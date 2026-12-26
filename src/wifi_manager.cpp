#include "wifi_manager.h"

#include <Arduino.h>
#include <WiFi.h>
#include <string.h>

namespace WiFiManagerPico {

  static bool wifiEnabled = true;
  static bool hotspotActive = false;
  static bool connecting = false;

  static int networkCount = 0;

  static unsigned long connectStartedAt = 0;
  static unsigned long lastStatusCheck = 0;

  static wl_status_t previousStatus = WL_IDLE_STATUS;

  // Initialize Wi-Fi
  void begin() {

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    wifiEnabled = true;
    hotspotActive = false;
    connecting = false;

    Serial.println("[WiFi] Manager initialized.");
  }

  // Wi-Fi ON / OFF
  void setEnabled(bool enabled) {

    if (enabled == wifiEnabled) {
      return;
    }

    if (!enabled) {

      WiFi.disconnect();
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_OFF);

      hotspotActive = false;
      connecting = false;
      networkCount = 0;

      wifiEnabled = false;

      Serial.println("[WiFi] Disabled.");

    } else {

      WiFi.mode(WIFI_STA);
      WiFi.setAutoReconnect(true);

      wifiEnabled = true;

      Serial.println("[WiFi] Enabled.");
    }
  }

  bool isEnabled() {
    return wifiEnabled;
  }

  // Scan nearby networks
  int scan() {

    if (!wifiEnabled || hotspotActive) {
      Serial.println("[WiFi] Scan unavailable.");
      return 0;
    }

    Serial.println("[WiFi] Scanning...");

    WiFi.scanDelete();

    networkCount = WiFi.scanNetworks(false, false);

    if (networkCount < 0) {

      networkCount = 0;

      Serial.println("[WiFi] Scan failed.");

      return 0;
    }

    Serial.printf(
      "[WiFi] Found %d network(s).\n",
      networkCount
    );

    for (int i = 0; i < networkCount; i++) {

      Serial.printf(
        "%d: %s | %d dBm | %s\n",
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

    if (
      !wifiEnabled ||
      ssid == nullptr ||
      strlen(ssid) == 0
    ) {
      Serial.println("[WiFi] Invalid connection request.");
      return false;
    }

    if (hotspotActive) {
      WiFi.softAPdisconnect(true);
      hotspotActive = false;
    }

    WiFi.mode(WIFI_STA);

    WiFi.disconnect();

    delay(150);

    Serial.printf(
      "[WiFi] Connecting to %s...\n",
      ssid
    );

    WiFi.begin(
      ssid,
      password != nullptr ? password : ""
    );

    connecting = true;
    connectStartedAt = millis();

    return true;
  }

  void disconnect() {

    WiFi.disconnect();

    connecting = false;

    Serial.println("[WiFi] Disconnected.");
  }

  bool isConnected() {

    return wifiEnabled &&
           WiFi.status() == WL_CONNECTED;
  }

  bool isConnecting() {
    return connecting;
  }

  String getSSID() {

    if (!isConnected()) {
      return "";
    }

    return WiFi.SSID();
  }

  String getIP() {

    if (!isConnected()) {
      return "";
    }

    return WiFi.localIP().toString();
  }

  int getRSSI() {

    if (!isConnected()) {
      return 0;
    }

    return WiFi.RSSI();
  }

  // Start hotspot
  bool startHotspot(
    const char* ssid,
    const char* password
  ) {

    if (
      ssid == nullptr ||
      password == nullptr ||
      strlen(ssid) == 0 ||
      strlen(password) < 8
    ) {

      Serial.println("[WiFi] Invalid hotspot settings.");

      return false;
    }

    WiFi.disconnect();

    WiFi.mode(WIFI_AP);

    hotspotActive = WiFi.softAP(
      ssid,
      password
    );

    if (hotspotActive) {

      wifiEnabled = true;
      connecting = false;

      Serial.println("[WiFi] Hotspot started.");

      Serial.print("[WiFi] Hotspot IP: ");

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

    wifiEnabled = true;

    Serial.println("[WiFi] Hotspot stopped.");
  }

  bool isHotspotActive() {
    return hotspotActive;
  }

  // Update connection status
  void update() {

    if (!wifiEnabled || hotspotActive) {
      return;
    }

    wl_status_t currentStatus = WiFi.status();

    if (currentStatus == WL_CONNECTED) {

      connecting = false;

    } else if (connecting) {

      if (millis() - connectStartedAt >= 20000) {

        connecting = false;

        Serial.println("[WiFi] Connection timeout.");
      }
    }

    if (millis() - lastStatusCheck >= 3000) {

      lastStatusCheck = millis();

      if (currentStatus != previousStatus) {

        previousStatus = currentStatus;

        if (currentStatus == WL_CONNECTED) {

          Serial.println("[WiFi] Connected.");

          Serial.print("[WiFi] SSID: ");
          Serial.println(WiFi.SSID());

          Serial.print("[WiFi] IP: ");
          Serial.println(WiFi.localIP());

        } else if (!connecting) {

          Serial.println("[WiFi] Not connected.");
        }
      }
    }
  }

}
