
#include "wifi_manager.h"

#include <Arduino.h>
#include <WiFi.h>
#include <string.h>

namespace WiFiManagerPico {

  static bool hotspotActive = false;
  static unsigned long lastStatusCheck = 0;
  static int networkCount = 0;

  void begin() {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    Serial.println("[WiFi] Manager initialized.");
  }

  // Scan nearby Wi-Fi networks
  int scan() {
    Serial.println("[WiFi] Scanning...");

    WiFi.scanDelete();

    networkCount = WiFi.scanNetworks(false, false);

    if (networkCount < 0) {
      networkCount = 0;
      Serial.println("[WiFi] Scan failed.");
      return 0;
    }

    Serial.printf(
      "[WiFi] Found %d network(s)\n",
      networkCount
    );

    for (int i = 0; i < networkCount; i++) {
      Serial.printf(
        "%d: %s | Signal: %d dBm | Security: %s\n",
        i + 1,
        WiFi.SSID(i).c_str(),
        WiFi.RSSI(i),
        WiFi.encryptionType(i) == WIFI_AUTH_OPEN
          ? "Open"
          : "Protected"
      );
    }

    return networkCount;
  }

  int getNetworkCount() {
    return networkCount;
  }

  String getNetworkSSID(int index) {
    if (index < 0 || index >= networkCount) {
      return "";
    }

    return WiFi.SSID(index);
  }

  int getNetworkRSSI(int index) {
    if (index < 0 || index >= networkCount) {
      return 0;
    }

    return WiFi.RSSI(index);
  }

  bool isNetworkSecure(int index) {
    if (index < 0 || index >= networkCount) {
      return false;
    }

    return WiFi.encryptionType(index) != WIFI_AUTH_OPEN;
  }

  // Connect to Wi-Fi
  bool connect(
    const char* ssid,
    const char* password
  ) {
    if (ssid == nullptr || strlen(ssid) == 0) {
      Serial.println("[WiFi] Invalid SSID.");
      return false;
    }

    Serial.printf(
      "[WiFi] Connecting to %s...\n",
      ssid
    );

    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    delay(200);

    WiFi.begin(
      ssid,
      password != nullptr ? password : ""
    );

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
    return isConnected() ? WiFi.SSID() : "";
  }

  String getIP() {
    return isConnected()
      ? WiFi.localIP().toString()
      : "";
  }

  // Start hotspot
  bool startHotspot(
    const char* ssid,
    const char* password
  ) {
    if (
      ssid == nullptr ||
      password == nullptr ||
      strlen(password) < 8
    ) {
      Serial.println("[WiFi] Invalid hotspot settings.");
      return false;
    }

    WiFi.mode(WIFI_AP);

    hotspotActive = WiFi.softAP(
      ssid,
      password
    );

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
