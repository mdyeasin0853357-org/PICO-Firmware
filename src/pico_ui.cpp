#include "pico_theme.h"
#include "pico_ui.h"
#include "board_config.h"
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

// ==================================================
// PICO COLORS
// ==================================================

static const lv_color_t PICO_WHITE =
    lv_color_hex(0xFFFFFF);

static const lv_color_t PICO_BG =
    lv_color_hex(0xF3F6FC);

static const lv_color_t PICO_TEXT =
    lv_color_hex(0x202A44);

static const lv_color_t PICO_MUTED =
    lv_color_hex(0x7C879D);

static const lv_color_t PICO_BLUE =
    lv_color_hex(0x438BFA);

static const lv_color_t PICO_PURPLE =
    lv_color_hex(0x9167F8);

static const lv_color_t PICO_CYAN =
    lv_color_hex(0x35C6D9);

static const lv_color_t PICO_GREEN =
    lv_color_hex(0x35B987);

static const lv_color_t PICO_ORANGE =
    lv_color_hex(0xFFAA55);

static const lv_color_t PICO_BORDER =
    lv_color_hex(0xE4EAF4);

// ==================================================
// FORWARD DECLARATIONS
// ==================================================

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
        int32_t width =
            area->x2 - area->x1 + 1;

        int32_t height =
            area->y2 - area->y1 + 1;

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
    lv_obj_set_style_bg_color(
        screen, PICO_BG, 0
    );

    lv_obj_set_style_bg_opa(
        screen, LV_OPA_COVER, 0
    );

    lv_obj_set_style_pad_all(
        screen, 0, 0
    );
}

static void styleCard(lv_obj_t *obj) {
    lv_obj_set_style_radius(obj, 18, 0);

    lv_obj_set_style_bg_color(
        obj, PICO_WHITE, 0
    );

    lv_obj_set_style_bg_opa(
        obj, LV_OPA_COVER, 0
    );

    lv_obj_set_style_border_width(
        obj, 1, 0
    );

    lv_obj_set_style_border_color(
        obj, PICO_BORDER, 0
    );

    lv_obj_set_style_shadow_width(
        obj, 10, 0
    );

    lv_obj_set_style_shadow_color(
        obj, lv_color_hex(0xC8D3E5), 0
    );

    lv_obj_set_style_shadow_opa(
        obj, LV_OPA_20, 0
    );

    lv_obj_set_style_pad_all(
        obj, 10, 0
    );
}

static void styleGlass(lv_obj_t *obj) {
    lv_obj_set_style_radius(obj, 22, 0);

    lv_obj_set_style_bg_color(
        obj, PICO_WHITE, 0
    );

    lv_obj_set_style_bg_opa(
        obj, LV_OPA_80, 0
    );

    lv_obj_set_style_border_width(
        obj, 1, 0
    );

    lv_obj_set_style_border_color(
        obj, PICO_BORDER, 0
    );

    lv_obj_set_style_shadow_width(
        obj, 14, 0
    );

    lv_obj_set_style_shadow_color(
        obj, lv_color_hex(0xAABBD5), 0
    );

    lv_obj_set_style_shadow_opa(
        obj, LV_OPA_20, 0
    );
}

static void styleButton(
    lv_obj_t *button,
    lv_color_t color1,
    lv_color_t color2
) {
    lv_obj_set_style_radius(
        button, 15, 0
    );

    lv_obj_set_style_bg_color(
        button, color1, 0
    );

    lv_obj_set_style_bg_grad_color(
        button, color2, 0
    );

    lv_obj_set_style_bg_grad_dir(
        button, LV_GRAD_DIR_VER, 0
    );

    lv_obj_set_style_bg_opa(
        button, LV_OPA_COVER, 0
    );

    lv_obj_set_style_border_width(
        button, 0, 0
    );
}

// ==================================================
// LABEL CREATION
// ==================================================

static lv_obj_t *makeLabel(
    lv_obj_t *parent,
    const char *text,
    const lv_font_t *font,
    lv_color_t color
) {
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(label, text);

    lv_obj_set_style_text_font(
        label, font, 0
    );

    lv_obj_set_style_text_color(
        label, color, 0
    );

    return label;
}

// ==================================================
// BUTTON CREATION
// ==================================================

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
        button, width, height
    );

    styleButton(
        button, color1, color2
    );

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

// ==================================================
// SCROLL PAGE
// ==================================================

