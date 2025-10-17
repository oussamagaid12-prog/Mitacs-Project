#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_BME680.h>
#include "Nextion.h"
#include <WiFi.h>
#include <WebServer.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <EEPROM.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>

#define I2C_SDA 26
#define I2C_SCL 21
#define NEXTION_RX 18
#define NEXTION_TX 17
#define EEPROM_SIZE 128
#define EEPROM_ADDR 0
#define PRESENCE_PIN 15
float setTemp = 10;
HardwareSerial nexSerial(1);
#define nexSerial nexSerial

Adafruit_BME680 bme;
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", -10800, 60000);

WebServer server(80);
char ssid[32] = {0};
char password[64] = {0};
bool wifiConnected = false;
unsigned long lastSentTime = 0;
bool lastPresence = false;
struct Credentials {
  char ssid[32];
  char pass[64];
};

struct BME680_Data {
  float temperature;
  float humidity;
  float pressure;
  float gasResistance;
  bool valid;
};

NexText t0 = NexText(0, 4, "t0");
NexText t1 = NexText(0, 5, "t1");
NexText t2 = NexText(0, 6, "t2");
NexText t3 = NexText(0, 7, "t3");
NexButton bt0 = NexButton(0, 1, "bt0");
NexButton bt1 = NexButton(0, 2, "bt1");
NexButton b1  = NexButton(0, 9, "b1");
NexButton b0  = NexButton(0, 8, "b0");
NexTouch *nex_listen_list[] = { &bt0, &bt1, &b1, &b0, NULL };

const char* htmlPage = R"rawliteral(
<!DOCTYPE html><html><head><meta charset="UTF-8"><title>WiFi Setup</title></head>
<body><h2>Configuration WiFi</h2>
<form action="/save" method="POST">
SSID: <input type="text" name="ssid"><br><br>
Mot de passe: <input type="password" name="pass"><br><br>
<input type="submit" value="Connexion">
</form></body></html>)rawliteral";

void saveCredentialsToEEPROM(const char* ssidIn, const char* passIn) {
  Credentials creds;
  strncpy(creds.ssid, ssidIn, sizeof(creds.ssid));
  strncpy(creds.pass, passIn, sizeof(creds.pass));
  EEPROM.put(EEPROM_ADDR, creds);
  EEPROM.commit();
  Serial.println("💾 Identifiants Wi-Fi enregistrés dans EEPROM");
}

bool loadCredentialsFromEEPROM(char* ssidOut, char* passOut) {
  Credentials creds;
  EEPROM.get(EEPROM_ADDR, creds);
  if (strlen(creds.ssid) > 0 && strlen(creds.pass) > 0) {
    strncpy(ssidOut, creds.ssid, 32);
    strncpy(passOut, creds.pass, 64);
    Serial.println("📥 Identifiants récupérés de l’EEPROM");
    return true;
  }
  return false;
}

void handleRoot() {
  server.send(200, "text/html", htmlPage);
}

void handleSave() {
  String ssidStr = server.arg("ssid");
  String passStr = server.arg("pass");
  ssidStr.toCharArray(ssid, sizeof(ssid));
  passStr.toCharArray(password, sizeof(password));
  saveCredentialsToEEPROM(ssid, password);
  server.send(200, "text/html", "<h3>Connexion en cours... redémarrage...</h3>");
  delay(1000);
  ESP.restart();
}

void startWiFiAP() {
  WiFi.softAP("ESP32_Config", "12345678");
  Serial.println("📶 AP lancé : ESP32_Config");
  Serial.println("🌐 Allez sur : http://192.168.4.1");
  server.on("/", handleRoot);
  server.on("/save", handleSave);
  server.begin();
}

void tryConnectToWiFi() {
  WiFi.begin(ssid, password);
  Serial.print("📡 Connexion à : "); Serial.println(ssid);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 10000) {
    delay(500); Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ Connecté à : " + WiFi.SSID());
    Serial.print("IP : "); Serial.println(WiFi.localIP());
    wifiConnected = true;
    timeClient.begin();
    if (MDNS.begin("thermostat")) {
      Serial.println("✅ mDNS thermostat.local actif");
    }
  } else {
    Serial.println("\n❌ Échec. Lancement du point d'accès.");
    startWiFiAP();
  }
}

String getCurrentDate() {
  time_t rawTime = timeClient.getEpochTime();
  struct tm *timeInfo = localtime(&rawTime);
  char dateStr[11];
  sprintf(dateStr, "%02d/%02d/%04d", timeInfo->tm_mday, timeInfo->tm_mon + 1, timeInfo->tm_year + 1900);
  return String(dateStr);
}

String getCurrentTime() {
  time_t rawTime = timeClient.getEpochTime();
  struct tm *timeInfo = localtime(&rawTime);
  char timeStr[9];
  sprintf(timeStr, "%02d:%02d:%02d", timeInfo->tm_hour, timeInfo->tm_min, timeInfo->tm_sec);
  return String(timeStr);
}

