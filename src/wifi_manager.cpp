#include "wifi_manager.h"

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <cstring>
#include <cstdio>

#include "lwip/lwip_napt.h"
#include "lwip/app/dhcpserver.h"
#include "lwip/err.h"

namespace WiFiManagerPico {

static Preferences prefs;

static bool wifiEnabled = true;
static bool hotspotActive = false;
static bool repeaterEnabled = false;
static bool natInitialized = false;
static bool natEnabled = false;

static String hotspotSSID = "PICO-Hotspot";
static String hotspotPassword = "PICO12345";

static String repeaterSSID;
static String repeaterPassword;

static int networkCount = 0;
static uint32_t lastReconnectAttempt = 0;

static const uint8_t MAX_SAVED_NETWORKS = 8;
static const uint8_t MAX_AP_CLIENTS = 10;

static const IPAddress AP_IP(192, 168, 4, 1);
static const IPAddress AP_GATEWAY(192, 168, 4, 1);
static const IPAddress AP_SUBNET(255, 255, 255, 0);


// --------------------------------------------------
// INTERNAL HELPERS
// --------------------------------------------------

static void disableNAT() {
    if (natEnabled) {
        ip_napt_enable_no(1, 0);
        natEnabled = false;
        Serial.println("[PICO WiFi] NAT disabled.");
    }
}


static bool initializeNAT() {
    if (natInitialized) {
        return true;
    }

    err_t result = ip_napt_init(IP_NAPT_MAX, IP_PORTMAP_MAX);

    if (result != ERR_OK) {
        Serial.printf(
            "[PICO WiFi] NAPT initialization failed: %d\n",
            (int)result
        );

        return false;
    }

    natInitialized = true;

    Serial.println("[PICO WiFi] NAPT initialized.");

    return true;
}


static bool enableNAT() {
    if (natEnabled) {
        return true;
    }

    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }

    if (!hotspotActive) {
        return false;
    }

    if (!initializeNAT()) {
        return false;
    }

    IPAddress upstreamDNS = WiFi.dnsIP();

    if (upstreamDNS != IPAddress(0, 0, 0, 0)) {
        dhcps_set_DNS(upstreamDNS);
    }

    err_t result = ip_napt_enable_no(1, 1);

    if (result != ERR_OK) {
        Serial.printf(
            "[PICO WiFi] NAPT enable failed: %d\n",
            (int)result
        );

        natEnabled = false;
        return false;
    }

    natEnabled = true;

    Serial.println("[PICO WiFi] NAT internet sharing enabled.");

    return true;
}


static void makeSavedKey(
    uint8_t index,
    char* key,
    size_t keySize
) {
    snprintf(
        key,
        keySize,
        "ssid%u",
        (unsigned int)index
    );
}


static void makePasswordKey(
    uint8_t index,
    char* key,
    size_t keySize
) {
    snprintf(
        key,
        keySize,
        "pass%u",
        (unsigned int)index
    );
}


static int findSavedNetwork(const char* ssid) {
    if (!ssid || !ssid[0]) {
        return -1;
    }

    prefs.begin("pico_wifi", true);

    uint8_t count = prefs.getUChar("count", 0);

    for (uint8_t i = 0; i < count; i++) {
        char key[12];
        makeSavedKey(i, key, sizeof(key));

        String savedSSID = prefs.getString(key, "");

        if (savedSSID == ssid) {
            prefs.end();
            return i;
        }
    }

    prefs.end();

    return -1;
}


// --------------------------------------------------
// INITIALIZATION
// --------------------------------------------------

void begin() {
    Serial.println("[PICO WiFi] Starting WiFi manager...");

    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);

    WiFi.mode(WIFI_STA);

    wifiEnabled = true;

    prefs.begin("pico_wifi", true);

    hotspotSSID = prefs.getString(
        "ap_ssid",
        "PICO-Hotspot"
    );

    hotspotPassword = prefs.getString(
        "ap_pass",
        "PICO12345"
    );

    prefs.end();

    Serial.println("[PICO WiFi] WiFi manager ready.");
}


void update() {
    if (!wifiEnabled) {
        return;
    }

    if (!repeaterEnabled) {
        return;
    }

    if (WiFi.status() == WL_CONNECTED) {
        if (!natEnabled) {
            enableNAT();
        }
    } else {
        disableNAT();

        uint32_t now = millis();

        if (now - lastReconnectAttempt >= 15000) {
            lastReconnectAttempt = now;

            Serial.println(
                "[PICO WiFi] Reconnecting upstream network..."
            );

            WiFi.reconnect();
        }
    }
}


