
#include "wifi_manager.h"

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <string.h>
#include <stdio.h>

#if defined(CONFIG_LWIP_IP_NAPT) && __has_include("lwip/lwip_napt.h")
#include "lwip/lwip_napt.h"
#define PICO_NAPT_AVAILABLE 1
#else
#define PICO_NAPT_AVAILABLE 0
#endif

namespace WiFiManagerPico {

static constexpr int MAX_SAVED_NETWORKS = 5;
static constexpr unsigned long CONNECT_TIMEOUT = 25000;

struct SavedNetwork {
    String ssid;
    String password;
};

static Preferences prefs;
static SavedNetwork saved[MAX_SAVED_NETWORKS];

static int savedCount = 0;
static int networkCount = 0;

static bool enabled = true;
static bool hotspotActive = false;
static bool connecting = false;
static bool repeaterActive = false;
static bool sharingActive = false;

static String hotspotName = "PICO_HOTSPOT";
static String hotspotPassword = "PICO12345";

static String upstreamName;
static String upstreamPassword;

static unsigned long connectStarted = 0;
static unsigned long lastStatusCheck = 0;

static bool prefsReady = false;
static bool naptStarted = false;

static void makeKey(
    const char* prefix,
    int index,
    char* output,
    size_t size
) {
    snprintf(output, size, "%s%d", prefix, index);
}

static void loadNetworks() {
    savedCount = 0;

    if (!prefsReady) return;

    int count = prefs.getInt("count", 0);

    if (count < 0) count = 0;
    if (count > MAX_SAVED_NETWORKS) {
        count = MAX_SAVED_NETWORKS;
    }

    for (int i = 0; i < count; i++) {
        char ssidKey[16];
        char passKey[16];

        makeKey("ssid", i, ssidKey, sizeof(ssidKey));
        makeKey("pass", i, passKey, sizeof(passKey));

        String ssid = prefs.getString(ssidKey, "");

        if (ssid.length() == 0) continue;

        saved[savedCount].ssid = ssid;
        saved[savedCount].password =
            prefs.getString(passKey, "");

        savedCount++;
    }

    hotspotName = prefs.getString(
        "ap_name", "PICO_HOTSPOT"
    );

    hotspotPassword = prefs.getString(
        "ap_pass", "PICO12345"
    );
}

static void writeNetworks() {
    if (!prefsReady) return;

    for (int i = 0; i < MAX_SAVED_NETWORKS; i++) {
        char ssidKey[16];
        char passKey[16];

        makeKey("ssid", i, ssidKey, sizeof(ssidKey));
        makeKey("pass", i, passKey, sizeof(passKey));

        if (i < savedCount) {
            prefs.putString(ssidKey, saved[i].ssid);
            prefs.putString(passKey, saved[i].password);
        } else {
            prefs.remove(ssidKey);
            prefs.remove(passKey);
        }
    }

    prefs.putInt("count", savedCount);
}

static void enableSharing() {
#if PICO_NAPT_AVAILABLE
    if (!hotspotActive || !WiFi.isConnected()) {
        sharingActive = false;
        return;
    }

    // Enable NAT on the SoftAP interface.
    ip_napt_enable_no(WIFI_IF_AP, 1);

    naptStarted = true;
    sharingActive = true;

    Serial.println("[WiFi] NAT sharing enabled.");
#else
    sharingActive = false;

    Serial.println(
        "[WiFi] NAT unavailable: LWIP NAPT is not enabled."
    );
#endif
}

static void disableSharing() {
#if PICO_NAPT_AVAILABLE
    if (naptStarted) {
        ip_napt_enable_no(WIFI_IF_AP, 0);
    }
#endif

    naptStarted = false;
    sharingActive = false;
}

static bool startAPInternal(
    const char* ssid,
    const char* password
) {
    if (
        ssid == nullptr ||
        password == nullptr ||
        strlen(ssid) == 0 ||
        strlen(password) < 8
    ) {
        return false;
    }

    WiFi.mode(WIFI_AP_STA);

    bool result = WiFi.softAP(
        ssid,
        password
    );

    hotspotActive = result;

    if (result) {
        hotspotName = ssid;
        hotspotPassword = password;

        Serial.print("[WiFi] AP IP: ");
        Serial.println(WiFi.softAPIP());
    }

    return result;
}

// ============================================================
// INITIALIZATION
// ============================================================

void begin() {
    prefsReady = prefs.begin("pico_wifi", false);

    if (prefsReady) {
        loadNetworks();
    }

    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);
    WiFi.mode(WIFI_STA);

    enabled = true;
    hotspotActive = false;
    connecting = false;
    repeaterActive = false;

    if (savedCount > 0) {
        int index = prefsReady
            ? prefs.getInt("last", 0)
            : 0;

        if (index < 0 || index >= savedCount) {
            index = 0;
        }

        WiFi.begin(
            saved[index].ssid.c_str(),
            saved[index].password.c_str()
        );

        connecting = true;
        connectStarted = millis();
    }

    Serial.println("[WiFi] Initialized.");
}

