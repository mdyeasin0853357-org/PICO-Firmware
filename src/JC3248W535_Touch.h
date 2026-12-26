
#pragma once

#include <Arduino.h>
#include <Wire.h>

struct TouchPoint {
  uint16_t x;
  uint16_t y;
  bool touched;
};

class JC3248W535_Touch {
public:
  bool begin();
  bool read(TouchPoint &point);
};
