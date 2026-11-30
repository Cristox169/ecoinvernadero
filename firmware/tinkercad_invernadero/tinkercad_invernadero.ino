/*
  EcoInvernadero - Prototipo Tinkercad (Arduino Uno)
  ==================================================
  Sistema de sensores y actuadores del invernadero que se conecta con la
  aplicacion Android EcoInvernadero (version Wemos D1 mini / TCP 8080).

  IMPORTANTE - Que simula y que no:
    - Tinkercad Circuits NO tiene ESP8266/Wemos ni WiFi, por lo que no puede
      abrir el socket TCP de la app. Este montaje replica el MISMO sistema
      fisico (sensores, actuadores y logica) y emite por el Monitor Serie las
      mismas tramas firmadas con HMAC-SHA256 que el firmware real, para
      demostrar el protocolo sin hardware.
    - El HC-SR04 de Tinkercad no entrega una distancia interactiva. Por eso el
      nivel de agua se simula con el potenciometro de A1. Si el HC-SR04
      entrega una medida valida (placa real), se usa esa medida.
    - Para la conexion real con la app use firmware/ecoinvernadero (Wemos D1
      mini) o tools/simulador_invernadero.js (Node.js).

  Hardware (identico en pines al firmware del Wemos):
    HC-SR04 TRIG .... D7        LED verde .... D4 (ventilacion abierta)
    HC-SR04 ECHO .... D6        LED rojo ..... D3 (alarma de nivel)
    Servo ........... D9        Buzzer ....... D5 (sirena 1800 Hz)
    Pulsador ........ D2        LDR .......... A0
    Potenciometro ... A1 (nivel de agua simulado)

  Comandos por Monitor Serie (115200 o 9600, con salto de linea):
    VENT_OPEN / VENT_CLOSE / AUTO / ALARM_OFF / ALARM_ON / TH <nivel%> <luz>
    PING

  Tramas de salida (una por linea):
    seq|TELEMETRIA|{...}|ts|hmac16
    seq|PONG|{"ts":...}|ts|hmac16
    seq|ACK|{"cmd":"...","ok":true}|ts|hmac16
    hmac16 = primeros 16 hex de HMAC-SHA256(DEVICE_KEY, "seq|TIPO|payload|ts")
*/

#include <Servo.h>
#include "sha256_hmac.h"

const char* DEVICE_KEY = "CAMBIA_CLAVE_INVERNADERO_2026";

const uint8_t PIN_TRIG = 7;
const uint8_t PIN_ECHO = 6;
const uint8_t PIN_SERVO = 9;
const uint8_t PIN_LED_VERDE = 4;
const uint8_t PIN_LED_ROJO = 3;
const uint8_t PIN_BOTON = 2;
const uint8_t PIN_BUZZER = 5;
const uint8_t PIN_LDR = A0;
const uint8_t PIN_POT_NIVEL = A1;

const int ALTURA_ESTANQUE_CM = 40;
const unsigned long INTERVALO_TELEMETRIA = 2000;
const unsigned long INTERVALO_BEEP = 2000;

Servo ventilacion;

int umbralNivel = 30;
int umbralLuz = 600;
bool modoAuto = true;
bool abrirManual = false;
bool silencio = false;
bool ultimaAlarma = false;

uint32_t secuencia = 0;
unsigned long tTelemetria = 0;
unsigned long tBeep = 0;
unsigned long tBoton = 0;
bool botonAnterior = HIGH;
String lineaSerie;

struct Telemetria {
  int dist;
  int nivel;
  int luz;
  int servo;
  bool vent;
  bool alarma;
  bool sirena;
  const char* modo;
};

Telemetria ultima = {999, 0, 0, 0, false, false, false, "AUTO"};

void actualizarSensores();
void aplicarSalidas(bool ventAbrir, bool alarma);
void atenderSirena();
void atenderBoton();
void atenderSerie();
void procesarComando(const String& linea);
void responderAck(const String& cmd, bool ok);
String jsonTelemetria();
String construirTrama(const String& tipo, const String& payload);

int medirDistancia() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long d = pulseIn(PIN_ECHO, HIGH, 30000UL);
  if (d == 0) return -1;
  return (int)(d / 58UL);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED_VERDE, OUTPUT);
  pinMode(PIN_LED_ROJO, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_BOTON, INPUT_PULLUP);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_LDR, INPUT);
  pinMode(PIN_POT_NIVEL, INPUT);

  ventilacion.attach(PIN_SERVO);
  ventilacion.write(0);
  aplicarSalidas(false, false);

  Serial.println(F("READY|EcoInvernadero|v1.0 Tinkercad"));
  Serial.println(F("Comandos: VENT_OPEN VENT_CLOSE AUTO ALARM_OFF ALARM_ON TH <nivel> <luz> PING"));
  actualizarSensores();
}

void loop() {
  atenderBoton();
  atenderSerie();
  atenderSirena();

  if (millis() - tTelemetria >= INTERVALO_TELEMETRIA) {
    tTelemetria = millis();
    actualizarSensores();
    Serial.println(construirTrama("TELEMETRIA", jsonTelemetria()));
  }
  delay(10);
}

