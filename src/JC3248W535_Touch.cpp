
#include "JC3248W535_Touch.h"

const uint8_t JC3248W535_Touch::AXS_READ_TOUCHPAD[8] = {
  0xB5, 0xAB, 0xA5, 0x5A,
  0x00, 0x00, 0x00, 0x08
};

bool JC3248W535_Touch::begin() {
  Wire.begin(JC3248_TOUCH_SDA, JC3248_TOUCH_SCL);
  Wire.setClock(400000);

  pinMode(JC3248_TOUCH_INT, INPUT);

  Wire.beginTransmission(JC3248_TOUCH_ADDR);
  return Wire.endTransmission() == 0;
}

bool JC3248W535_Touch::read(TouchPoint &point) {
  uint8_t data[8] = {0};

  Wire.beginTransmission(JC3248_TOUCH_ADDR);
  Wire.write(AXS_READ_TOUCHPAD, 8);

  if (Wire.endTransmission() != 0) {
    point.touched = false;
    return false;
  }

  delayMicroseconds(50);

  if (Wire.requestFrom(JC3248_TOUCH_ADDR, (uint8_t)8) != 8) {
    point.touched = false;
    return false;
  }

  for (int i = 0; i < 8; i++) {
    data[i] = Wire.read();
  }

  if (data[0] != 0 || data[1] == 0) {
    point.touched = false;
    return false;
  }

  uint16_t x = ((data[2] & 0x0F) << 8) | data[3];
  uint16_t y = ((data[4] & 0x0F) << 8) | data[5];

  switch (currentRotation) {
    case 1:
      point.x = y;
      point.y = 320 - x;
      break;

    case 2:
      point.x = 320 - x;
      point.y = 480 - y;
      break;

    case 3:
      point.x = 480 - y;
      point.y = x;
      break;

    default:
      point.x = x;
      point.y = y;
      break;
  }

  if (point.x >= logicalWidth) {
    point.x = logicalWidth - 1;
  }

  if (point.y >= logicalHeight) {
    point.y = logicalHeight - 1;
  }

  point.touched = true;
  return true;
}

void JC3248W535_Touch::setRotation(
    uint8_t rotation,
    int16_t width,
    int16_t height
) {
  currentRotation = rotation;
  logicalWidth = width;
  logicalHeight = height;
}
