
#include "wifi_manager.h"

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <string.h>

namespace WiFiManagerPico {

static Preferences prefs;

static bool wifiEnabled = true;
static bool hotspotActive = false;
static bool repeaterEnabled = false;
static bool connecting = false;
static bool prefsReady = false;

static unsigned long connectStartTime = 0;
static unsigned long lastStatusCheck = 0;

static const char* DEFAULT_AP_SSID = "PICO-Hotspot";
static const char* DEFAULT_AP_PASS = "PICO12345";

static String hotspotSSID = DEFAULT_AP_SSID;
static String hotspotPassword = DEFAULT_AP_PASS;

static String savedSSID[10];
static String savedPassword[10];
static int savedCount = 0;

static String scannedSSID[30];
static int scannedRSSI[30];
static bool scannedSecure[30];
static int scannedCount = 0;

// --------------------------------------------------
// Preferences
// --------------------------------------------------

static void loadSavedNetworks() {
    savedCount = 0;

    if (!prefsReady) return;

    int count = prefs.getInt("wifi_count", 0);
    if (count < 0) count = 0;
    if (count > 10) count = 10;

    for (int i = 0; i < count; i++) {
        String keySSID = "ssid" + String(i);
        String keyPASS = "pass" + String(i);

        String ssid = prefs.getString(keySSID.c_str(), "");
        String pass = prefs.getString(keyPASS.c_str(), "");

        if (ssid.length() > 0) {
            savedSSID[savedCount] = ssid;
            savedPassword[savedCount] = pass;
            savedCount++;
        }
    }
}

static void saveNetworksToFlash() {
    if (!prefsReady) return;

    prefs.putInt("wifi_count", savedCount);

    for (int i = 0; i < savedCount; i++) {
        String keySSID = "ssid" + String(i);
        String keyPASS = "pass" + String(i);

        prefs.putString(keySSID.c_str(), savedSSID[i]);
        prefs.putString(keyPASS.c_str(), savedPassword[i]);
    }
}

static void loadHotspotConfig() {
    if (!prefsReady) return;

    hotspotSSID = prefs.getString("ap_ssid", DEFAULT_AP_SSID);
    hotspotPassword = prefs.getString("ap_pass", DEFAULT_AP_PASS);

    if (hotspotSSID.length() == 0)
        hotspotSSID = DEFAULT_AP_SSID;

    if (hotspotPassword.length() < 8)
        hotspotPassword = DEFAULT_AP_PASS;
}

// --------------------------------------------------
// Initialization
// --------------------------------------------------

void begin() {
    prefsReady = prefs.begin("pico_wifi", false);

    loadSavedNetworks();
    loadHotspotConfig();

    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.mode(WIFI_STA);

    wifiEnabled = true;
    hotspotActive = false;
    repeaterEnabled = false;
    connecting = false;
}

// --------------------------------------------------
// Main update
// --------------------------------------------------

void update() {
    if (!wifiEnabled) return;

    unsigned long now = millis();

    if (connecting) {
        wl_status_t status = WiFi.status();

        if (status == WL_CONNECTED) {
            connecting = false;

            String currentSSID = WiFi.SSID();

            for (int i = 0; i < savedCount; i++) {
                if (savedSSID[i] == currentSSID) {
                    prefs.putString("last_ssid", currentSSID);
                    break;
                }
            }
        }

        if (now - connectStartTime > 20000) {
            connecting = false;
        }
    }

    if (now - lastStatusCheck >= 1000) {
        lastStatusCheck = now;

        if (repeaterEnabled &&
            WiFi.status() != WL_CONNECTED) {
            // AP remains active while upstream reconnects.
            WiFi.reconnect();
        }
    }
}

// --------------------------------------------------
// Wi-Fi Enable / Disable
// --------------------------------------------------

void setEnabled(bool enabled) {
    wifiEnabled = enabled;

    if (!enabled) {
        WiFi.disconnect(true, false);
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_OFF);

        hotspotActive = false;
        repeaterEnabled = false;
        connecting = false;
    } else {
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);
    }
}

