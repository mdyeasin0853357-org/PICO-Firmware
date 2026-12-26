
#include "JC3248W535_Touch.h"

#define TOUCH_SDA 4
#define TOUCH_SCL 8
#define TOUCH_ADDR 0x3B

bool JC3248W535_Touch::begin() {
  Wire.begin(TOUCH_SDA, TOUCH_SCL);
  Wire.setClock(400000);

  Wire.beginTransmission(TOUCH_ADDR);
  return Wire.endTransmission() == 0;
}

bool JC3248W535_Touch::read(TouchPoint &point) {
  point.touched = false;

  Wire.beginTransmission(TOUCH_ADDR);
  Wire.write(0x01);

  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  uint8_t count = Wire.requestFrom(
    TOUCH_ADDR, (uint8_t)5
  );

  if (count < 5) {
    return false;
  }

  uint8_t data[5];

  for (int i = 0; i < 5; i++) {
    data[i] = Wire.read();
  }

  if (data[0] == 0) {
    return true;
  }

  point.x = ((data[1] & 0x0F) << 8) | data[2];
  point.y = ((data[3] & 0x0F) << 8) | data[4];
  point.touched = true;

  return true;
}
