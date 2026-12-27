#include "pico_theme.h"
#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include <stdlib.h>

#include "pico_ui.h"
#include "JC3248W535_Touch.h"
#include "wifi_manager.h"
#include "wifi_signal_tools.h"

namespace PicoUI {

static Mode currentMode = Mode::OWNER;

static constexpr int SCREEN_W = 320;
static constexpr int SCREEN_H = 480;
static constexpr int BUFFER_LINES = 40;

static Arduino_DataBus *bus = nullptr;
static Arduino_GFX *panel = nullptr;
static Arduino_GFX *canvas = nullptr;

static lv_display_t *lvDisplay = nullptr;
static lv_indev_t *lvTouch = nullptr;
static uint16_t *drawBuffer = nullptr;

static JC3248W535_Touch touch;

static bool displayReady = false;
static bool touchReady = false;

static lv_obj_t *networkList = nullptr;
static lv_obj_t *wifiStatusLabel = nullptr;
static lv_obj_t *wifiToggleButton = nullptr;
static lv_obj_t *hotspotStatusLabel = nullptr;

static int selectedPage = 0;

static const lv_color_t BG =
    lv_color_hex(0x0B1020);

static const lv_color_t PICO_WHITE =
    lv_color_hex(0xFFFFFF);

static const lv_color_t MUTED =
    lv_color_hex(0xAAB6D3);

// --------------------------------------------------
// LVGL TICK
// --------------------------------------------------

static uint32_t getTick() {
    return millis();
}

// --------------------------------------------------
// DISPLAY FLUSH
// --------------------------------------------------

static void flushDisplay(
    lv_display_t *display,
    const lv_area_t *area,
    uint8_t *pxMap
) {
    if (canvas != nullptr) {
        int32_t width = area->x2 - area->x1 + 1;
        int32_t height = area->y2 - area->y1 + 1;

        canvas->draw16bitRGBBitmap(
            area->x1,
            area->y1,
            (uint16_t *)pxMap,
            width,
            height
        );

        canvas->flush();
    }

    lv_display_flush_ready(display);
}

// --------------------------------------------------
// TOUCH INPUT
// --------------------------------------------------

static void touchReadCallback(
    lv_indev_t *indev,
    lv_indev_data_t *data
) {
    (void)indev;

    if (!touchReady) {
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    TouchPoint point;

    if (touch.read(point) && point.touched) {
        data->point.x = point.x;
        data->point.y = point.y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

// --------------------------------------------------
// COMMON UI HELPERS
// --------------------------------------------------

static void styleScreen(lv_obj_t *screen) {
    lv_obj_set_style_bg_color(screen, BG, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 0, 0);
}

static void styleGlassCard(lv_obj_t *obj) {
    lv_obj_set_style_radius(obj, 20, 0);

    lv_obj_set_style_bg_color(
        obj,
        lv_color_hex(0x202D49),
        0
    );

    lv_obj_set_style_bg_grad_color(
        obj,
        lv_color_hex(0x34375F),
        0
    );

    lv_obj_set_style_bg_grad_dir(
        obj,
        LV_GRAD_DIR_VER,
        0
    );

    lv_obj_set_style_bg_opa(
        obj,
        LV_OPA_COVER,
        0
    );

    lv_obj_set_style_border_width(obj, 1, 0);

    lv_obj_set_style_border_color(
        obj,
        lv_color_hex(0x58658C),
        0
    );

    lv_obj_set_style_shadow_width(obj, 12, 0);

    lv_obj_set_style_shadow_color(
        obj,
        lv_color_hex(0x090D1A),
        0
    );

    lv_obj_set_style_shadow_opa(
        obj,
        LV_OPA_40,
        0
    );
}

static void styleButton(
    lv_obj_t *button,
    lv_color_t color1,
    lv_color_t color2
) {
    lv_obj_set_style_radius(button, 16, 0);

    lv_obj_set_style_bg_color(
        button,
        color1,
        0
    );

    lv_obj_set_style_bg_grad_color(
        button,
        color2,
        0
    );

    lv_obj_set_style_bg_grad_dir(
        button,
        LV_GRAD_DIR_VER,
        0
    );

    lv_obj_set_style_bg_opa(
        button,
        LV_OPA_COVER,
        0
    );

    lv_obj_set_style_border_width(button, 0, 0);
}

static lv_obj_t *makeLabel(
    lv_obj_t *parent,
    const char *text,
    const lv_font_t *font,
    lv_color_t color
) {
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(label, text);

    lv_obj_set_style_text_font(
        label,
        font,
        0
    );

    lv_obj_set_style_text_color(
        label,
        color,
        0
    );

    return label;
}

static lv_obj_t *makeButton(
    lv_obj_t *parent,
    const char *text,
    int width,
    int height,
    lv_color_t color1,
    lv_color_t color2
) {
    lv_obj_t *button = lv_button_create(parent);

    lv_obj_set_size(
        button,
        width,
        height
    );

    styleButton(button, color1, color2);

    lv_obj_t *label = lv_label_create(button);

    lv_label_set_text(label, text);

    lv_obj_set_style_text_font(
        label,
        &lv_font_montserrat_14,
        0
    );

    lv_obj_set_style_text_color(
        label,
        PICO_WHITE,
        0
    );

    lv_obj_center(label);

    return button;
}

// --------------------------------------------------
// PAGE NAVIGATION
// --------------------------------------------------

static void showHome();
static void showWiFi();

static void homeButtonEvent(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        showHome();
    }
}

static void wifiPageEvent(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        showWiFi();
    }
}

// --------------------------------------------------
// HOME SCREEN
// --------------------------------------------------

static void showHome() {
    selectedPage = 0;

    lv_obj_t *screen = lv_screen_active();
    lv_obj_clean(screen);

    styleScreen(screen);

    // Top header
    lv_obj_t *header = lv_obj_create(screen);

    lv_obj_remove_style_all(header);
    lv_obj_set_size(header, 280, 58);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 14);

    makeLabel(
        header,
        "PICO",
        &lv_font_montserrat_14,
        PICO_WHITE
    );

    // PICO Core
    lv_obj_t *core = lv_obj_create(header);

    lv_obj_set_size(core, 48, 48);
    lv_obj_align(core, LV_ALIGN_RIGHT_MID, 0, 0);

    lv_obj_set_style_radius(
        core,
        LV_RADIUS_CIRCLE,
        0
    );

    lv_obj_set_style_bg_color(
        core,
        lv_color_hex(0x713CFF),
        0
    );

    lv_obj_set_style_bg_grad_color(
        core,
        lv_color_hex(0x16C9FF),
        0
    );

    lv_obj_set_style_bg_grad_dir(
        core,
        LV_GRAD_DIR_VER,
        0
    );

    lv_obj_set_style_bg_opa(
        core,
        LV_OPA_COVER,
        0
    );

    lv_obj_set_style_border_width(core, 2, 0);

    lv_obj_set_style_border_color(
        core,
        lv_color_hex(0xA6DFFF),
        0
    );

    lv_obj_t *coreText = lv_label_create(core);

    lv_label_set_text(coreText, "P");

    lv_obj_set_style_text_color(
        coreText,
        PICO_WHITE,
        0
    );

    lv_obj_set_style_text_font(
        coreText,
        &lv_font_montserrat_14,
        0
    );

    lv_obj_center(coreText);

    // Greeting
    lv_obj_t *greeting = lv_obj_create(screen);

    lv_obj_set_size(greeting, 280, 76);
    lv_obj_align(greeting, LV_ALIGN_TOP_MID, 0, 82);

    styleGlassCard(greeting);

    lv_obj_t *hello = makeLabel(
        greeting,
        "Hello! Welcome to PICO",
        &lv_font_montserrat_14,
        PICO_WHITE
    );

    lv_obj_align(
        hello,
        LV_ALIGN_TOP_LEFT,
        10,
        10
    );

    lv_obj_t *subtitle = makeLabel(
        greeting,
        "Your Personal AI Assistant",
        &lv_font_montserrat_14,
        MUTED
    );

    lv_obj_align(
        subtitle,
        LV_ALIGN_BOTTOM_LEFT,
        10,
        -10
    );

    // App cards
    const char *names[4] = {
        "AI ASSISTANT",
        "BROWSER",
        "3D MODELS",
        "GAMES"
    };

    const char *symbols[4] = {
        "AI",
        "WEB",
        "3D",
        "PLAY"
    };

    lv_color_t colors1[4] = {
        lv_color_hex(0x713CFF),
        lv_color_hex(0x087FEA),
        lv_color_hex(0x009E9A),
        lv_color_hex(0xD94D9C)
    };

    lv_color_t colors2[4] = {
        lv_color_hex(0xB13DFF),
        lv_color_hex(0x24B8FF),
        lv_color_hex(0x20D6B5),
        lv_color_hex(0xFF8A65)
    };

    for (int i = 0; i < 4; i++) {
        int x = (i % 2 == 0) ? 18 : 166;
        int y = (i < 2) ? 180 : 290;

        lv_obj_t *card = lv_obj_create(screen);

        lv_obj_set_size(card, 136, 94);
        lv_obj_set_pos(card, x, y);

        styleGlassCard(card);

        lv_obj_t *icon = lv_obj_create(card);

        lv_obj_set_size(icon, 42, 42);
        lv_obj_align(
            icon,
            LV_ALIGN_TOP_LEFT,
            8,
            8
        );

        lv_obj_set_style_radius(
            icon,
            13,
            0
        );

        lv_obj_set_style_bg_color(
            icon,
            colors1[i],
            0
        );

        lv_obj_set_style_bg_grad_color(
            icon,
            colors2[i],
            0
        );

        lv_obj_set_style_bg_grad_dir(
            icon,
            LV_GRAD_DIR_VER,
            0
        );

        lv_obj_set_style_bg_opa(
            icon,
            LV_OPA_COVER,
            0
        );

        lv_obj_t *symbol = lv_label_create(icon);

        lv_label_set_text(symbol, symbols[i]);

        lv_obj_set_style_text_color(
            symbol,
            PICO_WHITE,
            0
        );

        lv_obj_set_style_text_font(
            symbol,
            &lv_font_montserrat_14,
            0
        );

        lv_obj_center(symbol);

        lv_obj_t *name = makeLabel(
            card,
            names[i],
            &lv_font_montserrat_14,
            PICO_WHITE
        );

        lv_obj_align(
            name,
            LV_ALIGN_BOTTOM_LEFT,
            8,
            -9
        );
    }

    // Wi-Fi button
    lv_obj_t *wifiButton = makeButton(
        screen,
        "Wi-Fi Settings",
        280,
        44,
        lv_color_hex(0x087FEA),
        lv_color_hex(0x713CFF)
    );

    lv_obj_align(
        wifiButton,
        LV_ALIGN_BOTTOM_MID,
        0,
        -18
    );

    lv_obj_add_event_cb(
        wifiButton,
        wifiPageEvent,
        LV_EVENT_CLICKED,
        nullptr
    );
}

// --------------------------------------------------
// WIFI NETWORK LIST
// --------------------------------------------------


static void updateNetworkList() {
    if (networkList == nullptr) {
        return;
    }

    lv_obj_clean(networkList);

    if (!WiFiManagerPico::isEnabled()) {
        makeLabel(
            networkList,
            "Wi-Fi is turned OFF",
            &lv_font_montserrat_14,
            PicoTheme::textSecondary()
        );
        return;
    }

    int count = WiFiManagerPico::getNetworkCount();

    if (count <= 0) {
        makeLabel(
            networkList,
            "No networks found. Press Scan.",
            &lv_font_montserrat_14,
            PicoTheme::textSecondary()
        );
        return;
    }

    for (int i = 0; i < count && i < 8; i++) {
        String ssid =
            WiFiManagerPico::getNetworkSSID(i);

        int rssi =
            WiFiManagerPico::getNetworkRSSI(i);

        int quality =
            WiFiSignalTools::getQuality(rssi);

        const char *qualityText =
            WiFiSignalTools::getQualityText(rssi);

        lv_obj_t *row = lv_obj_create(networkList);

        lv_obj_set_size(row, 250, 58);

        lv_obj_set_style_radius(row, 12, 0);

        lv_obj_set_style_bg_color(
            row,
            PicoTheme::background(),
            0
        );

        lv_obj_set_style_bg_opa(
            row,
            LV_OPA_COVER,
            0
        );

        lv_obj_set_style_border_color(
            row,
            PicoTheme::border(),
            0
        );

        lv_obj_set_style_border_width(row, 1, 0);

        lv_obj_t *name = lv_label_create(row);

        lv_label_set_text(name, ssid.c_str());

        lv_obj_set_style_text_color(
            name,
            PicoTheme::textPrimary(),
            0
        );

        lv_obj_set_style_text_font(
            name,
            &lv_font_montserrat_14,
            0
        );

        lv_obj_align(
            name,
            LV_ALIGN_TOP_LEFT,
            5,
            2
        );

        char info[60];

        snprintf(
            info,
            sizeof(info),
            "%d dBm  |  %d%%  |  %s",
            rssi,
            quality,
            qualityText
        );

        lv_obj_t *details = lv_label_create(row);

        lv_label_set_text(details, info);

        lv_obj_set_style_text_color(
            details,
            PicoTheme::textSecondary(),
            0
        );

        lv_obj_set_style_text_font(
            details,
            &lv_font_montserrat_14,
            0
        );

        lv_obj_align(
            details,
            LV_ALIGN_BOTTOM_LEFT,
            5,
            -2
        );
    }
}


// --------------------------------------------------
// WIFI ACTIONS
// --------------------------------------------------

static void updateWiFiStatus() {
    if (wifiStatusLabel == nullptr) {
        return;
    }

    if (!WiFiManagerPico::isEnabled()) {
        lv_label_set_text(
            wifiStatusLabel,
            "Wi-Fi: OFF"
        );
        return;
    }

    if (WiFiManagerPico::isConnected()) {
        String ssid = WiFiManagerPico::getSSID();
        String ip = WiFiManagerPico::getIP();

        char status[100];

        snprintf(
            status,
            sizeof(status),
            "Connected: %s\nIP: %s",
            ssid.c_str(),
            ip.c_str()
        );

        lv_label_set_text(
            wifiStatusLabel,
            status
        );
    } else {
        lv_label_set_text(
            wifiStatusLabel,
            "Wi-Fi: ON | Not connected"
        );
    }
}

static void wifiToggleEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    bool enabled = WiFiManagerPico::isEnabled();

