#include "pico_theme.h"
#include "pico_ui.h"
#include "JC3248W535_Touch.h"
#include "wifi_manager.h"
#include "wifi_signal_tools.h"
#include "pico_file_manager.h"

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
// SETTINGS SCREEN
// ==================================================

static void showSettings() {
    currentPage = Page::SETTINGS;

    lv_obj_t *scroll = makeScrollPage();
    addAppHeader(scroll, "Settings");

    struct SettingItem {
        const char *name;
        const char *description;
        Page page;
        lv_color_t color;
    };

    static const SettingItem items[] = {
        {
            "Network & Internet",
            "Wi-Fi and network settings",
            Page::NETWORK,
            PICO_BLUE
        },
        {
            "Connected Devices",
            "Manage connected devices",
            Page::BLUETOOTH,
            PICO_CYAN
        },
        {
            "Display",
            "Screen and brightness settings",
            Page::DISPLAY,
            PICO_PURPLE
        },
        {
            "Sound",
            "Volume and audio settings",
            Page::SOUND,
            PICO_GREEN
        },
        {
            "Storage",
            "Internal and SD card storage",
            Page::STORAGE,
            PICO_ORANGE
        },
        {
            "Apps",
            "Manage PICO applications",
            Page::APPS,
            PICO_BLUE
        },
        {
            "Security & Owner",
            "Owner and public mode",
            Page::SECURITY,
            PICO_PURPLE
        },
        {
            "Privacy & History",
            "Privacy and conversation history",
            Page::PRIVACY,
            PICO_CYAN
        },
        {
            "Power",
            "Power management",
            Page::POWER,
            PICO_ORANGE
        },
        {
            "System",
            "System information and maintenance",
            Page::SYSTEM,
            PICO_GREEN
        },
        {
            "About PICO",
            "Device and firmware information",
            Page::ABOUT,
            PICO_BLUE
        }
    };

    for (size_t i = 0;
         i < sizeof(items) / sizeof(items[0]);
         i++) {

        lv_obj_t *card = lv_button_create(scroll);

        lv_obj_set_width(card, 278);
        lv_obj_set_height(card, 66);

        lv_obj_set_style_radius(card, 15, 0);
        lv_obj_set_style_bg_color(
            card, PICO_WHITE, 0
        );
        lv_obj_set_style_bg_opa(
            card, LV_OPA_COVER, 0
        );
        lv_obj_set_style_border_width(
            card, 1, 0
        );
        lv_obj_set_style_border_color(
            card, PICO_BORDER, 0
        );
        lv_obj_set_style_pad_all(card, 9, 0);

        lv_obj_t *title = makeLabel(
            card,
            items[i].name,
            &lv_font_montserrat_14,
            items[i].color
        );

        lv_obj_align(
            title, LV_ALIGN_TOP_LEFT, 2, 2
        );

        lv_obj_t *description = makeLabel(
            card,
            items[i].description,
            &lv_font_montserrat_12,
            PICO_MUTED
        );

        lv_obj_align(
            description, LV_ALIGN_BOTTOM_LEFT, 2, -2
        );

        lv_obj_add_event_cb(
            card,
            navigationEvent,
            LV_EVENT_CLICKED,
            (void *)(intptr_t)items[i].page
        );
    }
}

// ==================================================
// WI-FI STATUS
// ==================================================

static void updateWiFiStatus() {
    if (wifiStatusLabel == nullptr) {
        return;
    }

    if (!WiFiManagerPico::isEnabled()) {
        lv_label_set_text(
            wifiStatusLabel,
            "Wi-Fi is turned off"
        );
        return;
    }

    if (WiFiManagerPico::isConnecting()) {
        lv_label_set_text(
            wifiStatusLabel,
            "Connecting to Wi-Fi..."
        );
        return;
    }

    if (WiFiManagerPico::isConnected()) {
        String ssid = WiFiManagerPico::getSSID();
        String ip = WiFiManagerPico::getIP();

        char status[128];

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

        return;
    }

    lv_label_set_text(
        wifiStatusLabel,
        "Not connected to any network"
    );
}

// ==================================================
// WI-FI NETWORK LIST
// ==================================================

