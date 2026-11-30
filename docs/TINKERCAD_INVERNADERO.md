# Sistema Tinkercad · EcoInvernadero (Arduino Uno)

Guía para construir en **Tinkercad Circuits** el sistema de sensores y
actuadores del invernadero, con el **mismo protocolo firmado** que usa la app
Android. Diseñado para el prototipo físico de la Unidad 1 y para demostrar la
lógica sin hardware.

> **Alcance real de Tinkercad:** Tinkercad no tiene ESP8266/Wemos ni WiFi, por lo
> que **no puede abrir el socket TCP 8080** de la app. Este montaje replica el
> sistema físico (HC-SR04, LDR, servo, LEDs, sirena, pulsador) y emite por el
> Monitor Serie las mismas tramas `seq|TIPO|payload|ts|hmac16`. La conexión
> real con la app se hace con `firmware/ecoinvernadero` (Wemos D1 mini) o con
> `tools/simulador_invernadero.js`. El diseño se construye en la cuenta de
> Tinkercad del estudiante: esta guía no modifica ni edita ningún diseño
> existente.

## 1. Componentes en Tinkercad

| Componente (buscador) | Cantidad | Uso |
|---|---|---|
| Arduino Uno R3 | 1 | Microcontrolador |
| Breadboard pequeño | 1 | Montaje |
| Sensor ultrasónico HC-SR04 | 1 | Distancia al agua (nivel) |
| Servomotor | 1 | Compuerta de ventilación 0–90° |
| LED (verde y rojo) | 2 | Ventilación abierta / alarma |
| Resistencia 220 Ω | 2 | Protección de los LEDs |
| Zumbador piezoeléctrico | 1 | Sirena de nivel bajo |
| Pulsador | 1 | Silenciar la sirena |
| Fotoresistencia (LDR) | 1 | Luz del invernadero |
| Resistencia 10 kΩ | 1 | Divisor del LDR |
| Potenciómetro | 1 | Simula el nivel de agua |

## 2. Cableado

![Diagrama de conexiones](tinkercad/diagrama_conexiones.png)

Diagrama completo: [`tinkercad/diagrama_conexiones.png`](tinkercad/diagrama_conexiones.png)
(vector editable en `tinkercad/diagrama_conexiones.svg`).

El diagrama usa exactamente los pines del sketch. Para armarlo en Tinkercad:

1. Arrastre el **Arduino Uno R3** y una **protoboard** al área de trabajo.
2. Coloque a la derecha del Arduino el pulsador, los dos LEDs con sus
   resistencias de 220 Ω, el zumbador, el HC-SR04 y el servo.
3. Coloque a la izquierda el **LDR con su resistencia de 10 kΩ** y el
   **potenciómetro** (estanque simulado).
4. Una cada señal al pin indicado. Los **5 V** van al riel positivo y los
   **GND** al riel negativo; recuerde que los rieles del protoboard no están
   unidos entre sí, así que puentee `+` con `+` y `-` con `-`.
5. El HC-SR04 no entrega una distancia manipulable en Tinkercad: el nivel se
   controla con el potenciómetro (0 % = estanque vacío / alarma).

> Este repositorio no crea ni modifica circuitos dentro de Tinkercad: el
> montaje se arma en la cuenta del estudiante con este diagrama. Si pega el
> enlace de solo lectura del circuito, se puede revisar contra el sketch sin
> editarlo.

| Componente | Pin del componente | Arduino Uno |
|---|---|---|
| HC-SR04 | VCC | 5V |
| HC-SR04 | GND | GND |
| HC-SR04 | TRIG | **D7** |
| HC-SR04 | ECHO | **D6** |
| Servo | Alimentación (+) | 5V |
| Servo | Tierra (−) | GND |
| Servo | Señal | **D9** |
| LED verde | Ánodo (largo) | **D4** → resistencia 220 Ω → GND |
| LED rojo | Ánodo (largo) | **D3** → resistencia 220 Ω → GND |
| Zumbador | Positivo | **D5** |
| Zumbador | Negativo | GND |
| Pulsador | Terminal 1 | **D2** |
| Pulsador | Terminal 2 | GND |
| LDR | Terminal 1 | 5V |
| LDR | Terminal 2 | **A0** y resistencia 10 kΩ a GND |
| Potenciómetro | Extremos | 5V y GND |
| Potenciómetro | Cursor (medio) | **A1** |

El potenciómetro hace de "estanque": en Tinkercad el HC-SR04 no entrega una
distancia manipulable, así que el sketch usa el potenciómetro para simular el
nivel. Si el HC-SR04 entrega una medida válida (placa real), el sketch la usa
automáticamente.

## 3. Cargar el código

1. En el editor de Tinkercad, abra **Código** y elija la vista **Texto**.
2. Borre el contenido y pegue **completo** el archivo
   [`pegar_en_tinkercad.txt`](../../firmware/tinkercad_invernadero/pegar_en_tinkercad.txt)
   (incluye el bloque SHA-256/HMAC y el sketch en un solo archivo, porque
   Tinkercad no permite agregar librerías ni archivos .h).
3. Pulse **Iniciar simulación**.

Los archivos por separado ([`tinkercad_invernadero.ino`](../../firmware/tinkercad_invernadero/tinkercad_invernadero.ino)
y [`sha256_hmac.h`](../../firmware/tinkercad_invernadero/sha256_hmac.h)) son la
versión legible para Arduino IDE y repositorio.

