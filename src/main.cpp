#include "wifi_manager.h"
#include <Arduino.h>
#include <WiFi.h>

namespace WiFiManagerPico {

  void begin() {
    WiFi.mode(WIFI_STA);
    Serial.println("[WiFi] Manager initialized; not connecting automatically.");
  }

  void scan() {
    Serial.println("[WiFi] Scanning...");
    int count = WiFi.scanNetworks();

    Serial.printf("[WiFi] Found %d network(s)\n", count);

    for (int i = 0; i < count; ++i) {
      Serial.printf("  %d: %s (%d dBm)\n",
                    i + 1, WiFi.SSID(i).c_str(), WiFi.RSSI(i));
    }

    WiFi.scanDelete();
  }

  void update() {
    // Future Wi-Fi tasks will be added here.
  }

}
