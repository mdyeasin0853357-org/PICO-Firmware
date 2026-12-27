#include "pico_theme.h"
#include "pico_ui.h"
#include "JC3248W535_Touch.h"
#include "wifi_manager.h"
#include "wifi_signal_tools.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include <stdlib.h>

namespace PicoUI {

static Mode currentMode = Mode::OWNER;
static Page currentPage = Page::HOME;
static Page previousPage = Page::HOME;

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

// All UI colors use PICO_ prefix to avoid Arduino_GFX macros.
static const lv_color_t PICO_WHITE = lv_color_hex(0xFFFFFF);
static const lv_color_t PICO_BG = lv_color_hex(0xF3F6FC);
static const lv_color_t PICO_TEXT = lv_color_hex(0x202A44);
static const lv_color_t PICO_MUTED = lv_color_hex(0x7C879D);
static const lv_color_t PICO_BLUE = lv_color_hex(0x438BFA);
static const lv_color_t PICO_PURPLE = lv_color_hex(0x9167F8);
static const lv_color_t PICO_CYAN = lv_color_hex(0x35C6D9);
static const lv_color_t PICO_GREEN = lv_color_hex(0x35B987);
static const lv_color_t PICO_ORANGE = lv_color_hex(0xFFAA55);
static const lv_color_t PICO_BORDER = lv_color_hex(0xE4EAF4);

// Forward declarations
static void showHome();
static void showSettings();
static void showWiFi();
static void showGenericPage(Page page);
static void renderPage(Page page);
static void updateNetworkList();
static void updateWiFiStatus();

// ==================================================
// LVGL AND DISPLAY
// ==================================================

static uint32_t getTick() {
    return millis();
}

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

// ==================================================
// COMMON UI STYLES
// ==================================================

static void styleScreen(lv_obj_t *screen) {
    lv_obj_set_style_bg_color(screen, PICO_BG, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(screen, 0, 0);
}

static void styleCard(lv_obj_t *obj) {
    lv_obj_set_style_radius(obj, 18, 0);
    lv_obj_set_style_bg_color(obj, PICO_WHITE, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, PICO_BORDER, 0);
    lv_obj_set_style_shadow_width(obj, 10, 0);
    lv_obj_set_style_shadow_color(
        obj, lv_color_hex(0xC8D3E5), 0
    );
    lv_obj_set_style_shadow_opa(obj, LV_OPA_20, 0);
    lv_obj_set_style_pad_all(obj, 10, 0);
}

static void styleGlass(lv_obj_t *obj) {
    lv_obj_set_style_radius(obj, 22, 0);
    lv_obj_set_style_bg_color(obj, PICO_WHITE, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_80, 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_border_color(obj, PICO_BORDER, 0);
    lv_obj_set_style_shadow_width(obj, 14, 0);
    lv_obj_set_style_shadow_color(
        obj, lv_color_hex(0xAABBD5), 0
    );
    lv_obj_set_style_shadow_opa(obj, LV_OPA_20, 0);
}

static void styleButton(
    lv_obj_t *button,
    lv_color_t color1,
    lv_color_t color2
) {
    lv_obj_set_style_radius(button, 15, 0);
    lv_obj_set_style_bg_color(button, color1, 0);
    lv_obj_set_style_bg_grad_color(button, color2, 0);
    lv_obj_set_style_bg_grad_dir(
        button, LV_GRAD_DIR_VER, 0
    );
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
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
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, color, 0);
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
    lv_obj_set_size(button, width, height);
    styleButton(button, color1, color2);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(
        label, &lv_font_montserrat_14, 0
    );
    lv_obj_set_style_text_color(label, PICO_WHITE, 0);
    lv_obj_center(label);

    return button;
}

// ==================================================
// SCROLL PAGE
// ==================================================

static lv_obj_t *makeScrollPage() {
    lv_obj_t *screen = lv_screen_active();
    lv_obj_clean(screen);
    styleScreen(screen);

    lv_obj_t *scroll = lv_obj_create(screen);

    lv_obj_set_size(scroll, 320, 480);
    lv_obj_set_pos(scroll, 0, 0);

    lv_obj_set_style_bg_opa(
        scroll, LV_OPA_TRANSP, 0
    );
    lv_obj_set_style_border_width(scroll, 0, 0);
    lv_obj_set_style_pad_all(scroll, 14, 0);
    lv_obj_set_style_pad_row(scroll, 10, 0);

    lv_obj_set_flex_flow(
        scroll, LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(
        scroll, LV_SCROLLBAR_MODE_AUTO
    );

    return scroll;
}

// ==================================================
// NAVIGATION EVENTS
// ==================================================

static void navigationEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    Page page = (Page)(intptr_t)
        lv_event_get_user_data(event);

    openPage(page);
}

static void backEvent(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        goBack();
    }
}

static void homeEvent(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        goHome();
    }
}

