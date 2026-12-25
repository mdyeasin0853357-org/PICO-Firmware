
#include <Arduino.h>
#include "board_config.h"
#include "pico_ui.h"
#include "wifi_manager.h"
#include "storage_manager.h"

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println("PICO Starting...");

  PicoUI::begin();
  WiFiManagerPico::begin();
  PicoStorage::begin();

  Serial.println("PICO Initialization complete.");
}

void loop() {
  PicoUI::update();
  WiFiManagerPico::update();
  PicoStorage::update();

  delay(10);
}