bool isEnabled() {
    return wifiEnabled;
}

// --------------------------------------------------
// Scan Networks
// --------------------------------------------------

int scan() {
    if (!wifiEnabled || hotspotActive) return -1;

    WiFi.mode(WIFI_STA);

    int count = WiFi.scanNetworks(false, true);

    scannedCount = 0;

    if (count < 0) return count;

    for (int i = 0; i < count && i < 30; i++) {
        scannedSSID[i] = WiFi.SSID(i);
        scannedRSSI[i] = WiFi.RSSI(i);
        scannedSecure[i] =
            WiFi.encryptionType(i) != WIFI_AUTH_OPEN;

        scannedCount++;
    }

    WiFi.scanDelete();

    return scannedCount;
}

int getNetworkCount() {
    return scannedCount;
}

String getNetworkSSID(int index) {
    if (index < 0 || index >= scannedCount) return "";
    return scannedSSID[index];
}

int getNetworkRSSI(int index) {
    if (index < 0 || index >= scannedCount) return 0;
    return scannedRSSI[index];
}

bool isNetworkSecure(int index) {
    if (index < 0 || index >= scannedCount) return false;
    return scannedSecure[index];
}

// --------------------------------------------------
// Connect / Disconnect
// --------------------------------------------------

bool connect(const char* ssid, const char* password) {
    if (!wifiEnabled || ssid == nullptr || password == nullptr)
        return false;

    if (strlen(ssid) == 0) return false;

    if (repeaterEnabled) stopRepeater();

    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    delay(100);

    WiFi.begin(ssid, password);

    connecting = true;
    connectStartTime = millis();

    return true;
}

void disconnect() {
    connecting = false;
    WiFi.disconnect(false, false);
}

bool isConnected() {
    return wifiEnabled && WiFi.status() == WL_CONNECTED;
}

bool isConnecting() {
    return connecting;
}

String getSSID() {
    if (!isConnected()) return "";
    return WiFi.SSID();
}

String getIP() {
    if (!isConnected()) return "";
    return WiFi.localIP().toString();
}

int getRSSI() {
    if (!isConnected()) return 0;
    return WiFi.RSSI();
}

// --------------------------------------------------
// Saved Networks
// --------------------------------------------------

bool saveNetwork(const char* ssid, const char* password) {
    if (!prefsReady || ssid == nullptr || password == nullptr)
        return false;

    if (strlen(ssid) == 0) return false;

    for (int i = 0; i < savedCount; i++) {
        if (savedSSID[i] == ssid) {
            savedPassword[i] = password;
            saveNetworksToFlash();
            return true;
        }
    }

    if (savedCount >= 10) return false;

    savedSSID[savedCount] = ssid;
    savedPassword[savedCount] = password;
    savedCount++;

    saveNetworksToFlash();

    return true;
}

bool removeSavedNetwork(const char* ssid) {
    if (!prefsReady || ssid == nullptr) return false;

    for (int i = 0; i < savedCount; i++) {
        if (savedSSID[i] == ssid) {
            for (int j = i; j < savedCount - 1; j++) {
                savedSSID[j] = savedSSID[j + 1];
                savedPassword[j] = savedPassword[j + 1];
            }

            savedCount--;
            saveNetworksToFlash();
            return true;
        }
    }

    return false;
}

int getSavedNetworkCount() {
    return savedCount;
}

String getSavedNetworkSSID(int index) {
    if (index < 0 || index >= savedCount) return "";
    return savedSSID[index];
}

bool connectSavedNetwork(int index) {
    if (index < 0 || index >= savedCount) return false;

    return connect(
        savedSSID[index].c_str(),
        savedPassword[index].c_str()
    );
}

void clearSavedNetworks() {
    savedCount = 0;

    if (!prefsReady) return;

    prefs.clear();
    loadHotspotConfig();
}

// --------------------------------------------------
// Hotspot
// --------------------------------------------------