// ==================================================
// COMMON APP HEADER
// ==================================================

static void addAppHeader(
    lv_obj_t *parent,
    const char *title
) {
    lv_obj_t *header = lv_obj_create(parent);

    lv_obj_set_size(header, 278, 48);
    lv_obj_set_style_bg_opa(
        header, LV_OPA_TRANSP, 0
    );
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);

    lv_obj_t *back = makeButton(
        header, "<", 40, 36, PICO_BLUE, PICO_PURPLE
    );

    lv_obj_align(
        back, LV_ALIGN_LEFT_MID, 0, 0
    );

    lv_obj_add_event_cb(
        back, backEvent, LV_EVENT_CLICKED, nullptr
    );

    lv_obj_t *heading = makeLabel(
        header,
        title,
        &lv_font_montserrat_18,
        PICO_TEXT
    );

    lv_obj_align(
        heading, LV_ALIGN_LEFT_MID, 50, 0
    );

    lv_obj_t *home = makeButton(
        header, "HOME", 56, 34, PICO_GREEN, PICO_CYAN
    );

    lv_obj_align(
        home, LV_ALIGN_RIGHT_MID, 0, 0
    );

    lv_obj_add_event_cb(
        home, homeEvent, LV_EVENT_CLICKED, nullptr
    );
}

// ==================================================
// HOME SCREEN
// ==================================================

