/*
  EcoInvernadero - Wemos D1 mini (ESP8266)
  ========================================
  Proposito (distinto del control de acceso):
    Monitorear el nivel de agua de un estanque y la luz del invernadero,
    abrir/cerrar una ventilacion (servo) de forma automatica y alertar con
    sirena cuando el estanque baja del minimo.

  Sensores : HC-SR04 (distancia a la superficie del agua) + LDR (luz)
  Actuadores: Servomotor (ventilacion 0-90 grados) + LED verde/rojo + buzzer
  Pulsador : D3 silencia o reactiva la sirena.

  Conectividad:
    1) Servidor TCP local en el puerto 8080 (la app Android se conecta aqui).
       Tramas con integridad HMAC-SHA256 y secuencia.
    2) Firebase Realtime Database por HTTPS REST (telemetria/comandos/eventos).
    3) Cola offline en LittleFS: los eventos se guardan sin conexion y se
       sincronizan cuando vuelve la red.

  Requisitos (Arduino IDE):
    - Placa: "LOLIN(WEMOS) D1 R2 & mini" (ESP8266 core >= 3.0)
    - Librerias incluidas en el core: ESP8266WiFi, ESP8266HTTPClient,
      WiFiClientSecure, LittleFS, Servo, BearSSL.
    - Sin librerias externas de Firebase.

  Estructura Firebase (Realtime Database):
    invernadero/
      telemetria : {seq, dist, nivel, luz, servo, vent, alarma, sirena, modo, ts}
      comandos   : {seq, cmd, nivel, luz, ts}
      estado     : {ultimoCmdSeq, cmd, ok, ts}
      eventos    : lista push {evento, detalle, ts, seq}

  Protocolo TCP (una trama por linea, terminador \n):
    seq|TIPO|payload|ts|hmac16
    hmac16 = primeros 16 hex de HMAC-SHA256(DEVICE_KEY, "seq|TIPO|payload|ts")
    Tipos: CMD, PING, TELEMETRIA, ACK, PONG, EVENT
    Comandos: VENT_OPEN, VENT_CLOSE, AUTO, ALARM_OFF, ALARM_ON, TH

  Seguridad: cambia DEVICE_KEY, WIFI_SSID/PASS y FIREBASE_AUTH antes de cargar.
  Para produccion usa reglas de Firebase con autenticacion y reemplaza
  setInsecure() por la huella/CA del servidor.
*/

#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <ESP8266HTTPClient.h>
#include <LittleFS.h>
#include <Servo.h>
#include <time.h>
#include <memory>
#include <bearssl/bearssl_hmac.h>

// ------------------------- CONFIGURACION -------------------------
const char* WIFI_SSID     = "TU_WIFI";
const char* WIFI_PASS     = "TU_CLAVE";
const char* FIREBASE_HOST = "tu-proyecto-default-rtdb.firebaseio.com";
const char* FIREBASE_AUTH = "TU_DATABASE_SECRET";       // ?auth=...
const char* DEVICE_KEY    = "CAMBIA_CLAVE_INVERNADERO_2026"; // misma clave en la app
const uint16_t TCP_PORT   = 8080;

const uint8_t PIN_TRIG = D1;      // GPIO5
const uint8_t PIN_ECHO = D2;      // GPIO4
const uint8_t PIN_SERVO = D5;     // GPIO14
const uint8_t PIN_LED_VERDE = D6; // GPIO12: ventilacion abierta
const uint8_t PIN_LED_ROJO = D7;  // GPIO13: alarma de nivel
const uint8_t PIN_BOTON = D3;     // GPIO0 (INPUT_PULLUP): silenciar sirena
const uint8_t PIN_BUZZER = D8;    // GPIO15

// El sensor se monta en la tapa del estanque apuntando al agua.
const int ALTURA_ESTANQUE_CM = 40;

const unsigned long INTERVALO_TELEMETRIA = 2000;
const unsigned long INTERVALO_FIREBASE = 2000;
const unsigned long INTERVALO_RECONEXION = 5000;
const unsigned long INTERVALO_BEEP = 2000;
const size_t LIMITE_COLA = 64 * 1024;
const size_t LIMITE_TELEMETRIA = 24 * 1024;

