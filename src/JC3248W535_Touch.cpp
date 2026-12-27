
#include "JC3248W535_Touch.h"

const uint8_t JC3248W535_Touch::AXS_READ_TOUCHPAD[8] = {
    0xB5, 0xAB, 0xA5, 0x5A,
    0x00, 0x00, 0x00, 0x08
};

bool JC3248W535_Touch::begin() {

    Wire.begin(
        JC3248_TOUCH_SDA,
        JC3248_TOUCH_SCL
    );

    Wire.setClock(400000);

    pinMode(JC3248_TOUCH_INT, INPUT_PULLUP);

    Wire.beginTransmission(JC3248_TOUCH_ADDR);

    if (Wire.endTransmission() != 0) {
        Serial.println("[TOUCH] I2C device not found!");
        return false;
    }

    Serial.println("[TOUCH] AXS Touch initialized.");

    return true;
}

void JC3248W535_Touch::setRotation(
    uint8_t rotation,
    int16_t width,
    int16_t height
) {
    currentRotation = rotation % 4;

    logicalWidth = width;
    logicalHeight = height;
}

void JC3248W535_Touch::mapCoordinates(
    uint16_t rawX,
    uint16_t rawY,
    uint16_t &mappedX,
    uint16_t &mappedY
) {

    switch (currentRotation) {

        case 0:
            mappedX = rawX;
            mappedY = rawY;
            break;

        case 1:
            mappedX = logicalWidth - 1 - rawY;
            mappedY = rawX;
            break;

        case 2:
            mappedX = logicalWidth - 1 - rawX;
            mappedY = logicalHeight - 1 - rawY;
            break;

        case 3:
            mappedX = rawY;
            mappedY = logicalHeight - 1 - rawX;
            break;

        default:
            mappedX = rawX;
            mappedY = rawY;
            break;
    }
}

bool JC3248W535_Touch::read(TouchPoint &point) {

    point.touched = false;

    uint8_t data[8] = {0};

    Wire.beginTransmission(JC3248_TOUCH_ADDR);

    Wire.write(AXS_READ_TOUCHPAD, 8);

    if (Wire.endTransmission() != 0) {
        return false;
    }

    delayMicroseconds(50);

    uint8_t received = Wire.requestFrom(
        (uint16_t)JC3248_TOUCH_ADDR,
        (uint8_t)8
    );

    if (received != 8) {

        while (Wire.available()) {
            Wire.read();
        }

        return false;
    }

    for (int i = 0; i < 8; i++) {
        data[i] = Wire.read();
    }

    static unsigned long lastLog = 0;

    if (millis() - lastLog >= 500) {

        Serial.printf(
            "[TOUCH RAW] %02X %02X %02X %02X "
            "%02X %02X %02X %02X\n",
            data[0], data[1], data[2], data[3],
            data[4], data[5], data[6], data[7]
        );

        lastLog = millis();
    }

    if (data[1] == 0 || data[1] > 2) {
        return false;
    }

    uint16_t rawX =
        ((data[2] & 0x0F) << 8) | data[3];

    uint16_t rawY =
        ((data[4] & 0x0F) << 8) | data[5];

    uint16_t mappedX = 0;
    uint16_t mappedY = 0;

    mapCoordinates(
        rawX,
        rawY,
        mappedX,
        mappedY
    );

    if (
        mappedX >= logicalWidth ||
        mappedY >= logicalHeight
    ) {
        return false;
    }

    point.x = mappedX;
    point.y = mappedY;
    point.touched = true;

    return true;
}
