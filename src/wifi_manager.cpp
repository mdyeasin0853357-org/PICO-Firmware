
#include "wifi_manager.h"

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <string.h>
#include <stdio.h>

namespace WiFiManagerPico {

  // ============================================================
  // INTERNAL VARIABLES
  // ============================================================

  static bool wifiEnabled = true;
  static bool hotspotActive = false;
  static bool connecting = false;
  static bool preferencesReady = false;

  static int networkCount = 0;

  static unsigned long connectStartedAt = 0;
  static unsigned long lastStatusCheck = 0;

  static wl_status_t previousStatus = WL_IDLE_STATUS;

  // Saved network storage
  static Preferences wifiPreferences;

  static const int MAX_SAVED_NETWORKS = 5;

  struct SavedNetwork {
    String ssid;
    String password;
  };

  static SavedNetwork savedNetworks[MAX_SAVED_NETWORKS];
  static int savedNetworkCount = 0;

  // ============================================================
  // INTERNAL HELPERS
  // ============================================================

  static void makeSSIDKey(int index, char* key, size_t size) {
    snprintf(key, size, "ssid%d", index);
  }

  static void makePasswordKey(int index, char* key, size_t size) {
    snprintf(key, size, "pass%d", index);
  }

  static void loadSavedNetworks() {

    savedNetworkCount = 0;

    if (!preferencesReady) {
      return;
    }

    int count = wifiPreferences.getInt("count", 0);

    if (count < 0) count = 0;
    if (count > MAX_SAVED_NETWORKS) {
      count = MAX_SAVED_NETWORKS;
    }

    for (int i = 0; i < count; i++) {

      char ssidKey[16];
      char passwordKey[16];

      makeSSIDKey(i, ssidKey, sizeof(ssidKey));
      makePasswordKey(i, passwordKey, sizeof(passwordKey));

      String ssid = wifiPreferences.getString(ssidKey, "");

      if (ssid.length() == 0) {
        continue;
      }

      savedNetworks[savedNetworkCount].ssid = ssid;

      savedNetworks[savedNetworkCount].password =
        wifiPreferences.getString(passwordKey, "");

      savedNetworkCount++;
    }

    Serial.printf(
      "[WiFi] Loaded %d saved network(s).\n",
      savedNetworkCount
    );
  }

  static void writeSavedNetworks() {

    if (!preferencesReady) {
      return;
    }

    for (int i = 0; i < MAX_SAVED_NETWORKS; i++) {

      char ssidKey[16];
      char passwordKey[16];

      makeSSIDKey(i, ssidKey, sizeof(ssidKey));
      makePasswordKey(i, passwordKey, sizeof(passwordKey));

      if (i < savedNetworkCount) {

        wifiPreferences.putString(
          ssidKey,
          savedNetworks[i].ssid
        );

        wifiPreferences.putString(
          passwordKey,
          savedNetworks[i].password
        );

      } else {

        wifiPreferences.remove(ssidKey);
        wifiPreferences.remove(passwordKey);
      }
    }

    wifiPreferences.putInt("count", savedNetworkCount);
  }

  // ============================================================
  // INITIALIZATION
  // ============================================================

  void begin() {

    preferencesReady = wifiPreferences.begin(
      "pico_wifi",
      false
    );

    if (preferencesReady) {
      loadSavedNetworks();
    } else {
      Serial.println("[WiFi] Preferences initialization failed.");
    }

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    wifiEnabled = true;
    hotspotActive = false;
    connecting = false;

    // Try the previously saved network after startup
    if (savedNetworkCount > 0) {

      int lastIndex = preferencesReady
        ? wifiPreferences.getInt("last", 0)
        : 0;

      if (lastIndex < 0 || lastIndex >= savedNetworkCount) {
        lastIndex = 0;
      }

      Serial.println("[WiFi] Trying saved network...");

      WiFi.begin(
        savedNetworks[lastIndex].ssid.c_str(),
        savedNetworks[lastIndex].password.c_str()
      );

      connecting = true;
      connectStartedAt = millis();
    }

    Serial.println("[WiFi] Manager initialized.");
  }

  // ============================================================
  // WI-FI ON / OFF
  // ============================================================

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

  // ============================================================
  // NETWORK SCANNING
  // ============================================================

