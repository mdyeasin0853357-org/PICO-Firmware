
#include "pico_ui.h"
#include <Arduino.h>
#include <Arduino_GFX_Library.h>

#define GFX_BL 1

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    45, 47, 21, 48, 40, 39
);

Arduino_GFX *panel = new Arduino_AXS15231B(
    bus,
    GFX_NOT_DEFINED,
    0,
    false,
    320,
    480
);

Arduino_Canvas *gfx = new Arduino_Canvas(
    320, 480, panel, 0, 0, 0
);

namespace {
  PicoUI::Mode currentMode = PicoUI::Mode::OWNER;
}

namespace PicoUI {

  void begin() {
    Serial.println("[UI] Initializing display...");

    pinMode(GFX_BL, OUTPUT);
    digitalWrite(GFX_BL, HIGH);

    if (!gfx->begin()) {
      Serial.println("[UI] Display initialization FAILED");
      return;
    }

    gfx->fillScreen(0x0000);

    gfx->setTextColor(0xFFFF);
    gfx->setTextSize(3);
    gfx->setCursor(55, 170);
    gfx->println("PICO");

    gfx->setTextSize(2);
    gfx->setCursor(55, 220);
    gfx->println("Display Ready!");

    gfx->flush();

    Serial.println("[UI] Display initialized successfully.");
  }

  void update() {
  }

  void setMode(Mode mode) {
    currentMode = mode;
  }

  Mode getMode() {
    return currentMode;
  }

}
