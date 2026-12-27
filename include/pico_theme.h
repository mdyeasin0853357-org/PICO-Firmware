
#pragma once

#include <lvgl.h>

namespace PicoTheme {

// Main app backgrounds
static inline lv_color_t background() {
    return lv_color_hex(0xF4F7FC);
}

static inline lv_color_t card() {
    return lv_color_hex(0xFFFFFF);
}

// Text colors
static inline lv_color_t textPrimary() {
    return lv_color_hex(0x202A44);
}

static inline lv_color_t textSecondary() {
    return lv_color_hex(0x77839A);
}

// Accent colors
static inline lv_color_t blue() {
    return lv_color_hex(0x4A8DFF);
}

static inline lv_color_t purple() {
    return lv_color_hex(0x9167F8);
}

static inline lv_color_t cyan() {
    return lv_color_hex(0x35C6D9);
}

static inline lv_color_t green() {
    return lv_color_hex(0x35B987);
}

static inline lv_color_t orange() {
    return lv_color_hex(0xFFAA55);
}

// Borders and shadows
static inline lv_color_t border() {
    return lv_color_hex(0xE4EAF4);
}

static inline lv_color_t shadow() {
    return lv_color_hex(0xCBD5E5);
}

}