  int scan() {

    if (!wifiEnabled || hotspotActive) {
      Serial.println("[WiFi] Scan unavailable.");
      return -1;
    }

    Serial.println("[WiFi] Scanning...");

    WiFi.scanDelete();

    networkCount = WiFi.scanNetworks(false, false);

    if (networkCount < 0) {

      networkCount = 0;

      Serial.println("[WiFi] Scan failed.");

      return -1;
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

  // ============================================================
  // WI-FI CONNECTION
  // ============================================================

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

  // ============================================================
  // SAVED WI-FI NETWORKS
  // ============================================================

  bool saveNetwork(
    const char* ssid,
    const char* password
  ) {

    if (
      !preferencesReady ||
      ssid == nullptr ||
      strlen(ssid) == 0
    ) {
      return false;
    }

    int index = -1;

    // Check whether network already exists
    for (int i = 0; i < savedNetworkCount; i++) {

      if (savedNetworks[i].ssid == ssid) {
        index = i;
        break;
      }
    }

    // Add a new network
    if (index == -1) {

      if (savedNetworkCount >= MAX_SAVED_NETWORKS) {
        Serial.println("[WiFi] Saved network limit reached.");
        return false;
      }

      index = savedNetworkCount;
      savedNetworkCount++;
    }

    savedNetworks[index].ssid = ssid;

    savedNetworks[index].password =
      password != nullptr ? password : "";

    writeSavedNetworks();

    Serial.println("[WiFi] Network saved.");

    return true;
  }

  bool removeSavedNetwork(const char* ssid) {

    if (
      !preferencesReady ||
      ssid == nullptr
    ) {
      return false;
    }

    int index = -1;

    for (int i = 0; i < savedNetworkCount; i++) {

      if (savedNetworks[i].ssid == ssid) {
        index = i;
        break;
      }
    }

    if (index == -1) {
      return false;
    }

    for (int i = index; i < savedNetworkCount - 1; i++) {
      savedNetworks[i] = savedNetworks[i + 1];
    }

    savedNetworkCount--;

    savedNetworks[savedNetworkCount].ssid = "";
    savedNetworks[savedNetworkCount].password = "";

    writeSavedNetworks();

    Serial.println("[WiFi] Saved network removed.");

    return true;
  }

  int getSavedNetworkCount() {
    return savedNetworkCount;
  }

  String getSavedNetworkSSID(int index) {

    if (
      index < 0 ||
      index >= savedNetworkCount
    ) {
      return "";
    }

    return savedNetworks[index].ssid;
  }

  bool connectSavedNetwork(int index) {

    if (
      !wifiEnabled ||
      index < 0 ||
      index >= savedNetworkCount
    ) {
      return false;
    }

    if (preferencesReady) {
      wifiPreferences.putInt("last", index);
    }

    return connect(
      savedNetworks[index].ssid.c_str(),
      savedNetworks[index].password.c_str()
    );
  }

  void clearSavedNetworks() {

    if (!preferencesReady) {
      return;
    }

    savedNetworkCount = 0;

    for (int i = 0; i < MAX_SAVED_NETWORKS; i++) {
      savedNetworks[i].ssid = "";
      savedNetworks[i].password = "";
    }

    writeSavedNetworks();

    wifiPreferences.remove("last");

    Serial.println("[WiFi] Saved networks cleared.");
  }

  // ============================================================
  // HOTSPOT
  // ============================================================

  bool startHotspot(
    const char* ssid,
    const char* password
  ) {

    if (
      !wifiEnabled ||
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

  int getHotspotClientCount() {

    if (!hotspotActive) {
      return 0;
    }

    return WiFi.softAPgetStationNum();
  }

  String getHotspotIP() {

    if (!hotspotActive) {
      return "";
    }

    return WiFi.softAPIP().toString();
  }

  // ============================================================
  // CONNECTION STATUS UPDATE
  // ============================================================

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

          connecting = false;

          Serial.println("[WiFi] Connected.");

          Serial.print("[WiFi] SSID: ");
          Serial.println(WiFi.SSID());

          Serial.print("[WiFi] IP: ");
          Serial.println(WiFi.localIP());

          // Remember the connected saved network
          for (int i = 0; i < savedNetworkCount; i++) {

            if (savedNetworks[i].ssid == WiFi.SSID()) {

              if (preferencesReady) {
                wifiPreferences.putInt("last", i);
              }

              break;
            }
          }

        } else if (!connecting) {

          Serial.println("[WiFi] Not connected.");
        }
      }
    }
  }

}
