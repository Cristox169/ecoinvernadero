# EcoInvernadero · Monitoreo y ventilación automática IoT

Aplicación Android nativa (Kotlin + XML) y firmware para **Wemos D1 mini
(ESP8266)** que monitorean el **nivel de agua de un estanque** (HC-SR04) y la
**luz del invernadero** (LDR), abren una **ventilación con servomotor** cuando
hay luz suficiente, y activan una **sirena** cuando el estanque baja del mínimo.
El enlace con la app es TCP autenticado con HMAC-SHA256 y la sincronización con
**Firebase Realtime Database** es por HTTPS.

> Este proyecto es una aplicación **distinta** del control de acceso del ZIP
> original: aquí el propósito es el riego y el clima de un invernadero. La
> lógica, los comandos y la base de datos cambiaron (ver
> [Diferencias con el proyecto original](#diferencias-con-el-proyecto-original)).

Proyecto académico de la asignatura **TI3042 · Aplicaciones Móviles para IoT**
(Unidad 3). El repositorio incluye el código fuente completo, el firmware, la
documentación de cumplimiento y un ZIP descargable.

![Pantalla de inicio de sesión](docs/capturas/01-login.png)

## Características

| Área | Implementación |
|---|---|
| Autenticación local | Usuario `admin`, contraseña derivada con PBKDF2-HMAC-SHA1 (120 000 iteraciones + sal aleatoria). Bloqueo de 30 s tras 3 fallos. |
| Enlace IoT | TCP 8080 contra el Wemos, tramas `seq\|TIPO\|payload\|ts\|hmac16` firmadas con HMAC-SHA256. |
| Comandos | `VENT_OPEN`, `VENT_CLOSE`, `AUTO`, `ALARM_OFF`, `ALARM_ON`, `TH <nivel%> <luz>` y comando manual libre. |
| Telemetría | Distancia al agua, nivel del estanque (%), luz, ángulo del servo, ventilación abierta/cerrada, alarma de nivel, sirena, modo, secuencia y marca de tiempo. |
| Automatización | Modo AUTO: abre la ventilación si el nivel es seguro **y** hay luz sobre el umbral. Nivel bajo → alarma y sirena. |
| Salud del enlace | PING/PONG cada 10 s, timeout de 30 s, reconexión con backoff 1 → 30 s, latencia, paquetes Tx/Rx y pérdida. |
| Almacenamiento local | Hasta 2000 muestras NDJSON en el teléfono y cola de comandos/eventos/historial (200 elementos por cola). |
| Firebase | Telemetría, historial, eventos y comandos por REST HTTPS; colas que se vacían al recuperar la conexión. |
| Auditoría | Cadena SHA-256 de eventos de seguridad, con verificación completa desde la app. |
| Modo demo | Simulación interna del estanque (el nivel baja y se rellena) sin hardware ni red. |
| Compatibilidad | `minSdk 24` (Android 7.0), `targetSdk 37`, sin bibliotecas nativas por ABI. |

### Capturas

| Clima (nivel, luz, ventilación) | Riego (controles) | Alarma de nivel bajo |
|---|---|---|
| ![Clima](docs/capturas/03-demo.png) | ![Riego](docs/capturas/05-ventilacion.png) | ![Alarma](docs/capturas/06-alarma.png) |

Más evidencia en [`docs/capturas/`](docs/capturas/): login, registro de tramas,
auditoría, ajustes y enlace TCP conectado.

## Qué hace el sistema

1. El HC-SR04 mide la distancia a la superficie del agua montado en la tapa del
   estanque; el firmware la convierte a **nivel %** (`ALTURA_ESTANQUE_CM = 40`).
2. El LDR entrega la **luz** del invernadero (0–1023 en `A0`).
3. **Modo AUTO:** si el nivel está sobre el umbral y la luz alcanza el umbral,
   el servo abre la ventilación (90°). Si el nivel baja, la ventilación se
   cierra y se activa la **sirena**.
4. **Modo MANUAL:** la app abre o cierra la ventilación a mano; la sirena puede
   silenciarse con `ALARM_OFF` o con el pulsador D3 del Wemos.
5. La app muestra el estado, permite cambiar umbrales con `TH` y registra todo
   en la cadena de auditoría.

## Estructura del repositorio

```
EcoInvernadero/
├── app/                        App Android (Kotlin, ViewBinding, Material 3)
├── firmware/
│   ├── ecoinvernadero/         Sketch principal del Wemos D1 mini
│   ├── tinkercad_invernadero/  Prototipo Arduino Uno para Tinkercad Circuits
│   └── esp8266_core_verification/  Autoverificación de HMAC y LittleFS
├── firebase/database.rules.json    Reglas cerradas para RTDB (nodo invernadero)
├── tools/simulador_invernadero.js  Servidor TCP de laboratorio (Node.js)
├── docs/                       Cumplimiento, protocolo, seguridad, pruebas, capturas
└── README.md
```

## Requisitos

- Android Studio con JDK 17 o superior (se probó con el JBR de Android Studio).
- Android SDK 37 y un emulador o teléfono con Android 7.0 o superior.
- Para el firmware: Arduino IDE con el core **ESP8266 >= 3.0** y placa
  *LOLIN(WEMOS) D1 R2 & mini*.
- Node.js solo si se desea usar el simulador TCP.

## Puesta en marcha de la app

> **No abra el archivo `.zip` directamente en Android Studio.** Descomprímalo y
> abra la **carpeta** que contiene `settings.gradle.kts`. Si selecciona el ZIP en
> `File > Open`, Android Studio no reconoce el proyecto ni muestra el botón Run.
> Tampoco abra una carpeta que solo contenga otra carpeta: debe ver
> `settings.gradle.kts` al mismo nivel que `app/`, `gradle/` y `build.gradle.kts`.
> Pasos exactos en [`ABRIR_AQUI.txt`](ABRIR_AQUI.txt).

1. Descomprima el ZIP y abra la carpeta extraída. Los dos ZIP de entrega
   ([`dist/EcoInvernadero.zip`](dist/EcoInvernadero.zip) y
   [`dist/EcoInvernadero-EVA3-AndroidStudio.zip`](dist/EcoInvernadero-EVA3-AndroidStudio.zip))
   incluyen `local.properties` con la ruta del SDK de este equipo.
2. Android Studio → `File > Open` → seleccione la carpeta `EcoInvernadero`.
3. Espere la sincronización de Gradle. Si no aparece Run:
   `File > Sync Project with Gradle Files`.
4. Seleccione el módulo `app` y un emulador o teléfono, y pulse **Run**.
5. Inicie sesión con **usuario `admin`** y **contraseña `Admin123!`**.
   - La contraseña se guarda derivada, nunca en texto plano.
   - Tras 3 intentos fallidos la cuenta se bloquea 30 segundos.
   - Para una entrega real cambie `DEFAULT_PASSWORD` en
     `app/src/main/java/com/example/ecoinvernadero/SecurityManager.kt` y
     reinstale; no existe pantalla de cambio de contraseña.

Compilación por consola:

```bash
./gradlew assembleDebug
./gradlew testDebugUnitTest
```

APK generado en `app/build/outputs/apk/debug/app-debug.apk`.

## Conexión con el hardware

### Cableado del Wemos D1 mini

| Elemento | Pin Wemos | GPIO | Nota |
|---|---|---|---|
| HC-SR04 TRIG | D1 | 5 | Salida de disparo; sensor en la tapa del estanque |
| HC-SR04 ECHO | D2 | 4 | Entrada; use divisor de tensión si el sensor es de 5 V |
| Servomotor (ventilación) | D5 | 14 | Señal PWM; alimente el servo con fuente externa y tierra común |
| LED verde | D6 | 12 | Indica ventilación abierta; resistencia de 220 Ω |
| LED rojo | D7 | 13 | Indica alarma de nivel bajo; resistencia de 220 Ω |
| Pulsador de sirena | D3 | 0 | `INPUT_PULLUP`; el otro extremo a GND; silencia/reactiva |
| Buzzer | D8 | 15 | Sirena de nivel bajo (tono 1800 Hz cada 2 s) |
| LDR | A0 | — | Divisor con resistencia de 10 kΩ a 3.3 V |

### Configurar el firmware

Edite las primeras constantes de
[`firmware/ecoinvernadero/ecoinvernadero.ino`](firmware/ecoinvernadero/ecoinvernadero.ino):

```cpp
const char* WIFI_SSID     = "TU_WIFI";
const char* WIFI_PASS     = "TU_CLAVE";
const char* FIREBASE_HOST = "tu-proyecto-default-rtdb.firebaseio.com";
const char* FIREBASE_AUTH = "TU_DATABASE_SECRET";
const char* DEVICE_KEY    = "CAMBIA_CLAVE_INVERNADERO_2026";

const int ALTURA_ESTANQUE_CM = 40;  // altura útil del estanque
```

`DEVICE_KEY` debe coincidir con la clave configurada en la app (Ajustes).
Cargue el sketch y anote la IP que asigna el router; en la app use esa IP y el
puerto `8080`. El firmware sigue midiendo y accionando sin WiFi y guarda eventos
y telemetría en LittleFS para reenviarlos al reconectar.

Antes de cargar, ejecute el sketch de
[`firmware/esp8266_core_verification`](firmware/esp8266_core_verification/esp8266_core_verification.ino)
si desea comprobar HMAC y LittleFS; debe imprimir `RESULTADO|OK`.

## Probar sin hardware

```bash
node tools/simulador_invernadero.js
```

El simulador genera nivel de estanque y luz, responde `PONG`, `ACK` y telemetría
firmada con la misma `DEVICE_KEY`. En el emulador de Android, redirija el puerto:

```bash
adb reverse tcp:8080 tcp:8080
```

En **Ajustes** configure host `127.0.0.1`, puerto `8080` y la misma
`DEVICE_KEY`. Pulse **CONECTAR**.

También puede pulsar **DEMO** para usar el generador interno: el estanque baja
poco a poco, dispara la alarma y se rellena solo, sin servidor ni red.

## Sistema Tinkercad (Arduino Uno)

Tinkercad no tiene ESP8266/Wemos ni WiFi, así que el prototipo de Tinkercad
replica el **mismo sistema físico** (HC-SR04, LDR, servo, LEDs, sirena y
pulsador) sobre Arduino Uno y emite por el Monitor Serie las **mismas tramas
firmadas** `seq|TIPO|payload|ts|hmac16` que la app, con un potenciómetro que
simula el nivel del estanque.

- Guía de montaje, cableado y pruebas:
  [`docs/TINKERCAD_INVERNADERO.md`](docs/TINKERCAD_INVERNADERO.md).
- Código de archivo único para pegar en Tinkercad:
  [`firmware/tinkercad_invernadero/pegar_en_tinkercad.txt`](firmware/tinkercad_invernadero/pegar_en_tinkercad.txt).
- Sketch legible para Arduino IDE:
  [`firmware/tinkercad_invernadero/tinkercad_invernadero.ino`](firmware/tinkercad_invernadero/tinkercad_invernadero.ino).

La conexión real con la app se hace con el Wemos o el simulador Node; Tinkercad
valida sensores, actuadores, umbrales, sirena y firmas HMAC antes del montaje.

## Firebase Realtime Database

La app no necesita `google-services.json`: usa la API REST de RTDB. Cree su
propio proyecto y habilite Realtime Database. En **Ajustes** pegue la URL
`https://<proyecto>-default-rtdb.firebaseio.com` y, si corresponde, el token de
base (`?auth=`). Solo se aceptan URL `https://`.

Estructura:

```
invernadero/
  telemetria : {seq, dist, nivel, luz, servo, vent, alarma, sirena, modo, ts}
  comandos   : {seq, cmd, nivel?, luz?, ts}
  estado     : {ultimoCmdSeq, cmd, ok, ts}
  eventos    : lista push {evento, detalle, ok?, ts, seq?}
  historial  : lista push {seq, dist, nivel, luz, servo, vent, alarma, sirena, modo, ts}
```

Aplique [`firebase/database.rules.json`](firebase/database.rules.json): niega
todo por defecto y exige autenticación bajo `invernadero`. El *database secret*
de Firebase omite las reglas, por lo que es solo para laboratorio; en producción
use Firebase Authentication y tokens de usuario.

## Arquitectura del enlace

```
┌──────────────────────────┐        TCP 8080 (HMAC-SHA256)        ┌─────────────────────┐
│ App Android              │  PING / CMD / TELEMETRIA / ACK ...   │ Wemos D1 mini       │
│ LoginActivity            │ ◄──────────────────────────────────► │ Servidor TCP        │
│ MainActivity             │                                      │ Servo + HC-SR04+LDR │
│ DeviceLinkManager        │                                      │ Sirena + LEDs       │
│ FirebaseSyncManager ─────┼──── HTTPS REST ──► Firebase RTDB ◄───┼── HTTPS REST ───────┘
└──────────────────────────┘                                      └─────────────────────┘
```

- La app inicia el enlace, envía comandos firmados y valida cada respuesta.
- El Wemos mantiene su automatización local aunque se caiga la red.
- Ambos extremos guardan datos pendientes y los reenvían al reconectar.
- Firebase es el almacenamiento externo opcional de telemetría, historial y
  auditoría.

Detalle de tramas, estados y códigos en [`docs/PROTOCOLO.md`](docs/PROTOCOLO.md).

## Diferencias con el proyecto original

| Aspecto | ZIP original (control de acceso) | EcoInvernadero |
|---|---|---|
| Propósito | Abrir una barrera al detectar presencia en la oscuridad | Regar y ventilar un invernadero según nivel de agua y luz |
| Sensores leídos | Distancia (presencia) + luz (noche) | Distancia (nivel del estanque) + luz (clima) |
| Decisión | `AUTO`: abre si presencia y poca luz | `AUTO`: abre ventilación si **nivel seguro y luz alta** |
| Actuadores | Barrera + LEDs | Ventilación (servo) + LEDs + **sirena de nivel bajo** |
| Comandos | `OPEN`, `CLOSE`, `EMERG_ON/OFF`, `TH` | `VENT_OPEN`, `VENT_CLOSE`, `ALARM_OFF/ON`, `TH` |
| Nodo Firebase | `acceso/` | `invernadero/` |
| Campos nuevos | — | `nivel`, `vent`, `sirena` |
| Pestañas | Monitoreo / Activador / Conexión | Clima / Riego / Registro / Ajustes |

## Seguridad y límites

- **Integridad y autenticidad:** cada trama TCP lleva HMAC-SHA256 truncado a
  16 hex; una trama alterada se rechaza y se registra el evento.
- **Credenciales:** PBKDF2 con sal aleatoria; comparación en tiempo constante;
  bloqueo temporal; `allowBackup=false`.
- **Auditoría:** cadena SHA-256 verificable desde la app (pantalla Registro →
  AUDITORÍA).
- **Transporte:** Firebase exige HTTPS. El enlace TCP **no cifra** el
  contenido: HMAC protege integridad y autenticidad, no confidencialidad. Para
  datos sensibles use TLS, una red aislada o una VPN.
- El firmware usa `setInsecure()` en la demostración. En producción valide el
  certificado del servidor (huella o CA).
- Las reglas incluidas son una base cerrada; adáptelas a su proyecto y revise
  los permisos antes de publicar.
- **Ningún apartado de este repositorio constituye una certificación ISO.**
  Se siguen buenas prácticas alineadas con ISO/IEC 27001, pero no existe una
  auditoría ni un certificado asociado.

## Documentación

| Documento | Contenido |
|---|---|
| [`docs/INFORME_ECOINVERNADERO_EVA3.docx`](docs/INFORME_ECOINVERNADERO_EVA3.docx) | Informe Word de la aplicación: arquitectura, pantallas, firmware, Tinkercad, pruebas y cumplimiento de la escala. |
| [`docs/CUMPLIMIENTO_ESCALA_U3.md`](docs/CUMPLIMIENTO_ESCALA_U3.md) | Mapa de los 14 indicadores de la escala y los 6 pasos de la guía, con evidencia y prueba reproducible. |
| [`docs/PROTOCOLO.md`](docs/PROTOCOLO.md) | Formato de tramas, comandos del invernadero, estados, timeouts y ejemplos. |
| [`docs/SEGURIDAD.md`](docs/SEGURIDAD.md) | Modelo de amenazas, controles implementados y límites declarados. |
| [`docs/CONTINGENCIA.md`](docs/CONTINGENCIA.md) | Operación sin red, colas, reconexión y recuperación. |
| [`docs/PRUEBAS.md`](docs/PRUEBAS.md) | Pruebas unitarias, de emulador y de enlace TCP con resultados. |
| [`docs/GUIA_RAPIDA.md`](docs/GUIA_RAPIDA.md) | Puesta en marcha paso a paso para la demostración. |
| [`docs/TINKERCAD_INVERNADERO.md`](docs/TINKERCAD_INVERNADERO.md) | Montaje, diagrama de conexiones, código y pruebas del prototipo Arduino Uno en Tinkercad. |
| [`docs/tinkercad/diagrama_conexiones.png`](docs/tinkercad/diagrama_conexiones.png) | Diagrama visual de conexiones para armar el circuito en Tinkercad. |

## Pruebas realizadas

- `./gradlew assembleDebug testDebugUnitTest` → compilación correcta y 5/5
  pruebas de `SecureChannelTest`.
- Emulador Pixel 8 (API 37): login, panel Clima, DEMO (nivel 59 % → alarma en
  17 %, relleno a 72 %), ventilación manual 90°, silencio de sirena, registro,
  auditoría y ajustes.
- Enlace real contra `tools/simulador_invernadero.js`: estado `CONECTADO`,
  telemetría firmada, `Tx/Rx` sin pérdidas, comando `VENT_CLOSE` confirmado con
  `ACK` y HMAC válido en todas las tramas.
- Capturas en [`docs/capturas/`](docs/capturas/).

## Entrega

- [`dist/EcoInvernadero.zip`](dist/EcoInvernadero.zip): código fuente con la
  carpeta del proyecto en la raíz del ZIP (versión "extraer y abrir").
- [`dist/EcoInvernadero-EVA3-AndroidStudio.zip`](dist/EcoInvernadero-EVA3-AndroidStudio.zip):
  el mismo código, plano, para abrir y ejecutar directamente en este equipo.
  Incluye el APK en la raíz del ZIP.
- Ambos incluyen `local.properties` con la ruta del SDK local; en otro PC
  Android Studio lo regenera desde `Project Structure > SDK Location`.
- [`dist/EcoInvernadero-debug.apk`](dist/EcoInvernadero-debug.apk): APK ya
  compilado para instalar sin Android Studio.

Los ZIP incluyen la app, el firmware, las reglas, el simulador, la documentación
y las capturas; excluyen artefactos de compilación y credenciales.

---

Proyecto académico TI3042 · Unidad 3 · 2026.