static void showHome() {
    currentPage = Page::HOME;

    lv_obj_t *screen = lv_screen_active();
    lv_obj_clean(screen);
    styleScreen(screen);

    lv_obj_t *header = lv_obj_create(screen);
    lv_obj_remove_style_all(header);
    lv_obj_set_size(header, 284, 54);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 10);

    makeLabel(
        header, "PICO",
        &lv_font_montserrat_20, PICO_TEXT
    );

    lv_obj_t *mode = makeLabel(
        header,
        currentMode == Mode::OWNER ? "OWNER" : "PUBLIC",
        &lv_font_montserrat_14,
        PICO_MUTED
    );

    lv_obj_align(
        mode, LV_ALIGN_RIGHT_MID, -56, 0
    );

    lv_obj_t *core = lv_obj_create(header);
    lv_obj_set_size(core, 46, 46);
    lv_obj_align(core, LV_ALIGN_RIGHT_MID, 0, 0);

    lv_obj_set_style_radius(
        core, LV_RADIUS_CIRCLE, 0
    );
    lv_obj_set_style_bg_color(core, PICO_PURPLE, 0);
    lv_obj_set_style_bg_grad_color(core, PICO_CYAN, 0);
    lv_obj_set_style_bg_grad_dir(
        core, LV_GRAD_DIR_VER, 0
    );
    lv_obj_set_style_bg_opa(core, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(core, 2, 0);
    lv_obj_set_style_border_color(core, PICO_WHITE, 0);

    lv_obj_t *coreText = makeLabel(
        core, "P",
        &lv_font_montserrat_20, PICO_WHITE
    );
    lv_obj_center(coreText);

    // Greeting
    lv_obj_t *greeting = lv_obj_create(screen);
    lv_obj_set_size(greeting, 284, 76);
    lv_obj_align(
        greeting, LV_ALIGN_TOP_MID, 0, 72
    );
    styleGlass(greeting);

    makeLabel(
        greeting,
        currentMode == Mode::OWNER
            ? "Welcome back!"
            : "Welcome to PICO",
        &lv_font_montserrat_18,
        PICO_TEXT
    );

    lv_obj_t *subtitle = makeLabel(
        greeting,
        "Personal AI Assistant",
        &lv_font_montserrat_14,
        PICO_MUTED
    );

    lv_obj_align(
        subtitle, LV_ALIGN_BOTTOM_LEFT, 0, -2
    );

    // App definitions
    struct AppItem {
        const char *name;
        const char *symbol;
        Page page;
        lv_color_t color;
    };

    static const AppItem ownerApps[] = {
        {"AI Assistant", "AI", Page::AI_ASSISTANT, PICO_PURPLE},
        {"Browser", "WEB", Page::BROWSER, PICO_BLUE},
        {"3D Models", "3D", Page::MODELS, PICO_CYAN},
        {"Games", "PLAY", Page::GAMES, PICO_ORANGE},
        {"File Manager", "FILE", Page::FILE_MANAGER, PICO_GREEN},
        {"Study Center", "BOOK", Page::STUDY, PICO_BLUE}
    };

    static const AppItem publicApps[] = {
        {"YouTube", "YT", Page::VIDEO_PLAYER, PICO_ORANGE},
        {"Google", "G", Page::BROWSER, PICO_BLUE},
        {"My Files", "FILE", Page::FILE_MANAGER, PICO_GREEN}
    };

    const AppItem *apps =
        currentMode == Mode::OWNER
            ? ownerApps : publicApps;

    int appCount =
        currentMode == Mode::OWNER ? 6 : 3;

    for (int i = 0; i < appCount; i++) {
        int col = i % 2;
        int row = i / 2;

        lv_obj_t *card = lv_button_create(screen);

        lv_obj_set_size(card, 136, 74);
        lv_obj_set_pos(
            card,
            16 + col * 148,
            158 + row * 82
        );

        lv_obj_set_style_radius(card, 17, 0);
        lv_obj_set_style_bg_color(card, PICO_WHITE, 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_border_color(card, PICO_BORDER, 0);
        lv_obj_set_style_shadow_width(card, 8, 0);
        lv_obj_set_style_shadow_color(
            card, lv_color_hex(0xB8C7DD), 0
        );
        lv_obj_set_style_shadow_opa(
            card, LV_OPA_20, 0
        );

        lv_obj_t *symbol = makeLabel(
            card,
            apps[i].symbol,
            &lv_font_montserrat_16,
            apps[i].color
        );

        lv_obj_align(
            symbol, LV_ALIGN_TOP_LEFT, 4, 2
        );

        lv_obj_t *name = makeLabel(
            card,
            apps[i].name,
            &lv_font_montserrat_14,
            PICO_TEXT
        );

        lv_obj_align(
            name, LV_ALIGN_BOTTOM_LEFT, 4, -2
        );

        lv_obj_add_event_cb(
            card,
            navigationEvent,
            LV_EVENT_CLICKED,
            (void *)(intptr_t)apps[i].page
        );
    }

    // Bottom controls
    lv_obj_t *bottom = lv_obj_create(screen);
    lv_obj_remove_style_all(bottom);
    lv_obj_set_size(bottom, 284, 44);
    lv_obj_align(
        bottom, LV_ALIGN_BOTTOM_MID, 0, -8
    );

    lv_obj_t *settings = makeButton(
        bottom, "SETTINGS", 132, 40,
        PICO_BLUE, PICO_PURPLE
    );

    lv_obj_align(
        settings, LV_ALIGN_LEFT_MID, 0, 0
    );

    lv_obj_add_event_cb(
        settings,
        navigationEvent,
        LV_EVENT_CLICKED,
        (void *)(intptr_t)Page::SETTINGS
    );

    lv_obj_t *network = makeButton(
        bottom, "NETWORK", 132, 40,
        PICO_CYAN, PICO_BLUE
    );

    lv_obj_align(
        network, LV_ALIGN_RIGHT_MID, 0, 0
    );

    lv_obj_add_event_cb(
        network,
        navigationEvent,
        LV_EVENT_CLICKED,
        (void *)(intptr_t)Page::NETWORK
    );
}
// ==================================================
// SETTINGS ITEMS
// ==================================================

static void addSettingsItem(
    lv_obj_t *parent,
    const char *title,
    const char *description,
    Page page,
    lv_color_t color
) {
    lv_obj_t *card = lv_button_create(parent);

    lv_obj_set_size(card, 278, 62);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_bg_color(card, PICO_WHITE, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, PICO_BORDER, 0);

    lv_obj_t *indicator = lv_obj_create(card);
    lv_obj_set_size(indicator, 7, 38);
    lv_obj_align(
        indicator, LV_ALIGN_LEFT_MID, 0, 0
    );

    lv_obj_set_style_radius(indicator, 5, 0);
    lv_obj_set_style_bg_color(indicator, color, 0);
    lv_obj_set_style_bg_opa(
        indicator, LV_OPA_COVER, 0
    );
    lv_obj_set_style_border_width(indicator, 0, 0);

    lv_obj_t *name = makeLabel(
        card, title,
        &lv_font_montserrat_14, PICO_TEXT
    );

    lv_obj_align(
        name, LV_ALIGN_TOP_LEFT, 16, 4
    );

    lv_obj_t *desc = makeLabel(
        card, description,
        &lv_font_montserrat_14, PICO_MUTED
    );

    lv_obj_align(
        desc, LV_ALIGN_BOTTOM_LEFT, 16, -3
    );

    lv_obj_add_event_cb(
        card,
        navigationEvent,
        LV_EVENT_CLICKED,
        (void *)(intptr_t)page
    );
}

// ==================================================
// SETTINGS SCREEN
// ==================================================

static void showSettings() {
    currentPage = Page::SETTINGS;

    lv_obj_t *scroll = makeScrollPage();
    addAppHeader(scroll, "Settings");

    addSettingsItem(
        scroll, "Network & Internet",
        "Wi-Fi, hotspot and network",
        Page::NETWORK, PICO_BLUE
    );

    addSettingsItem(
        scroll, "Connected Devices",
        "Bluetooth and device links",
        Page::BLUETOOTH, PICO_PURPLE
    );

    addSettingsItem(
        scroll, "Display",
        "Brightness and screen options",
        Page::DISPLAY_SETTINGS, PICO_CYAN
    );

    addSettingsItem(
        scroll, "Sound",
        "Volume and audio settings",
        Page::SOUND, PICO_GREEN
    );

    addSettingsItem(
        scroll, "Storage",
        "SD card and internal storage",
        Page::STORAGE, PICO_ORANGE
    );

    addSettingsItem(
        scroll, "Apps",
        "Installed PICO applications",
        Page::APPS, PICO_BLUE
    );

    addSettingsItem(
        scroll, "Security & Owner",
        "Owner and Public mode",
        Page::SECURITY, PICO_PURPLE
    );

    addSettingsItem(
        scroll, "Privacy & History",
        "Permissions and history",
        Page::PRIVACY, PICO_CYAN
    );

    addSettingsItem(
        scroll, "Power",
        "Power and energy options",
        Page::POWER, PICO_GREEN
    );

    addSettingsItem(
        scroll, "System",
        "Language and system controls",
        Page::SYSTEM, PICO_ORANGE
    );

    addSettingsItem(
        scroll, "About PICO",
        "Firmware and board information",
        Page::ABOUT, PICO_BLUE
    );
}

// ==================================================
// WIFI STATUS
// ==================================================

static void updateWiFiStatus() {
    if (wifiStatusLabel == nullptr) {
        return;
    }

    if (!WiFiManagerPico::isEnabled()) {
        lv_label_set_text(
            wifiStatusLabel, "Wi-Fi is OFF"
        );
        return;
    }

    if (WiFiManagerPico::isConnected()) {
        String status =
            "Connected: " +
            WiFiManagerPico::getSSID() +
            "\nIP: " +
            WiFiManagerPico::getIP();

        lv_label_set_text(
            wifiStatusLabel, status.c_str()
        );
    } else if (WiFiManagerPico::isConnecting()) {
        lv_label_set_text(
            wifiStatusLabel, "Connecting..."
        );
    } else {
        lv_label_set_text(
            wifiStatusLabel,
            "Wi-Fi ON | Not connected"
        );
    }
}

static void updateNetworkList() {
    if (networkList == nullptr) {
        return;
    }

    lv_obj_clean(networkList);

    if (!WiFiManagerPico::isEnabled()) {
        makeLabel(
            networkList, "Wi-Fi is OFF",
            &lv_font_montserrat_14, PICO_MUTED
        );
        return;
    }

    int count = WiFiManagerPico::getNetworkCount();

    if (count <= 0) {
        makeLabel(
            networkList,
            "No networks found. Press Scan.",
            &lv_font_montserrat_14,
            PICO_MUTED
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

        lv_obj_set_size(row, 252, 56);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_bg_color(row, PICO_BG, 0);
        lv_obj_set_style_bg_opa(
            row, LV_OPA_COVER, 0
        );
        lv_obj_set_style_border_color(
            row, PICO_BORDER, 0
        );
        lv_obj_set_style_border_width(row, 1, 0);

        lv_obj_t *name = makeLabel(
            row, ssid.c_str(),
            &lv_font_montserrat_14, PICO_TEXT
        );

        lv_obj_align(
            name, LV_ALIGN_TOP_LEFT, 4, 2
        );

        char info[64];

        snprintf(
            info, sizeof(info),
            "%d dBm | %d%% | %s",
            rssi, quality, qualityText
        );

        lv_obj_t *details = makeLabel(
            row, info,
            &lv_font_montserrat_14, PICO_MUTED
        );

        lv_obj_align(
            details, LV_ALIGN_BOTTOM_LEFT, 4, -2
        );
    }
}

// ==================================================
// WIFI EVENTS
// ==================================================

static void wifiToggleEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    bool enabled = WiFiManagerPico::isEnabled();

    WiFiManagerPico::setEnabled(!enabled);

    updateWiFiStatus();
    updateNetworkList();
}

static void wifiScanEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (!WiFiManagerPico::isEnabled()) {
        if (wifiStatusLabel) {
            lv_label_set_text(
                wifiStatusLabel,
                "Turn Wi-Fi ON first."
            );
        }
        return;
    }

    if (wifiStatusLabel) {
        lv_label_set_text(
            wifiStatusLabel,
            "Scanning networks..."
        );
    }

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

// ==================================================
// NETWORK PAGE
// ==================================================

static void showWiFi() {
    currentPage = Page::NETWORK;

    lv_obj_t *scroll = makeScrollPage();
    addAppHeader(scroll, "Network & Internet");

    lv_obj_t *status = lv_obj_create(scroll);
    lv_obj_set_size(status, 278, 76);
    styleCard(status);

    wifiStatusLabel = makeLabel(
        status,
        "Checking Wi-Fi...",
        &lv_font_montserrat_14,
        PICO_TEXT
    );

    lv_obj_align(
        wifiStatusLabel,
        LV_ALIGN_TOP_LEFT, 4, 4
    );

    lv_obj_t *toggle = makeButton(
        scroll, "WI-FI ON / OFF",
        278, 42, PICO_BLUE, PICO_CYAN
    );

    lv_obj_add_event_cb(
        toggle, wifiToggleEvent,
        LV_EVENT_CLICKED, nullptr
    );

    lv_obj_t *scan = makeButton(
        scroll, "SCAN NETWORKS",
        278, 42, PICO_PURPLE, PICO_BLUE
    );

    lv_obj_add_event_cb(
        scan, wifiScanEvent,
        LV_EVENT_CLICKED, nullptr
    );

    lv_obj_t *disconnect = makeButton(
        scroll, "DISCONNECT",
        278, 42, PICO_ORANGE, PICO_PURPLE
    );

    lv_obj_add_event_cb(
        disconnect, disconnectEvent,
        LV_EVENT_CLICKED, nullptr
    );

    makeLabel(
        scroll, "Available Networks",
        &lv_font_montserrat_16, PICO_TEXT
    );

    networkList = lv_obj_create(scroll);
    lv_obj_set_size(networkList, 278, 220);

    lv_obj_set_style_bg_color(
        networkList, PICO_WHITE, 0
    );
    lv_obj_set_style_bg_opa(
        networkList, LV_OPA_COVER, 0
    );
    lv_obj_set_style_radius(
        networkList, 16, 0
    );
    lv_obj_set_style_border_color(
        networkList, PICO_BORDER, 0
    );
    lv_obj_set_style_border_width(
        networkList, 1, 0
    );
    lv_obj_set_style_pad_all(
        networkList, 8, 0
    );
    lv_obj_set_style_pad_row(
        networkList, 6, 0
    );
    lv_obj_set_flex_flow(
        networkList, LV_FLEX_FLOW_COLUMN
    );

    updateWiFiStatus();
    updateNetworkList();
}
// ==================================================
// PAGE TITLES
// ==================================================

static const char *getPageTitle(Page page) {
    switch (page) {
        case Page::AI_ASSISTANT: return "AI Assistant";
        case Page::BROWSER: return "Browser";
        case Page::FILE_MANAGER: return "File Manager";
        case Page::GALLERY: return "Gallery";
        case Page::VIDEO_PLAYER: return "Video Player";
        case Page::MUSIC_PLAYER: return "Music Player";
        case Page::GAMES: return "Games";
        case Page::MODELS: return "3D Models";
        case Page::STUDY: return "Study Center";
        case Page::NOTES: return "Notes";
        case Page::CALCULATOR: return "Calculator";
        case Page::CALENDAR: return "Calendar";
        case Page::CLOCK: return "Clock";
        case Page::WEATHER: return "Weather";
        case Page::BLUETOOTH: return "Connected Devices";
        case Page::DISPLAY_SETTINGS: return "Display";
        case Page::SOUND: return "Sound";
        case Page::STORAGE: return "Storage";
        case Page::APPS: return "Applications";
        case Page::SECURITY: return "Security & Owner";
        case Page::PRIVACY: return "Privacy & History";
        case Page::POWER: return "Power";
        case Page::SYSTEM: return "System";
        case Page::ABOUT: return "About PICO";
        default: return "PICO";
    }
}

// ==================================================
// INFORMATION CARDS
// ==================================================

static void addInfoCard(
    lv_obj_t *parent,
    const char *heading,
    const char *description,
    lv_color_t color
) {
    lv_obj_t *card = lv_obj_create(parent);

    lv_obj_set_size(card, 278, 82);
    styleCard(card);

    lv_obj_t *indicator = lv_obj_create(card);

    lv_obj_set_size(indicator, 7, 48);
    lv_obj_align(
        indicator, LV_ALIGN_LEFT_MID, 0, 0
    );

    lv_obj_set_style_radius(indicator, 5, 0);
    lv_obj_set_style_bg_color(indicator, color, 0);
    lv_obj_set_style_bg_opa(
        indicator, LV_OPA_COVER, 0
    );
    lv_obj_set_style_border_width(indicator, 0, 0);

    lv_obj_t *title = makeLabel(
        card, heading,
        &lv_font_montserrat_14, PICO_TEXT
    );

    lv_obj_align(
        title, LV_ALIGN_TOP_LEFT, 16, 2
    );

    lv_obj_t *desc = makeLabel(
        card, description,
        &lv_font_montserrat_14, PICO_MUTED
    );

    lv_label_set_long_mode(
        desc, LV_LABEL_LONG_WRAP
    );
    lv_obj_set_width(desc, 235);

    lv_obj_align(
        desc, LV_ALIGN_BOTTOM_LEFT, 16, -2
    );
}

// ==================================================
// OWNER / PUBLIC MODE
// ==================================================

static void ownerModeEvent(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        setMode(Mode::OWNER);
    }
}

