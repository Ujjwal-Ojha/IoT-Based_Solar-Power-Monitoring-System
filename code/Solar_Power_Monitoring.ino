#include <Wire.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Adafruit_INA219.h>

// ==========================================
// WiFi and ThingSpeak Configuration
// ==========================================
const char* ssid = "narzoN53";
const char* password = "17092026";

const char* server = "http://api.thingspeak.com/update";
const char* apiKey = "JF9YWA7X4EDFULDT";

Adafruit_INA219 ina219;
bool ina219Ready = false;

// ==========================================
// Solar Monitoring Parameters
// ==========================================
float voltage = 0.0f;
float current_mA = 0.0f;
float power_mW = 0.0f;

// ==========================================
// Threshold Configuration
// ==========================================
const float MIN_VOLTAGE = 8.0f;    // V
const float MIN_CURRENT = 15.0f;   // mA
const float MIN_POWER = 350.0f;    // mW

// ==========================================
// Timing Configuration
// ==========================================
const unsigned long UPDATE_INTERVAL = 16000UL;
const unsigned long WIFI_RETRY_INTERVAL = 10000UL;
const unsigned long SENSOR_RETRY_INTERVAL = 5000UL;

unsigned long lastUpdate = 0;
unsigned long lastWiFiRetry = 0;
unsigned long lastSensorRetry = 0;

void connectWiFi();
bool initINA219();
void readSolarParameters();
void displayParameters();
bool checkThresholds();
void sendToThingSpeak(bool alertFlag);

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println("\n================================");
  Serial.println(" ESP32 SOLAR POWER MONITORING ");
  Serial.println("================================");

  Wire.begin(21, 22);
  Serial.println("I2C initialized (SDA: GPIO 21, SCL: GPIO 22).");

  ina219Ready = initINA219();
  connectWiFi();

  // Trigger first reading immediately on entering loop()
  lastUpdate = millis() - UPDATE_INTERVAL;
  Serial.println("System initialization complete.\n================================");
}

void loop() {
  unsigned long currentTime = millis();

  if (WiFi.status() != WL_CONNECTED &&
      currentTime - lastWiFiRetry >= WIFI_RETRY_INTERVAL) {
    lastWiFiRetry = currentTime;
    Serial.println("WiFi disconnected. Reconnecting...");
    WiFi.disconnect();
    WiFi.begin(ssid, password);
  }

  if (!ina219Ready && currentTime - lastSensorRetry >= SENSOR_RETRY_INTERVAL) {
    lastSensorRetry = currentTime;
    ina219Ready = initINA219();
  }

  if (currentTime - lastUpdate >= UPDATE_INTERVAL) {
    lastUpdate = currentTime;

    if (!ina219Ready) {
      Serial.println("Skipping read: INA219 not initialized.");
      return;
    }

    readSolarParameters();
    displayParameters();
    bool alertFlag = checkThresholds();
    sendToThingSpeak(alertFlag);
  }
}

bool initINA219() {
  Serial.println("Initializing INA219...");
  if (!ina219.begin()) {
    Serial.println("ERROR: INA219 sensor not detected! Check wiring/I2C address.");
    return false;
  }
  ina219.setCalibration_32V_2A();
  Serial.println("INA219 initialized (32V / 2A calibration).");
  return true;
}

void connectWiFi() {
  Serial.println("\nConnecting to WiFi...");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);

  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(1000);
    Serial.print(".");
    attempts++;
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi connected successfully!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());
    Serial.print("RSSI: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
  } else {
    Serial.println("WiFi connection failed. Continuing offline.");
  }
}

void readSolarParameters() {
  voltage = ina219.getBusVoltage_V();
  current_mA = ina219.getCurrent_mA();
  power_mW = ina219.getPower_mW();

  if (current_mA < 0.0f) {
    current_mA = 0.0f;
  }
  if (power_mW < 0.0f) {
    power_mW = 0.0f;
  }
}

void displayParameters() {
  Serial.println("\n========== SOLAR PANEL STATUS ==========");
  Serial.printf("Voltage: %.2f V\n", voltage);
  Serial.printf("Current: %.2f mA\n", current_mA);
  Serial.printf("Power:   %.2f mW (%.3f W)\n", power_mW, power_mW / 1000.0f);
  Serial.println("========================================");
}

bool checkThresholds() {
  bool alertFlag = false;

  if (voltage < MIN_VOLTAGE) {
    Serial.println("ALERT: Voltage below threshold!");
    alertFlag = true;
  }
  if (current_mA < MIN_CURRENT) {
    Serial.println("ALERT: Current below threshold!");
    alertFlag = true;
  }
  if (power_mW < MIN_POWER) {
    Serial.println("ALERT: Power output below threshold!");
    alertFlag = true;
  }

  Serial.println(alertFlag
    ? "SYSTEM WARNING: Performance issue detected!"
    : "SYSTEM STATUS: Operating normally.");

  return alertFlag;
}

void sendToThingSpeak(bool alertFlag) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi unavailable. Skipping ThingSpeak upload.");
    return;
  }

  HTTPClient http;
  http.setTimeout(5000);

  String url = String(server) +
               "?api_key=" + apiKey +
               "&field1=" + String(voltage, 2) +
               "&field2=" + String(current_mA, 2) +
               "&field3=" + String(power_mW, 2) +
               "&field4=" + String(alertFlag ? 1 : 0);

  Serial.println("\nUploading data to ThingSpeak...");
  if (!http.begin(url)) {
    Serial.println("HTTP begin() failed.");
    return;
  }

  int httpCode = http.GET();
  if (httpCode == HTTP_CODE_OK) {
    String response = http.getString();
    int entryId = response.toInt();
    if (entryId > 0) {
      Serial.printf("ThingSpeak update successful! Entry Number: %d\n", entryId);
    } else {
      Serial.println("ThingSpeak update rejected! Check API key and rate limit.");
    }
  } else {
    Serial.printf("HTTP Error: %d (%s)\n", httpCode, http.errorToString(httpCode).c_str());
  }

  http.end();
}
