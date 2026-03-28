/*
 * CompostMonitor — ESP8266 NodeMCU
 * Sensor: DHT22 (temperatura + umidade)
 * Atuador: Relay 5V (bomba d'água)
 * Comunicação: HTTP POST via WiFi
 *
 * PINAGEM:
 *   DHT22 DATA  → D4 (GPIO2)
 *   RELAY IN    → D5 (GPIO14)
 *   DHT22 VCC   → 3.3V
 *   DHT22 GND   → GND
 *   RELAY VCC   → VIN (5V via USB)
 *   RELAY GND   → GND
 */

#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <DHT.h>
#include <ArduinoJson.h>

// ═══════════════════════════════════════════
// CONFIGURAÇÕES — EDITE AQUI
// ═══════════════════════════════════════════
const char* WIFI_SSID     = "SUA_REDE_WIFI";
const char* WIFI_PASS     = "SUA_SENHA_WIFI";
const char* SERVER_URL    = "https://SEU-APP.onrender.com/api/data";
const char* PUMP_URL      = "https://SEU-APP.onrender.com/api/pump";
const char* API_KEY       = "compost-secret-2026";
const char* DEVICE_ID     = "composteira-01";

// Pinos
#define DHTPIN    2   // D4 no NodeMCU
#define DHTTYPE   DHT22
#define RELAY_PIN 14  // D5 no NodeMCU

// Intervalos (ms)
#define SEND_INTERVAL   30000   // envia dados a cada 30s
#define READ_INTERVAL   5000    // lê sensor a cada 5s
#define RETRY_INTERVAL  60000   // reconecta WiFi a cada 60s
#define LED_BLINK_OK    100     // blink rápido = ok
#define LED_BLINK_ERR   500     // blink lento = erro

// ═══════════════════════════════════════════
// OBJETOS
// ═══════════════════════════════════════════
DHT dht(DHTPIN, DHTTYPE);
WiFiClient wifiClient;

// ═══════════════════════════════════════════
// VARIÁVEIS
// ═══════════════════════════════════════════
float lastTemp = 0;
float lastHum  = 0;
bool  pumpOn   = false;
unsigned long lastSend = 0;
unsigned long lastRead = 0;
unsigned long lastWifiCheck = 0;
int failCount = 0;

// ═══════════════════════════════════════════
// LED BUILTIN FEEDBACK (sem display)
// Pisca rápido = tudo ok
// Pisca lento  = erro/desconectado
// Aceso fixo   = bomba ligada
// ═══════════════════════════════════════════
void blinkLed(int times, int delayMs) {
  for (int i = 0; i < times; i++) {
    digitalWrite(LED_BUILTIN, LOW);  // LED_BUILTIN é invertido no NodeMCU
    delay(delayMs);
    digitalWrite(LED_BUILTIN, HIGH);
    delay(delayMs);
  }
}

// ═══════════════════════════════════════════
// WIFI
// ═══════════════════════════════════════════
void connectWifi() {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.print("Conectando WiFi: ");
  Serial.println(WIFI_SSID);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    blinkLed(1, 200);
    attempts++;
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println();
    Serial.print("Conectado! IP: ");
    Serial.println(WiFi.localIP());
    blinkLed(3, LED_BLINK_OK);  // 3 blinks rápidos = conectou
  } else {
    Serial.println("\nFalha na conexão WiFi");
    blinkLed(5, LED_BLINK_ERR);  // 5 blinks lentos = falhou
  }
}

// ═══════════════════════════════════════════
// LER SENSOR
// ═══════════════════════════════════════════
bool readSensor() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();

  if (isnan(h) || isnan(t)) {
    Serial.println("Erro leitura DHT22!");
    blinkLed(2, LED_BLINK_ERR);
    return false;
  }

  lastTemp = t;
  lastHum  = h;

  Serial.print("Temp: ");
  Serial.print(t, 1);
  Serial.print("°C  Umid: ");
  Serial.print(h, 1);
  Serial.println("%");

  return true;
}