// --------------------------------------------------
// WIFI ENABLE / DISABLE
// --------------------------------------------------

void setEnabled(bool enabled) {
    wifiEnabled = enabled;

    if (!enabled) {
        stopRepeater();
        stopHotspot();

        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);

        Serial.println("[PICO WiFi] WiFi disabled.");
    } else {
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);

        Serial.println("[PICO WiFi] WiFi enabled.");
    }
}


bool isEnabled() {
    return wifiEnabled;
}


// --------------------------------------------------
// NETWORK SCANNING
// --------------------------------------------------

int scan() {
    if (!wifiEnabled) {
        return -1;
    }

    Serial.println("[PICO WiFi] Scanning networks...");

    int result = WiFi.scanNetworks(false, true);

    if (result < 0) {
        networkCount = 0;
        return result;
    }

    networkCount = result;

    Serial.printf(
        "[PICO WiFi] Found %d networks.\n",
        networkCount
    );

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
        return -100;
    }

    return WiFi.RSSI(index);
}


bool isNetworkSecure(int index) {
    if (index < 0 || index >= networkCount) {
        return false;
    }

    return WiFi.encryptionType(index) != WIFI_AUTH_OPEN;
}


// --------------------------------------------------
// NORMAL WIFI CONNECTION
// --------------------------------------------------

bool connect(
    const char* ssid,
    const char* password
) {
    if (!wifiEnabled || !ssid || !ssid[0]) {
        return false;
    }

    if (!repeaterEnabled) {
        WiFi.mode(
            hotspotActive ? WIFI_AP_STA : WIFI_STA
        );
    }

    Serial.printf(
        "[PICO WiFi] Connecting to: %s\n",
        ssid
    );

    WiFi.begin(
        ssid,
        password ? password : ""
    );

    return true;
}


void disconnect() {
    disableNAT();

    WiFi.disconnect(false, false);

    Serial.println("[PICO WiFi] Disconnected.");
}


bool isConnected() {
    return WiFi.status() == WL_CONNECTED;
}


bool isConnecting() {
    return WiFi.status() == WL_IDLE_STATUS ||
           WiFi.status() == WL_DISCONNECTED;
}


String getSSID() {
    if (!isConnected()) {
        return "";
    }

    return WiFi.SSID();
}


String getIP() {
    if (!isConnected()) {
        return "0.0.0.0";
    }

    return WiFi.localIP().toString();
}


int getRSSI() {
    if (!isConnected()) {
        return -100;
    }

    return WiFi.RSSI();
}


// --------------------------------------------------
// SAVED NETWORKS
// --------------------------------------------------

bool saveNetwork(
    const char* ssid,
    const char* password
) {
    if (!ssid || !ssid[0]) {
        return false;
    }

    prefs.begin("pico_wifi", false);

    uint8_t count = prefs.getUChar("count", 0);

    int existing = -1;

    for (uint8_t i = 0; i < count; i++) {
        char key[12];
        makeSavedKey(i, key, sizeof(key));

        if (prefs.getString(key, "") == ssid) {
            existing = i;
            break;
        }
    }

    uint8_t index;

    if (existing >= 0) {
        index = (uint8_t)existing;
    } else {
        if (count >= MAX_SAVED_NETWORKS) {
            prefs.end();
            return false;
        }

        index = count;
        count++;

        prefs.putUChar("count", count);
    }

    char ssidKey[12];
    char passKey[12];

    makeSavedKey(index, ssidKey, sizeof(ssidKey));
    makePasswordKey(index, passKey, sizeof(passKey));

    prefs.putString(ssidKey, ssid);
    prefs.putString(
        passKey,
        password ? password : ""
    );

    prefs.end();

    Serial.printf(
        "[PICO WiFi] Saved network: %s\n",
        ssid
    );

    return true;
}


