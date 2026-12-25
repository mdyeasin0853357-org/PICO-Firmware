#include <Arduino.h>
#include "board_config.h"
#include "pico_ui.h"
#include "wifi_manager.h"
#include "storage_manager.h"

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println();
  Serial.println("[PICO] YEASIN AI POCKET starting");
  Serial.printf("[PICO] Target: JC3248W535C_I_Y scaffold, %ux%u\n",
                PicoBoard::SCREEN_WIDTH, PicoBoard::SCREEN_HEIGHT);

  PicoUI::begin();
  WiFiManagerPico::begin();
  StorageManagerPico::begin();

  Serial.println("[PICO] Scaffold ready. Display driver is not enabled yet.");
}

void loop() {
  PicoUI::update();
  WiFiManagerPico::update();
  StorageManagerPico::update();
  delay(10);
}
