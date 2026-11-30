package com.example.ecoinvernadero

import android.os.Handler
import android.os.Looper
import kotlin.random.Random

/**
 * Simulador local del Wemos para probar la app sin hardware.
 * Simula el estanque (nivel descendente), la luz y la ventilación automática.
 */
class DemoEngine(
    private val onTelemetry: (Telemetry) -> Unit,
    private val onLog: (String) -> Unit
) {

    private val handler = Handler(Looper.getMainLooper())
    private var running = false
    private var seq = 0L
    private var level = 62
    private var light = 520
    private var ventOpen = false
    private var alarm = false
    private var silenced = false
    private var manual = false
    private var thresholdLevel = 30
    private var thresholdLight = 600

    private val tick = object : Runnable {
        override fun run() {
            if (!running) return
            simular()
            handler.postDelayed(this, 2_000L)
        }
    }

    fun start() {
        if (running) return
        running = true
        onLog("[DEMO] Simulador de invernadero iniciado")
        handler.post(tick)
    }

    fun stop() {
        if (!running) return
        running = false
        handler.removeCallbacks(tick)
        onLog("[DEMO] Simulador detenido")
    }

    fun isRunning() = running

    fun sendCommand(cmd: String): Boolean {
        val limpio = cmd.trim().uppercase()
        when {
            limpio == "VENT_OPEN" -> {
                manual = true
                ventOpen = true
            }

            limpio == "VENT_CLOSE" -> {
                manual = true
                ventOpen = false
            }

            limpio == "AUTO" -> {
                manual = false
            }

            limpio == "ALARM_OFF" -> silenced = true

            limpio == "ALARM_ON" -> silenced = false

            limpio.startsWith("TH") -> {
                val partes = limpio.split(" ").filter { it.isNotBlank() }
                val nivel = partes.getOrNull(1)?.toIntOrNull() ?: thresholdLevel
                val luz = partes.getOrNull(2)?.toIntOrNull() ?: thresholdLight
                thresholdLevel = nivel.coerceIn(5, 80)
                thresholdLight = luz.coerceIn(0, 1023)
            }

            else -> {
                onLog("[DEMO] Comando no reconocido: $cmd")
                return false
            }
        }
        onLog("[DEMO] ACK $limpio")
        emitir()
        return true
    }

    fun sendThresholds(levelPercent: Int, lightValue: Int): Boolean {
        thresholdLevel = levelPercent.coerceIn(5, 80)
        thresholdLight = lightValue.coerceIn(0, 1023)
        onLog("[DEMO] Umbrales: nivel mínimo $thresholdLevel % / luz $thresholdLight")
        emitir()
        return true
    }

    private fun simular() {
        light = (light + Random.nextInt(-30, 31)).coerceIn(0, 1023)
        level = (level + Random.nextInt(-2, 1)).coerceIn(0, 100)
        if (level <= 6) {
            level = 72
            onLog("[DEMO] Estanque rellenado por el operador (72 %)")
        }

        alarm = level <= thresholdLevel
        if (!manual) ventOpen = !alarm && light >= thresholdLight
        emitir()
    }

    private fun emitir() {
        seq++
        val distanceCm = 40 - (level * 40 / 100)
        onTelemetry(
            Telemetry(
                seq = seq,
                distanceCm = distanceCm,
                levelPercent = level,
                light = light,
                ventPercent = if (ventOpen) 90 else 0,
                ventOpen = ventOpen,
                alarm = alarm,
                siren = alarm && !silenced,
                mode = if (manual) "MANUAL" else "AUTO",
                timestamp = System.currentTimeMillis() / 1000
            )
        )
    }
}
