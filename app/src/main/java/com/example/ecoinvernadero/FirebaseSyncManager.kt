package com.example.ecoinvernadero

import android.content.Context
import org.json.JSONObject
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL
import java.net.URLEncoder
import javax.net.ssl.HttpsURLConnection

/**
 * Sincronización con Firebase Realtime Database por HTTPS REST.
 * No requiere google-services.json: usa la URL de la base y, opcionalmente,
 * un token de base (?auth=). Todo el tráfico va cifrado por TLS.
 *
 * Estructura usada:
 *   invernadero/telemetria, invernadero/comandos, invernadero/estado,
 *   invernadero/eventos, invernadero/historial
 */
class FirebaseSyncManager(
    private val context: Context,
    private val onTelemetry: (Telemetry) -> Unit,
    private val onState: (LinkState, String) -> Unit,
    private val onLog: (String) -> Unit
) {

    private val commandQueue = OfflineQueue(context, "inv_cmds")
    private val eventQueue = OfflineQueue(context, "inv_events")
    private val historyQueue = OfflineQueue(context, "inv_hist")

    @Volatile private var running = false
    @Volatile private var foreground = true
    private var worker: Thread? = null

    fun start() {
        if (running) return
        running = true
        worker = Thread({ runLoop() }, "invernadero-firebase").apply {
            isDaemon = true
            start()
        }
    }

    fun stop() {
        running = false
        worker?.interrupt()
        worker = null
        onState(LinkState.DISCONNECTED, "Firebase detenido")
    }

    fun setForeground(value: Boolean) {
        foreground = value
    }

    fun queueSize() = commandQueue.size() + eventQueue.size() + historyQueue.size()

    fun clearQueues() {
        commandQueue.clear()
        eventQueue.clear()
        historyQueue.clear()
        onLog("[FIREBASE] Colas locales borradas")
    }

    /** Guarda una muestra para enviarla a /invernadero/historial cuando haya HTTPS. */
    fun sendTelemetry(telemetria: Telemetry) {
        val body = JSONObject()
            .put("seq", telemetria.seq)
            .put("dist", telemetria.distanceCm)
            .put("nivel", telemetria.levelPercent)
            .put("luz", telemetria.light)
            .put("servo", telemetria.ventPercent)
            .put("vent", telemetria.ventOpen)
            .put("alarma", telemetria.alarm)
            .put("sirena", telemetria.siren)
            .put("modo", telemetria.mode)
            .put("ts", if (telemetria.timestamp > 0) telemetria.timestamp else System.currentTimeMillis() / 1000)
            .toString()
        historyQueue.enqueue("SAMPLE", body)
    }

    fun sendCommand(cmd: String, levelPercent: Int? = null, light: Int? = null): Boolean {
        val cfg = ConnectionConfig.load(context)
        val body = JSONObject()
            .put("seq", ConnectionConfig.nextCommandSeq(context))
            .put("cmd", cmd)
            .put("ts", System.currentTimeMillis() / 1000)
            .apply {
                if (levelPercent != null) put("nivel", levelPercent)
                if (light != null) put("luz", light)
            }
            .toString()
        val result = if (foreground) request(cfg, "PUT", "/invernadero/comandos.json", body) else null
        if (result == null) {
            commandQueue.enqueue("CMD", body)
            onLog("[FIREBASE] Comando en cola (${commandQueue.size()})")
            return false
        }
        return true
    }

    fun logEvent(evento: String, detalle: String, exito: Boolean) {
        val body = JSONObject()
            .put("evento", evento)
            .put("detalle", detalle)
            .put("ok", exito)
            .put("ts", System.currentTimeMillis() / 1000)
            .toString()
        val cfg = ConnectionConfig.load(context)
        val result = if (foreground) request(cfg, "POST", "/invernadero/eventos.json", body) else null
        if (result == null) eventQueue.enqueue("EVENT", body)
    }

    private fun runLoop() {
        var backoff = 2_000L
        while (running) {
            if (!foreground) {
                pause(500)
                continue
            }
            val cfg = ConnectionConfig.load(context)
            if (!cfg.firebaseUrl.startsWith("https://", ignoreCase = true)) {
                onState(LinkState.DISABLED, "Configure la URL HTTPS de Firebase")
                pause(2_000)
                continue
            }
            try {
                onState(LinkState.CONNECTING, "Sincronizando con Firebase")
                flush(eventQueue, cfg, "POST", "/invernadero/eventos.json")
                flush(commandQueue, cfg, "PUT", "/invernadero/comandos.json")
                flush(historyQueue, cfg, "POST", "/invernadero/historial.json")

                val body = request(cfg, "GET", "/invernadero/telemetria.json", null)
                if (body == null) throw IOException("Sin respuesta de Firebase")

                parseTelemetry(body)?.let(onTelemetry)
                onState(LinkState.CONNECTED, "Firebase sincronizado")
                backoff = 2_000L
            } catch (e: Exception) {
                onState(LinkState.RECONNECTING, e.message ?: "Error de sincronización")
                pause(backoff)
                backoff = (backoff * 2).coerceAtMost(30_000L)
                continue
            }
            pause(2_500L)
        }
        onState(LinkState.DISCONNECTED, "Firebase detenido")
    }

    private fun flush(
        queue: OfflineQueue,
        cfg: ConnectionConfig.Values,
        method: String,
        path: String
    ) {
        while (queue.size() > 0) {
            val item = queue.snapshot().firstOrNull() ?: return
            if (request(cfg, method, path, item.payload) == null) return
            queue.removeFirst()
            onLog("[FIREBASE] Cola sincronizada (${queue.size()} pendientes)")
        }
    }

    private fun request(
        cfg: ConnectionConfig.Values,
        method: String,
        path: String,
        body: String?
    ): String? {
        if (!cfg.firebaseUrl.startsWith("https://", ignoreCase = true)) return null
        var urlText = cfg.firebaseUrl.trimEnd('/') + path
        if (cfg.firebaseToken.isNotBlank()) {
            val token = URLEncoder.encode(cfg.firebaseToken, "UTF-8")
            urlText += "?auth=$token"
        }
        var conn: HttpURLConnection? = null
        return try {
            val connection = URL(urlText).openConnection() as HttpsURLConnection
            conn = connection
            connection.connectTimeout = 4_000
            connection.readTimeout = 4_000
            connection.requestMethod = method
            connection.setRequestProperty("Content-Type", "application/json")
            connection.setRequestProperty("Accept", "application/json")
            if (body != null) {
                connection.doOutput = true
                connection.outputStream.use { it.write(body.toByteArray(Charsets.UTF_8)) }
            }
            val code = connection.responseCode
            if (code !in 200..299) {
                onLog("[FIREBASE] HTTP $code en $path")
                null
            } else {
                connection.inputStream.bufferedReader().use { it.readText() }
            }
        } catch (e: Exception) {
            onLog("[FIREBASE] ${e.message ?: "error de red"}")
            null
        } finally {
            conn?.disconnect()
        }
    }

    private fun parseTelemetry(body: String): Telemetry? = try {
        val json = JSONObject(body)
        val ventOpen = json.optBoolean("vent")
        Telemetry(
            seq = json.optLong("seq"),
            distanceCm = json.optInt("dist", 999),
            levelPercent = json.optInt("nivel"),
            light = json.optInt("luz"),
            ventPercent = if (json.has("servo")) json.optInt("servo") else if (ventOpen) 90 else 0,
            ventOpen = ventOpen,
            alarm = json.optBoolean("alarma"),
            siren = json.optBoolean("sirena"),
            mode = json.optString("modo", "AUTO"),
            timestamp = json.optLong("ts")
        )
    } catch (_: Exception) {
        null
    }

    private fun pause(ms: Long) {
        try {
            Thread.sleep(ms)
        } catch (_: InterruptedException) {
        }
    }
}
