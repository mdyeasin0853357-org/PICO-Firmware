#pragma once
#include <Arduino.h>

namespace PicoBoard {

  constexpr uint16_t SCREEN_WIDTH  = 320;
  constexpr uint16_t SCREEN_HEIGHT = 480;

  constexpr bool DISPLAY_DRIVER_CONFIGURED = false;

  constexpr int PIN_BACKLIGHT = -1;
  constexpr int PIN_TOUCH_SDA = -1;
  constexpr int PIN_TOUCH_SCL = -1;
  constexpr int PIN_TOUCH_INT = -1;

  // microSD SPI
  constexpr int PIN_SD_CS   = 10;
  constexpr int PIN_SD_MOSI = 11;
  constexpr int PIN_SD_MISO = 13;
  constexpr int PIN_SD_SCK  = 12;

  constexpr size_t PSRAM_EXPECTED_BYTES = 8 * 1024 * 1024;
  constexpr size_t FLASH_EXPECTED_BYTES = 16 * 1024 * 1024;
}
