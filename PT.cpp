#include <ESP8266WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <time.h>

/* ====================== 1. KONFIGURASI ====================== */
// Wi-Fi
const char* WIFI_SSID  = "GGI_GC2_Comnet";
const char* WIFI_PASS  = "GistexgarmenindonesiA@19";

// MQTT Broker/-
const char* MQTT_HOST  = "10.5.0.106";
const uint16_t MQTT_PORT = 1883;
const char* MQTT_USER  = "admin";
const char* MQTT_PASS  = "satu1";
const char* MQTT_TOPIC = "8D0RD03305";

const char* DEVICE_ID  = "counter2";

// Zona waktu UTC+7 (WIB)
const long  GMT_OFFSET_SEC = 3600L * 7;
const char* NTP_SERVER     = "pool.ntp.org";

/* ====================== 2. PIN I/O ========================== */
const uint8_t PIN_SWITCH1 = D5;  // Limit-switch 1 – LOW = ditekan
const uint8_t PIN_SWITCH2 = D6;  // Limit-switch 2 – LOW = reset siklus
const uint8_t PIN_LED     = D7;  // LED indikator

/* ====================== 3. VARIABEL PROSES =================== */
unsigned long totalWorkingMs = 0;  // akumulasi ditekan
unsigned long totalLostMs    = 0;  // akumulasi lepas
unsigned long lastChangeMs   = 0;  // millis() saat status LS1 berubah

int lastLS1State = LOW;        // status terakhir LS1
int lastLS2State = HIGH;       // status terakhir LS2

// Variabel outputCounter sudah dihapus

// --- Variabel untuk LED berkedip ---
unsigned long lastBlinkMs = 0;
const int BLINK_INTERVAL = 250;  // interval kedip dalam milidetik

/* ====================== 4. OBJEK Wi-Fi & MQTT =============== */
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);

/* ====================== 5. UTIL FUNGSI ====================== */
void connectWiFi() {
  // WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.print(F("Wi-Fi connecting"));
  while (WiFi.status() != WL_CONNECTED) { Serial.println('.'); delay(500); }
  Serial.printf("\nConnected: %s\n", WiFi.localIP().toString().c_str());
}

void connectMQTT() {
  while (!mqtt.connected()) {
    Serial.print(F("MQTT connecting … "));
    if (mqtt.connect(DEVICE_ID, MQTT_USER, MQTT_PASS)) {
      Serial.println(F("OK"));
      mqtt.publish(MQTT_TOPIC, "ONLINE", true);
    } else {
      Serial.printf("failed rc=%d – retry 3s\n", mqtt.state());
      delay(3000);
    }
  }
}

void syncTime() {
  configTime(GMT_OFFSET_SEC, 0, NTP_SERVER);
  Serial.print(F("Sync NTP"));
  time_t now = time(nullptr);
  while (now < 8 * 3600 * 2) { Serial.print('.'); delay(500); now = time(nullptr); }
  Serial.printf("\nEpoch: %lu\n", now);
}

// --- FUNGSI DIPERBARUI ---
void publishData(unsigned long workMs, unsigned long lostMs) {
  StaticJsonDocument<256> doc;
  doc["device"]      = DEVICE_ID;
  doc["epoch_ms"]   = (uint64_t)time(nullptr) * 1000ULL;
  doc["working_ms"] = workMs;
  doc["lost_ms"]    = lostMs;

  char buf[256];
  serializeJson(doc, buf, sizeof(buf));
  mqtt.publish(MQTT_TOPIC, buf, true);
  Serial.println(F("MQTT published"));
}


/* ====================== 6. SETUP ============================ */
void setup() {
  Serial.begin(9600);

  pinMode(PIN_SWITCH1, INPUT_PULLUP);
  pinMode(PIN_SWITCH2, INPUT_PULLUP);
  pinMode(PIN_LED, OUTPUT);

  lastLS1State = digitalRead(PIN_SWITCH1);
  lastChangeMs = millis();

  connectWiFi();
  // syncTime();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  connectMQTT();

  Serial.println(F("====================================================="));
  Serial.println(F(">>>  PROSES PENGHITUNGAN DIMULAI SECARA OTOMATIS <<<"));
  Serial.println(F("====================================================="));
}

/* ====================== 7. LOOP ============================= */
void loop() {
  // -------- Jaga koneksi Wi-Fi & MQTT --------
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (!mqtt.connected())             connectMQTT();
  mqtt.loop();

  // -------- Baca status switch saat ini --------
  int currentLS1 = digitalRead(PIN_SWITCH1);
  int currentLS2 = digitalRead(PIN_SWITCH2);


  // ==========================================================
  // --- Blok Logika LED ---
  if (currentLS1 == LOW && currentLS2 == LOW) {
    digitalWrite(PIN_LED, HIGH); // LED menyala solid
  } else {
    // LED berkedip
    if (millis() - lastBlinkMs > BLINK_INTERVAL) {
      digitalWrite(PIN_LED, !digitalRead(PIN_LED));
      lastBlinkMs = millis();
    }
  }
  // ==========================================================


  // -------- Pemrosesan LS1 (counter on/off) ---
  if (currentLS1 != lastLS1State) {
    unsigned long dur = millis() - lastChangeMs;

    if (lastLS1State == LOW)    totalWorkingMs += dur;
    else                         totalLostMs    += dur;

    lastChangeMs   = millis();
    lastLS1State   = currentLS1;
  }

  // -------- Pemrosesan LS2 (trigger selesai) ---
  if (currentLS2 == LOW && lastLS2State == HIGH) {
    unsigned long durLast = millis() - lastChangeMs;
    if (lastLS1State == HIGH) totalWorkingMs += durLast;
    else                      totalLostMs    += durLast;

    Serial.println(F("\n=========== PROSES SELESAI ==========="));
    Serial.printf("Total Working : %lu ms\n", totalWorkingMs);
    Serial.printf("Total Lost    : %lu ms\n", totalLostMs);

    // --- PEMANGGILAN FUNGSI DIPERBARUI ---
    publishData(totalWorkingMs, totalLostMs);

    // outputCounter++ sudah dihapus

    totalWorkingMs = 0;
    totalLostMs    = 0;
    lastChangeMs   = millis();
    lastLS1State   = digitalRead(PIN_SWITCH1);

    Serial.println(F("\n>>>  PROSES BARU DIMULAI (RESET)  <<<"));
  }
  lastLS2State = currentLS2;

  delay(200);
}