// ============================================================
// POWER
// ============================================================

void setEnabled(bool value) {
    if (enabled == value) return;

    if (!value) {
        disableSharing();

        WiFi.disconnect();
        WiFi.softAPdisconnect(true);
        WiFi.mode(WIFI_OFF);

        enabled = false;
        hotspotActive = false;
        connecting = false;
        repeaterActive = false;
        networkCount = 0;

        Serial.println("[WiFi] Disabled.");
        return;
    }

    enabled = true;
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);

    Serial.println("[WiFi] Enabled.");
}

bool isEnabled() {
    return enabled;
}

// ============================================================
// SCANNING
// ============================================================

int scan() {
    if (!enabled) return -1;

    Serial.println("[WiFi] Scanning...");

    WiFi.scanDelete();

    int result = WiFi.scanNetworks(false, false);

    if (result < 0) {
        networkCount = 0;
        return -1;
    }

    networkCount = result;

    for (int i = 0; i < networkCount; i++) {
        Serial.printf(
            "%d: %s | %d dBm\n",
            i + 1,
            WiFi.SSID(i).c_str(),
            WiFi.RSSI(i)
        );
    }

    return networkCount;
}

int getNetworkCount() {
    return networkCount;
}

String getNetworkSSID(int index) {
    if (index < 0 || index >= networkCount) return "";
    return WiFi.SSID(index);
}

int getNetworkRSSI(int index) {
    if (index < 0 || index >= networkCount) return 0;
    return WiFi.RSSI(index);
}

bool isNetworkSecure(int index) {
    if (index < 0 || index >= networkCount) return false;
    return WiFi.encryptionType(index) != WIFI_AUTH_OPEN;
}

// ============================================================
// CONNECTION
// ============================================================

bool connect(
    const char* ssid,
    const char* password
) {
    if (
        !enabled ||
        ssid == nullptr ||
        strlen(ssid) == 0
    ) {
        return false;
    }

    if (hotspotActive) {
        disableSharing();
        WiFi.mode(WIFI_AP_STA);
    } else {
        WiFi.mode(WIFI_STA);
    }

    WiFi.disconnect(false, false);
    delay(100);

    WiFi.begin(
        ssid,
        password != nullptr ? password : ""
    );

    connecting = true;
    connectStarted = millis();

    Serial.printf("[WiFi] Connecting to %s\n", ssid);

    return true;
}

void disconnect() {
    WiFi.disconnect();

    connecting = false;
    disableSharing();

    Serial.println("[WiFi] Disconnected.");
}

bool isConnected() {
    return enabled && WiFi.status() == WL_CONNECTED;
}

bool isConnecting() {
    return connecting;
}

String getSSID() {
    return isConnected() ? WiFi.SSID() : "";
}

String getIP() {
    return isConnected()
        ? WiFi.localIP().toString()
        : "";
}

int getRSSI() {
    return isConnected() ? WiFi.RSSI() : 0;
}

// ============================================================
// SAVED NETWORKS
// ============================================================

bool saveNetwork(
    const char* ssid,
    const char* password
) {
    if (
        !prefsReady ||
        ssid == nullptr ||
        strlen(ssid) == 0
    ) {
        return false;
    }

    int index = -1;

    for (int i = 0; i < savedCount; i++) {
        if (saved[i].ssid == ssid) {
            index = i;
            break;
        }
    }

    if (index < 0) {
        if (savedCount >= MAX_SAVED_NETWORKS) {
            return false;
        }

        index = savedCount++;
    }

    saved[index].ssid = ssid;
    saved[index].password =
        password != nullptr ? password : "";

    writeNetworks();

    return true;
}

bool removeSavedNetwork(const char* ssid) {
    if (!prefsReady || ssid == nullptr) return false;

    int index = -1;

    for (int i = 0; i < savedCount; i++) {
        if (saved[i].ssid == ssid) {
            index = i;
            break;
        }
    }

    if (index < 0) return false;

    for (int i = index; i < savedCount - 1; i++) {
        saved[i] = saved[i + 1];
    }

    savedCount--;

    saved[savedCount].ssid = "";
    saved[savedCount].password = "";

    writeNetworks();

    return true;
}

int getSavedNetworkCount() {
    return savedCount;
}

String getSavedNetworkSSID(int index) {
    if (index < 0 || index >= savedCount) return "";
    return saved[index].ssid;
}

bool connectSavedNetwork(int index) {
    if (index < 0 || index >= savedCount) return false;

    if (prefsReady) {
        prefs.putInt("last", index);
    }

    return connect(
        saved[index].ssid.c_str(),
        saved[index].password.c_str()
    );
}

void clearSavedNetworks() {
    if (!prefsReady) return;

    savedCount = 0;

    for (int i = 0; i < MAX_SAVED_NETWORKS; i++) {
        saved[i].ssid = "";
        saved[i].password = "";
    }

    writeNetworks();
    prefs.remove("last");
}

// ============================================================
// HOTSPOT
// ============================================================