    WiFiManagerPico::setEnabled(!enabled);

    updateWiFiStatus();
    updateNetworkList();
}

static void scanEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (!WiFiManagerPico::isEnabled()) {
        return;
    }

    lv_label_set_text(
        wifiStatusLabel,
        "Scanning networks..."
    );

    lv_refr_now(lvDisplay);

    WiFiManagerPico::scan();

    updateNetworkList();
    updateWiFiStatus();
}

static void disconnectEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    WiFiManagerPico::disconnect();

    updateWiFiStatus();
}

// --------------------------------------------------
// WIFI SCREEN
// --------------------------------------------------

static void showWiFi() {
    selectedPage = 1;

    lv_obj_t *screen = lv_screen_active();
    lv_obj_clean(screen);

    // Light app background
    lv_obj_set_style_bg_color(
        screen, PicoTheme::background(), 0
    );
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    // Header
    lv_obj_t *title = makeLabel(
        screen,
        "Wi-Fi Manager",
        &lv_font_montserrat_20,
        PicoTheme::textPrimary()
    );

    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 18, 18);

    // Back button
    lv_obj_t *back = makeButton(
        screen,
        "< BACK",
        80,
        34,
        PicoTheme::blue(),
        PicoTheme::purple()
    );

    lv_obj_align(back, LV_ALIGN_TOP_RIGHT, -18, 15);

    lv_obj_add_event_cb(
        back,
        homeButtonEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Wi-Fi status card
    lv_obj_t *statusCard = lv_obj_create(screen);

    lv_obj_set_size(statusCard, 284, 94);
    lv_obj_align(statusCard, LV_ALIGN_TOP_MID, 0, 65);

    lv_obj_set_style_bg_color(
        statusCard, PicoTheme::card(), 0
    );
    lv_obj_set_style_bg_opa(statusCard, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(statusCard, 18, 0);
    lv_obj_set_style_border_color(
        statusCard, PicoTheme::border(), 0
    );
    lv_obj_set_style_border_width(statusCard, 1, 0);
    lv_obj_set_style_shadow_color(
        statusCard, PicoTheme::shadow(), 0
    );
    lv_obj_set_style_shadow_width(statusCard, 12, 0);
    lv_obj_set_style_shadow_opa(statusCard, LV_OPA_20, 0);
    lv_obj_set_style_pad_all(statusCard, 10, 0);

    wifiStatusLabel = lv_label_create(statusCard);

    lv_obj_set_style_text_color(
        wifiStatusLabel, PicoTheme::textPrimary(), 0
    );
    lv_obj_set_style_text_font(
        wifiStatusLabel, &lv_font_montserrat_14, 0
    );
    lv_label_set_long_mode(
        wifiStatusLabel, LV_LABEL_LONG_WRAP
    );
    lv_obj_set_width(wifiStatusLabel, 260);
    lv_obj_align(
        wifiStatusLabel, LV_ALIGN_TOP_LEFT, 0, 5
    );

    // Wi-Fi ON/OFF
    wifiToggleButton = makeButton(
        screen,
        "Wi-Fi ON / OFF",
        135,
        40,
        PicoTheme::blue(),
        PicoTheme::cyan()
    );

    lv_obj_align(
        wifiToggleButton, LV_ALIGN_TOP_LEFT, 18, 170
    );

    lv_obj_add_event_cb(
        wifiToggleButton,
        wifiToggleEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Scan button
    lv_obj_t *scanButton = makeButton(
        screen,
        "SCAN",
        125,
        40,
        PicoTheme::purple(),
        PicoTheme::blue()
    );
        lv_obj_align(
        scanButton,
        LV_ALIGN_TOP_RIGHT,
        -18,
        170
    );

    lv_obj_add_event_cb(
        scanButton,
        [](lv_event_t *e) {
            (void)e;

            if (!WiFiManagerPico::isEnabled()) {
                if (wifiStatusLabel) {
                    lv_label_set_text(
                        wifiStatusLabel,
                        "Wi-Fi is OFF. Turn it ON first."
                    );
                }
                return;
            }

            if (wifiStatusLabel) {
                lv_label_set_text(
                    wifiStatusLabel,
                    "Scanning nearby networks..."
                );
            }

            int count = WiFiManagerPico::scan();

            if (wifiStatusLabel) {
                char message[64];
                snprintf(
                    message,
                    sizeof(message),
                    "Scan complete: %d networks found.",
                    count
                );
                lv_label_set_text(wifiStatusLabel, message);
            }

            updateNetworkList();
        },
        LV_EVENT_CLICKED,
        nullptr
    );

    // Nearby networks heading
    lv_obj_t *networkTitle = makeLabel(
        screen,
        "Available Networks",
        &lv_font_montserrat_16,
        PicoTheme::textPrimary()
    );

    lv_obj_align(
        networkTitle,
        LV_ALIGN_TOP_LEFT,
        18,
        225
    );

    // Network list container
    networkList = lv_obj_create(screen);

    lv_obj_set_size(networkList, 284, 185);
    lv_obj_align(
        networkList,
        LV_ALIGN_TOP_MID,
        0,
        255
    );

    lv_obj_set_style_bg_color(
        networkList,
        PicoTheme::card(),
        0
    );
    lv_obj_set_style_bg_opa(
        networkList,
        LV_OPA_COVER,
        0
    );
    lv_obj_set_style_radius(networkList, 16, 0);
    lv_obj_set_style_border_color(
        networkList,
        PicoTheme::border(),
        0
    );
    lv_obj_set_style_border_width(networkList, 1, 0);
    lv_obj_set_style_pad_all(networkList, 8, 0);
    lv_obj_set_style_pad_row(networkList, 6, 0);
    lv_obj_set_flex_flow(
        networkList,
        LV_FLEX_FLOW_COLUMN
    );

    updateNetworkList();

    // Initial Wi-Fi status
    if (wifiStatusLabel) {
        if (WiFiManagerPico::isConnected()) {
            String status =
                "Connected: " + WiFiManagerPico::getSSID() +
                "\nIP: " + WiFiManagerPico::getIP();

            lv_label_set_text(
                wifiStatusLabel,
                status.c_str()
            );
        } else if (WiFiManagerPico::isEnabled()) {
            lv_label_set_text(
                wifiStatusLabel,
                "Wi-Fi ON - Not connected"
            );
        } else {
            lv_label_set_text(
                wifiStatusLabel,
                "Wi-Fi is OFF"
            );
        }
    }
}
// --------------------------------------------------
// PUBLIC API
// --------------------------------------------------


void begin() {
    Serial.println("[PICO] Starting display...");

    // Enable Display Backlight
    pinMode(1, OUTPUT);
    digitalWrite(1, HIGH);
    delay(100);

    bus = new Arduino_ESP32QSPI(
        45, 47, 21, 48, 40, 39
    );

    panel = new Arduino_AXS15231B(
        bus,
        GFX_NOT_DEFINED,
        0,
        false,
        SCREEN_W,
        SCREEN_H
    );

    canvas = new Arduino_Canvas(
        SCREEN_W,
        SCREEN_H,
        panel,
        0,
        0,
        0
    );

    if (!canvas->begin()) {
        Serial.println("[PICO] Display initialization failed!");
        return;
    }

    canvas->fillScreen(BLACK);
    canvas->flush();

    lv_init();
    lv_tick_set_cb(getTick);

    size_t bufferBytes =
        SCREEN_W * BUFFER_LINES * sizeof(uint16_t);

    drawBuffer = (uint16_t *)heap_caps_malloc(
        bufferBytes,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );

    if (drawBuffer == nullptr) {
        drawBuffer = (uint16_t *)malloc(bufferBytes);
    }

    if (drawBuffer == nullptr) {
        Serial.println("[PICO] Buffer allocation failed!");
        return;
    }

    lvDisplay = lv_display_create(SCREEN_W, SCREEN_H);

    if (lvDisplay == nullptr) {
        Serial.println("[PICO] Display creation failed!");
        return;
    }

    lv_display_set_color_format(
        lvDisplay,
        LV_COLOR_FORMAT_RGB565
    );

    lv_display_set_flush_cb(
        lvDisplay,
        flushDisplay
    );

    lv_display_set_buffers(
        lvDisplay,
        drawBuffer,
        nullptr,
        bufferBytes,
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );

    // Touch initialization
    touchReady = touch.begin();

    if (touchReady) {
        touch.setRotation(0, SCREEN_W, SCREEN_H);

        lvTouch = lv_indev_create();

        if (lvTouch != nullptr) {
            lv_indev_set_type(
                lvTouch,
                LV_INDEV_TYPE_POINTER
            );

            lv_indev_set_read_cb(
                lvTouch,
                touchReadCallback
            );

            lv_indev_set_display(
                lvTouch,
                lvDisplay
            );

            Serial.println("[PICO] Touch registered.");
        } else {
            touchReady = false;
        }
    }

    // Initialize Wi-Fi manager
    Serial.println("[PICO] Starting UI...");

    showHome();

    displayReady = true;

    Serial.println("[PICO] UI ready.");
}

void update() {
    if (!displayReady) {
        return;
    }

    lv_timer_handler();
    delay(5);
}

void setMode(Mode mode) {
    currentMode = mode;
}

Mode getMode() {
    return currentMode;
}

} // namespace PicoUI
