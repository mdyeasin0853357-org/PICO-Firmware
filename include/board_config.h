#pragma once
#include <Arduino.h>

// GUITION JC3248W535C_I_Y — values below are a starting record only.
// Verify every pin against the exact board revision's official schematic
// or vendor example before enabling hardware drivers.

namespace PicoBoard {
  constexpr uint16_t SCREEN_WIDTH  = 320;
  constexpr uint16_t SCREEN_HEIGHT = 480;

  // Display controller is reported as AXS15231B for this board family.
  // Driver initialization intentionally left disabled until the matching
  // vendor example/library API is confirmed.
  constexpr bool DISPLAY_DRIVER_CONFIGURED = false;

  // Candidate pin mapping from board-family references; NOT yet verified
  // against this exact revision. Do not wire peripherals based on this list.
  constexpr int PIN_BACKLIGHT = -1;
  constexpr int PIN_TOUCH_SDA = -1;
  constexpr int PIN_TOUCH_SCL = -1;
  constexpr int PIN_TOUCH_INT = -1;

  constexpr int PIN_SD_CS   = -1;
  constexpr int PIN_SD_MOSI = -1;
  constexpr int PIN_SD_MISO = -1;
  constexpr int PIN_SD_SCK  = -1;

  constexpr size_t PSRAM_EXPECTED_BYTES = 8 * 1024 * 1024;
  constexpr size_t FLASH_EXPECTED_BYTES = 16 * 1024 * 1024;
}
