
#include "JC3248W535_Touch.h"

const uint8_t JC3248W535_Touch::AXS_READ_TOUCHPAD[11] = {
  0xB5, 0xAB, 0xA5, 0x5A,
  0x00, 0x00, 0x00, 0x08,
  0x00, 0x00, 0x00
};

bool JC3248W535_Touch::begin() {
  Wire.begin(JC3248_TOUCH_SDA, JC3248_TOUCH_SCL);
  Wire.setClock(400000);

  pinMode(JC3248_TOUCH_INT, INPUT);

  Wire.beginTransmission(JC3248_TOUCH_ADDR);

  bool ready = (Wire.endTransmission() == 0);

  if (ready) {
    Serial.println("[TOUCH] I2C device detected.");
  } else {
    Serial.println("[TOUCH] I2C device not detected.");
  }

  return ready;
}

bool JC3248W535_Touch::read(TouchPoint &point) {
  uint8_t data[8] = {0};

  Wire.beginTransmission(JC3248_TOUCH_ADDR);

  Wire.write(
    AXS_READ_TOUCHPAD,
    sizeof(AXS_READ_TOUCHPAD)
  );

  if (Wire.endTransmission() != 0) {
    point.touched = false;
    return false;
  }

  delayMicroseconds(50);

  uint8_t received = Wire.requestFrom(
    (uint16_t)JC3248_TOUCH_ADDR,
    (uint8_t)8
  );

  if (received != 8) {
    point.touched = false;
    return false;
  }

  for (int i = 0; i < 8; i++) {
    data[i] = Wire.read();
  }

  static unsigned long lastRawLog = 0;

  if (millis() - lastRawLog >= 500) {
    Serial.printf(
      "[TOUCH RAW] %02X %02X %02X %02X %02X %02X %02X %02X\n",
      data[0], data[1], data[2], data[3],
      data[4], data[5], data[6], data[7]
    );

    lastRawLog = millis();
  }

  if (data[0] == 0 || data[1] == 0) {
    point.touched = false;
    return false;
  }

  uint16_t x = ((data[2] & 0x0F) << 8) | data[3];
  uint16_t y = ((data[4] & 0x0F) << 8) | data[5];

  point.x = x;
  point.y = y;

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
