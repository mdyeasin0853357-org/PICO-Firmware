#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace WiFiManagerPico {

struct ClientInfo {
    uint8_t mac[6];
    int8_t rssi;
};

struct NetworkInfo {
    String ssid;
    int32_t rssi;
    bool secure;
};

void begin();
void update();

void setEnabled(bool enabled);
bool isEnabled();

int scan();
int getNetworkCount();
String getNetworkSSID(int index);
int getNetworkRSSI(int index);
bool isNetworkSecure(int index);

bool connect(const char* ssid, const char* password);
void disconnect();

bool isConnected();
bool isConnecting();

String getSSID();
String getIP();
int getRSSI();

bool saveNetwork(const char* ssid, const char* password);
bool removeSavedNetwork(const char* ssid);

int getSavedNetworkCount();
String getSavedNetworkSSID(int index);

bool connectSavedNetwork(int index);
void clearSavedNetworks();

bool startHotspot(
    const char* ssid,
    const char* password
);

void stopHotspot();
bool isHotspotActive();

bool setHotspotConfig(
    const char* ssid,
    const char* password
);

String getHotspotSSID();
String getHotspotIP();

int getHotspotClientCount();

bool startRepeater(
    const char* upstreamSSID,
    const char* upstreamPassword,
    const char* hotspotSSID,
    const char* hotspotPassword
);

void stopRepeater();

bool isRepeaterEnabled();
bool isRepeaterConnected();
bool isInternetSharingActive();

int getClientCount();

bool getClientInfo(
    int index,
    ClientInfo& info
);

}
