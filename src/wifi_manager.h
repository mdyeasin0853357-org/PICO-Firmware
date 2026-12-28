#pragma once

#include <Arduino.h>

namespace WiFiManagerPico {

  void begin();
  void update();

  // Wi-Fi power
  void setEnabled(bool enabled);
  bool isEnabled();

  // Scanning
  int scan();
  int getNetworkCount();
  String getNetworkSSID(int index);
  int getNetworkRSSI(int index);
  bool isNetworkSecure(int index);

  // Connection
  bool connect(const char* ssid, const char* password);
  void disconnect();

  bool isConnected();
  bool isConnecting();
  String getSSID();
  String getIP();
  int getRSSI();

  // Hotspot
  bool startHotspot(
    const char* ssid,
    const char* password
  );

  void stopHotspot();
  bool isHotspotActive();

  // Saved Wi-Fi networks
  bool saveNetwork(const char* ssid, const char* password);
  bool removeSavedNetwork(const char* ssid);
  int getSavedNetworkCount();
  String getSavedNetworkSSID(int index);
  bool connectSavedNetwork(int index);
  void clearSavedNetworks();

  // Hotspot information
  int getHotspotClientCount();
  String getHotspotIP();

}