static lv_obj_t *makeScrollPage() {
    lv_obj_t *screen = lv_screen_active();

    lv_obj_clean(screen);

    styleScreen(screen);

    lv_obj_t *scroll = lv_obj_create(screen);

    lv_obj_set_size(
        scroll, SCREEN_W, SCREEN_H
    );

    lv_obj_set_pos(scroll, 0, 0);

    lv_obj_set_style_bg_opa(
        scroll, LV_OPA_TRANSP, 0
    );

    lv_obj_set_style_border_width(
        scroll, 0, 0
    );

    lv_obj_set_style_pad_all(
        scroll, 14, 0
    );

    lv_obj_set_style_pad_row(
        scroll, 10, 0
    );

    lv_obj_set_flex_flow(
        scroll, LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_scroll_dir(
        scroll, LV_DIR_VER
    );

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

    lv_obj_set_style_border_width(
        header, 0, 0
    );

    lv_obj_set_style_pad_all(
        header, 0, 0
    );

    lv_obj_t *back = makeButton(
        header,
        "<",
        40,
        36,
        PICO_BLUE,
        PICO_PURPLE
    );

    lv_obj_align(
        back, LV_ALIGN_LEFT_MID, 0, 0
    );

    lv_obj_add_event_cb(
        back,
        backEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t *heading = makeLabel(
        header,
        title,
        &lv_font_montserrat_14,
        PICO_TEXT
    );

    lv_obj_align(
        heading,
        LV_ALIGN_LEFT_MID,
        50,
        0
    );

    lv_obj_t *home = makeButton(
        header,
        "HOME",
        56,
        34,
        PICO_GREEN,
        PICO_CYAN
    );

    lv_obj_align(
        home,
        LV_ALIGN_RIGHT_MID,
        0,
        0
    );

    lv_obj_add_event_cb(
        home,
        homeEvent,
        LV_EVENT_CLICKED,
        nullptr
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

    lv_obj_align(
        header,
        LV_ALIGN_TOP_MID,
        0,
        10
    );

    makeLabel(
        header,
        "PICO",
        &lv_font_montserrat_14,
        PICO_TEXT
    );

    lv_obj_t *mode = makeLabel(
        header,
        currentMode == Mode::OWNER
            ? "OWNER"
            : "PUBLIC",
        &lv_font_montserrat_14,
        PICO_MUTED
    );

    lv_obj_align(
        mode,
        LV_ALIGN_RIGHT_MID,
        -56,
        0
    );

    lv_obj_t *core = lv_obj_create(header);

    lv_obj_set_size(core, 46, 46);

    lv_obj_align(
        core,
        LV_ALIGN_RIGHT_MID,
        0,
        0
    );

    lv_obj_set_style_radius(
        core,
        LV_RADIUS_CIRCLE,
        0
    );

    lv_obj_set_style_bg_color(
        core,
        PICO_PURPLE,
        0
    );

    lv_obj_set_style_bg_grad_color(
        core,
        PICO_CYAN,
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

    lv_obj_set_style_border_width(
        core,
        2,
        0
    );

    lv_obj_set_style_border_color(
        core,
        PICO_WHITE,
        0
    );

    lv_obj_t *coreText = makeLabel(
        core,
        "P",
        &lv_font_montserrat_14,
        PICO_WHITE
    );

    lv_obj_center(coreText);

    lv_obj_t *greeting = lv_obj_create(screen);

    lv_obj_set_size(
        greeting, 284, 76
    );

    lv_obj_align(
        greeting,
        LV_ALIGN_TOP_MID,
        0,
        72
    );

    styleGlass(greeting);

    makeLabel(
        greeting,
        currentMode == Mode::OWNER
            ? "Welcome back!"
            : "Welcome to PICO",
        &lv_font_montserrat_14,
        PICO_TEXT
    );

    lv_obj_t *subtitle = makeLabel(
        greeting,
        "Personal AI Assistant",
        &lv_font_montserrat_14,
        PICO_MUTED
    );

    lv_obj_align(
        subtitle,
        LV_ALIGN_BOTTOM_LEFT,
        0,
        -2
    );

    struct AppItem {
        const char *name;
        const char *symbol;
        Page page;
        lv_color_t color;
    };

    static const AppItem ownerApps[] = {
        {
            "AI Assistant",
            "AI",
            Page::AI_ASSISTANT,
            PICO_PURPLE
        },
        {
            "Browser",
            "WEB",
            Page::BROWSER,
            PICO_BLUE
        },
        {
            "3D Models",
            "3D",
            Page::MODELS,
            PICO_CYAN
        },
        {
            "Games",
            "PLAY",
            Page::GAMES,
            PICO_ORANGE
        },
        {
            "File Manager",
            "FILE",
            Page::FILE_MANAGER,
            PICO_GREEN
        },
        {
            "Study Center",
            "BOOK",
            Page::STUDY,
            PICO_BLUE
        }
    };

    static const AppItem publicApps[] = {
        {
            "YouTube",
            "YT",
            Page::VIDEO_PLAYER,
            PICO_ORANGE
        },
        {
            "Google",
            "G",
            Page::BROWSER,
            PICO_BLUE
        },
        {
            "My Files",
            "FILE",
            Page::FILE_MANAGER,
            PICO_GREEN
        }
    };

    const AppItem *apps =
        currentMode == Mode::OWNER
            ? ownerApps
            : publicApps;

    int appCount =
        currentMode == Mode::OWNER
            ? 6
            : 3;

    for (int i = 0; i < appCount; i++) {
        int col = i % 2;
        int row = i / 2;

        lv_obj_t *card = lv_button_create(screen);

        lv_obj_set_size(
            card, 136, 74
        );

        lv_obj_set_pos(
            card,
            16 + col * 148,
            158 + row * 82
        );

        lv_obj_set_style_radius(
            card, 17, 0
        );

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

        lv_obj_set_style_shadow_width(
            card, 8, 0
        );

        lv_obj_set_style_shadow_color(
            card,
            lv_color_hex(0xB8C7DD),
            0
        );

        lv_obj_set_style_shadow_opa(
            card,
            LV_OPA_20,
            0
        );

        lv_obj_t *symbol = makeLabel(
            card,
            apps[i].symbol,
            &lv_font_montserrat_14,
            apps[i].color
        );

        lv_obj_align(
            symbol,
            LV_ALIGN_TOP_LEFT,
            4,
            2
        );

        lv_obj_t *name = makeLabel(
            card,
            apps[i].name,
            &lv_font_montserrat_14,
            PICO_TEXT
        );

        lv_obj_align(
            name,
            LV_ALIGN_BOTTOM_LEFT,
            4,
            -2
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

    lv_obj_set_size(
        bottom, 284, 44
    );

    lv_obj_align(
        bottom,
        LV_ALIGN_BOTTOM_MID,
        0,
        -8
    );

    lv_obj_t *settings = makeButton(
        bottom,
        "SETTINGS",
        132,
        40,
        PICO_BLUE,
        PICO_PURPLE
    );

    lv_obj_align(
        settings,
        LV_ALIGN_LEFT_MID,
        0,
        0
    );

    lv_obj_add_event_cb(
        settings,
        navigationEvent,
        LV_EVENT_CLICKED,
        (void *)(intptr_t)Page::SETTINGS
    );

    lv_obj_t *network = makeButton(
        bottom,
        "NETWORK",
        132,
        40,
        PICO_CYAN,
        PICO_BLUE
    );

    lv_obj_align(
        network,
        LV_ALIGN_RIGHT_MID,
        0,
        0
    );

    lv_obj_add_event_cb(
        network,
        navigationEvent,
        LV_EVENT_CLICKED,
        (void *)(intptr_t)Page::NETWORK
    );
}
// ============================================================
// PART 2/5 — SETTINGS, WIFI PAGE AND WIFI EVENTS
// ============================================================

static const char* getWiFiStatusText() {
    if (!WiFiManagerPico::isEnabled()) {
        return "Wi-Fi is OFF";
    }

    if (WiFiManagerPico::isConnecting()) {
        return "Connecting...";
    }

    if (WiFiManagerPico::isConnected()) {
        return "Connected";
    }

    return "Not connected";
}

// ------------------------------------------------------------
// SETTINGS PAGE
// ------------------------------------------------------------

static void settingsItemEvent(lv_event_t* e) {
    Page target = (Page)(intptr_t)lv_event_get_user_data(e);
    previousPage = currentPage;
    currentPage = target;
    renderPage();
}

static void addSettingsItem(
    lv_obj_t* parent,
    const char* title,
    const char* subtitle,
    Page target
) {
    lv_obj_t* card = lv_obj_create(parent);

    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, 66);

    lv_obj_set_style_bg_color(card, PICO_WHITE, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, PICO_BORDER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 14, 0);
    lv_obj_set_style_pad_all(card, 10, 0);

    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(
        card,
        settingsItemEvent,
        LV_EVENT_CLICKED,
        (void*)(intptr_t)target
    );

    lv_obj_t* titleLabel = lv_label_create(card);
    lv_label_set_text(titleLabel, title);
    lv_obj_set_style_text_color(titleLabel, PICO_TEXT, 0);
    lv_obj_set_style_text_font(titleLabel, &lv_font_montserrat_14, 0);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t* subtitleLabel = lv_label_create(card);
    lv_label_set_text(subtitleLabel, subtitle);
    lv_obj_set_style_text_color(subtitleLabel, PICO_MUTED, 0);
    lv_obj_set_style_text_font(subtitleLabel, &lv_font_montserrat_14, 0);
    lv_obj_align(subtitleLabel, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t* arrow = lv_label_create(card);
    lv_label_set_text(arrow, ">");
    lv_obj_set_style_text_color(arrow, PICO_BLUE, 0);
    lv_obj_set_style_text_font(arrow, &lv_font_montserrat_14, 0);
    lv_obj_align(arrow, LV_ALIGN_RIGHT_MID, -4, 0);
}

static void showSettings() {
    lv_obj_t* scroll = makeScrollPage();

    addAppHeader(scroll, "Settings");

    addSettingsItem(
        scroll,
        "Network & Internet",
        "Wi-Fi and network settings",
        Page::WIFI
    );

    addSettingsItem(
        scroll,
        "Connected Devices",
        "Device connection settings",
        Page::BLUETOOTH
    );

    addSettingsItem(
        scroll,
        "Display",
        "Brightness and screen options",
        Page::DISPLAY
    );

    addSettingsItem(
        scroll,
        "Sound",
        "Volume and audio options",
        Page::SOUND
    );

    addSettingsItem(
        scroll,
        "Storage",
        "SD card and storage information",
        Page::STORAGE
    );

    addSettingsItem(
        scroll,
        "Apps",
        "Installed apps and permissions",
        Page::APPS
    );

    addSettingsItem(
        scroll,
        "Security & Owner",
        "Owner and public mode",
        Page::SECURITY
    );

    addSettingsItem(
        scroll,
        "Privacy & History",
        "Privacy and conversation history",
        Page::PRIVACY
    );

    addSettingsItem(
        scroll,
        "Power",
        "Power and device status",
        Page::POWER
    );

    addSettingsItem(
        scroll,
        "System",
        "System information and updates",
        Page::SYSTEM
    );

    addSettingsItem(
        scroll,
        "About PICO",
        "PICO device information",
        Page::ABOUT
    );
}

// ------------------------------------------------------------
// WIFI EVENT HANDLERS
// ------------------------------------------------------------

static void wifiToggleEvent(lv_event_t* e) {
    (void)e;

    if (WiFiManagerPico::isEnabled()) {
        WiFiManagerPico::disable();
    } else {
        WiFiManagerPico::enable();
    }

    updateWiFiStatus();
}

static void wifiScanEvent(lv_event_t* e) {
    (void)e;

    WiFiManagerPico::scan();
    updateNetworkList();
    updateWiFiStatus();
}

static void wifiDisconnectEvent(lv_event_t* e) {
    (void)e;

    WiFiManagerPico::disconnect();
    updateWiFiStatus();
}

// ------------------------------------------------------------
// WIFI STATUS
// ------------------------------------------------------------

static void updateWiFiStatus() {
    if (wifiStatusLabel == nullptr) {
        return;
    }

    lv_label_set_text(
        wifiStatusLabel,
        getWiFiStatusText()
    );
}

// ------------------------------------------------------------
// WIFI PAGE
// ------------------------------------------------------------

static void showWiFi() {
    lv_obj_t* scroll = makeScrollPage();

    addAppHeader(scroll, "Network & Internet");

    lv_obj_t* statusCard = lv_obj_create(scroll);

    lv_obj_set_width(statusCard, LV_PCT(100));
    lv_obj_set_height(statusCard, 76);

    lv_obj_set_style_bg_color(statusCard, PICO_WHITE, 0);
    lv_obj_set_style_bg_opa(statusCard, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(statusCard, PICO_BORDER, 0);
    lv_obj_set_style_border_width(statusCard, 1, 0);
    lv_obj_set_style_radius(statusCard, 14, 0);
    lv_obj_set_style_pad_all(statusCard, 12, 0);

    lv_obj_t* statusTitle = lv_label_create(statusCard);
    lv_label_set_text(statusTitle, "Wi-Fi Status");
    lv_obj_set_style_text_color(statusTitle, PICO_TEXT, 0);
    lv_obj_set_style_text_font(
        statusTitle,
        &lv_font_montserrat_14,
        0
    );
    lv_obj_align(statusTitle, LV_ALIGN_TOP_LEFT, 0, 0);

    wifiStatusLabel = lv_label_create(statusCard);
    lv_label_set_text(
        wifiStatusLabel,
        getWiFiStatusText()
    );
    lv_obj_set_style_text_color(
        wifiStatusLabel,
        PICO_BLUE,
        0
    );
    lv_obj_set_style_text_font(
        wifiStatusLabel,
        &lv_font_montserrat_14,
        0
    );
    lv_obj_align(
        wifiStatusLabel,
        LV_ALIGN_BOTTOM_LEFT,
        0,
        0
    );

    // Wi-Fi ON / OFF button
    lv_obj_t* toggleButton = lv_btn_create(scroll);
    lv_obj_set_width(toggleButton, LV_PCT(100));
    lv_obj_set_height(toggleButton, 46);
    lv_obj_set_style_bg_color(
        toggleButton,
        PICO_BLUE,
        0
    );
    lv_obj_set_style_radius(toggleButton, 12, 0);
    lv_obj_add_event_cb(
        toggleButton,
        wifiToggleEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t* toggleLabel = lv_label_create(toggleButton);
    lv_label_set_text(toggleLabel, "Toggle Wi-Fi");
    lv_obj_set_style_text_color(
        toggleLabel,
        PICO_WHITE,
        0
    );
    lv_obj_set_style_text_font(
        toggleLabel,
        &lv_font_montserrat_14,
        0
    );
    lv_obj_center(toggleLabel);

    // Scan button
    lv_obj_t* scanButton = lv_btn_create(scroll);
    lv_obj_set_width(scanButton, LV_PCT(100));
    lv_obj_set_height(scanButton, 46);
    lv_obj_set_style_bg_color(
        scanButton,
        PICO_PURPLE,
        0
    );
    lv_obj_set_style_radius(scanButton, 12, 0);
    lv_obj_add_event_cb(
        scanButton,
        wifiScanEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t* scanLabel = lv_label_create(scanButton);
    lv_label_set_text(scanLabel, "Scan Networks");
    lv_obj_set_style_text_color(
        scanLabel,
        PICO_WHITE,
        0
    );
    lv_obj_set_style_text_font(
        scanLabel,
        &lv_font_montserrat_14,
        0
    );
    lv_obj_center(scanLabel);

    // Disconnect button
    lv_obj_t* disconnectButton = lv_btn_create(scroll);
    lv_obj_set_width(disconnectButton, LV_PCT(100));
    lv_obj_set_height(disconnectButton, 46);
    lv_obj_set_style_bg_color(
        disconnectButton,
        PICO_ORANGE,
        0
    );
    lv_obj_set_style_radius(disconnectButton, 12, 0);
    lv_obj_add_event_cb(
        disconnectButton,
        wifiDisconnectEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t* disconnectLabel = lv_label_create(disconnectButton);
    lv_label_set_text(disconnectLabel, "Disconnect");
    lv_obj_set_style_text_color(
        disconnectLabel,
        PICO_WHITE,
        0
    );
    lv_obj_set_style_text_font(
        disconnectLabel,
        &lv_font_montserrat_14,
        0
    );
    lv_obj_center(disconnectLabel);

    // Available networks heading
    lv_obj_t* networkHeading = lv_label_create(scroll);
    lv_label_set_text(
        networkHeading,
        "Available Networks"
    );
    lv_obj_set_style_text_color(
        networkHeading,
        PICO_TEXT,
        0
    );
    lv_obj_set_style_text_font(
        networkHeading,
        &lv_font_montserrat_14,
        0
    );

    networkList = lv_obj_create(scroll);
    lv_obj_set_width(networkList, LV_PCT(100));
    lv_obj_set_height(networkList, LV_SIZE_CONTENT);

    lv_obj_set_flex_flow(
        networkList,
        LV_FLEX_FLOW_COLUMN
    );
    lv_obj_set_style_pad_all(networkList, 6, 0);
    lv_obj_set_style_pad_row(networkList, 6, 0);
    lv_obj_set_style_bg_opa(
        networkList,
        LV_OPA_TRANSP,
        0
    );
    lv_obj_set_style_border_width(
        networkList,
        0,
        0
    );

    updateNetworkList();
    updateWiFiStatus();
}

// ------------------------------------------------------------
// NETWORK LIST
// ------------------------------------------------------------

static void updateNetworkList() {
    if (networkList == nullptr) {
        return;
    }

    lv_obj_clean(networkList);

    int count = WiFiManagerPico::getNetworkCount();

    if (count <= 0) {
        lv_obj_t* emptyLabel = lv_label_create(networkList);
        lv_label_set_text(
            emptyLabel,
            "No networks found. Tap Scan Networks."
        );
        lv_obj_set_style_text_color(
            emptyLabel,
            PICO_MUTED,
            0
        );
        lv_obj_set_style_text_font(
            emptyLabel,
            &lv_font_montserrat_14,
            0
        );
        return;
    }

    for (int i = 0; i < count; i++) {
        const char* ssid =
            WiFiManagerPico::getNetworkSSID(i);

        int rssi =
            WiFiManagerPico::getNetworkRSSI(i);

        lv_obj_t* item = lv_obj_create(networkList);

        lv_obj_set_width(item, LV_PCT(100));
        lv_obj_set_height(item, 48);

        lv_obj_set_style_bg_color(
            item,
            PICO_WHITE,
            0
        );
        lv_obj_set_style_bg_opa(
            item,
            LV_OPA_COVER,
            0
        );
        lv_obj_set_style_border_color(
            item,
            PICO_BORDER,
            0
        );
        lv_obj_set_style_border_width(
            item,
            1,
            0
        );
        lv_obj_set_style_radius(
            item,
            10,
            0
        );
        lv_obj_set_style_pad_all(
            item,
            8,
            0
        );

        char networkText[100];

        snprintf(
            networkText,
            sizeof(networkText),
            "%s  (%d dBm)",
            ssid ? ssid : "Unknown",
            rssi
        );

        lv_obj_t* label = lv_label_create(item);
        lv_label_set_text(label, networkText);
        lv_obj_set_style_text_color(
            label,
            PICO_TEXT,
            0
        );
        lv_obj_set_style_text_font(
            label,
            &lv_font_montserrat_14,
            0
        );
        lv_obj_align(
            label,
            LV_ALIGN_LEFT_MID,
            0,
            0
        );
    }
}
// ============================================================
// PART 3/5 — PAGE SYSTEM AND FILE MANAGER
// ============================================================

static const char* getPageTitle(Page page) {
    switch (page) {
        case Page::HOME:         return "Home";
        case Page::SETTINGS:     return "Settings";
        case Page::WIFI:         return "Network & Internet";
        case Page::BLUETOOTH:    return "Connected Devices";
        case Page::DISPLAY:      return "Display";
        case Page::SOUND:        return "Sound";
        case Page::STORAGE:      return "Storage";
        case Page::FILE_MANAGER: return "My Files";
        case Page::APPS:         return "Apps";
        case Page::SECURITY:     return "Security & Owner";
        case Page::PRIVACY:      return "Privacy & History";
        case Page::POWER:        return "Power";
        case Page::SYSTEM:       return "System";
        case Page::ABOUT:        return "About PICO";
        default:                 return "PICO";
    }
}

static void addInfoCard(
    lv_obj_t* parent,
    const char* title,
    const char* value
) {
    lv_obj_t* card = lv_obj_create(parent);

    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, 64);

    lv_obj_set_style_bg_color(card, PICO_WHITE, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(card, PICO_BORDER, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_pad_all(card, 10, 0);

    lv_obj_t* titleLabel = lv_label_create(card);
    lv_label_set_text(titleLabel, title);
    lv_obj_set_style_text_color(titleLabel, PICO_MUTED, 0);
    lv_obj_set_style_text_font(
        titleLabel,
        &lv_font_montserrat_14,
        0
    );
    lv_obj_align(titleLabel, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t* valueLabel = lv_label_create(card);
    lv_label_set_text(valueLabel, value);
    lv_obj_set_style_text_color(valueLabel, PICO_TEXT, 0);
    lv_obj_set_style_text_font(
        valueLabel,
        &lv_font_montserrat_14,
        0
    );
    lv_obj_align(valueLabel, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

// ------------------------------------------------------------
// HOME AND MODE EVENTS
// ------------------------------------------------------------

static void ownerModeEvent(lv_event_t* e) {
    (void)e;
    currentMode = Mode::OWNER;
    currentPage = Page::HOME;
    renderPage();
}

static void publicModeEvent(lv_event_t* e) {
    (void)e;
    currentMode = Mode::PUBLIC;
    currentPage = Page::HOME;
    renderPage();
}

// ------------------------------------------------------------
// GENERIC PAGE
// ------------------------------------------------------------

static void showGenericPage(Page page) {
    lv_obj_t* scroll = makeScrollPage();

    addAppHeader(scroll, getPageTitle(page));

    switch (page) {

        case Page::BLUETOOTH: {
            addInfoCard(
                scroll,
                "Connected Devices",
                "Device connection support is not active yet."
            );

            addInfoCard(
                scroll,
                "Status",
                "No external device connected."
            );
            break;
        }

        case Page::DISPLAY: {
            addInfoCard(
                scroll,
                "Display",
                "Screen settings"
            );

            addInfoCard(
                scroll,
                "Brightness",
                "Brightness control will be enabled after hardware testing."
            );

            addInfoCard(
                scroll,
                "Screen",
                "320 x 480"
            );
            break;
        }

        case Page::SOUND: {
            addInfoCard(
                scroll,
                "Sound System",
                "Audio hardware is not installed."
            );

            addInfoCard(
                scroll,
                "Volume",
                "Volume control will be enabled after speaker installation."
            );

            addInfoCard(
                scroll,
                "Microphone",
                "Not installed"
            );

            addInfoCard(
                scroll,
                "Speaker",
                "Not installed"
            );
            break;
        }

        case Page::STORAGE: {
            PicoStorage::StorageInfo info = {};

            bool available =
                PicoStorage::getStorageInfo(info);

            if (available && info.ready) {
                char totalText[48];
                char usedText[48];
                char freeText[48];

                snprintf(
                    totalText,
                    sizeof(totalText),
                    "%llu MB",
                    (unsigned long long)(
                        info.totalBytes / (1024ULL * 1024ULL)
                    )
                );

                snprintf(
                    usedText,
                    sizeof(usedText),
                    "%llu MB",
                    (unsigned long long)(
                        info.usedBytes / (1024ULL * 1024ULL)
                    )
                );

                snprintf(
                    freeText,
                    sizeof(freeText),
                    "%llu MB",
                    (unsigned long long)(
                        info.freeBytes / (1024ULL * 1024ULL)
                    )
                );

                addInfoCard(scroll, "SD Card", "Ready");
                addInfoCard(scroll, "Total Storage", totalText);
                addInfoCard(scroll, "Used Storage", usedText);
                addInfoCard(scroll, "Free Storage", freeText);
            } else {
                addInfoCard(
                    scroll,
                    "SD Card",
                    "Not available"
                );
            }

            addInfoCard(
                scroll,
                "File Manager",
                "Open My Files to manage files."
            );
            break;
        }

        case Page::FILE_MANAGER: {
            PicoFileManager::show(scroll);
            break;
        }

        default: {
            addInfoCard(
                scroll,
                "PICO",
                "This page is being prepared."
            );
            break;
        }
    }
}
// ============================================================
// PART 4/5 — REMAINING SETTINGS PAGES AND PAGE RENDERING
// ============================================================

static void showRemainingPage(Page page) {
    lv_obj_t* scroll = makeScrollPage();

    addAppHeader(scroll, getPageTitle(page));

    switch (page) {

        case Page::APPS: {
            addInfoCard(
                scroll,
                "Installed Apps",
                "PICO built-in apps"
            );

            addInfoCard(
                scroll,
                "App Storage",
                "Apps will use SD card storage where supported."
            );

            addInfoCard(
                scroll,
                "Permissions",
                "App permissions will be managed here."
            );
            break;
        }

        case Page::SECURITY: {
            addInfoCard(
                scroll,
                "Current Mode",
                currentMode == Mode::OWNER
                    ? "Owner Mode"
                    : "Public Mode"
            );

            lv_obj_t* ownerButton = lv_btn_create(scroll);
            lv_obj_set_width(ownerButton, LV_PCT(100));
            lv_obj_set_height(ownerButton, 46);
            lv_obj_set_style_bg_color(
                ownerButton,
                PICO_BLUE,
                0
            );
            lv_obj_set_style_radius(ownerButton, 12, 0);
            lv_obj_add_event_cb(
                ownerButton,
                ownerModeEvent,
                LV_EVENT_CLICKED,
                nullptr
            );

            lv_obj_t* ownerLabel = lv_label_create(ownerButton);
            lv_label_set_text(ownerLabel, "Owner Mode");
            lv_obj_set_style_text_color(
                ownerLabel,
                PICO_WHITE,
                0
            );
            lv_obj_set_style_text_font(
                ownerLabel,
                &lv_font_montserrat_14,
                0
            );
            lv_obj_center(ownerLabel);

            lv_obj_t* publicButton = lv_btn_create(scroll);
            lv_obj_set_width(publicButton, LV_PCT(100));
            lv_obj_set_height(publicButton, 46);
            lv_obj_set_style_bg_color(
                publicButton,
                PICO_PURPLE,
                0
            );
            lv_obj_set_style_radius(publicButton, 12, 0);
            lv_obj_add_event_cb(
                publicButton,
                publicModeEvent,
                LV_EVENT_CLICKED,
                nullptr
            );

            lv_obj_t* publicLabel = lv_label_create(publicButton);
            lv_label_set_text(publicLabel, "Public Mode");
            lv_obj_set_style_text_color(
                publicLabel,
                PICO_WHITE,
                0
            );
            lv_obj_set_style_text_font(
                publicLabel,
                &lv_font_montserrat_14,
                0
            );
            lv_obj_center(publicLabel);

            addInfoCard(
                scroll,
                "Voice Recognition",
                "Owner voice recognition is not configured yet."
            );
            break;
        }

        case Page::PRIVACY: {
            addInfoCard(
                scroll,
                "Conversation History",
                "History storage is managed separately."
            );

            addInfoCard(
                scroll,
                "Permissions",
                "PICO should request permission before important actions."
            );

            addInfoCard(
                scroll,
                "Privacy",
                "Privacy controls will be expanded in a later update."
            );
            break;
        }

        case Page::POWER: {
            addInfoCard(
                scroll,
                "Power",
                "External power supply"
            );

            addInfoCard(
                scroll,
                "Battery",
                "No internal battery status available."
            );

            addInfoCard(
                scroll,
                "Power Management",
                "Power controls will be added after hardware testing."
            );
            break;
        }

        case Page::SYSTEM: {
            addInfoCard(
                scroll,
                "Device",
                "YEASIN AI POCKET"
            );

            addInfoCard(
                scroll,
                "Assistant",
                "PICO"
            );

            addInfoCard(
                scroll,
                "Platform",
                "ESP32-S3"
            );

            addInfoCard(
                scroll,
                "Firmware",
                "PICO Firmware"
            );
            break;
        }

        case Page::ABOUT: {
            addInfoCard(
                scroll,
                "PICO",
                "Personal Intelligence & Creative Operator"
            );

            addInfoCard(
                scroll,
                "Device",
                "YEASIN AI POCKET"
            );

            addInfoCard(
                scroll,
                "Hardware",
                "ESP32-S3 Touch Display"
            );

            addInfoCard(
                scroll,
                "Project",
                "Modular pocket AI assistant"
            );
            break;
        }

        default: {
            addInfoCard(
                scroll,
                "PICO",
                "This feature is not available yet."
            );
            break;
        }
    }
}

// ------------------------------------------------------------
// MAIN PAGE RENDERER
// ------------------------------------------------------------

static void renderPage() {
    if (!displayReady || lv_scr_act() == nullptr) {
        return;
    }

    wifiStatusLabel = nullptr;
    networkList = nullptr;

    switch (currentPage) {

        case Page::HOME:
            showHome();
            break;

        case Page::SETTINGS:
            showSettings();
            break;

        case Page::WIFI:
            showWiFi();
            break;

        case Page::BLUETOOTH:
        case Page::DISPLAY:
        case Page::SOUND:
        case Page::STORAGE:
        case Page::FILE_MANAGER:
            showGenericPage(currentPage);
            break;

        case Page::APPS:
        case Page::SECURITY:
        case Page::PRIVACY:
        case Page::POWER:
        case Page::SYSTEM:
        case Page::ABOUT:
            showRemainingPage(currentPage);
            break;

        default:
            showHome();
            currentPage = Page::HOME;
            break;
    }
}
// ============================================================
// PART 5/5 — DISPLAY, LVGL AND PICO INITIALIZATION
// ============================================================

// LVGL display flush callback
static void picoDisplayFlush(
    lv_display_t* display,
    const lv_area_t* area,
    uint8_t* colorData
) {
    if (canvas == nullptr) {
        lv_display_flush_ready(display);
        return;
    }

    int32_t width = area->x2 - area->x1 + 1;
    int32_t height = area->y2 - area->y1 + 1;

    canvas->draw16bitRGBBitmap(
        area->x1,
        area->y1,
        (uint16_t*)colorData,
        width,
        height
    );

    canvas->flush();

    lv_display_flush_ready(display);
}

// ------------------------------------------------------------
// LVGL INITIALIZATION
// ------------------------------------------------------------

static bool initializeLVGL() {
    lv_init();

    drawBuffer = (lv_color_t*)heap_caps_malloc(
        SCREEN_W * BUFFER_LINES * sizeof(lv_color_t),
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );

    if (drawBuffer == nullptr) {
        drawBuffer = (lv_color_t*)heap_caps_malloc(
            SCREEN_W * BUFFER_LINES * sizeof(lv_color_t),
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT
        );
    }

    if (drawBuffer == nullptr) {
        return false;
    }

    lvDisplay = lv_display_create(
        SCREEN_W,
        SCREEN_H
    );

    if (lvDisplay == nullptr) {
        return false;
    }

    lv_display_set_color_format(
        lvDisplay,
        LV_COLOR_FORMAT_RGB565
    );

    lv_display_set_flush_cb(
        lvDisplay,
        picoDisplayFlush
    );

    lv_display_set_buffers(
        lvDisplay,
        drawBuffer,
        nullptr,
        SCREEN_W * BUFFER_LINES * sizeof(lv_color_t),
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );

    return true;
}

// ------------------------------------------------------------
// DISPLAY STARTUP
// ------------------------------------------------------------

static bool initializeDisplay() {
    bus = new Arduino_ESP32QSPI(
        45,
        47,
        21,
        48,
        40,
        39
    );

    if (bus == nullptr) {
        return false;
    }

    panel = new Arduino_AXS15231B(
        bus,
        GFX_NOT_DEFINED,
        0,
        true,
        SCREEN_W,
        SCREEN_H
    );

    if (panel == nullptr) {
        return false;
    }

    if (!panel->begin()) {
        return false;
    }

    panel->fillScreen(BLACK);

    canvas = new Arduino_Canvas(
        SCREEN_W,
        SCREEN_H,
        panel
    );

    if (canvas == nullptr) {
        return false;
    }

    if (!canvas->begin()) {
        return false;
    }

    canvas->fillScreen(BLACK);
    canvas->flush();

    return true;
}

// ------------------------------------------------------------
// PICO BEGIN
// ------------------------------------------------------------

void begin() {
    Serial.println();
    Serial.println("================================");
    Serial.println("       PICO INITIALIZING");
    Serial.println("================================");

    displayReady = false;
    touchReady = false;

    currentMode = Mode::OWNER;
    currentPage = Page::HOME;
    previousPage = Page::HOME;

    if (!initializeDisplay()) {
        Serial.println("[PICO] Display initialization failed.");
        return;
    }

    Serial.println("[PICO] Display initialized.");

    if (!initializeLVGL()) {
        Serial.println("[PICO] LVGL initialization failed.");
        return;
    }

    Serial.println("[PICO] LVGL initialized.");

    displayReady = true;

    lv_obj_t* screen = lv_screen_active();

    lv_obj_set_style_bg_color(
        screen,
        PICO_BG,
        0
    );

    lv_obj_set_style_bg_opa(
        screen,
        LV_OPA_COVER,
        0
    );

    renderPage();

    Serial.println("[PICO] UI initialized.");
}

// ------------------------------------------------------------
// PICO UPDATE LOOP
// ------------------------------------------------------------

void update() {
    if (!displayReady) {
        return;
    }

    lv_timer_handler();

    static unsigned long lastStatusUpdate = 0;

    if (millis() - lastStatusUpdate >= 2000) {
        lastStatusUpdate = millis();

        if (currentPage == Page::WIFI) {
            updateWiFiStatus();
        }
    }
}

// ------------------------------------------------------------
// MODE CONTROL
// ------------------------------------------------------------

void setMode(Mode mode) {
    if (currentMode == mode) {
        return;
    }

    currentMode = mode;
    currentPage = Page::HOME;

    if (displayReady) {
        renderPage();
    }
}

Mode getMode() {
    return currentMode;
}

} // namespace PicoUI