bool startHotspot(const char* ssid, const char* password) {
    if (!wifiEnabled || ssid == nullptr || password == nullptr)
        return false;

    if (strlen(ssid) == 0 || strlen(password) < 8)
        return false;

    if (repeaterEnabled) stopRepeater();

    WiFi.disconnect(false, false);
    WiFi.mode(WIFI_AP);

    bool result = WiFi.softAP(ssid, password);

    if (result) {
        hotspotSSID = ssid;
        hotspotPassword = password;
        hotspotActive = true;

        if (prefsReady) {
            prefs.putString("ap_ssid", hotspotSSID);
            prefs.putString("ap_pass", hotspotPassword);
        }
    }

    return result;
}

void stopHotspot() {
    if (repeaterEnabled) {
        stopRepeater();
        return;
    }

    WiFi.softAPdisconnect(true);
    hotspotActive = false;
}

bool isHotspotActive() {
    return hotspotActive;
}

bool setHotspotConfig(const char* ssid, const char* password) {
    if (ssid == nullptr || password == nullptr) return false;
    if (strlen(ssid) == 0 || strlen(password) < 8) return false;

    hotspotSSID = ssid;
    hotspotPassword = password;

    if (prefsReady) {
        prefs.putString("ap_ssid", hotspotSSID);
        prefs.putString("ap_pass", hotspotPassword);
    }

    if (hotspotActive) {
        if (repeaterEnabled) return false;
        return startHotspot(ssid, password);
    }

    return true;
}

String getHotspotSSID() {
    return hotspotSSID;
}

String getHotspotIP() {
    if (!hotspotActive) return "";
    return WiFi.softAPIP().toString();
}

int getHotspotClientCount() {
    if (!hotspotActive) return 0;
    return WiFi.softAPgetStationNum();
}

// --------------------------------------------------
// Repeater: AP + STA
// --------------------------------------------------

bool startRepeater(
    const char* upstreamSSID,
    const char* upstreamPassword,
    const char* apSSID,
    const char* apPassword
) {
    if (!wifiEnabled ||
        upstreamSSID == nullptr ||
        upstreamPassword == nullptr ||
        apSSID == nullptr ||
        apPassword == nullptr)
        return false;

    if (strlen(upstreamSSID) == 0 ||
        strlen(apSSID) == 0 ||
        strlen(apPassword) < 8)
        return false;

    WiFi.disconnect(false, false);
    WiFi.softAPdisconnect(true);

    WiFi.mode(WIFI_AP_STA);
    delay(100);

    bool apResult = WiFi.softAP(apSSID, apPassword);

    if (!apResult) {
        WiFi.mode(WIFI_STA);
        return false;
    }

    WiFi.begin(upstreamSSID, upstreamPassword);

    hotspotSSID = apSSID;
    hotspotPassword = apPassword;

    hotspotActive = true;
    repeaterEnabled = true;
    connecting = true;
    connectStartTime = millis();

    return true;
}

void stopRepeater() {
    WiFi.softAPdisconnect(true);
    WiFi.disconnect(false, false);

    repeaterEnabled = false;
    hotspotActive = false;
    connecting = false;

    if (wifiEnabled)
        WiFi.mode(WIFI_STA);
}

bool isRepeaterEnabled() {
    return repeaterEnabled;
}

bool isRepeaterConnected() {
    return repeaterEnabled && WiFi.status() == WL_CONNECTED;
}

// NAT forwarding is not implemented in this file.
bool isInternetSharingActive() {
    return false;
}

// --------------------------------------------------
// Connected Device Information
// --------------------------------------------------

int getClientCount() {
    if (!hotspotActive) return 0;
    return WiFi.softAPgetStationNum();
}

bool getClientInfo(int index, ClientInfo& info) {
    if (!hotspotActive || index < 0) return false;

    wifi_sta_list_t stationList = {};

    esp_err_t result = esp_wifi_ap_get_sta_list(&stationList);

    if (result != ESP_OK) return false;
    if (index >= stationList.num) return false;

    memcpy(
        info.mac,
        stationList.sta[index].mac,
        6
    );

    info.rssi = stationList.sta[index].rssi;

    return true;
}

} // namespace WiFiManagerPico