## 4. Operar la simulación

1. Abra el **Monitor Serie** y seleccione **115200 baudios** con terminación
   **Nueva línea**.
2. Al iniciar aparece:

```
READY|EcoInvernadero|v1.0 Tinkercad
Comandos: VENT_OPEN VENT_CLOSE AUTO ALARM_OFF ALARM_ON TH <nivel> <luz> PING
```

3. Cada 2 s se imprime una trama de telemetría firmada:

```
7|TELEMETRIA|{"seq":7,"dist":28,"nivel":30,"luz":412,"servo":0,"vent":false,
"alarma":true,"sirena":true,"modo":"AUTO","ts":14}|2f6a1c0b9d8e4a73
```

4. Escriba comandos en el monitor (con Enter):

| Comando | Efecto esperado | Respuesta |
|---|---|---|
| `PING` | — | `seq|PONG|{"ts":...}|ts|hmac16` |
| `VENT_OPEN` | Servo 90°, modo MANUAL, LED verde | `ACK ... "ok":true` y telemetría |
| `VENT_CLOSE` | Servo 0°, modo MANUAL | `ACK ... "ok":true` |
| `AUTO` | Vuelve a sensores | `ACK ... "ok":true` |
| `ALARM_OFF` | Silencia la sirena | `ACK ... "ok":true` |
| `ALARM_ON` | Reactiva la sirena | `ACK ... "ok":true` |
| `TH 40 300` | Umbral nivel 40 %, luz 300 | `ACK ... "ok":true` |
| Botón físico | Alterna silencio | `EVENT|SIRENA_SILENCIADA` / `EVENT|SIRENA_REACTIVADA` |

5. Gire el potenciómetro para cambiar el nivel:

| Potenciómetro | Nivel | Distancia equivalente | Resultado |
|---|---|---|---|
| 0 % | 0 % | 40 cm | Alarma y sirena |
| 30 % | 30 % | 28 cm | Alarma si el umbral es 30 % |
| 60 % | 60 % | 16 cm | Normal; ventilación si hay luz |
| 100 % | 100 % | 0 cm | Estanque lleno |

6. Para provocar la apertura automática: nivel sobre el umbral **y** LDR
   iluminado (presione el LDR y mueva el control de luz de Tinkercad).

## 5. Verificar la firma HMAC

Todas las tramas usan `hmac16 = primeros 16 hex de
HMAC-SHA256("CAMBIA_CLAVE_INVERNADERO_2026", "seq|TIPO|payload|ts")`, igual que
la app y el firmware del Wemos. Verificación con Node.js:

```bash
node -e "const c=require('crypto');console.log(c.createHmac('sha256','CAMBIA_CLAVE_INVERNADERO_2026').update('1|PING|{}|1700000000').digest('hex').slice(0,16))"
# c8a27d4da3a238f8
```

La implementación C++ del sketch fue validada contra este mismo resultado y
compila con `avr-g++` (ATmega328P). En la app, una trama con HMAC incorrecto
se rechaza y se registra `TRAMA_RECHAZADA`.

## 6. Cómo se conecta con la app

```
┌──────────────────┐   TCP 8080 firmado   ┌──────────────────┐
│ App EcoInvernadero│ ◄─────────────────► │ Wemos D1 mini    │  hardware real
└──────────────────┘                       └──────────────────┘
        ▲
        │ mismo protocolo y lógica
┌──────────────────┐   Monitor Serie     ┌──────────────────┐
│ App / simulador   │ ◄──── (demo) ─────► │ Arduino Uno      │  Tinkercad
└──────────────────┘                     └──────────────────┘
```

- La app no se conecta directamente a Tinkercad: Tinkercad no expone red.
- Para la demo con la app se usa el Wemos o el simulador Node
  (`docs/GUIA_RAPIDA.md`, secciones 3 y 4).
- El montaje Tinkercad sirve para validar sensores, actuadores, umbrales,
  sirena, protocolo y firmas antes de montar el hardware real.

## 7. Pruebas sugeridas (evidencia para la escala)

| Prueba | Cómo | Indicador |
|---|---|---|
| P1 | `PING` → `PONG` firmado en el monitor | 3.1.3.8 |
| P2 | `VENT_OPEN` / `VENT_CLOSE` → servo y ACK | 3.1.3.9 |
| P3 | Potenciómetro a 20 % → alarma + sirena + LED rojo | 3.1.3.9, 3.1.4.13 |
| P4 | `ALARM_OFF` → sirena se detiene | 3.1.3.9 |
| P5 | Verificar HMAC de una trama copiada | 3.1.1.1, 3.1.1.2 |
| P6 | `TH 40 300` → nuevo umbral en la siguiente telemetría | 3.1.3.9 |
| P7 | Pulsador → evento de silencio | 3.1.3.8 |

> Tinkercad no simula WiFi, TCP ni Firebase: los indicadores de reconexión,
> almacenamiento temporal y sincronización externa se demuestran con el
> firmware del Wemos, el simulador Node y la app (ver `docs/PRUEBAS.md`).

## 8. Entrega del diseño

Comparta el circuito con **Compartir → Enlace público (solo lectura)** y pegue
ese enlace en el informe o en el README de su entrega. El enlace es de solo
lectura para el docente; no requiere cuenta para verlo.
