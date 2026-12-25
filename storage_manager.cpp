#include "storage_manager.h"
#include <Arduino.h>
#include "board_config.h"

namespace {
  bool ready = false;
}

namespace StorageManagerPico {
  void begin() {
    // SD.begin() intentionally disabled until the exact board SD interface
    // and pin mapping are verified from the vendor example/schematic.
    ready = false;
    Serial.println("[Storage] SD initialization pending verified board pin map.");
  }

  void update() {}
  bool isReady() { return ready; }
}