bool startHotspot(
    const char* ssid,
    const char* password
) {
    if (!enabled) return false;

    disableSharing();

    bool result = startAPInternal(ssid, password);

    if (result) {
        repeaterActive = false;

        if (prefsReady) {
            prefs.putString("ap_name", ssid);
            prefs.putString("ap_pass", password);
        }
    }

    return result;
}

void stopHotspot() {
    disableSharing();

    WiFi.softAPdisconnect(true);

    hotspotActive = false;
    repeaterActive = false;

    WiFi.mode(WIFI_STA);

    Serial.println("[WiFi] Hotspot stopped.");
}

bool isHotspotActive() {
    return hotspotActive;
}

String getHotspotIP() {
    return hotspotActive
        ? WiFi.softAPIP().toString()
        : "";
}

int getHotspotClientCount() {
    return hotspotActive
        ? WiFi.softAPgetStationNum()
        : 0;
}

bool setHotspotConfig(
    const char* ssid,
    const char* password
) {
    if (
        ssid == nullptr ||
        password == nullptr ||
        strlen(ssid) == 0 ||
        strlen(password) < 8
    ) {
        return false;
    }

    hotspotName = ssid;
    hotspotPassword = password;

    if (prefsReady) {
        prefs.putString("ap_name", ssid);
        prefs.putString("ap_pass", password);
    }

    if (hotspotActive) {
        return startAPInternal(ssid, password);
    }

    return true;
}

String getHotspotSSID() {
    return hotspotName;
}

// ============================================================
// REPEATER
// ============================================================

bool startRepeater(
    const char* upstreamSSID,
    const char* upstreamPassword,
    const char* hotspotSSID,
    const char* hotspotPassword
) {
    if (
        !enabled ||
        upstreamSSID == nullptr ||
        hotspotSSID == nullptr ||
        hotspotPassword == nullptr ||
        strlen(upstreamSSID) == 0 ||
        strlen(hotspotSSID) == 0 ||
        strlen(hotspotPassword) < 8
    ) {
        return false;
    }

    disableSharing();

    upstreamName = upstreamSSID;
    upstreamPassword =
        upstreamPassword != nullptr
        ? upstreamPassword
        : "";

    if (!startAPInternal(hotspotSSID, hotspotPassword)) {
        return false;
    }

    WiFi.begin(
        upstreamName.c_str(),
        upstreamPassword.c_str()
    );

    connecting = true;
    connectStarted = millis();

    repeaterActive = true;

    Serial.println("[WiFi] Repeater started.");

    return true;
}

void stopRepeater() {
    disableSharing();

    if (hotspotActive) {
        WiFi.softAPdisconnect(true);
    }

    hotspotActive = false;
    repeaterActive = false;
    connecting = false;

    WiFi.disconnect();
    WiFi.mode(WIFI_STA);

    Serial.println("[WiFi] Repeater stopped.");
}

bool isRepeaterEnabled() {
    return repeaterActive;
}

bool isRepeaterConnected() {
    return repeaterActive && WiFi.status() == WL_CONNECTED;
}

bool isInternetSharingActive() {
    return sharingActive;
}

// ============================================================
// CONNECTED CLIENTS
// ============================================================

int getClientCount() {
    if (!hotspotActive) return 0;

    wifi_sta_list_t stationList = {};

    esp_err_t result = esp_wifi_ap_get_sta_list(
        &stationList
    );

    if (result != ESP_OK) return 0;

    return stationList.num;
}

bool getClientInfo(
    int index,
    ClientInfo& info
) {
    if (!hotspotActive || index < 0) return false;

    wifi_sta_list_t stationList = {};

    if (
        esp_wifi_ap_get_sta_list(&stationList) != ESP_OK
    ) {
        return false;
    }

    if (index >= stationList.num) return false;

    memcpy(
        info.mac,
        stationList.sta[index].mac,
        6
    );

    info.rssi = stationList.sta[index].rssi;
    info.aid = stationList.sta[index].aid;

    return true;
}

// ============================================================
// UPDATE
// ============================================================

void update() {
    if (!enabled) return;

    unsigned long now = millis();

    if (connecting) {
        if (WiFi.status() == WL_CONNECTED) {
            connecting = false;

            Serial.println("[WiFi] Connected.");
            Serial.println(WiFi.localIP());

            for (int i = 0; i < savedCount; i++) {
                if (saved[i].ssid == WiFi.SSID()) {
                    if (prefsReady) {
                        prefs.putInt("last", i);
                    }
                    break;
                }
            }
        } else if (
            now - connectStarted >= CONNECT_TIMEOUT
        ) {
            connecting = false;
            Serial.println("[WiFi] Connection timeout.");
        }
    }

    if (now - lastStatusCheck >= 3000) {
        lastStatusCheck = now;

        if (repeaterActive && hotspotActive) {
            if (WiFi.status() == WL_CONNECTED) {
                if (!sharingActive) {
                    enableSharing();
                }
            } else {
                if (sharingActive) {
                    disableSharing();
                }
            }
        }
    }
}

}
