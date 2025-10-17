#include <Arduino.h>
#include <WiFi.h>
#include <EEPROM.h>
#include <WebServer.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <ESPmDNS.h>
#include "Nextion.h"

#define HEATER_PIN 20
#define Pres_led 
// --- Définition des pins UART1 pour Nextion ---
#define NEXTION_RX 12
#define NEXTION_TX 13

// --- EEPROM ---
#define EEPROM_SIZE 128
#define EEPROM_ADDR 0
// ---WebSERVER---
WebServer server(80);

//--- Communication NEXTION---
HardwareSerial nexSerial(1);

// Objets Nextion
NexButton ssidField = NexButton(1, 1, "bssid");  // Texte pour SSID
NexButton passField = NexButton(1, 2, "b1");     // Texte pour mot de passe
NexButton connectButton = NexButton(1, 3, "b0"); // Bouton Connexion
NexCrop q0 = NexCrop(0, 1 ,"q0");
NexCrop pres = NexCrop(4, 1,"q0");
NexText t0 = NexText(0, 6, "t6");
NexText t1 = NexText(0, 7, "t1");
NexText t2 = NexText(0, 2, "t2");
NexText t3 = NexText(0, 3, "t3");
NexText t4 = NexText(0, 4, "t4");
NexText t5 = NexText(0, 5, "t5");
NexText t40 = NexText(4, 2, "t40");
NexText t41 = NexText(4, 3, "t41");
NexText t42 = NexText(4, 4, "t42");
NexText t43 = NexText(4, 5, "t43");
NexText t50 = NexText(5, 2, "t50");
NexText t51 = NexText(5, 3, "t51");
NexText t52 = NexText(5, 4, "t52");
NexText t53 = NexText(5, 5, "t53");
NexText t60 = NexText(6, 2, "t60");
NexText t61 = NexText(6, 3, "t61");
NexText t62 = NexText(6, 4, "t62");
NexText t63 = NexText(6, 5, "t63");
NexTouch *nex_listen_list[] = {
  &connectButton,
  NULL
};

String ssid = "";
String password = "";
bool wifiConnected = false;
bool triedToConnect = false;
unsigned long lastWiFiCheck = 0;
String temp = "";
String hum = "";
String setpoint ="";
bool isPresent = false;

// Time and Date 
WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", -10800, 60000);

// Structure pour stocker SSID/MDP
struct WiFiCredentials {
  char ssid[32];
  char password[64];
};

// --- Callback Nextion ---
void connectButtonCallback(void *ptr) {
  char buffer[100]= {0}; 
  // Get SSID
  ssidField.getText(buffer, sizeof(buffer));
  ssid = String(buffer);
  ssid.replace("\r", "");
  ssid.replace("\n", "");
  ssid.trim();

  // Get Password
  memset(buffer, 0, sizeof(buffer));
  passField.getText(buffer, sizeof(buffer));
  password = String(buffer);
  password.replace("\r", "");
  password.replace("\n", "");
  password.trim();

  Serial.println("📡 SSID: " + ssid);
  Serial.println("🔑 Password: " + password);

  triedToConnect = true;
}

// --- Sauvegarde dans EEPROM ---
void saveCredentials() {
  WiFiCredentials creds;
  ssid.toCharArray(creds.ssid, sizeof(creds.ssid));
  password.toCharArray(creds.password, sizeof(creds.password));
  EEPROM.put(EEPROM_ADDR, creds);
  EEPROM.commit();
  Serial.println("💾 Identifiants Wi-Fi enregistrés en EEPROM");
}

// --- Lecture depuis EEPROM ---
bool loadCredentials() {
  WiFiCredentials creds;
  EEPROM.get(EEPROM_ADDR, creds);

  if (strlen(creds.ssid) > 0 && strlen(creds.password) > 0) {
    ssid = String(creds.ssid);
    password = String(creds.password);
    Serial.println("📥 Identifiants chargés depuis EEPROM :");
    Serial.println("📡 SSID: " + ssid);
    Serial.println("🔑 Password: " + password);
    return true;
  }
  return false;
}