static void updateNetworkList() {
    if (networkList == nullptr) {
        return;
    }

    lv_obj_clean(networkList);

    if (!WiFiManagerPico::isEnabled()) {
        lv_obj_t *label = makeLabel(
            networkList,
            "Turn on Wi-Fi to find networks.",
            &lv_font_montserrat_14,
            PICO_MUTED
        );

        lv_obj_center(label);
        return;
    }

    int count = WiFiManagerPico::getNetworkCount();

    if (count <= 0) {
        lv_obj_t *label = makeLabel(
            networkList,
            "No networks found. Tap Scan.",
            &lv_font_montserrat_14,
            PICO_MUTED
        );

        lv_obj_center(label);
        return;
    }

    for (int i = 0; i < count; i++) {
        String ssid =
            WiFiManagerPico::getNetworkSSID(i);

        int rssi =
            WiFiManagerPico::getNetworkRSSI(i);

        int quality =
            WiFiSignalTools::getQuality(rssi);

        const char *qualityText =
            WiFiSignalTools::getQualityText(rssi);

        char line[128];

        snprintf(
            line,
            sizeof(line),
            "%s  |  %d%%  |  %s",
            ssid.c_str(),
            quality,
            qualityText
        );

        lv_obj_t *item = lv_obj_create(networkList);

        lv_obj_set_width(item, 258);
        lv_obj_set_height(item, 48);

        lv_obj_set_style_radius(item, 12, 0);
        lv_obj_set_style_bg_color(
            item, PICO_WHITE, 0
        );
        lv_obj_set_style_bg_opa(
            item, LV_OPA_COVER, 0
        );
        lv_obj_set_style_border_width(
            item, 1, 0
        );
        lv_obj_set_style_border_color(
            item, PICO_BORDER, 0
        );
        lv_obj_set_style_pad_all(item, 8, 0);

        lv_obj_t *networkLabel = makeLabel(
            item,
            line,
            &lv_font_montserrat_12,
            PICO_TEXT
        );

        lv_obj_center(networkLabel);
    }
}

// ==================================================
// WI-FI CONTROL EVENTS
// ==================================================

static void wifiToggleEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (WiFiManagerPico::isEnabled()) {
        WiFiManagerPico::disable();
    } else {
        WiFiManagerPico::enable();
    }

    updateWiFiStatus();
    updateNetworkList();
}

static void wifiScanEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (!WiFiManagerPico::isEnabled()) {
        return;
    }

    WiFiManagerPico::scan();

    updateWiFiStatus();
    updateNetworkList();
}

static void wifiDisconnectEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    WiFiManagerPico::disconnect();

    updateWiFiStatus();
    updateNetworkList();
}

// ==================================================
// WI-FI SCREEN
// ==================================================