// ------------------------- ESTADO -------------------------
Servo ventilacion;
WiFiServer servidor(TCP_PORT);
WiFiClient clienteTcp;
WiFiClientSecure clienteTls;
bool firebaseListo = false;

int umbralNivel = 30;        // % minimo de agua
int umbralLuz = 600;         // ADC para abrir ventilacion
bool modoAuto = true;
bool abrirManual = false;
bool silencio = false;
bool ultimaAlarma = false;

uint32_t secuencia = 0;
uint32_t ultimoCmdSeq = 0;
unsigned long tTelemetria = 0;
unsigned long tFirebase = 0;
unsigned long tReconexion = 0;
unsigned long tBoton = 0;
unsigned long tBeep = 0;
bool botonAnterior = HIGH;

struct Telemetria {
  int dist;
  int nivel;
  int luz;
  int servo;
  bool vent;
  bool alarma;
  bool sirena;
  const char* modo;
  uint32_t seq;
  uint32_t ts;
};

Telemetria ultima = {999, 0, 0, 0, false, false, false, "AUTO", 0, 0};

uint32_t horaActual();
String jsonTelemetria();
void actualizarSensores();
void aplicarSalidas(bool ventAbrir, bool alarma);
void registrarEvento(const String& evento, const String& detalle);
void guardarTelemetriaPendiente(const String& linea);
void flushTelemetriaPendiente();
void flushCola();

// ------------------------- HMAC -------------------------
String hex16(const uint8_t* datos, size_t n) {
  static const char* hx = "0123456789abcdef";
  String s;
  s.reserve(16);
  for (size_t i = 0; i < 8 && i < n; i++) {
    s += hx[(datos[i] >> 4) & 0x0F];
    s += hx[datos[i] & 0x0F];
  }
  return s;
}

String hmacSha256(const String& mensaje) {
  uint8_t salida[32];
  br_hmac_key_context kc;
  br_hmac_key_init(&kc, &br_sha256_vtable, DEVICE_KEY, strlen(DEVICE_KEY));
  br_hmac_context hc;
  br_hmac_init(&hc, &kc, 0);
  br_hmac_update(&hc, mensaje.c_str(), mensaje.length());
  br_hmac_out(&hc, salida);
  return hex16(salida, sizeof(salida));
}

String construirTrama(const String& tipo, const String& payload) {
  uint32_t ts = horaActual();
  uint32_t seq = ++secuencia;
  String base = String(seq) + "|" + tipo + "|" + payload + "|" + String(ts);
  return base + "|" + hmacSha256(base);
}

bool verificarTrama(const String& seq, const String& tipo, const String& payload,
                    const String& ts, const String& firma) {
  String base = seq + "|" + tipo + "|" + payload + "|" + ts;
  return hmacSha256(base) == firma;
}

// ------------------------- UTILIDADES -------------------------
uint32_t horaActual() {
  time_t ahora = time(nullptr);
  if (ahora < 1700000000) return (uint32_t)(millis() / 1000);
  return (uint32_t)ahora;
}

String jsonString(const String& json, const char* clave, const String& porDefecto = "") {
  String patron = String("\"") + clave + "\":";
  int p = json.indexOf(patron);
  if (p < 0) return porDefecto;
  int i = p + patron.length();
  while (i < (int)json.length() && (json[i] == ' ' || json[i] == '"')) i++;
  int f = i;
  while (f < (int)json.length() && json[f] != '"' && json[f] != ',' && json[f] != '}' && json[f] != ' ') f++;
  return json.substring(i, f);
}

String escapar(const String& s) {
  String r;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') r += '\\';
    r += c;
  }
  return r;
}

// ------------------------- SETUP -------------------------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED_VERDE, OUTPUT);
  pinMode(PIN_LED_ROJO, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_BOTON, INPUT_PULLUP);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);

  ventilacion.attach(PIN_SERVO);
  ventilacion.write(0);
  aplicarSalidas(false, false);

  if (!LittleFS.begin()) {
    Serial.println(F("LittleFS no disponible: cola offline deshabilitada"));
  }

  WiFi.mode(WIFI_STA);
  WiFi.setSleepMode(WIFI_MODEM_SLEEP); // ahorro de energia
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  configTime(0, 0, "pool.ntp.org", "time.nist.gov");

  servidor.begin();
  servidor.setNoDelay(true);
  Serial.println(F("READY|EcoInvernadero|v1.0"));
}