// --- Connexion Wi-Fi ---
void connectToWiFi() {
  if (ssid.length() > 0 && password.length() > 0 && triedToConnect) {
    Serial.println("🔄 Connexion Wi-Fi en cours...");
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), password.c_str());

    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(500);
      Serial.print(".");
      attempts++;
    }

    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\n✅ Connecté au réseau !");
      Serial.println("💡 IP STA : " + WiFi.localIP().toString());
      wifiConnected = true;
      saveCredentials(); // Sauvegarde après connexion réussie
    } else {
      Serial.println("\n❌ Connexion Wi-Fi échouée.");
      Serial.print("Code erreur WiFi: ");
      Serial.println(WiFi.status());
      wifiConnected = false;
      
    }
    triedToConnect = false;
  }
}
void checkWiFiConnection() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("📴 Wi-Fi déconnecté. Tentative de reconnexion...");

    WiFi.disconnect();  // Clean up before reconnect
    WiFi.begin(ssid.c_str(), password.c_str());

    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 20) {
      delay(500);
      Serial.print(".");
      attempts++;
    }

    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("\n✅ Reconnecté au Wi-Fi !");
      Serial.print("📡 IP: ");
      Serial.println(WiFi.localIP());
    } else {
      Serial.println("\n❌ Échec de reconnexion Wi-Fi.");
    }
  }
}
void handleUpdate() {
  String zone = server.arg("zone");
  String temp = server.arg("temp");
  String hum = server.arg("hum");
  String setpoint = server.arg("setpoint");

  if (zone == "kitchen") {
    if (temp != "") {t50.setText(temp.c_str());t3.setText(temp.c_str());}
    if (hum != "") t51.setText(hum.c_str());
    if (setpoint != "") t52.setText(setpoint.c_str());
  } else {
    if (temp != "") {t40.setText(temp.c_str());t2.setText(temp.c_str());}
    if (hum != "") t41.setText(hum.c_str());
    if (setpoint != "") t42.setText(setpoint.c_str());
  }

  server.send(200, "text/plain", "OK");
}

void handlePresence() {
  if (server.hasArg("plain")) {
    String body = server.arg("plain");
    Serial.println("📦 Reçu présence: " + body);

    if (body.indexOf("true") >= 0) {
      isPresent = true;
      pres.setPic(6);
      Serial.println("👤 Présence détectée");
    } else if (body.indexOf("false") >= 0) {
      isPresent = false;
      pres.setPic(5);
      Serial.println("🚫 Absence détectée");
    }
    server.send(200, "text/plain", "Presence OK");
  } else {
    server.send(400, "text/plain", "Bad Request");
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
void updateDateTime(String date, String time) {
  t0.setText(date.c_str());
  t1.setText(time.c_str());
}
void heat(float T_current, float T_set, float T_ext) {
  // --- Modèle thermique simplifié ---
  const float a = 0.9;     // inertie thermique
  const float b = 0.1;     // effet du chauffage
  const float c = 0.05;    // effet de la température extérieure
  const int horizon = 10;  // horizon de prédiction
  float Tmin = 1000;
  int bestU = 0;
  if (T_current >= T_set - 0.2) {
  digitalWrite(HEATER_PIN, LOW);
  Serial.println("❄️ Chauffage OFF (température > consigne)");
  return;
  }
  // --- Essai pour deux commandes : u = 0 ou 1 ---
  for (int u = 0; u <= 1; u++) {
    float T_pred = T_current;

    for (int k = 0; k < horizon; k++) {
      T_pred = a * T_pred + b * u + c * T_ext;
    }
    Serial.print("Tpred "); Serial.println(T_pred);

    float cost = abs(T_pred - T_set);
    Serial.print("Cost");Serial.println(cost);
    if (cost < Tmin) {
      Tmin = cost;
      bestU = u;
    }
  }
  
  // --- Commande le chauffage ---
  if (bestU == 1) {
    digitalWrite(HEATER_PIN, HIGH);
    Serial.println("🔥 Chauffage ON (MPC)");
  } else {
    digitalWrite(HEATER_PIN, LOW);
    Serial.println("❄️ Chauffage OFF (MPC)");
  }
}
void setup() {
  Serial.begin(115200);
  delay(1000);
  EEPROM.begin(EEPROM_SIZE);
  nexSerial.begin(9600, SERIAL_8N1, NEXTION_RX, NEXTION_TX);
  nexInit();
  connectButton.attachPop(connectButtonCallback, &connectButton);
  pinMode(HEATER_PIN, OUTPUT);

  Serial.println("🔎 Lecture des identifiants depuis EEPROM...");
  if (loadCredentials()) {
    triedToConnect = true;
    connectToWiFi(); // Appel direct au lieu d'attendre loop()
  if (wifiConnected) {
    server.on("/update", handleUpdate);
    server.on("/presence", HTTP_POST, handlePresence);
    server.begin();
    timeClient.begin();
    if (MDNS.begin("tableau")) {
    Serial.println("✅ mDNS tableau.local actif");
    } else {
    Serial.println("❌ Erreur mDNS");
  }
  }
  }
}

void loop() {
  nexLoop(nex_listen_list);
  if (!wifiConnected) {
    connectToWiFi();
    q0.setPic(0);
  }
  if (millis() - lastWiFiCheck > 5000) {  // every 5 seconds
    checkWiFiConnection();
    lastWiFiCheck = millis();
  }
  if (WiFi.status() == WL_CONNECTED) {
  timeClient.update();
  updateDateTime(getCurrentDate(), getCurrentTime());
  q0.setPic(1);
  }
  
  server.handleClient();
  if (temp != "" && setpoint != "") {
  float T_cur = temp.toFloat();
  float T_set = setpoint.toFloat();
  if (T_cur < 5 || T_cur > 50) {
    Serial.println("⚠️ Température anormale, MPC ignoré");
  } else {
    heat(T_cur, T_set, 25); // valeur fictive de T_ext
  }
 }

  delay(50);
}
