
#pragma once

#include <Arduino.h>

namespace WiFiManagerPico {

  void begin();
  void update();

  void scan();

  bool connect(const char* ssid, const char* password);
  void disconnect();

  bool isConnected();
  String getSSID();
  String getIP();

  bool startHotspot(
    const char* ssid,
    const char* password
  );

  void stopHotspot();
  bool isHotspotActive();

}