// ------------------------- LOOP -------------------------
void loop() {
  mantenerWifi();
  atenderBotonSirena();
  procesarTcp();
  procesarFirebase();
  atenderSirena();

  if (millis() - tTelemetria >= INTERVALO_TELEMETRIA) {
    tTelemetria = millis();
    actualizarSensores();
  }
  delay(10);
}

void mantenerWifi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!firebaseListo) {
      firebaseListo = true;
      clienteTls.setInsecure(); // demo; en produccion validar certificado
      Serial.println(F("WIFI|CONNECTED"));
      flushCola();
    }
    return;
  }
  firebaseListo = false;
  if (millis() - tReconexion >= INTERVALO_RECONEXION) {
    tReconexion = millis();
    Serial.println(F("WIFI|RECONNECT"));
    WiFi.reconnect();
  }
}

void atenderBotonSirena() {
  bool actual = digitalRead(PIN_BOTON);
  if (actual == LOW && botonAnterior == HIGH && millis() - tBoton > 300) {
    tBoton = millis();
    silencio = !silencio;
    registrarEvento(silencio ? "SIRENA_SILENCIADA" : "SIRENA_REACTIVADA", "Pulsador fisico");
    actualizarSensores();
  }
  botonAnterior = actual;
}

int medirDistancia() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long d = pulseIn(PIN_ECHO, HIGH, 30000UL);
  if (d == 0) return 999;
  return (int)(d / 58UL);
}

int nivelDesdeDistancia(int dist) {
  if (dist <= 2 || dist > ALTURA_ESTANQUE_CM + 10) return 0;
  int nivel = (ALTURA_ESTANQUE_CM - dist) * 100 / ALTURA_ESTANQUE_CM;
  if (nivel < 0) nivel = 0;
  if (nivel > 100) nivel = 100;
  return nivel;
}

void actualizarSensores() {
  int dist = medirDistancia();
  int nivel = nivelDesdeDistancia(dist);
  int luz = analogRead(A0);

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
  ultima.seq = ++secuencia;
  ultima.ts = horaActual();

  if (alarma != ultimaAlarma) {
    registrarEvento(alarma ? "NIVEL_BAJO" : "NIVEL_NORMAL",
                    "Estanque en " + String(nivel) + "%");
    ultimaAlarma = alarma;
  }

  Serial.print(F("TELEMETRIA|")); Serial.print(ultima.seq); Serial.print('|');
  Serial.print(dist); Serial.print('|'); Serial.print(nivel); Serial.print('|');
  Serial.print(luz); Serial.print('|'); Serial.println(ventAbrir ? 90 : 0);

  enviarTcp(construirTrama("TELEMETRIA", jsonTelemetria()));

  if (!clienteTcp || !clienteTcp.connected()) {
    guardarTelemetriaPendiente(jsonTelemetria());
  }
}