void actualizarSensores() {
  int dist = medirDistancia();

  // Sin HC-SR04 util (Tinkercad), el nivel se simula con el potenciometro.
  if (dist < 0 || dist > ALTURA_ESTANQUE_CM + 10) {
    int nivelPot = map(analogRead(PIN_POT_NIVEL), 0, 1023, 0, 100);
    dist = ALTURA_ESTANQUE_CM - (nivelPot * ALTURA_ESTANQUE_CM) / 100;
  }

  int nivel = (ALTURA_ESTANQUE_CM - dist) * 100 / ALTURA_ESTANQUE_CM;
  if (nivel < 0) nivel = 0;
  if (nivel > 100) nivel = 100;
  int luz = analogRead(PIN_LDR);

  bool alarma = (nivel <= umbralNivel);
  bool ventAbrir = modoAuto ? (!alarma && luz >= umbralLuz) : abrirManual;

  aplicarSalidas(ventAbrir, alarma);

  ultima.dist = dist;
  ultima.nivel = nivel;
  ultima.luz = luz;
  ultima.servo = ventAbrir ? 90 : 0;
  ultima.vent = ventAbrir;
  ultima.alarma = alarma;
  ultima.sirena = alarma && !silencio;
  ultima.modo = modoAuto ? "AUTO" : "MANUAL";

  if (alarma != ultimaAlarma) {
    ultimaAlarma = alarma;
  }
}

void aplicarSalidas(bool ventAbrir, bool alarma) {
  ventilacion.write(ventAbrir ? 90 : 0);
  digitalWrite(PIN_LED_VERDE, ventAbrir ? HIGH : LOW);
  digitalWrite(PIN_LED_ROJO, alarma ? HIGH : LOW);
  if (!alarma) noTone(PIN_BUZZER);
}

void atenderSirena() {
  if (!ultima.sirena) return;
  if (millis() - tBeep >= INTERVALO_BEEP) {
    tBeep = millis();
    tone(PIN_BUZZER, 1800, 150);
  }
}

void atenderBoton() {
  bool actual = digitalRead(PIN_BOTON);
  if (actual == LOW && botonAnterior == HIGH && millis() - tBoton > 300) {
    tBoton = millis();
    silencio = !silencio;
    ultima.sirena = ultima.alarma && !silencio;
    Serial.println(silencio ? F("EVENT|SIRENA_SILENCIADA") : F("EVENT|SIRENA_REACTIVADA"));
  }
  botonAnterior = actual;
}

String jsonTelemetria() {
  String j = "{";
  j += "\"seq\":" + String(++secuencia);
  j += ",\"dist\":" + String(ultima.dist);
  j += ",\"nivel\":" + String(ultima.nivel);
  j += ",\"luz\":" + String(ultima.luz);
  j += ",\"servo\":" + String(ultima.servo);
  j += ",\"vent\":" + String(ultima.vent ? "true" : "false");
  j += ",\"alarma\":" + String(ultima.alarma ? "true" : "false");
  j += ",\"sirena\":" + String(ultima.sirena ? "true" : "false");
  j += ",\"modo\":\"" + String(ultima.modo) + "\"";
  j += ",\"ts\":" + String(millis() / 1000);
  j += "}";
  return j;
}

String construirTrama(const String& tipo, const String& payload) {
  uint32_t ts = millis() / 1000;
  uint32_t seq = ++secuencia;
  String base = String(seq) + "|" + tipo + "|" + payload + "|" + String(ts);
  char firma[17];
  eco_hmac_hex16(DEVICE_KEY, (const uint8_t*)base.c_str(), base.length(), firma);
  return base + "|" + firma;
}

void atenderSerie() {
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      lineaSerie.trim();
      if (lineaSerie.length() > 0) procesarComando(lineaSerie);
      lineaSerie = "";
    } else if (lineaSerie.length() < 60) {
      lineaSerie += c;
    }
  }
}

void procesarComando(const String& linea) {
  String cmd = linea;
  cmd.toUpperCase();

  if (cmd == "PING") {
    Serial.println(construirTrama("PONG", "{\"ts\":" + String(millis() / 1000) + "}"));
    return;
  }

  bool ok = false;
  String nombre = cmd;

  if (cmd == "VENT_OPEN") {
    modoAuto = false; abrirManual = true; ok = true;
  } else if (cmd == "VENT_CLOSE") {
    modoAuto = false; abrirManual = false; ok = true;
  } else if (cmd == "AUTO") {
    modoAuto = true; abrirManual = false; ok = true;
  } else if (cmd == "ALARM_OFF") {
    silencio = true; ok = true;
  } else if (cmd == "ALARM_ON") {
    silencio = false; ok = true;
  } else if (cmd.startsWith("TH")) {
    int n = 0, l = 0;
    if (sscanf(cmd.c_str(), "TH %d %d", &n, &l) == 2) {
      if (n >= 5 && n <= 80) umbralNivel = n;
      if (l > 0) umbralLuz = l;
      ok = true;
      nombre = "TH " + String(umbralNivel) + " " + String(umbralLuz);
    }
  }

  actualizarSensores();
  responderAck(nombre, ok);
  Serial.println(construirTrama("TELEMETRIA", jsonTelemetria()));
}

void responderAck(const String& cmd, bool ok) {
  String payload = "{\"cmd\":\"" + cmd + "\",\"ok\":" + String(ok ? "true" : "false") + "}";
  Serial.println(construirTrama("ACK", payload));
}