bool removeSavedNetwork(const char* ssid) {
    if (!ssid || !ssid[0]) {
        return false;
    }

    prefs.begin("pico_wifi", false);

    uint8_t count = prefs.getUChar("count", 0);

    int found = -1;

    for (uint8_t i = 0; i < count; i++) {
        char key[12];
        makeSavedKey(i, key, sizeof(key));

        if (prefs.getString(key, "") == ssid) {
            found = i;
            break;
        }
    }

    if (found < 0) {
        prefs.end();
        return false;
    }

    for (uint8_t i = (uint8_t)found; i + 1 < count; i++) {
        char currentSSIDKey[12];
        char currentPassKey[12];

        char nextSSIDKey[12];
        char nextPassKey[12];

        makeSavedKey(i, currentSSIDKey, sizeof(currentSSIDKey));
        makePasswordKey(i, currentPassKey, sizeof(currentPassKey));

        makeSavedKey(i + 1, nextSSIDKey, sizeof(nextSSIDKey));
        makePasswordKey(i + 1, nextPassKey, sizeof(nextPassKey));

        prefs.putString(
            currentSSIDKey,
            prefs.getString(nextSSIDKey, "")
        );

        prefs.putString(
            currentPassKey,
            prefs.getString(nextPassKey, "")
        );
    }

    count--;

    char lastSSIDKey[12];
    char lastPassKey[12];

    makeSavedKey(count, lastSSIDKey, sizeof(lastSSIDKey));
    makePasswordKey(count, lastPassKey, sizeof(lastPassKey));

    prefs.remove(lastSSIDKey);
    prefs.remove(lastPassKey);

    prefs.putUChar("count", count);

    prefs.end();

    return true;
}


int getSavedNetworkCount() {
    prefs.begin("pico_wifi", true);

    int count = prefs.getUChar("count", 0);

    prefs.end();

    return count;
}


String getSavedNetworkSSID(int index) {
    if (index < 0 || index >= getSavedNetworkCount()) {
        return "";
    }

    prefs.begin("pico_wifi", true);

    char key[12];
    makeSavedKey(
        (uint8_t)index,
        key,
        sizeof(key)
    );

    String result = prefs.getString(key, "");

    prefs.end();

    return result;
}


bool connectSavedNetwork(int index) {
    if (index < 0 || index >= getSavedNetworkCount()) {
        return false;
    }

    prefs.begin("pico_wifi", true);

    char ssidKey[12];
    char passKey[12];

    makeSavedKey(
        (uint8_t)index,
        ssidKey,
        sizeof(ssidKey)
    );

    makePasswordKey(
        (uint8_t)index,
        passKey,
        sizeof(passKey)
    );

    String ssid = prefs.getString(ssidKey, "");
    String password = prefs.getString(passKey, "");

    prefs.end();

    if (ssid.isEmpty()) {
        return false;
    }

    return connect(
        ssid.c_str(),
        password.c_str()
    );
}


void clearSavedNetworks() {
    prefs.begin("pico_wifi", false);

    for (uint8_t i = 0; i < MAX_SAVED_NETWORKS; i++) {
        char ssidKey[12];
        char passKey[12];

        makeSavedKey(i, ssidKey, sizeof(ssidKey));
        makePasswordKey(i, passKey, sizeof(passKey));

        prefs.remove(ssidKey);
        prefs.remove(passKey);
    }

    prefs.putUChar("count", 0);

    prefs.end();

    Serial.println("[PICO WiFi] Saved networks cleared.");
}


// --------------------------------------------------
// HOTSPOT
// --------------------------------------------------

bool startHotspot(
    const char* ssid,
    const char* password
) {
    if (!wifiEnabled || !ssid || !ssid[0]) {
        return false;
    }

    if (password && password[0] && strlen(password) < 8) {
        return false;
    }

    if (repeaterEnabled) {
        stopRepeater();
    }

    WiFi.mode(
        WiFi.status() == WL_CONNECTED
            ? WIFI_AP_STA
            : WIFI_AP
    );

    if (!WiFi.softAPConfig(
        AP_IP,
        AP_GATEWAY,
        AP_SUBNET
    )) {
        Serial.println("[PICO WiFi] Hotspot IP setup failed.");
        return false;
    }

    bool result = WiFi.softAP(
        ssid,
        (password && password[0]) ? password : nullptr,
        1,
        0,
        4
    );

    if (!result) {
        Serial.println("[PICO WiFi] Hotspot start failed.");
        return false;
    }

    hotspotSSID = ssid;
    hotspotPassword = password ? password : "";

    hotspotActive = true;

    prefs.begin("pico_wifi", false);

    prefs.putString("ap_ssid", hotspotSSID);
    prefs.putString("ap_pass", hotspotPassword);

    prefs.end();

    Serial.println("[PICO WiFi] Hotspot started.");

    return true;
}


void stopHotspot() {
    disableNAT();

    WiFi.softAPdisconnect(false);

    hotspotActive = false;

    if (WiFi.status() == WL_CONNECTED) {
        WiFi.mode(WIFI_STA);
    } else {
        WiFi.mode(WIFI_STA);
    }

    Serial.println("[PICO WiFi] Hotspot stopped.");
}


bool isHotspotActive() {
    return hotspotActive;
}


