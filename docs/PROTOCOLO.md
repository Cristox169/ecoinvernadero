# Protocolo de enlace app ↔ Wemos (EcoInvernadero)

## 1. Transporte

- TCP sobre WiFi, puerto **8080** por defecto (configurable en Ajustes).
- Una trama por línea, terminador `\n`, UTF-8.
- La app actúa como cliente; el Wemos escucha con `WiFiServer`.
- `TCP_NODELAY` activo en ambos extremos.

El mismo formato de líneas se imprime por el puerto serie del Wemos
(115200 baudios) para diagnóstico, y es el que valida el sketch de
autoverificación.

## 2. Formato de trama

```
seq|TIPO|payload|ts|hmac16
```

| Campo | Descripción |
|---|---|
| `seq` | Secuencia entera creciente por emisor. |
| `TIPO` | `PING`, `PONG`, `CMD`, `ACK`, `TELEMETRIA` o `EVENT`. |
| `payload` | JSON compacto en una sola línea, sin `|` ni saltos de línea. |
| `ts` | Segundos Unix del emisor; si el Wemos aún no tiene NTP usa `millis()/1000`. |
| `hmac16` | Primeros 16 caracteres hex de `HMAC-SHA256(DEVICE_KEY, "seq\|TIPO\|payload\|ts")`. |

Ejemplo con `DEVICE_KEY = CAMBIA_CLAVE_INVERNADERO_2026`:

```
1|PING|{}|1700000000|9a77f9162ac9e347
```

Cualquier cambio en `seq`, tipo, payload o `ts` invalida la firma. El receptor
calcula el HMAC y compara en tiempo constante; si no coincide, descarta la
trama y registra el evento `TRAMA_RECHAZADA` (en la app) o responde
`ACK {"ok":false,"error":"HMAC"}` (en el Wemos).

## 3. Tipos de mensaje

### PING / PONG

- La app envía `PING` cada **10 s**.
- El Wemos responde `PONG` con `{"ts":<epoch>}`.
- Si pasan **30 s** sin `PONG`, la app cierra el socket y reintenta.
- La app también reacciona a `TELEMETRIA` como señal de vida.

### CMD (app → Wemos)

Payload del invernadero:

```json
{"cmd":"VENT_OPEN"}
{"cmd":"TH","nivel":30,"luz":600}
```

| Comando | Efecto en el Wemos |
|---|---|
| `VENT_OPEN` | Fuerza apertura de la ventilación (servo 90°), modo MANUAL, LED verde. |
| `VENT_CLOSE` | Fuerza cierre de la ventilación (servo 0°), modo MANUAL. |
| `AUTO` | Vuelve al control por sensores (nivel + luz). |
| `ALARM_OFF` | Silencia la sirena; la alarma de nivel sigue visible. |
| `ALARM_ON` | Reactiva la sirena si el nivel sigue bajo. |
| `TH <nivel%> <luz>` | Ajusta umbral de nivel (5–80 %) y luz (1–1023). |

Respuesta:

```json
{"seq":7,"ok":true}
```

### TELEMETRIA (Wemos → app)

El Wemos la envía cada **2 s**, al conectar un cliente y al reconectar:

```json
{"seq":42,"dist":25,"nivel":38,"luz":820,"servo":90,"vent":true,
 "alarma":false,"sirena":false,"modo":"AUTO","ts":1700000123}
```

| Campo | Significado |
|---|---|
| `dist` | Distancia en cm entre el sensor y el agua; `999` si el HC-SR04 no responde. |
| `nivel` | Nivel del estanque en % (`0` si la lectura es inválida). |
| `luz` | Lectura analógica de la LDR (0–1023). |
| `servo` | Ángulo de la ventilación: `0` cerrada, `90` abierta. |
| `vent` | `true` si la ventilación está abierta. |
| `alarma` | `true` si el nivel está en o bajo el umbral. |
| `sirena` | `true` si la alarma está activa y no fue silenciada. |
| `modo` | `AUTO` o `MANUAL`. |
| `ts` | Segundos Unix o `millis()/1000` si no hay NTP. |

### EVENT (Wemos → app)

```json
{"evento":"NIVEL_BAJO","detalle":"Estanque en 22%","ts":1700000200,"seq":43}
```

Eventos propios del invernadero: `NIVEL_BAJO`, `NIVEL_NORMAL`,
`SIRENA_SILENCIADA`, `SIRENA_REACTIVADA`, `CMD`, `TRAMA_RECHAZADA`.

La app lo muestra en el registro y lo incluye en su auditoría local.

### ACK (Wemos → app)

Confirma un `CMD` recibido con HMAC válido:

```json
{"seq":7,"ok":true}
```

Si el comando no se reconoce o la firma falla:

```json
{"seq":7,"ok":false,"error":"HMAC"}
```

## 4. Lógica del invernadero en el Wemos

```
nivel  = (ALTURA_ESTANQUE_CM - dist) * 100 / ALTURA_ESTANQUE_CM
alarma = nivel <= umbralNivel
AUTO   → ventAbrir = !alarma && luz >= umbralLuz
MANUAL → ventAbrir = abrirManual (VENT_OPEN / VENT_CLOSE)
sirena = alarma && !silencio
```

- LED verde = ventilación abierta; LED rojo = alarma de nivel.
- Sirena: tono de 1800 Hz cada 2 s mientras `sirena` esté activa.
- Pulsador D3 alterna silencio/reactivación física de la sirena.

## 5. Máquina de estados del enlace (app)

```
DISABLED ──(IP configurada)──► CONNECTING ──(socket)──► CONNECTED
     ▲                              │                      │
     │                              │ error                │ sin PONG 30 s
     │                              ▼                      ▼
     └──────────────────────── RECONNECTING ◄──────────────┘
                              backoff 1→2→4…→30 s
```

- `onPause` pausa el bucle sin cerrar la configuración; `onResume` lo reanuda.
- Los comandos se encolan antes de intentar enviarlos. Al conectar, la cola se
  vacía en orden.
- La cola TCP guarda hasta 200 elementos (`OfflineQueue`).

## 6. Cola offline

| Extremo | Archivo / almacén | Límite | Contenido |
|---|---|---|---|
| App | `SharedPreferences` `inv_queue_tcp_cmds` | 200 | Comandos pendientes |
| App | `SharedPreferences` `inv_queue_inv_cmds`, `inv_queue_inv_events`, `inv_queue_inv_hist` | 200 c/u | Eventos, comandos e historial para Firebase |
| App | `filesDir/invernadero.ndjson` | 2000 | Muestras de telemetría |
| Wemos | `/eventos.ndjson` (LittleFS) | 64 KB | Eventos pendientes de Firebase |
| Wemos | `/telemetria.ndjson` (LittleFS) | 24 KB | Telemetría sin cliente TCP |

Al superar el límite, el archivo se recorta conservando la mitad más reciente.
Al reconectar, el Wemos reenvía la telemetría guardada como tramas firmadas y
luego borra el archivo.

## 7. Compatibilidad

- La app usa sockets Java estándar y HMAC con `javax.crypto`; no requiere
  Play Services.
- El Wemos usa `ESP8266WiFi`, `WiFiServer`, `Servo` y BearSSL incluidos en el
  core ESP8266.
- El payload no contiene `|`; los textos de eventos se escapan para JSON.
- Las tramas no llevan acuse de telemetría: la app mide pérdida sobre PING/CMD.
- No hay control de replay por ventana temporal; el HMAC garantiza autenticidad
  e integridad, no unicidad. Ver `SEGURIDAD.md`.
