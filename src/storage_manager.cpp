#include "storage_manager.h"
#include <Arduino.h>

namespace PicoStorage {
  void begin() {
    Serial.println("[Storage] Manager initialized.");
    Serial.println("[Storage] SD card setup is pending verified board pin mapping.");
  }

  void update() {
    // SD card management will be added later.
  }
}
