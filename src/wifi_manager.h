
#pragma once

#include <Arduino.h>

namespace WiFiManagerPico {

  void begin();
  void update();

  // Wi-Fi scanning
  int scan();
  int getNetworkCount();
  String getNetworkSSID(int index);
  int getNetworkRSSI(int index);
  bool isNetworkSecure(int index);

  // Wi-Fi connection
  bool connect(const char* ssid, const char* password);
  void disconnect();

  bool isConnected();
  String getSSID();
  String getIP();

  // Hotspot
  bool startHotspot(
    const char* ssid,
    const char* password
  );

  void stopHotspot();
  bool isHotspotActive();

}