static void publicModeEvent(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        setMode(Mode::PUBLIC);
    }
}

// ==================================================
// GENERIC APPLICATION PAGES
// ==================================================

static void showGenericPage(Page page) {
    currentPage = page;

    lv_obj_t *scroll = makeScrollPage();

    addAppHeader(
        scroll,
        getPageTitle(page)
    );

    switch (page) {

        case Page::AI_ASSISTANT:
            addInfoCard(
                scroll, "PICO AI",
                "Online AI connection is pending.",
                PICO_PURPLE
            );
            addInfoCard(
                scroll, "Text Assistant",
                "AI conversation interface is pending.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "Voice Assistant",
                "Microphone and speaker are not installed yet.",
                PICO_CYAN
            );
            break;

        case Page::BROWSER:
            addInfoCard(
                scroll, "Web Browser",
                "Browser engine and page rendering are pending.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "Downloads",
                "Files will be saved to the SD card Downloads folder.",
                PICO_GREEN
            );
            break;

        case Page::FILE_MANAGER:
            addInfoCard(
                scroll, "Internal Storage",
                "PICO internal flash storage.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "SD Card",
                "SD card access requires successful initialization.",
                PICO_GREEN
            );
            addInfoCard(
                scroll, "Downloads",
                "/PICO/Downloads",
                PICO_PURPLE
            );
            addInfoCard(
                scroll, "File Operations",
                "Copy, move, rename and delete backend is pending.",
                PICO_ORANGE
            );
            break;

        case Page::GALLERY:
            addInfoCard(
                scroll, "Photos",
                "Browse photos stored on the SD card.",
                PICO_PURPLE
            );
            addInfoCard(
                scroll, "Wallpapers",
                "Wallpaper selection is pending.",
                PICO_BLUE
            );
            break;

        case Page::VIDEO_PLAYER:
            addInfoCard(
                scroll, "Video Library",
                "Compatible SD card video playback is pending.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "Playback",
                "Codec and performance support must be tested.",
                PICO_PURPLE
            );
            break;

        case Page::MUSIC_PLAYER:
            addInfoCard(
                scroll, "Music Library",
                "Audio browsing and playback are pending.",
                PICO_GREEN
            );
            addInfoCard(
                scroll, "Audio Output",
                "Speaker hardware is not installed yet.",
                PICO_CYAN
            );
            break;

        case Page::GAMES:
            addInfoCard(
                scroll, "PICO Games",
                "Lightweight games will be stored on SD card.",
                PICO_PURPLE
            );
            addInfoCard(
                scroll, "Game Packages",
                "Custom PICO packages only, not Android APKs.",
                PICO_BLUE
            );
            break;

        case Page::MODELS:
            addInfoCard(
                scroll, "3D Model Library",
                "Lightweight 3D model support is pending.",
                PICO_CYAN
            );
            break;

        case Page::STUDY:
            addInfoCard(
                scroll, "Study Materials",
                "Offline study files will be stored on SD card.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "Class 9 Library",
                "Study content and offline search are pending.",
                PICO_GREEN
            );
            break;

        case Page::NOTES:
            addInfoCard(
                scroll, "My Notes",
                "Note creation and saving are pending.",
                PICO_PURPLE
            );
            break;

        case Page::CALCULATOR:
            addInfoCard(
                scroll, "Calculator",
                "Calculator functions are pending.",
                PICO_BLUE
            );
            break;

        case Page::CALENDAR:
            addInfoCard(
                scroll, "Calendar",
                "Calendar and event storage are pending.",
                PICO_CYAN
            );
            break;

        case Page::CLOCK: {
            char uptime[48];

            snprintf(
                uptime, sizeof(uptime),
                "Device uptime: %lu seconds",
                millis() / 1000UL
            );

            addInfoCard(
                scroll, "Device Clock",
                uptime,
                PICO_GREEN
            );
            break;
        }

        case Page::WEATHER:
            addInfoCard(
                scroll, "Weather",
                "Internet weather service is pending.",
                PICO_BLUE
            );
            break;

        case Page::BLUETOOTH:
            addInfoCard(
                scroll, "Bluetooth",
                "Bluetooth device integration is pending.",
                PICO_PURPLE
            );
            break;

        case Page::DISPLAY_SETTINGS:
            addInfoCard(
                scroll, "Brightness",
                "Backlight brightness control needs integration.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "Wallpaper",
                "Wallpaper selection will use Gallery.",
                PICO_PURPLE
            );
            addInfoCard(
                scroll, "Screen Timeout",
                "Display sleep control is pending.",
                PICO_CYAN
            );
            break;

        case Page::SOUND:
            addInfoCard(
                scroll, "Media Volume",
                "Speaker hardware is not installed yet.",
                PICO_GREEN
            );
            addInfoCard(
                scroll, "Microphone",
                "Microphone hardware is not installed yet.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "System Sounds",
                "Audio integration is pending.",
                PICO_PURPLE
            );
            break;

        case Page::STORAGE:
            addInfoCard(
                scroll, "SD Card",
                "Storage status requires successful SD initialization.",
                PICO_GREEN
            );
            addInfoCard(
                scroll, "Internal Flash",
                "Firmware and internal storage.",
                PICO_BLUE
            );
            break;

        case Page::APPS:
            addInfoCard(
                scroll, "PICO Applications",
                "Application management is pending.",
                PICO_PURPLE
            );
            break;

        case Page::SECURITY: {
            addInfoCard(
                scroll, "Owner Mode",
                "Full PICO interface.",
                PICO_BLUE
            );

            lv_obj_t *ownerButton = makeButton(
                scroll,
                "SWITCH TO OWNER MODE",
                278, 44, PICO_BLUE, PICO_PURPLE
            );

            lv_obj_add_event_cb(
                ownerButton,
                ownerModeEvent,
                LV_EVENT_CLICKED,
                nullptr
            );

            lv_obj_t *publicButton = makeButton(
                scroll,
                "SWITCH TO PUBLIC MODE",
                278, 44, PICO_GREEN, PICO_CYAN
            );

            lv_obj_add_event_cb(
                publicButton,
                publicModeEvent,
                LV_EVENT_CLICKED,
                nullptr
            );

            addInfoCard(
                scroll, "Permissions",
                "Owner recognition and permissions are pending.",
                PICO_ORANGE
            );
            break;
        }

        case Page::PRIVACY:
            addInfoCard(
                scroll, "Conversation History",
                "History storage and deletion controls are pending.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "Permissions",
                "App permission management is pending.",
                PICO_PURPLE
            );
            break;

        case Page::POWER:
            addInfoCard(
                scroll, "Power Status",
                "Power and battery monitoring integration is pending.",
                PICO_GREEN
            );
            break;

        case Page::SYSTEM:
            addInfoCard(
                scroll, "Language",
                "Bengali and English interface support.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "Restart",
                "Restart controls will be added after testing.",
                PICO_ORANGE
            );
            break;

        case Page::ABOUT:
            addInfoCard(
                scroll, "PICO Firmware",
                "Personal Intelligence & Creative Operator.",
                PICO_PURPLE
            );
            addInfoCard(
                scroll, "Board",
                "ESP32-S3 touchscreen device.",
                PICO_BLUE
            );
            addInfoCard(
                scroll, "Display",
                "320 x 480 touchscreen.",
                PICO_CYAN
            );
            break;

        default:
            addInfoCard(
                scroll, "Coming Soon",
                "This feature is not implemented yet.",
                PICO_BLUE
            );
            break;
    }
}
// ==================================================
// PAGE RENDERER
// ==================================================