// ═══════════════════════════════════════════
// ENVIAR DADOS
// ═══════════════════════════════════════════
bool sendData() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi desconectado, pulando envio");
    return false;
  }

  HTTPClient http;
  http.begin(wifiClient, SERVER_URL);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-API-Key", API_KEY);
  http.setTimeout(10000);

  // Montar JSON
  StaticJsonDocument<200> doc;
  doc["temperature"] = round(lastTemp * 10.0) / 10.0;
  doc["humidity"]    = round(lastHum * 10.0) / 10.0;
  doc["device_id"]   = DEVICE_ID;

  String payload;
  serializeJson(doc, payload);

  Serial.print("Enviando: ");
  Serial.println(payload);

  int httpCode = http.POST(payload);

  if (httpCode == 200) {
    String response = http.getString();
    Serial.print("Resposta: ");
    Serial.println(response);

    // Parsear comando da bomba
    StaticJsonDocument<200> resDoc;
    DeserializationError err = deserializeJson(resDoc, response);
    if (!err) {
      const char* pumpCmd = resDoc["pump_command"];
      if (pumpCmd) {
        bool shouldPump = (strcmp(pumpCmd, "ON") == 0);
        setPump(shouldPump);
      }
    }

    failCount = 0;
    blinkLed(1, LED_BLINK_OK);
    http.end();
    return true;

  } else {
    Serial.print("Erro HTTP: ");
    Serial.println(httpCode);
    failCount++;
    blinkLed(2, LED_BLINK_ERR);
    http.end();
    return false;
  }
}

// ═══════════════════════════════════════════
// BOMBA
// ═══════════════════════════════════════════
void setPump(bool on) {
  pumpOn = on;
  digitalWrite(RELAY_PIN, on ? HIGH : LOW);

  if (on) {
    Serial.println(">>> BOMBA LIGADA <<<");
    digitalWrite(LED_BUILTIN, LOW);  // LED aceso = bomba ligada
  } else {
    Serial.println(">>> BOMBA DESLIGADA <<<");
    digitalWrite(LED_BUILTIN, HIGH);
  }
}

// ═══════════════════════════════════════════
// SETUP
// ═══════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  Serial.println();
  Serial.println("=== CompostMonitor v1.0 ===");

  // Pinos
  pinMode(LED_BUILTIN, OUTPUT);
  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(LED_BUILTIN, HIGH);  // LED apagado
  digitalWrite(RELAY_PIN, LOW);     // Bomba desligada

  // Sensor
  dht.begin();
  delay(2000);  // DHT22 precisa de 2s para estabilizar

  // WiFi
  connectWifi();

  Serial.println("Setup completo!");
  blinkLed(5, 50);  // Sequência rápida = boot ok
}

// ═══════════════════════════════════════════
// LOOP
// ═══════════════════════════════════════════
void loop() {
  unsigned long now = millis();

  // Reconectar WiFi se caiu
  if (now - lastWifiCheck > RETRY_INTERVAL) {
    lastWifiCheck = now;
    if (WiFi.status() != WL_CONNECTED) {
      connectWifi();
    }
  }

  // Ler sensor periodicamente
  if (now - lastRead >= READ_INTERVAL) {
    lastRead = now;
    readSensor();
  }

  // Enviar dados periodicamente
  if (now - lastSend >= SEND_INTERVAL) {
    lastSend = now;
    if (lastTemp > 0 || lastHum > 0) {
      sendData();
    }
  }

  // Feedback LED quando bomba ligada
  if (pumpOn && (now / 500) % 2 == 0) {
    digitalWrite(LED_BUILTIN, LOW);
  } else if (!pumpOn) {
    // Blink leve a cada 5s quando idle
    if ((now / 5000) % 2 == 0 && (now % 5000) < 100) {
      blinkLed(1, 30);
    }
  }

  delay(100);  // yield para WiFi stack
}
