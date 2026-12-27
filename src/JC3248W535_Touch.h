
#pragma once

#include <Arduino.h>
#include <Wire.h>

#define JC3248_TOUCH_SDA 4
#define JC3248_TOUCH_SCL 8
#define JC3248_TOUCH_INT 3
#define JC3248_TOUCH_ADDR 0x3B

struct TouchPoint {
    uint16_t x = 0;
    uint16_t y = 0;
    bool touched = false;
};

class JC3248W535_Touch {
public:
    bool begin();
    bool read(TouchPoint &point);

    void setRotation(
        uint8_t rotation,
        int16_t width,
        int16_t height
    );

private:
    uint8_t currentRotation = 0;

    int16_t logicalWidth = 320;
    int16_t logicalHeight = 480;

    static const uint8_t AXS_READ_TOUCHPAD[8];

    void mapCoordinates(
        uint16_t rawX,
        uint16_t rawY,
        uint16_t &mappedX,
        uint16_t &mappedY
    );
};