static void renderPage(Page page) {
    switch (page) {
        case Page::HOME:
            showHome();
            break;

        case Page::SETTINGS:
            showSettings();
            break;

        case Page::NETWORK:
            showWiFi();
            break;

        default:
            showGenericPage(page);
            break;
    }
}

// ==================================================
// PUBLIC NAVIGATION API
// ==================================================

void openPage(Page page) {
    if (!displayReady) {
        return;
    }

    if (
        currentMode == Mode::PUBLIC &&
        page != Page::HOME &&
        page != Page::BROWSER &&
        page != Page::VIDEO_PLAYER &&
        page != Page::FILE_MANAGER &&
        page != Page::SETTINGS &&
        page != Page::NETWORK
    ) {
        return;
    }

    previousPage = currentPage;
    currentPage = page;

    renderPage(page);
}

void goHome() {
    if (!displayReady) {
        return;
    }

    previousPage = currentPage;
    currentPage = Page::HOME;

    showHome();
}

void goBack() {
    if (!displayReady || currentPage == Page::HOME) {
        return;
    }

    Page target = previousPage;

    if (target == currentPage) {
        target = Page::HOME;
    }

    currentPage = target;
    renderPage(target);
}

Page getCurrentPage() {
    return currentPage;
}

// ==================================================
// DISPLAY INITIALIZATION
// ==================================================