String jsonTelemetria() {
  String j = "{";
  j += "\"seq\":" + String(ultima.seq);
  j += ",\"dist\":" + String(ultima.dist);
  j += ",\"nivel\":" + String(ultima.nivel);
  j += ",\"luz\":" + String(ultima.luz);
  j += ",\"servo\":" + String(ultima.servo);
  j += ",\"vent\":" + String(ultima.vent ? "true" : "false");
  j += ",\"alarma\":" + String(ultima.alarma ? "true" : "false");
  j += ",\"sirena\":" + String(ultima.sirena ? "true" : "false");
  j += ",\"modo\":\"" + String(ultima.modo) + "\"";
  j += ",\"ts\":" + String(ultima.ts);
  j += "}";
  return j;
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

// ------------------------- TCP -------------------------
void procesarTcp() {
  if (!clienteTcp || !clienteTcp.connected()) {
    WiFiClient nuevo = servidor.available();
    if (nuevo) {
      clienteTcp = nuevo;
      clienteTcp.setNoDelay(true);
      Serial.println(F("TCP|CLIENT_CONNECTED"));
      enviarTcp(construirTrama("TELEMETRIA", jsonTelemetria()));
      flushTelemetriaPendiente();
    }
    return;
  }
  while (clienteTcp.available()) {
    String linea = clienteTcp.readStringUntil('\n');
    linea.trim();
    if (linea.length() > 0) atenderLineaTcp(linea);
  }
}

void atenderLineaTcp(const String& linea) {
  int p1 = linea.indexOf('|');
  int p2 = linea.indexOf('|', p1 + 1);
  int p3 = linea.indexOf('|', p2 + 1);
  int p4 = linea.indexOf('|', p3 + 1);
  if (p1 < 0 || p2 < 0 || p3 < 0 || p4 < 0) return;

  String seq = linea.substring(0, p1);
  String tipo = linea.substring(p1 + 1, p2);
  String payload = linea.substring(p2 + 1, p3);
  String ts = linea.substring(p3 + 1, p4);
  String firma = linea.substring(p4 + 1);

  if (!verificarTrama(seq, tipo, payload, ts, firma)) {
    enviarTcp(construirTrama("ACK", "{\"seq\":" + seq + ",\"ok\":false,\"error\":\"HMAC\"}"));
    registrarEvento("TRAMA_RECHAZADA", "HMAC invalido seq=" + seq);
    return;
  }

  if (tipo == "PING") {
    enviarTcp(construirTrama("PONG", "{\"ts\":" + String(horaActual()) + "}"));
    return;
  }
  if (tipo == "CMD") {
    bool ok = ejecutarComando(payload);
    enviarTcp(construirTrama("ACK", "{\"seq\":" + seq + ",\"ok\":" + (ok ? "true" : "false") + "}"));
    actualizarSensores();
  }
}

void enviarTcp(const String& trama) {
  if (clienteTcp && clienteTcp.connected()) {
    clienteTcp.println(trama);
  }
}

// ------------------------- COMANDOS -------------------------
bool ejecutarComando(const String& json) {
  String cmd = jsonString(json, "cmd");
  if (cmd.length() == 0) return false;

  if (cmd == "VENT_OPEN") {
    modoAuto = false; abrirManual = true;
  } else if (cmd == "VENT_CLOSE") {
    modoAuto = false; abrirManual = false;
  } else if (cmd == "AUTO") {
    modoAuto = true; abrirManual = false;
  } else if (cmd == "ALARM_OFF") {
    silencio = true;
  } else if (cmd == "ALARM_ON") {
    silencio = false;
  } else if (cmd == "TH") {
    int n = jsonString(json, "nivel").toInt();
    int l = jsonString(json, "luz").toInt();
    if (n >= 5 && n <= 80) umbralNivel = n;
    if (l > 0) umbralLuz = l;
  } else {
    return false;
  }
  registrarEvento("CMD", cmd);
  Serial.println("CMD|" + cmd);
  return true;
}

// ------------------------- FIREBASE -------------------------
void procesarFirebase() {
  if (!firebaseListo || millis() - tFirebase < INTERVALO_FIREBASE) return;
  tFirebase = millis();

  String urlBase = String("https://") + FIREBASE_HOST;
  String auth = String("?auth=") + FIREBASE_AUTH;

  httpPut(urlBase + "/invernadero/telemetria.json" + auth, jsonTelemetria());

  String estado = httpGet(urlBase + "/invernadero/estado.json" + auth);
  ultimoCmdSeq = jsonString(estado, "ultimoCmdSeq", "0").toInt();

  String comandos = httpGet(urlBase + "/invernadero/comandos.json" + auth);
  if (comandos.length() > 2) {
    uint32_t seq = jsonString(comandos, "seq", "0").toInt();
    if (seq > ultimoCmdSeq) {
      bool ok = ejecutarComando(comandos);
      String estadoJson = "{\"ultimoCmdSeq\":" + String(seq) +
                          ",\"cmd\":\"" + jsonString(comandos, "cmd") +
                          "\",\"ok\":" + (ok ? "true" : "false") +
                          ",\"ts\":" + String(horaActual()) + "}";
      httpPut(urlBase + "/invernadero/estado.json" + auth, estadoJson);
      actualizarSensores();
    }
  }
  flushCola();
}

String httpGet(const String& url) {
  HTTPClient http;
  http.setTimeout(4000);
  if (!http.begin(clienteTls, url)) return "";
  int code = http.GET();
  String body = (code == 200) ? http.getString() : "";
  http.end();
  return body;
}

bool httpPut(const String& url, const String& body) {
  HTTPClient http;
  http.setTimeout(4000);
  if (!http.begin(clienteTls, url)) return false;
  http.addHeader("Content-Type", "application/json");
  int code = http.PUT(body);
  http.end();
  return code >= 200 && code < 300;
}

// ------------------------- COLA OFFLINE -------------------------
void guardarTelemetriaPendiente(const String& linea) {
  File f = LittleFS.open("/telemetria.ndjson", "a");
  if (!f) return;
  f.println(linea);
  f.close();
  File actual = LittleFS.open("/telemetria.ndjson", "r");
  if (actual && actual.size() > LIMITE_TELEMETRIA) {
    actual.close();
    File origen = LittleFS.open("/telemetria.ndjson", "r");
    if (!origen) return;
    std::unique_ptr<char[]> buffer(new char[origen.size() + 1]);
    origen.readBytes(buffer.get(), origen.size());
    buffer[origen.size()] = '\0';
    origen.close();
    String contenido(buffer.get());
    int mitad = contenido.indexOf('\n', contenido.length() / 2);
    if (mitad > 0) contenido = contenido.substring(mitad + 1);
    File destino = LittleFS.open("/telemetria.ndjson", "w");
    if (destino) {
      destino.print(contenido);
      destino.close();
    }
  } else if (actual) {
    actual.close();
  }
}

void flushTelemetriaPendiente() {
  if (!LittleFS.exists("/telemetria.ndjson")) return;
  File f = LittleFS.open("/telemetria.ndjson", "r");
  if (!f) return;
  Serial.println(F("TCP|FLUSH_TELEMETRIA"));
  while (f.available()) {
    String linea = f.readStringUntil('\n');
    linea.trim();
    if (linea.length() > 0) {
      enviarTcp(construirTrama("TELEMETRIA", linea));
      delay(15);
    }
  }
  f.close();
  LittleFS.remove("/telemetria.ndjson");
}

void registrarEvento(const String& evento, const String& detalle) {
  uint32_t ts = horaActual();
  String linea = "{\"evento\":\"" + escapar(evento) + "\",\"detalle\":\"" +
                 escapar(detalle) + "\",\"ts\":" + String(ts) + ",\"seq\":" + String(secuencia) + "}";
  Serial.println("EVENT|" + evento + "|" + detalle);
  enviarTcp(construirTrama("EVENT", linea));
  guardarCola(linea);

  if (firebaseListo) {
    String url = String("https://") + FIREBASE_HOST + "/invernadero/eventos.json?auth=" + FIREBASE_AUTH;
    httpPut(url, linea);
  }
}

void guardarCola(const String& linea) {
  File f = LittleFS.open("/eventos.ndjson", "a");
  if (!f) return;
  f.println(linea);
  f.close();
  File actual = LittleFS.open("/eventos.ndjson", "r");
  if (actual && actual.size() > LIMITE_COLA) {
    actual.close();
    recortarCola();
  } else if (actual) {
    actual.close();
  }
}

void recortarCola() {
  File origen = LittleFS.open("/eventos.ndjson", "r");
  if (!origen) return;
  std::unique_ptr<char[]> buffer(new char[origen.size() + 1]);
  origen.readBytes(buffer.get(), origen.size());
  buffer[origen.size()] = '\0';
  origen.close();
  String contenido(buffer.get());
  int mitad = contenido.indexOf('\n', contenido.length() / 2);
  if (mitad > 0) contenido = contenido.substring(mitad + 1);
  File destino = LittleFS.open("/eventos.ndjson", "w");
  if (destino) {
    destino.print(contenido);
    destino.close();
  }
}

void flushCola() {
  if (!LittleFS.exists("/eventos.ndjson")) return;
  File f = LittleFS.open("/eventos.ndjson", "r");
  if (!f) return;
  String pendientes;
  while (f.available()) {
    String linea = f.readStringUntil('\n');
    linea.trim();
    if (linea.length() > 0) {
      String url = String("https://") + FIREBASE_HOST + "/invernadero/eventos.json?auth=" + FIREBASE_AUTH;
      if (!httpPut(url, linea)) {
        pendientes += linea + "\n";
      }
    }
  }
  f.close();
  File destino = LittleFS.open("/eventos.ndjson", "w");
  if (destino) {
    destino.print(pendientes);
    destino.close();
  }
}
