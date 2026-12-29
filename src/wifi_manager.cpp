
#include "wifi_manager.h"

#include <Arduino.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp_wifi.h>
#include <esp_netif.h>
#include <cstring>
#include <cstdio>

namespace WiFiManagerPico {

static Preferences prefs;

static bool wifiEnabled = true;
static bool hotspotActive = false;
static bool repeaterEnabled = false;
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

static esp_netif_t* getAPNetif() {
    return esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
}

static esp_netif_t* getSTANetif() {
    return esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
}

static void configureAPDNS() {
    esp_netif_t* ap = getAPNetif();
    esp_netif_t* sta = getSTANetif();

    if (ap == nullptr || sta == nullptr) {
        return;
    }

    esp_netif_dns_info_t dnsInfo = {};

    if (esp_netif_get_dns_info(
            sta,
            ESP_NETIF_DNS_MAIN,
            &dnsInfo
        ) == ESP_OK) {

        esp_netif_set_dns_info(
            ap,
            ESP_NETIF_DNS_MAIN,
            &dnsInfo
        );
    }
}

static void disableNAT() {
    if (!natEnabled) {
        return;
    }

    esp_netif_t* ap = getAPNetif();

    if (ap != nullptr) {
        esp_err_t result = esp_netif_napt_disable(ap);

        if (result != ESP_OK) {
            Serial.printf(
                "[PICO WiFi] NAT disable error: %s\n",
                esp_err_to_name(result)
            );
        }
    }

    natEnabled = false;

    Serial.println("[PICO WiFi] NAT disabled.");
}

static bool enableNAT() {
    if (natEnabled) {
        return true;
    }

    if (!repeaterEnabled ||
        !hotspotActive ||
        WiFi.status() != WL_CONNECTED) {
        return false;
    }

    esp_netif_t* ap = getAPNetif();
    esp_netif_t* sta = getSTANetif();

    if (ap == nullptr || sta == nullptr) {
        Serial.println(
            "[PICO WiFi] AP/STA network interface unavailable."
        );
        return false;
    }

    // Use upstream STA as the default route.
    esp_err_t routeResult = esp_netif_set_default_netif(sta);

    if (routeResult != ESP_OK) {
        Serial.printf(
            "[PICO WiFi] Default route error: %s\n",
            esp_err_to_name(routeResult)
        );
        return false;
    }

    configureAPDNS();

    // Enable NAPT on the PICO AP interface.
    esp_err_t result = esp_netif_napt_enable(ap);

    if (result != ESP_OK) {
        Serial.printf(
            "[PICO WiFi] NAPT enable failed: %s\n",
            esp_err_to_name(result)
        );

        natEnabled = false;
        return false;
    }

    natEnabled = true;

    Serial.println("[PICO WiFi] NAPT enabled on AP.");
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


// --------------------------------------------------
// INITIALIZATION
// --------------------------------------------------

void begin() {
    Serial.println("[PICO WiFi] Starting...");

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

    Serial.println("[PICO WiFi] Ready.");
}

void update() {
    if (!wifiEnabled || !repeaterEnabled) {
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
                "[PICO WiFi] Reconnecting upstream..."
            );

            WiFi.reconnect();
        }
    }
}


// --------------------------------------------------
// WIFI ENABLE / DISABLE
// --------------------------------------------------

void setEnabled(bool enabled) {
    if (wifiEnabled == enabled) {
        return;
    }

    wifiEnabled = enabled;

    if (!enabled) {
        stopRepeater();
        stopHotspot();

        WiFi.disconnect(true, false);
        WiFi.mode(WIFI_OFF);

        Serial.println("[PICO WiFi] Disabled.");
    } else {
        WiFi.mode(WIFI_STA);
        WiFi.setAutoReconnect(true);

        Serial.println("[PICO WiFi] Enabled.");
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

    Serial.println("[PICO WiFi] Scanning...");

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
    if (!wifiEnabled || ssid == nullptr || ssid[0] == '\0') {
        return false;
    }

    if (hotspotActive || repeaterEnabled) {
        WiFi.mode(WIFI_AP_STA);
    } else {
        WiFi.mode(WIFI_STA);
    }

    Serial.printf(
        "[PICO WiFi] Connecting to %s\n",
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
    return WiFi.status() == WL_IDLE_STATUS;
}

String getSSID() {
    return isConnected() ? WiFi.SSID() : "";
}

String getIP() {
    return isConnected()
        ? WiFi.localIP().toString()
        : "0.0.0.0";
}

int getRSSI() {
    return isConnected() ? WiFi.RSSI() : -100;
}


// --------------------------------------------------
// SAVED NETWORKS
// --------------------------------------------------

bool saveNetwork(
    const char* ssid,
    const char* password
) {
    if (ssid == nullptr || ssid[0] == '\0') {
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

        index = count++;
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

    return true;
}

bool removeSavedNetwork(const char* ssid) {
    if (ssid == nullptr || ssid[0] == '\0') {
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
}


// --------------------------------------------------
// HOTSPOT
// --------------------------------------------------

bool startHotspot(
    const char* ssid,
    const char* password
) {
    if (!wifiEnabled || ssid == nullptr || ssid[0] == '\0') {
        return false;
    }

    if (password && password[0] && strlen(password) < 8) {
        return false;
    }

    if (repeaterEnabled) {
        stopRepeater();
    }

    WiFi.mode(WIFI_AP_STA);

    if (!WiFi.softAPConfig(
        AP_IP,
        AP_GATEWAY,
        AP_SUBNET
    )) {
        Serial.println("[PICO WiFi] AP IP config failed.");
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
        Serial.println("[PICO WiFi] Hotspot failed.");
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
    if (repeaterEnabled) {
        stopRepeater();
        return;
    }

    disableNAT();

    if (hotspotActive) {
        WiFi.softAPdisconnect(false);
        hotspotActive = false;
    }

    WiFi.mode(WIFI_STA);

    Serial.println("[PICO WiFi] Hotspot stopped.");
}

bool isHotspotActive() {
    return hotspotActive;
}

bool setHotspotConfig(
    const char* ssid,
    const char* password
) {
    if (ssid == nullptr || ssid[0] == '\0') {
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
        if (repeaterEnabled) {
            return startRepeater(
                repeaterSSID.c_str(),
                repeaterPassword.c_str(),
                hotspotSSID.c_str(),
                hotspotPassword.c_str()
            );
        }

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
    return hotspotActive
        ? WiFi.softAPIP().toString()
        : "0.0.0.0";
}

int getHotspotClientCount() {
    return hotspotActive
        ? WiFi.softAPgetStationNum()
        : 0;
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
        upstreamSSID == nullptr ||
        upstreamSSID[0] == '\0' ||
        newHotspotSSID == nullptr ||
        newHotspotSSID[0] == '\0') {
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
        Serial.println("[PICO WiFi] Repeater AP IP failed.");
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
        Serial.println("[PICO WiFi] Repeater AP failed.");
        return false;
    }

    hotspotActive = true;
    repeaterEnabled = true;
    natEnabled = false;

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

    if (!repeaterEnabled) {
        return;
    }

    WiFi.softAPdisconnect(false);
    WiFi.disconnect(false, false);

    repeaterEnabled = false;
    hotspotActive = false;

    WiFi.mode(WIFI_STA);
    WiFi.setSleep(true);

    Serial.println("[PICO WiFi] Repeater stopped.");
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

    wifi_sta_list_t stationList = {};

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

    wifi_sta_list_t stationList = {};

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
