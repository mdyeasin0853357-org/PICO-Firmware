
#include "wifi_manager.h"

#include <Arduino.h>
#include <WiFi.h>

namespace WiFiManagerPico {

  bool hotspotActive = false;
  unsigned long lastStatusCheck = 0;

  void begin() {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    Serial.println("[WiFi] Manager initialized.");
  }

  void scan() {
    Serial.println("[WiFi] Scanning...");

    WiFi.scanDelete();

    int count = WiFi.scanNetworks();

    Serial.printf(
      "[WiFi] Found %d network(s)\n",
      count
    );

    for (int i = 0; i < count; i++) {
      Serial.printf(
        "%d: %s | Signal: %ld dBm | Security: %s\n",
        i + 1,
        WiFi.SSID(i).c_str(),
        (long)WiFi.RSSI(i),
        WiFi.encryptionType(i) == WIFI_AUTH_OPEN
          ? "Open"
          : "Protected"
      );
    }
  }

  bool connect(
    const char* ssid,
    const char* password
  ) {
    if (ssid == nullptr || strlen(ssid) == 0) {
      Serial.println("[WiFi] Invalid SSID.");
      return false;
    }

    Serial.printf("[WiFi] Connecting to %s...\n", ssid);

    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(200);

    WiFi.begin(ssid, password);

    return true;
  }

  void disconnect() {
    WiFi.disconnect();

    Serial.println("[WiFi] Disconnected.");
  }

  bool isConnected() {
    return WiFi.status() == WL_CONNECTED;
  }

  String getSSID() {
    if (isConnected()) {
      return WiFi.SSID();
    }

    return "";
  }

  String getIP() {
    if (isConnected()) {
      return WiFi.localIP().toString();
    }

    return "";
  }

  bool startHotspot(
    const char* ssid,
    const char* password
  ) {
    if (ssid == nullptr || password == nullptr) {
      return false;
    }

    if (strlen(password) < 8) {
      Serial.println("[WiFi] Hotspot password needs 8 characters.");
      return false;
    }

    WiFi.mode(WIFI_AP);

    hotspotActive = WiFi.softAP(ssid, password);

    if (hotspotActive) {
      Serial.println("[WiFi] Hotspot started.");
      Serial.print("[WiFi] IP: ");
      Serial.println(WiFi.softAPIP());
    } else {
      Serial.println("[WiFi] Hotspot failed.");
    }

    return hotspotActive;
  }

  void stopHotspot() {
    WiFi.softAPdisconnect(true);
    hotspotActive = false;

    WiFi.mode(WIFI_STA);

    Serial.println("[WiFi] Hotspot stopped.");
  }

  bool isHotspotActive() {
    return hotspotActive;
  }

  void update() {
    if (millis() - lastStatusCheck >= 3000) {
      lastStatusCheck = millis();

      if (isConnected()) {
        Serial.printf(
          "[WiFi] Connected: %s | IP: %s\n",
          getSSID().c_str(),
          getIP().c_str()
        );
      }
    }
  }

}