bool setHotspotConfig(
    const char* ssid,
    const char* password
) {
    if (!ssid || !ssid[0]) {
        return false;
    }

    if (password && password[0] && strlen(password) < 8) {
        return false;
    }

    hotspotSSID = ssid;
    hotspotPassword = password ? password : "";

    prefs.begin("pico_wifi", false);

    prefs.putString("ap_ssid", hotspotSSID);
    prefs.putString("ap_pass", hotspotPassword);

    prefs.end();

    if (hotspotActive) {
        return startHotspot(
            hotspotSSID.c_str(),
            hotspotPassword.c_str()
        );
    }

    return true;
}


String getHotspotSSID() {
    return hotspotSSID;
}


String getHotspotIP() {
    if (!hotspotActive) {
        return "0.0.0.0";
    }

    return WiFi.softAPIP().toString();
}


int getHotspotClientCount() {
    if (!hotspotActive) {
        return 0;
    }

    return WiFi.softAPgetStationNum();
}


// --------------------------------------------------
// REPEATER / AP + STA
// --------------------------------------------------

bool startRepeater(
    const char* upstreamSSID,
    const char* upstreamPassword,
    const char* newHotspotSSID,
    const char* newHotspotPassword
) {
    if (!wifiEnabled ||
        !upstreamSSID ||
        !upstreamSSID[0] ||
        !newHotspotSSID ||
        !newHotspotSSID[0]) {
        return false;
    }

    if (newHotspotPassword &&
        newHotspotPassword[0] &&
        strlen(newHotspotPassword) < 8) {
        return false;
    }

    stopRepeater();

    repeaterSSID = upstreamSSID;
    repeaterPassword = upstreamPassword
        ? upstreamPassword
        : "";

    hotspotSSID = newHotspotSSID;
    hotspotPassword = newHotspotPassword
        ? newHotspotPassword
        : "";

    WiFi.mode(WIFI_AP_STA);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);

    if (!WiFi.softAPConfig(
        AP_IP,
        AP_GATEWAY,
        AP_SUBNET
    )) {
        Serial.println(
            "[PICO WiFi] Repeater AP IP setup failed."
        );

        return false;
    }

    bool apResult = WiFi.softAP(
        hotspotSSID.c_str(),
        hotspotPassword.length() >= 8
            ? hotspotPassword.c_str()
            : nullptr,
        1,
        0,
        4
    );

    if (!apResult) {
        Serial.println(
            "[PICO WiFi] Repeater hotspot failed."
        );

        return false;
    }

    hotspotActive = true;
    repeaterEnabled = true;

    WiFi.begin(
        repeaterSSID.c_str(),
        repeaterPassword.c_str()
    );

    lastReconnectAttempt = millis();

    Serial.println("[PICO WiFi] Repeater starting...");
    Serial.printf(
        "[PICO WiFi] Upstream: %s\n",
        repeaterSSID.c_str()
    );

    return true;
}


void stopRepeater() {
    disableNAT();

    if (repeaterEnabled) {
        WiFi.softAPdisconnect(false);

        repeaterEnabled = false;
        hotspotActive = false;

        WiFi.mode(WIFI_STA);

        Serial.println("[PICO WiFi] Repeater stopped.");
    }
}


bool isRepeaterEnabled() {
    return repeaterEnabled;
}


bool isRepeaterConnected() {
    return repeaterEnabled &&
           WiFi.status() == WL_CONNECTED;
}


bool isInternetSharingActive() {
    return repeaterEnabled &&
           hotspotActive &&
           natEnabled &&
           WiFi.status() == WL_CONNECTED;
}


// --------------------------------------------------
// CONNECTED CLIENT INFORMATION
// --------------------------------------------------

int getClientCount() {
    if (!hotspotActive) {
        return 0;
    }

    wifi_sta_list_t stationList;

    memset(&stationList, 0, sizeof(stationList));

    if (esp_wifi_ap_get_sta_list(&stationList) != ESP_OK) {
        return 0;
    }

    return stationList.num;
}


bool getClientInfo(
    int index,
    ClientInfo& info
) {
    if (!hotspotActive || index < 0) {
        return false;
    }

    wifi_sta_list_t stationList;

    memset(&stationList, 0, sizeof(stationList));

    if (esp_wifi_ap_get_sta_list(&stationList) != ESP_OK) {
        return false;
    }

    if (index >= stationList.num ||
        index >= MAX_AP_CLIENTS) {
        return false;
    }

    memcpy(
        info.mac,
        stationList.sta[index].mac,
        sizeof(info.mac)
    );

    info.rssi = stationList.sta[index].rssi;

    return true;
}

} // namespace WiFiManagerPico
