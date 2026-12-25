#include "pico_ui.h"
#include <Arduino.h>

namespace {
  PicoUI::Mode currentMode = PicoUI::Mode::OWNER;
}

namespace PicoUI {
  void begin() {
    Serial.println("[UI] PICO UI scaffold initialized");
    Serial.println("[UI] Planned: glass home, PICO Core, clock, greeting");
    Serial.println("[UI] Owner: AI Assistant / Browser / 3D Models / Games");
    Serial.println("[UI] Public: YouTube / Google / My Files");
    Serial.println("[UI] Display drawing waits for verified AXS15231B + touch driver.");
  }

  void update() {
    // LVGL/display task will be added after exact display library configuration.
  }

  void setMode(Mode mode) { currentMode = mode; }
  Mode getMode() { return currentMode; }
}
