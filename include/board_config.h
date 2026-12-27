#pragma once
#include <Arduino.h>

namespace PicoBoard {

  constexpr uint16_t SCREEN_WIDTH  = 320;
  constexpr uint16_t SCREEN_HEIGHT = 480;

  constexpr bool DISPLAY_DRIVER_CONFIGURED = true;

  // Display
  constexpr int PIN_BACKLIGHT = 1;
  constexpr int PIN_LCD_CS    = 45;
  constexpr int PIN_LCD_SCK   = 47;
  constexpr int PIN_LCD_D0    = 21;
  constexpr int PIN_LCD_D1    = 48;
  constexpr int PIN_LCD_D2    = 40;
  constexpr int PIN_LCD_D3    = 39;

  // Touch
  constexpr int PIN_TOUCH_SDA = 4;
  constexpr int PIN_TOUCH_SCL = 8;
  constexpr int PIN_TOUCH_INT = 3;

  // microSD — SPI
  constexpr int PIN_SD_CS   = 10;
  constexpr int PIN_SD_MOSI = 11;
  constexpr int PIN_SD_MISO = 13;
  constexpr int PIN_SD_SCK  = 12;

  constexpr size_t PSRAM_EXPECTED_BYTES = 8 * 1024 * 1024;
  constexpr size_t FLASH_EXPECTED_BYTES = 16 * 1024 * 1024;

}