void initNextion() {
  nexSerial.begin(9600, SERIAL_8N1, NEXTION_RX, NEXTION_TX);
  nexInit();
  b0.attachPop(b0_upCallback, &b0);
  b1.attachPop(b1_downCallback, &b1);
}

void b0_upCallback(void *ptr) {
  setTemp += 1;
  if (setTemp > 30) setTemp = 30;
  char SetSTR[10]; dtostrf(setTemp, 2, 1, SetSTR);
  t3.setText(SetSTR);
}

void b1_downCallback(void *ptr) {
  setTemp -= 1;
  if (setTemp < 15) setTemp = 15;
  char SetSTR[10]; dtostrf(setTemp, 2, 1, SetSTR);
  t3.setText(SetSTR);
}

void updateDateTime(String date, String time) {
  t1.setText(date.c_str());
  t2.setText(time.c_str());
}

void taskNextion(void *pv) {
  while (true) {
    nexLoop(nex_listen_list);
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

bool initBME680() {
  Wire.begin(I2C_SDA, I2C_SCL);
  if (!bme.begin(0x76)) {
    Serial.println("❌ BME680 non détecté");
    return false;
  }
  bme.setTemperatureOversampling(BME680_OS_8X);
  bme.setHumidityOversampling(BME680_OS_2X);
  bme.setPressureOversampling(BME680_OS_4X);
  bme.setIIRFilterSize(BME680_FILTER_SIZE_3);
  bme.setGasHeater(320, 150);
  return true;
}

BME680_Data readBME680() {
  BME680_Data data = {0, 0, 0, 0, false};
  if (!bme.performReading()) return data;
  data.temperature = bme.temperature;
  data.humidity = bme.humidity;
  data.pressure = bme.pressure / 100.0;
  data.gasResistance = bme.gas_resistance / 1000.0;
  data.valid = true;
  return data;
}

void sendDataToCentral(float temp, float hum, float setpoint) {
  if (!wifiConnected) return;

  WiFiClient client;
  HTTPClient http;
  String serverUrl = "http://tableau.local/update";
  String payload = "temp=" + String(temp, 1) + "&hum=" + String(hum, 1) + "&setpoint=" + String(setpoint, 1);

  http.begin(client, serverUrl);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  int httpResponseCode = http.POST(payload);

  if (httpResponseCode > 0) {
    Serial.println("📤 Données envoyées : " + payload);
    t1.setText("✔");
  } else {
    Serial.println("❌ Échec HTTP");
    t1.setText("✘");
  }
  http.end();
}
bool detectPresence() {
  return digitalRead(PRESENCE_PIN) == HIGH;  // HIGH means presence detected
}

void sendPresenceStatus(bool presence) {
  if (!MDNS.begin("thermostat")) {
    Serial.println("❌ mDNS not started");
    return;
  }

  // Resolve IP of tableau-g.local
  IPAddress tableauIP;
  if (!MDNS.queryHost("tableau-g", tableauIP)) {
    Serial.println("❌ Failed to resolve tableau-g.local");
    return;
  }

  String url = "http://" + tableauIP.toString() + "/presence";
  HTTPClient http;
  http.begin(url);
  http.addHeader("Content-Type", "application/json");

  String json = "{\"presence\": " + String(presence ? "true" : "false") + "}";
  int httpCode = http.POST(json);

  if (httpCode > 0) {
    Serial.printf("✅ Presence sent. HTTP code: %d\n", httpCode);
  } else {
    Serial.printf("❌ HTTP POST failed: %s\n", http.errorToString(httpCode).c_str());
  }

  http.end();
}

void checkAndSendPresence() {
  bool presence = detectPresence();

  // Send only if status changes or every 30 sec
  if (presence != lastPresence || millis() - lastSentTime > 30000) {
    sendPresenceStatus(presence);
    lastPresence = presence;
    lastSentTime = millis();
  }
}

void setup() {
  Serial.begin(115200);
  initNextion();
  EEPROM.begin(EEPROM_SIZE);
  pinMode(PRESENCE_PIN, INPUT);
  if (!initBME680()) while (1);
  xTaskCreate(taskNextion, "Nextion", 4096, NULL, 1, NULL);
  if (loadCredentialsFromEEPROM(ssid, password)) {
    tryConnectToWiFi();
  } else {
    startWiFiAP();
  }
}

void loop() {
  if (wifiConnected) {
    timeClient.update();
    updateDateTime(getCurrentDate(), getCurrentTime());
  } else {
    server.handleClient();
  }
  BME680_Data data = readBME680();
  if (data.valid) {
    char tempStr[10];
    dtostrf(data.temperature, 4, 1, tempStr);
    t0.setText(tempStr);
    sendDataToCentral(data.temperature, data.humidity, setTemp);
  }
  checkAndSendPresence();
  delay(50);
}