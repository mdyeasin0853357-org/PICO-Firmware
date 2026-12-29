
#include <Arduino.h>

#include "board_config.h"
#include "pico_ui.h"
#include "wifi_manager.h"
#include "storage_manager.h"

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("================================");
  Serial.println("       PICO INITIALIZING");
  Serial.println("================================");

  // 1. Initialize SD storage
  PicoStorage::begin();

  // 2. Initialize Wi-Fi
  WiFiManagerPico::begin();

  // 3. Initialize user interface
  PicoUI::begin();

  Serial.println("[PICO] Initialization complete.");
}

void loop() {
    PicoStorage::update();
    WiFiManagerPico::update();
    PicoUI::update();

    delay(5);
}