static void showWiFi() {
    currentPage = Page::NETWORK;

    lv_obj_t *scroll = makeScrollPage();

    addAppHeader(
        scroll,
        "Network & Internet"
    );

    // Wi-Fi status card
    lv_obj_t *statusCard = lv_obj_create(scroll);

    lv_obj_set_size(statusCard, 278, 88);
    styleCard(statusCard);

    makeLabel(
        statusCard,
        "Wi-Fi Status",
        &lv_font_montserrat_16,
        PICO_TEXT
    );

    wifiStatusLabel = makeLabel(
        statusCard,
        "Checking Wi-Fi...",
        &lv_font_montserrat_12,
        PICO_MUTED
    );

    lv_obj_align(
        wifiStatusLabel,
        LV_ALIGN_BOTTOM_LEFT,
        0,
        -2
    );

    // Wi-Fi control buttons
    lv_obj_t *toggleButton = makeButton(
        scroll,
        "ON / OFF",
        132,
        42,
        PICO_BLUE,
        PICO_PURPLE
    );

    lv_obj_add_event_cb(
        toggleButton,
        wifiToggleEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t *scanButton = makeButton(
        scroll,
        "SCAN NETWORKS",
        132,
        42,
        PICO_CYAN,
        PICO_BLUE
    );

    lv_obj_add_event_cb(
        scanButton,
        wifiScanEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t *disconnectButton = makeButton(
        scroll,
        "DISCONNECT",
        132,
        42,
        PICO_ORANGE,
        PICO_PURPLE
    );

    lv_obj_add_event_cb(
        disconnectButton,
        wifiDisconnectEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Available networks heading
    makeLabel(
        scroll,
        "Available Networks",
        &lv_font_montserrat_16,
        PICO_TEXT
    );

    networkList = lv_obj_create(scroll);

    lv_obj_set_width(networkList, 278);
    lv_obj_set_height(networkList, LV_SIZE_CONTENT);

    lv_obj_set_style_bg_opa(
        networkList, LV_OPA_TRANSP, 0
    );
    lv_obj_set_style_border_width(
        networkList, 0, 0
    );
    lv_obj_set_style_pad_all(
        networkList, 0, 0
    );
    lv_obj_set_style_pad_row(
        networkList, 7, 0
    );

    lv_obj_set_flex_flow(
        networkList,
        LV_FLEX_FLOW_COLUMN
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
        case Page::BROWSER:      return "Browser";
        case Page::GALLERY:      return "Gallery";
        case Page::VIDEO_PLAYER: return "Video Player";
        case Page::MUSIC_PLAYER: return "Music Player";
        case Page::GAMES:        return "Games";
        case Page::MODELS:       return "3D Models";
        case Page::STUDY:        return "Study Center";
        case Page::NOTES:        return "Notes";
        case Page::CALCULATOR:   return "Calculator";
        case Page::CALENDAR:     return "Calendar";
        case Page::CLOCK:        return "Clock";
        case Page::WEATHER:      return "Weather";
        case Page::BLUETOOTH:    return "Connected Devices";
        case Page::DISPLAY:      return "Display";
        case Page::SOUND:        return "Sound";
        case Page::STORAGE:      return "Storage";
        case Page::APPS:         return "Apps";
        case Page::SECURITY:     return "Security & Owner";
        case Page::PRIVACY:      return "Privacy & History";
        case Page::POWER:        return "Power";
        case Page::SYSTEM:       return "System";
        case Page::ABOUT:        return "About PICO";
        case Page::FILE_MANAGER: return "File Manager";
        default:                 return "PICO";
    }
}

// ==================================================
// INFORMATION CARD
// ==================================================

static void addInfoCard(
    lv_obj_t *parent,
    const char *title,
    const char *description,
    lv_color_t accent
) {
    lv_obj_t *card = lv_obj_create(parent);

    lv_obj_set_width(card, 278);
    lv_obj_set_height(card, 76);

    styleCard(card);

    lv_obj_t *heading = makeLabel(
        card,
        title,
        &lv_font_montserrat_16,
        accent
    );

    lv_obj_align(
        heading,
        LV_ALIGN_TOP_LEFT,
        0,
        0
    );

    lv_obj_t *body = makeLabel(
        card,
        description,
        &lv_font_montserrat_12,
        PICO_MUTED
    );

    lv_label_set_long_mode(
        body,
        LV_LABEL_LONG_WRAP
    );

    lv_obj_set_width(body, 250);

    lv_obj_align(
        body,
        LV_ALIGN_BOTTOM_LEFT,
        0,
        0
    );
}

// ==================================================
// OWNER / PUBLIC MODE EVENTS
// ==================================================

static void ownerModeEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    currentMode = Mode::OWNER;
    goHome();
}

static void publicModeEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    currentMode = Mode::PUBLIC;
    goHome();
}

// ==================================================
// GENERIC PAGE
// ==================================================

static void showGenericPage(Page page) {
    currentPage = page;

    lv_obj_t *scroll = makeScrollPage();

    addAppHeader(
        scroll,
        getPageTitle(page)
    );

    switch (page) {

        // ------------------------------------------
        // AI ASSISTANT
        // ------------------------------------------

        case Page::AI_ASSISTANT:
            addInfoCard(
                scroll,
                "PICO AI",
                "Your Personal Intelligence & Creative Operator.",
                PICO_PURPLE
            );

            addInfoCard(
                scroll,
                "Voice Assistant",
                "Microphone and speaker hardware will be configured later.",
                PICO_BLUE
            );

            addInfoCard(
                scroll,
                "Cloud AI",
                "Internet-based AI services will be integrated later.",
                PICO_CYAN
            );
            break;

        // ------------------------------------------
        // BROWSER
        // ------------------------------------------

        case Page::BROWSER:
            addInfoCard(
                scroll,
                "Web Browser",
                "Internet browsing support is planned for a future module.",
                PICO_BLUE
            );

            addInfoCard(
                scroll,
                "Search",
                "Search the web using an internet connection.",
                PICO_CYAN
            );
            break;

        // ------------------------------------------
        // GALLERY
        // ------------------------------------------

        case Page::GALLERY:
            addInfoCard(
                scroll,
                "Photos",
                "Browse supported image files stored on the SD card.",
                PICO_PURPLE
            );
            break;

        // ------------------------------------------
        // VIDEO PLAYER
        // ------------------------------------------

        case Page::VIDEO_PLAYER:
            addInfoCard(
                scroll,
                "Video Player",
                "Video playback module is planned.",
                PICO_ORANGE
            );

            addInfoCard(
                scroll,
                "Supported Media",
                "Video format and playback support will be added later.",
                PICO_BLUE
            );
            break;

        // ------------------------------------------
        // MUSIC PLAYER
        // ------------------------------------------

        case Page::MUSIC_PLAYER:
            addInfoCard(
                scroll,
                "Music Player",
                "Audio playback module is planned.",
                PICO_GREEN
            );
            break;

        // ------------------------------------------
        // GAMES
        // ------------------------------------------

        case Page::GAMES:
            addInfoCard(
                scroll,
                "PICO Games",
                "Lightweight games designed for ESP32-S3.",
                PICO_PURPLE
            );

            addInfoCard(
                scroll,
                "Game Library",
                "Game installation and management will be added later.",
                PICO_BLUE
            );
            break;

        // ------------------------------------------
        // 3D MODELS
        // ------------------------------------------

        case Page::MODELS:
            addInfoCard(
                scroll,
                "3D Model Viewer",
                "Lightweight 3D model support is planned.",
                PICO_CYAN
            );

            addInfoCard(
                scroll,
                "Model Library",
                "Store supported models on the SD card.",
                PICO_PURPLE
            );
            break;

        // ------------------------------------------
        // STUDY CENTER
        // ------------------------------------------

        case Page::STUDY:
            addInfoCard(
                scroll,
                "Study Center",
                "Offline study materials will be stored on the SD card.",
                PICO_BLUE
            );

            addInfoCard(
                scroll,
                "Class 9 Materials",
                "School subjects and reference materials are planned.",
                PICO_GREEN
            );
            break;

        // ------------------------------------------
        // NOTES
        // ------------------------------------------

        case Page::NOTES:
            addInfoCard(
                scroll,
                "Notes",
                "Create and manage text notes.",
                PICO_CYAN
            );
            break;

        // ------------------------------------------
        // CALCULATOR
        // ------------------------------------------

        case Page::CALCULATOR:
            addInfoCard(
                scroll,
                "Calculator",
                "Calculator interface will be added later.",
                PICO_BLUE
            );
            break;

        // ------------------------------------------
        // CALENDAR
        // ------------------------------------------

        case Page::CALENDAR:
            addInfoCard(
                scroll,
                "Calendar",
                "Calendar and reminders are planned.",
                PICO_PURPLE
            );
            break;

        // ------------------------------------------
        // CLOCK
        // ------------------------------------------

        case Page::CLOCK: {
            char uptimeText[80];

            unsigned long seconds = millis() / 1000;

            unsigned long hours = seconds / 3600;
            unsigned long minutes = (seconds % 3600) / 60;
            unsigned long remainingSeconds = seconds % 60;

            snprintf(
                uptimeText,
                sizeof(uptimeText),
                "Device uptime: %lu:%02lu:%02lu",
                hours,
                minutes,
                remainingSeconds
            );

            addInfoCard(
                scroll,
                "Device Clock",
                uptimeText,
                PICO_CYAN
            );
            break;
        }

        // ------------------------------------------
        // WEATHER
        // ------------------------------------------

        case Page::WEATHER:
            addInfoCard(
                scroll,
                "Weather",
                "Weather information requires an internet connection.",
                PICO_BLUE
            );
            break;

        // ------------------------------------------
        // CONNECTED DEVICES
        // ------------------------------------------

        case Page::BLUETOOTH:
            addInfoCard(
                scroll,
                "Connected Devices",
                "Bluetooth and external device support will be configured later.",
                PICO_CYAN
            );
            break;

        // ------------------------------------------
        // DISPLAY SETTINGS
        // ------------------------------------------

        case Page::DISPLAY:
            addInfoCard(
                scroll,
                "Brightness",
                "Display brightness control will be added.",
                PICO_ORANGE
            );

            addInfoCard(
                scroll,
                "Screen",
                "Screen appearance and display settings.",
                PICO_BLUE
            );
            break;

        // ------------------------------------------
        // SOUND SETTINGS
        // ------------------------------------------

        case Page::SOUND:
            addInfoCard(
                scroll,
                "Volume",
                "Volume controls will be available after audio hardware is installed.",
                PICO_GREEN
            );

            addInfoCard(
                scroll,
                "Audio Devices",
                "Microphone and speaker configuration is planned.",
                PICO_PURPLE
            );
            break;

        // ------------------------------------------
        // FILE MANAGER
        // ------------------------------------------

        case Page::FILE_MANAGER:
            PicoFileManager::show(scroll);
            break;

        // ------------------------------------------
        // STORAGE
        // ------------------------------------------

        case Page::STORAGE:
            addInfoCard(
                scroll,
                "SD Card",
                "SD card storage information.",
                PICO_GREEN
            );

            addInfoCard(
                scroll,
                "Storage Manager",
                "File storage and management services.",
                PICO_BLUE
            );
            break;
                // ------------------------------------------
        // APPS
        // ------------------------------------------

        case Page::APPS:
            addInfoCard(
                scroll,
                "Applications",
                "Manage installed PICO applications.",
                PICO_BLUE
            );

            addInfoCard(
                scroll,
                "App Storage",
                "Application data will be stored on the SD card where possible.",
                PICO_GREEN
            );
            break;

        // ------------------------------------------
        // SECURITY & OWNER
        // ------------------------------------------

        case Page::SECURITY:
        {
            addInfoCard(
                scroll,
                "User Mode",
                "Choose between Owner Mode and Public Mode.",
                PICO_PURPLE
            );

            lv_obj_t *ownerButton = makeButton(
                scroll,
                "OWNER MODE",
                278,
                46,
                PICO_BLUE,
                PICO_PURPLE
            );

            lv_obj_add_event_cb(
                ownerButton,
                ownerModeEvent,
                LV_EVENT_CLICKED,
                nullptr
            );

            lv_obj_t *publicButton = makeButton(
                scroll,
                "PUBLIC MODE",
                278,
                46,
                PICO_CYAN,
                PICO_BLUE
            );

            lv_obj_add_event_cb(
                publicButton,
                publicModeEvent,
                LV_EVENT_CLICKED,
                nullptr
            );
            break;
        }

        // ------------------------------------------
        // PRIVACY & HISTORY
        // ------------------------------------------

        case Page::PRIVACY:
            addInfoCard(
                scroll,
                "Privacy",
                "Privacy controls and permission management are planned.",
                PICO_PURPLE
            );

            addInfoCard(
                scroll,
                "Conversation History",
                "PICO conversation history will use SD card storage.",
                PICO_BLUE
            );
            break;

        // ------------------------------------------
        // POWER
        // ------------------------------------------

        case Page::POWER:
            addInfoCard(
                scroll,
                "Power Management",
                "Power status and power-saving controls are planned.",
                PICO_ORANGE
            );

            addInfoCard(
                scroll,
                "Power Button",
                "Physical power button support will be configured.",
                PICO_GREEN
            );
            break;

        // ------------------------------------------
        // SYSTEM
        // ------------------------------------------

        case Page::SYSTEM:
            addInfoCard(
                scroll,
                "System",
                "PICO system information and maintenance.",
                PICO_BLUE
            );

            addInfoCard(
                scroll,
                "Memory",
                "ESP32-S3 RAM and PSRAM monitoring will be added.",
                PICO_CYAN
            );
            break;

        // ------------------------------------------
        // ABOUT PICO
        // ------------------------------------------

        case Page::ABOUT:
            addInfoCard(
                scroll,
                "PICO",
                "Personal Intelligence & Creative Operator.",
                PICO_PURPLE
            );

            addInfoCard(
                scroll,
                "Hardware",
                "ESP32-S3 touchscreen development board.",
                PICO_BLUE
            );

            addInfoCard(
                scroll,
                "Firmware",
                "PICO firmware.",
                PICO_GREEN
            );
            break;

        // ------------------------------------------
        // DEFAULT
        // ------------------------------------------

        default:
            addInfoCard(
                scroll,
                "Coming Soon",
                "This feature will be added in a future update.",
                PICO_MUTED
            );
            break;
    }
}

// ==================================================
// PAGE RENDERING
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
    if (page == currentPage) {
        return;
    }

    previousPage = currentPage;
    currentPage = page;

    renderPage(page);
}