void begin() {
    Serial.println("[PICO] Starting display...");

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
        Serial.println(
            "[PICO] Display initialization failed!"
        );
        return;
    }

    // BLACK is intentionally the Arduino_GFX color macro.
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
        Serial.println(
            "[PICO] Buffer allocation failed!"
        );
        return;
    }

    lvDisplay = lv_display_create(
        SCREEN_W, SCREEN_H
    );

    if (lvDisplay == nullptr) {
        Serial.println(
            "[PICO] Display creation failed!"
        );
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
        touch.setRotation(
            0, SCREEN_W, SCREEN_H
        );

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

            Serial.println(
                "[PICO] Touch registered."
            );
        } else {
            touchReady = false;
        }
    }

    displayReady = true;
    currentPage = Page::HOME;
    previousPage = Page::HOME;

    showHome();

    Serial.println("[PICO] UI ready.");
}

// ==================================================
// MAIN UPDATE
// ==================================================

void update() {
    if (!displayReady) {
        return;
    }

    lv_timer_handler();
    delay(5);
}

// ==================================================
// MODE CONTROL
// ==================================================

void setMode(Mode mode) {
    currentMode = mode;

    if (displayReady) {
        previousPage = Page::HOME;
        showHome();
    }
}

Mode getMode() {
    return currentMode;
}

} // namespace PicoUI