void goHome() {
    previousPage = currentPage;
    currentPage = Page::HOME;

    renderPage(Page::HOME);
}

void goBack() {
    if (currentPage == Page::HOME) {
        return;
    }

    Page destination = previousPage;

    if (destination == currentPage) {
        destination = Page::HOME;
    }

    currentPage = destination;
    renderPage(destination);
}

Page getCurrentPage() {
    return currentPage;
}

// ==================================================
// PICO UI INITIALIZATION
// ==================================================

void begin() {

    // Backlight initialization
    pinMode(PicoBoard::PIN_BACKLIGHT, OUTPUT);
    digitalWrite(
        PicoBoard::PIN_BACKLIGHT,
        HIGH
    );

    // Display bus initialization
    bus = new Arduino_ESP32QSPI(
        PicoBoard::PIN_LCD_CS,
        PicoBoard::PIN_LCD_SCK,
        PicoBoard::PIN_LCD_D0,
        PicoBoard::PIN_LCD_D1,
        PicoBoard::PIN_LCD_D2,
        PicoBoard::PIN_LCD_D3
    );

    if (bus == nullptr) {
        Serial.println(
            "[PICO UI] Display bus allocation failed"
        );
        return;
    }

    // AXS15231B display initialization
    panel = new Arduino_AXS15231B(
        bus,
        GFX_NOT_DEFINED,
        0,
        false,
        PicoBoard::SCREEN_WIDTH,
        PicoBoard::SCREEN_HEIGHT
    );

    if (panel == nullptr) {
        Serial.println(
            "[PICO UI] Display allocation failed"
        );
        return;
    }

    if (!panel->begin()) {
        Serial.println(
            "[PICO UI] Display initialization failed"
        );
        return;
    }

    // Canvas initialization
    canvas = new Arduino_Canvas(
        PicoBoard::SCREEN_WIDTH,
        PicoBoard::SCREEN_HEIGHT,
        panel
    );

    if (canvas == nullptr) {
        Serial.println(
            "[PICO UI] Canvas allocation failed"
        );
        return;
    }

    if (!canvas->begin()) {
        Serial.println(
            "[PICO UI] Canvas initialization failed"
        );
        return;
    }

    displayReady = true;

    Serial.println(
        "[PICO UI] Display initialized"
    );

    // LVGL initialization
    lv_init();

    lv_tick_set_cb(getTick);

    // Allocate LVGL draw buffer from PSRAM
    const size_t bufferPixels =
        PicoBoard::SCREEN_WIDTH * BUFFER_LINES;

    const size_t bufferBytes =
        bufferPixels * sizeof(uint16_t);

    drawBuffer = (uint16_t *)heap_caps_malloc(
        bufferBytes,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );

    if (drawBuffer == nullptr) {
        drawBuffer = (uint16_t *)heap_caps_malloc(
            bufferBytes,
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT
        );
    }

    if (drawBuffer == nullptr) {
        Serial.println(
            "[PICO UI] LVGL buffer allocation failed"
        );
        return;
    }

    // LVGL display registration
    lvDisplay = lv_display_create(
        PicoBoard::SCREEN_WIDTH,
        PicoBoard::SCREEN_HEIGHT
    );

    if (lvDisplay == nullptr) {
        Serial.println(
            "[PICO UI] LVGL display creation failed"
        );
        return;
    }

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
        }

        Serial.println(
            "[PICO UI] Touch initialized"
        );
    } else {
        Serial.println(
            "[PICO UI] Touch initialization failed"
        );
    }

    // Show home screen
    showHome();

    Serial.println(
        "[PICO UI] Initialization complete"
    );
}

// ==================================================
// PICO UI UPDATE
// ==================================================

void update() {
    if (!displayReady || lvDisplay == nullptr) {
        return;
    }

    lv_timer_handler();

    delay(5);
}

// ==================================================
// OWNER / PUBLIC MODE
// ==================================================

void setMode(Mode mode) {
    if (currentMode == mode) {
        return;
    }

    currentMode = mode;

    goHome();
}

Mode getMode() {
    return currentMode;
}

} // namespace PicoUI
