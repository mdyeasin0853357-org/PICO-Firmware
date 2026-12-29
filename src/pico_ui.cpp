// ============================================================
// PICO FIRMWARE — src/pico_ui.cpp
// PART 1/7
// Includes, Configuration, State, Helpers and Declarations
// ============================================================

#include "pico_ui.h"
#include "pico_theme.h"
#include "board_config.h"
#include "JC3248W535_Touch.h"
#include "wifi_manager.h"
#include "wifi_signal_tools.h"
#include "storage_manager.h"
#include "pico_file_manager.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <lvgl.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// ------------------------------------------------------------
// Namespace and display configuration
// ------------------------------------------------------------

namespace PicoUI {

static constexpr uint16_t SCREEN_W = PicoBoard::SCREEN_WIDTH;
static constexpr uint16_t SCREEN_H = PicoBoard::SCREEN_HEIGHT;
static constexpr uint16_t BUFFER_LINES = 30;

static constexpr uint32_t UI_UPDATE_INTERVAL = 1000;
static constexpr uint32_t WIFI_UPDATE_INTERVAL = 2000;
static constexpr uint32_t CLIENT_UPDATE_INTERVAL = 3000;

static constexpr uint8_t MAX_WIFI_NETWORKS = 20;
static constexpr uint8_t MAX_SAVED_NETWORKS = 20;
static constexpr uint8_t MAX_CLIENTS = 16;

static constexpr uint8_t DEFAULT_BRIGHTNESS = 85;
static constexpr uint8_t DEFAULT_VOLUME = 70;

// ------------------------------------------------------------
// Theme colors
// ------------------------------------------------------------

static const lv_color_t C_BG      = lv_color_hex(0xF4F7FC);
static const lv_color_t C_CARD    = lv_color_hex(0xFFFFFF);
static const lv_color_t C_TEXT    = lv_color_hex(0x202A44);
static const lv_color_t C_MUTED   = lv_color_hex(0x77839A);
static const lv_color_t C_BLUE    = lv_color_hex(0x4A8DFF);
static const lv_color_t C_PURPLE  = lv_color_hex(0x9167F8);
static const lv_color_t C_CYAN    = lv_color_hex(0x35C6D9);
static const lv_color_t C_GREEN   = lv_color_hex(0x35B987);
static const lv_color_t C_ORANGE  = lv_color_hex(0xFFAA55);
static const lv_color_t C_RED     = lv_color_hex(0xE45B68);
static const lv_color_t C_BORDER  = lv_color_hex(0xE4EAF4);
static const lv_color_t C_WHITE   = lv_color_hex(0xFFFFFF);

// ------------------------------------------------------------
// Display and LVGL objects
// ------------------------------------------------------------

static Arduino_ESP32QSPI *displayBus = nullptr;
static Arduino_AXS15231B *displayDriver = nullptr;
static Arduino_Canvas *canvas = nullptr;

static lv_display_t *lvDisplay = nullptr;
static lv_indev_t *lvTouchInput = nullptr;

static uint16_t *drawBuffer1 = nullptr;
static uint16_t *drawBuffer2 = nullptr;

static JC3248W535_Touch touchController;

static bool displayReady = false;
static bool lvglReady = false;
static bool touchReady = false;
static bool backlightPwmReady = false;

// ------------------------------------------------------------
// UI state
// ------------------------------------------------------------

static Mode currentMode = Mode::OWNER;
static Page currentPage = Page::HOME;
static Page previousPage = Page::HOME;

static lv_obj_t *screenRoot = nullptr;
static lv_obj_t *pageContainer = nullptr;
static lv_obj_t *headerContainer = nullptr;
static lv_obj_t *contentContainer = nullptr;
static lv_obj_t *footerContainer = nullptr;

static lv_obj_t *pageTitleLabel = nullptr;
static lv_obj_t *clockLabel = nullptr;
static lv_obj_t *dateLabel = nullptr;
static lv_obj_t *greetingLabel = nullptr;
static lv_obj_t *picoCoreLabel = nullptr;

static lv_obj_t *networkStatusLabel = nullptr;
static lv_obj_t *signalQualityLabel = nullptr;
static lv_obj_t *wifiPasswordInput = nullptr;
static lv_obj_t *repeaterPasswordInput = nullptr;
static lv_obj_t *advancedWiFiStatusLabel = nullptr;
static lv_obj_t *connectedDevicesLabel = nullptr;

static lv_obj_t *brightnessSlider = nullptr;
static lv_obj_t *brightnessValueLabel = nullptr;
static lv_obj_t *volumeSlider = nullptr;
static lv_obj_t *volumeValueLabel = nullptr;
static lv_obj_t *soundStatusLabel = nullptr;

static lv_obj_t *storageStatusLabel = nullptr;
static lv_obj_t *appsStatusLabel = nullptr;

static lv_obj_t *wifiNetworkList = nullptr;
static lv_obj_t *savedNetworkList = nullptr;
static lv_obj_t *clientListContainer = nullptr;

static lv_obj_t *selectedNetworkLabel = nullptr;
static lv_obj_t *selectedNetworkSecurityLabel = nullptr;

static lv_obj_t *homeOwnerContainer = nullptr;
static lv_obj_t *homePublicContainer = nullptr;

// ------------------------------------------------------------
// General state
// ------------------------------------------------------------

static bool wifiEnabled = true;
static bool passwordVisible = false;
static bool repeaterRunning = false;
static bool hotspotRunning = false;
static bool muted = false;

static uint8_t brightnessValue = DEFAULT_BRIGHTNESS;
static uint8_t volumeValue = DEFAULT_VOLUME;

static int selectedNetworkIndex = -1;
static int selectedSavedNetworkIndex = -1;

static String selectedSSID;
static String pendingWiFiPassword;

static String hotspotSSID = "PICO-HOTSPOT";
static String hotspotPassword;

static String repeaterSSID;
static String repeaterPassword;

static uint32_t lastUIUpdate = 0;
static uint32_t lastWiFiUpdate = 0;
static uint32_t lastClientUpdate = 0;

static bool pendingWiFiSave = false;
static bool pendingWiFiConnection = false;

static char displayBuffer[128];

// ------------------------------------------------------------
// Forward declarations
// ------------------------------------------------------------

// Display
static bool initializeDisplay();
static bool initializeLVGL();
static bool initializeTouch();
static void initializeBacklight();
static void applyBrightness(uint8_t value);

// Main UI
static void renderPage();
static void showHome();
static void showSettings();
static void showNetwork();
static void showDisplaySettings();
static void showSoundSettings();
static void showStoragePage();
static void showAppsPage();
static void showSecurityPage();
static void showPrivacyPage();
static void showPowerPage();
static void showSystemPage();
static void showAboutPage();

// Wi-Fi
static void showWiFi();
static void updateWiFiStatus();
static void updateNetworkList();
static void updateSavedNetworkList();
static void showConnectedDevices();
static void updateConnectedDevices();
static void showWiFiAdvanced();
static void startRepeater();
static void stopRepeater();
static void startHotspot();
static void stopHotspot();

// Navigation
static void navigateTo(Page page);
static void returnHome();
static void returnBack();

// Generic UI
static lv_obj_t *makeScrollPage(const char *title);
static lv_obj_t *makeButton(
    lv_obj_t *parent,
    const char *text,
    lv_color_t color,
    lv_event_cb_t callback
);
static lv_obj_t *makeLabel(
    lv_obj_t *parent,
    const char *text,
    uint32_t fontSize,
    lv_color_t color
);
static lv_obj_t *makeCard(lv_obj_t *parent);
static lv_obj_t *makeSwitch(
    lv_obj_t *parent,
    const char *title,
    bool initialState,
    lv_event_cb_t callback
);
static void addInfoCard(
    lv_obj_t *parent,
    const char *title,
    const char *description
);
static void addAppHeader(lv_obj_t *parent, const char *title);
static void addHomeButton(lv_obj_t *parent);

// App pages
static void showAIPage();
static void showBrowserPage();
static void showGalleryPage();
static void showVideoPage();
static void showMusicPage();
static void showGamesPage();
static void showModelsPage();
static void showStudyPage();
static void showNotesPage();
static void showCalculatorPage();
static void showCalendarPage();
static void showClockPage();
static void showWeatherPage();
static void showPhoneLinkPage();

// Callbacks
static void homeButtonEvent(lv_event_t *event);
static void backButtonEvent(lv_event_t *event);
static void settingsButtonEvent(lv_event_t *event);
static void networkButtonEvent(lv_event_t *event);
static void powerButtonEvent(lv_event_t *event);

static void wifiToggleEvent(lv_event_t *event);
static void wifiScanEvent(lv_event_t *event);
static void wifiDisconnectEvent(lv_event_t *event);
static void wifiNetworkSelectEvent(lv_event_t *event);
static void wifiPasswordToggleEvent(lv_event_t *event);
static void wifiConnectEvent(lv_event_t *event);
static void savedNetworkConnectEvent(lv_event_t *event);
static void savedNetworkDeleteEvent(lv_event_t *event);

static void hotspotToggleEvent(lv_event_t *event);
static void repeaterStartEvent(lv_event_t *event);
static void repeaterStopEvent(lv_event_t *event);

static void brightnessChangedEvent(lv_event_t *event);
static void volumeChangedEvent(lv_event_t *event);
static void muteToggleEvent(lv_event_t *event);

static void ownerModeEvent(lv_event_t *event);
static void publicModeEvent(lv_event_t *event);

// ------------------------------------------------------------
// Generic label helper
// ------------------------------------------------------------

static lv_obj_t *makeLabel(
    lv_obj_t *parent,
    const char *text,
    uint32_t fontSize,
    lv_color_t color
) {
    if (parent == nullptr) return nullptr;

    lv_obj_t *label = lv_label_create(parent);

    if (label == nullptr) return nullptr;

    lv_label_set_text(label, text ? text : "");

    lv_obj_set_style_text_color(label, color, 0);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_opa(label, LV_OPA_COVER, 0);

    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);

    if (fontSize >= 20) {
        lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
    }

    return label;
}

// ------------------------------------------------------------
// Card helper
// ------------------------------------------------------------

static lv_obj_t *makeCard(lv_obj_t *parent) {
    if (parent == nullptr) return nullptr;

    lv_obj_t *card = lv_obj_create(parent);

    if (card == nullptr) return nullptr;

    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, LV_SIZE_CONTENT);

    lv_obj_set_style_bg_color(card, C_CARD, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);

    lv_obj_set_style_border_color(card, C_BORDER, 0);
    lv_obj_set_style_border_width(card, 1, 0);

    lv_obj_set_style_radius(card, 14, 0);

    lv_obj_set_style_pad_all(card, 12, 0);
    lv_obj_set_style_pad_row(card, 8, 0);

    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        card,
        LV_FLEX_ALIGN_START,
        LV_FLEX_ALIGN_START,
        LV_FLEX_ALIGN_START
    );

    return card;
}

// ------------------------------------------------------------
// Button helper
// ------------------------------------------------------------

static lv_obj_t *makeButton(
    lv_obj_t *parent,
    const char *text,
    lv_color_t color,
    lv_event_cb_t callback
) {
    if (parent == nullptr) return nullptr;

    lv_obj_t *button = lv_button_create(parent);

    if (button == nullptr) return nullptr;

    lv_obj_set_width(button, LV_PCT(100));
    lv_obj_set_height(button, 42);

    lv_obj_set_style_bg_color(button, color, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_STATE_DEFAULT);

    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_border_width(button, 0, 0);

    lv_obj_set_style_shadow_width(button, 0, 0);

    lv_obj_t *label = lv_label_create(button);

    if (label != nullptr) {
        lv_label_set_text(label, text ? text : "");
        lv_obj_set_style_text_color(label, C_WHITE, 0);
        lv_obj_center(label);
    }

    if (callback != nullptr) {
        lv_obj_add_event_cb(
            button,
            callback,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    return button;
}

// ------------------------------------------------------------
// Scrollable page helper
// ------------------------------------------------------------

static lv_obj_t *makeScrollPage(const char *title) {
    lv_obj_t *parent = lv_screen_active();

    if (parent == nullptr) return nullptr;

    lv_obj_t *container = lv_obj_create(parent);

    if (container == nullptr) return nullptr;

    lv_obj_set_size(
        container,
        SCREEN_W,
        SCREEN_H - 78
    );

    lv_obj_align(
        container,
        LV_ALIGN_TOP_MID,
        0,
        48
    );

    lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(container, 0, 0);
    lv_obj_set_style_pad_all(container, 10, 0);

    lv_obj_set_scroll_dir(container, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(container, LV_SCROLLBAR_MODE_AUTO);

    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_COLUMN);

    lv_obj_set_style_pad_row(container, 10, 0);

    addAppHeader(container, title ? title : "PICO");

    return container;
}

// ------------------------------------------------------------
// Information card helper
// ------------------------------------------------------------

static void addInfoCard(
    lv_obj_t *parent,
    const char *title,
    const char *description
) {
    if (parent == nullptr) return;

    lv_obj_t *card = makeCard(parent);

    if (card == nullptr) return;

    makeLabel(card, title, 20, C_TEXT);
    makeLabel(card, description, 14, C_MUTED);
}

// ------------------------------------------------------------
// App header helper
// ------------------------------------------------------------

static void addAppHeader(lv_obj_t *parent, const char *title) {
    if (parent == nullptr) return;

    lv_obj_t *header = lv_obj_create(parent);

    if (header == nullptr) return;

    lv_obj_set_width(header, LV_PCT(100));
    lv_obj_set_height(header, 42);

    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 2, 0);

    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        header,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    lv_obj_t *label = lv_label_create(header);

    if (label != nullptr) {
        lv_label_set_text(label, title ? title : "PICO");
        lv_obj_set_style_text_color(label, C_TEXT, 0);
        lv_obj_set_style_text_font(
            label,
            &lv_font_montserrat_20,
            0
        );
    }

    lv_obj_t *back = lv_button_create(header);

    if (back != nullptr) {
        lv_obj_set_size(back, 38, 34);
        lv_obj_set_style_bg_color(back, C_BLUE, 0);
        lv_obj_set_style_radius(back, 10, 0);

        lv_obj_t *backLabel = lv_label_create(back);

        if (backLabel != nullptr) {
            lv_label_set_text(backLabel, LV_SYMBOL_LEFT);
            lv_obj_center(backLabel);
        }

        lv_obj_add_event_cb(
            back,
            backButtonEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }
}

// ------------------------------------------------------------
// Home button helper
// ------------------------------------------------------------

static void addHomeButton(lv_obj_t *parent) {
    if (parent == nullptr) return;

    makeButton(
        parent,
        "Home",
        C_BLUE,
        homeButtonEvent
    );
}

// ------------------------------------------------------------
// Switch helper
// ------------------------------------------------------------

static lv_obj_t *makeSwitch(
    lv_obj_t *parent,
    const char *title,
    bool initialState,
    lv_event_cb_t callback
) {
    if (parent == nullptr) return nullptr;

    lv_obj_t *row = lv_obj_create(parent);

    if (row == nullptr) return nullptr;

    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, 48);

    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 4, 0);

    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        row,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    makeLabel(row, title, 14, C_TEXT);

    lv_obj_t *toggle = lv_switch_create(row);

    if (toggle != nullptr) {
        if (initialState) {
            lv_obj_add_state(toggle, LV_STATE_CHECKED);
        }

        if (callback != nullptr) {
            lv_obj_add_event_cb(
                toggle,
                callback,
                LV_EVENT_VALUE_CHANGED,
                nullptr
            );
        }
    }

    return toggle;
}

// ============================================================
// END OF PART 1/7
// Continue directly with PART 2/7 in the same file.
// ============================================================
// ============================================================
// PICO FIRMWARE — src/pico_ui.cpp
// PART 2/7
// Owner Mode, Public Mode and Home Screen
// ============================================================

// ------------------------------------------------------------
// Home screen styling
// ------------------------------------------------------------

static void styleHomeButton(lv_obj_t *button, lv_color_t color) {
    if (button == nullptr) return;

    lv_obj_set_height(button, 76);
    lv_obj_set_width(button, LV_PCT(48));

    lv_obj_set_style_bg_color(
        button,
        color,
        LV_STATE_DEFAULT
    );

    lv_obj_set_style_bg_opa(
        button,
        LV_OPA_70,
        LV_STATE_DEFAULT
    );

    lv_obj_set_style_border_color(button, C_BORDER, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_radius(button, 16, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_pad_all(button, 8, 0);
}

static lv_obj_t *createHomeAppButton(
    lv_obj_t *parent,
    const char *symbol,
    const char *title,
    lv_color_t color,
    lv_event_cb_t callback
) {
    if (parent == nullptr) return nullptr;

    lv_obj_t *button = lv_button_create(parent);

    if (button == nullptr) return nullptr;

    styleHomeButton(button, color);

    lv_obj_set_flex_flow(button, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(
        button,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    lv_obj_t *symbolLabel = lv_label_create(button);

    if (symbolLabel != nullptr) {
        lv_label_set_text(
            symbolLabel,
            symbol ? symbol : LV_SYMBOL_DUMMY
        );

        lv_obj_set_style_text_color(
            symbolLabel,
            C_WHITE,
            0
        );

        lv_obj_set_style_text_font(
            symbolLabel,
            &lv_font_montserrat_20,
            0
        );
    }

    lv_obj_t *titleLabel = lv_label_create(button);

    if (titleLabel != nullptr) {
        lv_label_set_text(
            titleLabel,
            title ? title : "App"
        );

        lv_obj_set_style_text_color(
            titleLabel,
            C_WHITE,
            0
        );

        lv_obj_set_style_text_font(
            titleLabel,
            &lv_font_montserrat_14,
            0
        );
    }

    if (callback != nullptr) {
        lv_obj_add_event_cb(
            button,
            callback,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    return button;
}

// ------------------------------------------------------------
// App navigation callbacks
// ------------------------------------------------------------

static void openAIAppEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::AI_ASSISTANT);
}

static void openBrowserAppEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::BROWSER);
}

static void openModelsAppEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::MODELS);
}

static void openGamesAppEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::GAMES);
}

static void openYouTubeAppEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::VIDEO_PLAYER);
}

static void openGoogleAppEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::BROWSER);
}

static void openFilesAppEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::FILE_MANAGER);
}

// ------------------------------------------------------------
// Header information
// ------------------------------------------------------------

static void createHomeHeader(lv_obj_t *parent) {
    if (parent == nullptr) return;

    lv_obj_t *header = lv_obj_create(parent);

    if (header == nullptr) return;

    lv_obj_set_width(header, LV_PCT(100));
    lv_obj_set_height(header, 76);

    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_all(header, 4, 0);

    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        header,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    // Greeting and clock area
    lv_obj_t *information = lv_obj_create(header);

    lv_obj_set_size(information, 190, 66);
    lv_obj_set_style_bg_opa(information, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(information, 0, 0);
    lv_obj_set_style_pad_all(information, 2, 0);

    lv_obj_set_flex_flow(information, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(information, 3, 0);

    greetingLabel = makeLabel(
        information,
        "Hello! Welcome to PICO",
        14,
        C_TEXT
    );

    clockLabel = makeLabel(
        information,
        "--:--",
        20,
        C_TEXT
    );

    dateLabel = makeLabel(
        information,
        "Date unavailable",
        14,
        C_MUTED
    );

    // PICO Core at upper-right
    lv_obj_t *core = lv_obj_create(header);

    lv_obj_set_size(core, 68, 68);

    lv_obj_set_style_radius(core, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(core, C_PURPLE, 0);
    lv_obj_set_style_bg_opa(core, LV_OPA_20, 0);

    lv_obj_set_style_border_color(core, C_PURPLE, 0);
    lv_obj_set_style_border_width(core, 2, 0);

    lv_obj_set_style_shadow_color(core, C_PURPLE, 0);
    lv_obj_set_style_shadow_width(core, 8, 0);
    lv_obj_set_style_shadow_opa(core, LV_OPA_30, 0);

    picoCoreLabel = lv_label_create(core);

    if (picoCoreLabel != nullptr) {
        lv_label_set_text(picoCoreLabel, "PICO");

        lv_obj_set_style_text_color(
            picoCoreLabel,
            C_TEXT,
            0
        );

        lv_obj_set_style_text_font(
            picoCoreLabel,
            &lv_font_montserrat_14,
            0
        );

        lv_obj_center(picoCoreLabel);
    }
}

// ------------------------------------------------------------
// Home status card
// ------------------------------------------------------------

static void createHomeStatus(lv_obj_t *parent) {
    if (parent == nullptr) return;

    lv_obj_t *status = lv_obj_create(parent);

    if (status == nullptr) return;

    lv_obj_set_width(status, LV_PCT(100));
    lv_obj_set_height(status, 48);

    lv_obj_set_style_bg_color(status, C_CARD, 0);
    lv_obj_set_style_bg_opa(status, LV_OPA_60, 0);

    lv_obj_set_style_border_color(status, C_BORDER, 0);
    lv_obj_set_style_border_width(status, 1, 0);

    lv_obj_set_style_radius(status, 12, 0);
    lv_obj_set_style_pad_all(status, 8, 0);

    lv_obj_set_flex_flow(status, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        status,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    networkStatusLabel = lv_label_create(status);

    if (networkStatusLabel != nullptr) {
        lv_label_set_text(networkStatusLabel, "Wi-Fi: Checking");

        lv_obj_set_style_text_color(
            networkStatusLabel,
            C_MUTED,
            0
        );
    }

    lv_obj_t *modeLabel = lv_label_create(status);

    if (modeLabel != nullptr) {
        lv_label_set_text(
            modeLabel,
            currentMode == Mode::OWNER ? "Owner Mode" : "Public Mode"
        );

        lv_obj_set_style_text_color(
            modeLabel,
            C_PURPLE,
            0
        );
    }
}

// ------------------------------------------------------------
// Home app grid
// ------------------------------------------------------------

static lv_obj_t *createHomeAppGrid(lv_obj_t *parent) {
    if (parent == nullptr) return nullptr;

    lv_obj_t *grid = lv_obj_create(parent);

    if (grid == nullptr) return nullptr;

    lv_obj_set_width(grid, LV_PCT(100));
    lv_obj_set_height(LV_SIZE_CONTENT);

    lv_obj_set_style_bg_opa(grid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(grid, 0, 0);
    lv_obj_set_style_pad_all(grid, 2, 0);

    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);

    lv_obj_set_flex_align(
        grid,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    lv_obj_set_style_pad_row(grid, 10, 0);
    lv_obj_set_style_pad_column(grid, 8, 0);

    if (currentMode == Mode::OWNER) {
        homeOwnerContainer = grid;
        homePublicContainer = nullptr;

        createHomeAppButton(
            grid,
            LV_SYMBOL_AUDIO,
            "AI Assistant",
            C_PURPLE,
            openAIAppEvent
        );

        createHomeAppButton(
            grid,
            LV_SYMBOL_GLOBE,
            "Browser",
            C_BLUE,
            openBrowserAppEvent
        );

        createHomeAppButton(
            grid,
            LV_SYMBOL_IMAGE,
            "3D Models",
            C_CYAN,
            openModelsAppEvent
        );

        createHomeAppButton(
            grid,
            LV_SYMBOL_PLAY,
            "Games",
            C_GREEN,
            openGamesAppEvent
        );
    } else {
        homePublicContainer = grid;
        homeOwnerContainer = nullptr;

        createHomeAppButton(
            grid,
            LV_SYMBOL_PLAY,
            "YouTube",
            C_RED,
            openYouTubeAppEvent
        );

        createHomeAppButton(
            grid,
            LV_SYMBOL_GLOBE,
            "Google",
            C_BLUE,
            openGoogleAppEvent
        );

        createHomeAppButton(
            grid,
            LV_SYMBOL_DIRECTORY,
            "My Files",
            C_ORANGE,
            openFilesAppEvent
        );
    }

    return grid;
}

// ------------------------------------------------------------
// Bottom navigation
// ------------------------------------------------------------

static void createHomeFooter(lv_obj_t *parent) {
    if (parent == nullptr) return;

    lv_obj_t *footer = lv_obj_create(parent);

    if (footer == nullptr) return;

    lv_obj_set_width(footer, LV_PCT(100));
    lv_obj_set_height(54);

    lv_obj_set_style_bg_color(footer, C_CARD, 0);
    lv_obj_set_style_bg_opa(footer, LV_OPA_70, 0);

    lv_obj_set_style_border_color(footer, C_BORDER, 0);
    lv_obj_set_style_border_width(footer, 1, 0);

    lv_obj_set_style_radius(footer, 14, 0);
    lv_obj_set_style_pad_all(5, 0, 0);

    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(
        footer,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    lv_obj_t *settings = lv_button_create(footer);

    if (settings != nullptr) {
        lv_obj_set_size(settings, 86, 40);
        lv_obj_set_style_bg_color(settings, C_BLUE, 0);
        lv_obj_set_style_radius(settings, 10, 0);

        lv_obj_t *label = lv_label_create(settings);
        lv_label_set_text(label, LV_SYMBOL_SETTINGS " Settings");
        lv_obj_center(label);

        lv_obj_add_event_cb(
            settings,
            settingsButtonEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    lv_obj_t *wifi = lv_button_create(footer);

    if (wifi != nullptr) {
        lv_obj_set_size(wifi, 86, 40);
        lv_obj_set_style_bg_color(wifi, C_CYAN, 0);
        lv_obj_set_style_radius(wifi, 10, 0);

        lv_obj_t *label = lv_label_create(wifi);
        lv_label_set_text(label, LV_SYMBOL_WIFI " Wi-Fi");
        lv_obj_center(label);

        lv_obj_add_event_cb(
            wifi,
            networkButtonEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    lv_obj_t *power = lv_button_create(footer);

    if (power != nullptr) {
        lv_obj_set_size(power, 86, 40);
        lv_obj_set_style_bg_color(power, C_RED, 0);
        lv_obj_set_style_radius(power, 10, 0);

        lv_obj_t *label = lv_label_create(power);
        lv_label_set_text(label, LV_SYMBOL_POWER " Power");
        lv_obj_center(label);

        lv_obj_add_event_cb(
            power,
            powerButtonEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }
}

// ------------------------------------------------------------
// Home screen
// ------------------------------------------------------------

static void showHome() {
    lv_obj_t *screen = lv_screen_active();

    if (screen == nullptr) return;

    lv_obj_clean(screen);

    screenRoot = screen;

    lv_obj_set_style_bg_color(screen, C_BG, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    lv_obj_set_style_pad_all(screen, 10, 0);

    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);

    lv_obj_set_flex_align(
        screen,
        LV_FLEX_ALIGN_START,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    lv_obj_set_style_pad_row(screen, 10, 0);

    // Top section
    createHomeHeader(screen);

    // Greeting/status section
    createHomeStatus(screen);

    // App buttons
    createHomeAppGrid(screen);

    // Bottom controls
    createHomeFooter(screen);

    // Initial status update
    updateWiFiStatus();
}

// ------------------------------------------------------------
// Home navigation callbacks
// ------------------------------------------------------------

static void homeButtonEvent(lv_event_t *event) {
    (void)event;
    returnHome();
}

static void settingsButtonEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::SETTINGS);
}

static void networkButtonEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::NETWORK);
}

static void powerButtonEvent(lv_event_t *event) {
    (void)event;
    navigateTo(Page::POWER);
}

// ------------------------------------------------------------
// Date and time display
// Note: actual clock requires a valid system time source.
// ------------------------------------------------------------

static void updateHomeClock() {
    if (clockLabel == nullptr || dateLabel == nullptr) return;

    struct tm timeInfo;

    if (getLocalTime(&timeInfo, 10)) {
        char timeText[16];
        char dateText[32];

        strftime(
            timeText,
            sizeof(timeText),
            "%I:%M %p",
            &timeInfo
        );

        strftime(
            dateText,
            sizeof(dateText),
            "%d %b %Y",
            &timeInfo
        );

        lv_label_set_text(clockLabel, timeText);
        lv_label_set_text(dateLabel, dateText);
    } else {
        lv_label_set_text(clockLabel, "--:--");
        lv_label_set_text(dateLabel, "Time not synchronized");
    }
}

// ============================================================
// END OF PART 2/7
// Continue directly with PART 3/7 in the same file.
// ============================================================
// ============================================================
// PART 3-A/3 — WIFI STATE AND NETWORK LIST
// ============================================================

static lv_obj_t *hotspotSSIDInput = nullptr;
static lv_obj_t *hotspotPasswordInput = nullptr;
static lv_obj_t *upstreamSSIDInput = nullptr;
static lv_obj_t *upstreamPasswordInput = nullptr;

static lv_obj_t *wifiScanStatusLabel = nullptr;
static lv_obj_t *wifiIPLabel = nullptr;
static lv_obj_t *wifiRSSILabel = nullptr;
static lv_obj_t *wifiQualityLabel = nullptr;
static lv_obj_t *hotspotStatusLabel = nullptr;
static lv_obj_t *repeaterStatusLabel = nullptr;
static lv_obj_t *clientCountLabel = nullptr;
static lv_obj_t *signalAnalysisLabel = nullptr;

static String configuredHotspotSSID = "PICO-HOTSPOT";
static String configuredHotspotPassword;
static String configuredUpstreamSSID;
static String configuredUpstreamPassword;

static bool wifiScanInProgress = false;
static int lastScanResult = 0;

// ------------------------------------------------------------
// Label helper
// ------------------------------------------------------------

static void setLabelText(
    lv_obj_t *label,
    const String &text
) {
    if (label != nullptr) {
        lv_label_set_text(label, text.c_str());
    }
}

// ------------------------------------------------------------
// Wi-Fi status
// ------------------------------------------------------------

static void updateWiFiStatus() {
    const bool connected =
        WiFiManagerPico::isConnected();

    const bool connecting =
        WiFiManagerPico::isConnecting();

    if (networkStatusLabel != nullptr) {
        String text;

        if (connected) {
            text = "Connected: ";
            text += WiFiManagerPico::getSSID();
        } else if (connecting) {
            text = "Connecting...";
        } else {
            text = "Disconnected";
        }

        setLabelText(networkStatusLabel, text);
    }

    if (wifiIPLabel != nullptr) {
        String text = "IP: ";

        text += connected
            ? WiFiManagerPico::getIP()
            : "Unavailable";

        setLabelText(wifiIPLabel, text);
    }

    if (wifiRSSILabel != nullptr) {
        String text = "RSSI: ";

        if (connected) {
            text += String(WiFiManagerPico::getRSSI());
            text += " dBm";
        } else {
            text += "Unavailable";
        }

        setLabelText(wifiRSSILabel, text);
    }

    if (wifiQualityLabel != nullptr) {
        String text = "Signal quality: ";

        if (connected) {
            int rssi = WiFiManagerPico::getRSSI();

            text += WiFiSignalTools::getQualityText(rssi);
            text += " (";
            text += String(WiFiSignalTools::getQuality(rssi));
            text += "%)";
        } else {
            text += "Unavailable";
        }

        setLabelText(wifiQualityLabel, text);
    }

    if (signalQualityLabel != nullptr) {
        setLabelText(
            signalQualityLabel,
            connected
                ? WiFiSignalTools::getQualityText(
                    WiFiManagerPico::getRSSI()
                  )
                : "Signal unavailable"
        );
    }

    if (hotspotStatusLabel != nullptr) {
        setLabelText(
            hotspotStatusLabel,
            WiFiManagerPico::isHotspotActive()
                ? "Hotspot: Active"
                : "Hotspot: Inactive"
        );
    }

    if (repeaterStatusLabel != nullptr) {
        String text;

        if (WiFiManagerPico::isRepeaterConnected()) {
            text = "Repeater: Connected";
        } else if (WiFiManagerPico::isRepeaterEnabled()) {
            text = "Repeater: Enabled";
        } else {
            text = "Repeater: Disabled";
        }

        setLabelText(repeaterStatusLabel, text);
    }

    if (advancedWiFiStatusLabel != nullptr) {
        String text;

        text += "Wi-Fi: ";
        text += connected ? "Connected" : "Disconnected";

        text += "\nHotspot: ";
        text += WiFiManagerPico::isHotspotActive()
            ? "Active" : "Inactive";

        text += "\nRepeater: ";
        text += WiFiManagerPico::isRepeaterEnabled()
            ? "Enabled" : "Disabled";

        text += "\nInternet sharing: ";
        text += WiFiManagerPico::isInternetSharingActive()
            ? "Active" : "Inactive";

        setLabelText(advancedWiFiStatusLabel, text);
    }
}

// ------------------------------------------------------------
// Signal analysis
// ------------------------------------------------------------

static void updateSignalAnalysis() {
    if (signalAnalysisLabel == nullptr) return;

    if (!WiFiManagerPico::isConnected()) {
        setLabelText(
            signalAnalysisLabel,
            "Connect to Wi-Fi to analyze signal."
        );
        return;
    }

    int rssi = WiFiManagerPico::getRSSI();

    String text;

    text += "Signal strength: ";
    text += String(rssi);
    text += " dBm\n";

    text += "Quality: ";
    text += WiFiSignalTools::getQualityText(rssi);
    text += "\n";

    text += "Estimated quality: ";
    text += String(WiFiSignalTools::getQuality(rssi));
    text += "%\n";

    if (rssi >= -50) {
        text += "Status: Excellent";
    } else if (rssi >= -60) {
        text += "Status: Good";
    } else if (rssi >= -70) {
        text += "Status: Fair";
    } else if (rssi >= -80) {
        text += "Status: Weak";
    } else {
        text += "Status: Very weak";
    }

    setLabelText(signalAnalysisLabel, text);
}

// ------------------------------------------------------------
// Available network list
// ------------------------------------------------------------

static void updateNetworkList() {
    if (wifiNetworkList == nullptr) return;

    lv_obj_clean(wifiNetworkList);

    int count = WiFiManagerPico::getNetworkCount();

    if (count <= 0) {
        makeLabel(
            wifiNetworkList,
            "No networks found. Scan again.",
            14,
            C_MUTED
        );
        return;
    }

    int displayCount =
        count > MAX_WIFI_NETWORKS
            ? MAX_WIFI_NETWORKS
            : count;

    for (int i = 0; i < displayCount; i++) {
        String ssid =
            WiFiManagerPico::getNetworkSSID(i);

        int rssi =
            WiFiManagerPico::getNetworkRSSI(i);

        bool secure =
            WiFiManagerPico::isNetworkSecure(i);

        String text = ssid;

        text += "\n";
        text += String(rssi);
        text += " dBm | ";
        text += secure ? "Protected" : "Open";

        lv_obj_t *button =
            lv_button_create(wifiNetworkList);

        if (button == nullptr) continue;

        lv_obj_set_width(button, LV_PCT(100));
        lv_obj_set_height(button, 52);

        lv_obj_set_style_bg_color(
            button,
            C_CARD,
            LV_STATE_DEFAULT
        );

        lv_obj_set_style_border_color(button, C_BORDER, 0);
        lv_obj_set_style_border_width(button, 1, 0);
        lv_obj_set_style_radius(button, 10, 0);

        lv_obj_t *label = lv_label_create(button);

        lv_label_set_text(label, text.c_str());
        lv_obj_set_style_text_color(label, C_TEXT, 0);
        lv_obj_center(label);

        lv_obj_add_event_cb(
            button,
            wifiNetworkSelectEvent,
            LV_EVENT_CLICKED,
            (void *)(intptr_t)i
        );
    }
}

// ------------------------------------------------------------
// Saved network list
// ------------------------------------------------------------

static void updateSavedNetworkList() {
    if (savedNetworkList == nullptr) return;

    lv_obj_clean(savedNetworkList);

    int count =
        WiFiManagerPico::getSavedNetworkCount();

    if (count <= 0) {
        makeLabel(
            savedNetworkList,
            "No saved Wi-Fi networks.",
            14,
            C_MUTED
        );
        return;
    }

    int displayCount =
        count > MAX_SAVED_NETWORKS
            ? MAX_SAVED_NETWORKS
            : count;

    for (int i = 0; i < displayCount; i++) {
        String ssid =
            WiFiManagerPico::getSavedNetworkSSID(i);

        lv_obj_t *card = makeCard(savedNetworkList);

        if (card == nullptr) continue;

        makeLabel(card, ssid.c_str(), 14, C_TEXT);

        lv_obj_t *connectButton =
            lv_button_create(card);

        if (connectButton != nullptr) {
            lv_obj_set_width(connectButton, LV_PCT(100));
            lv_obj_set_height(connectButton, 36);

            lv_obj_set_style_bg_color(
                connectButton,
                C_GREEN,
                0
            );

            lv_obj_t *label = lv_label_create(connectButton);
            lv_label_set_text(label, "Connect");
            lv_obj_center(label);

            lv_obj_add_event_cb(
                connectButton,
                savedNetworkConnectEvent,
                LV_EVENT_CLICKED,
                (void *)(intptr_t)i
            );
        }

        lv_obj_t *forgetButton =
            lv_button_create(card);

        if (forgetButton != nullptr) {
            lv_obj_set_width(forgetButton, LV_PCT(100));
            lv_obj_set_height(forgetButton, 36);

            lv_obj_set_style_bg_color(
                forgetButton,
                C_RED,
                0
            );

            lv_obj_t *label = lv_label_create(forgetButton);
            lv_label_set_text(label, "Forget Network");
            lv_obj_center(label);

            lv_obj_add_event_cb(
                forgetButton,
                savedNetworkDeleteEvent,
                LV_EVENT_CLICKED,
                (void *)(intptr_t)i
            );
        }
    }
}
// ============================================================
// PART 3-B/3 — WIFI CONNECTION AND NETWORK PAGE
// ============================================================

// ------------------------------------------------------------
// Scan
// ------------------------------------------------------------

static void wifiScanEvent(lv_event_t *event) {
    (void)event;

    if (!wifiEnabled) {
        setLabelText(
            wifiScanStatusLabel,
            "Wi-Fi is disabled."
        );
        return;
    }

    if (wifiScanInProgress) return;

    wifiScanInProgress = true;

    setLabelText(
        wifiScanStatusLabel,
        "Scanning networks..."
    );

    lastScanResult = WiFiManagerPico::scan();

    wifiScanInProgress = false;

    if (lastScanResult >= 0) {
        updateNetworkList();

        String text = "Found ";
        text += String(lastScanResult);
        text += " networks.";

        setLabelText(wifiScanStatusLabel, text);
    } else {
        setLabelText(
            wifiScanStatusLabel,
            "Network scan failed."
        );
    }
}

// ------------------------------------------------------------
// Enable / disable Wi-Fi
// ------------------------------------------------------------

static void wifiToggleEvent(lv_event_t *event) {
    lv_obj_t *toggle = lv_event_get_target(event);

    wifiEnabled = lv_obj_has_state(
        toggle,
        LV_STATE_CHECKED
    );

    WiFiManagerPico::setEnabled(wifiEnabled);

    if (!wifiEnabled) {
        WiFiManagerPico::disconnect();
    }

    updateWiFiStatus();
}

// ------------------------------------------------------------
// Disconnect
// ------------------------------------------------------------

static void wifiDisconnectEvent(lv_event_t *event) {
    (void)event;

    WiFiManagerPico::disconnect();

    pendingWiFiConnection = false;
    pendingWiFiSave = false;

    updateWiFiStatus();
}

// ------------------------------------------------------------
// Select network
// ------------------------------------------------------------

static void wifiNetworkSelectEvent(lv_event_t *event) {
    int index =
        (int)(intptr_t)lv_event_get_user_data(event);

    if (index < 0 ||
        index >= WiFiManagerPico::getNetworkCount()) {
        return;
    }

    selectedNetworkIndex = index;

    selectedSSID =
        WiFiManagerPico::getNetworkSSID(index);

    bool secure =
        WiFiManagerPico::isNetworkSecure(index);

    if (selectedNetworkLabel != nullptr) {
        setLabelText(
            selectedNetworkLabel,
            selectedSSID
        );
    }

    if (selectedNetworkSecurityLabel != nullptr) {
        setLabelText(
            selectedNetworkSecurityLabel,
            secure
                ? "Password required"
                : "Open network"
        );
    }

    if (wifiPasswordInput != nullptr) {
        lv_textarea_set_text(wifiPasswordInput, "");
    }
}

// ------------------------------------------------------------
// Password visibility
// ------------------------------------------------------------

static void wifiPasswordToggleEvent(lv_event_t *event) {
    (void)event;

    if (wifiPasswordInput == nullptr) return;

    passwordVisible = !passwordVisible;

    lv_textarea_set_password_mode(
        wifiPasswordInput,
        !passwordVisible
    );
}

// ------------------------------------------------------------
// Connect
// ------------------------------------------------------------

static void wifiConnectEvent(lv_event_t *event) {
    (void)event;

    if (!wifiEnabled) return;

    if (selectedNetworkIndex < 0 ||
        selectedSSID.isEmpty()) {
        setLabelText(
            networkStatusLabel,
            "Select a network first."
        );
        return;
    }

    const char *password = "";

    if (wifiPasswordInput != nullptr) {
        password = lv_textarea_get_text(
            wifiPasswordInput
        );
    }

    pendingWiFiPassword =
        password ? password : "";

    pendingWiFiSave = true;

    bool accepted = WiFiManagerPico::connect(
        selectedSSID.c_str(),
        pendingWiFiPassword.c_str()
    );

    if (accepted) {
        pendingWiFiConnection = true;

        setLabelText(
            networkStatusLabel,
            "Connecting..."
        );
    } else {
        pendingWiFiConnection = false;
        pendingWiFiSave = false;

        setLabelText(
            networkStatusLabel,
            "Connection request failed."
        );
    }
}

// ------------------------------------------------------------
// Saved network connect
// ------------------------------------------------------------

static void savedNetworkConnectEvent(lv_event_t *event) {
    int index =
        (int)(intptr_t)lv_event_get_user_data(event);

    if (index < 0 ||
        index >= WiFiManagerPico::getSavedNetworkCount()) {
        return;
    }

    if (WiFiManagerPico::connectSavedNetwork(index)) {
        pendingWiFiConnection = true;
        pendingWiFiSave = false;

        setLabelText(
            networkStatusLabel,
            "Connecting to saved network..."
        );
    }

    updateWiFiStatus();
}

// ------------------------------------------------------------
// Forget network
// ------------------------------------------------------------

static void savedNetworkDeleteEvent(lv_event_t *event) {
    int index =
        (int)(intptr_t)lv_event_get_user_data(event);

    if (index < 0 ||
        index >= WiFiManagerPico::getSavedNetworkCount()) {
        return;
    }

    String ssid =
        WiFiManagerPico::getSavedNetworkSSID(index);

    WiFiManagerPico::removeSavedNetwork(ssid.c_str());

    updateSavedNetworkList();
}

// ------------------------------------------------------------
// Wi-Fi page
// ------------------------------------------------------------

static void showWiFi() {
    lv_obj_t *page = makeScrollPage("Wi-Fi");

    if (page == nullptr) return;

    lv_obj_t *statusCard = makeCard(page);

    makeLabel(
        statusCard,
        "Connection Status",
        20,
        C_TEXT
    );

    networkStatusLabel =
        makeLabel(statusCard, "Checking...", 14, C_MUTED);

    wifiIPLabel =
        makeLabel(statusCard, "IP: Unavailable", 14, C_MUTED);

    wifiRSSILabel =
        makeLabel(statusCard, "RSSI: Unavailable", 14, C_MUTED);

    wifiQualityLabel =
        makeLabel(statusCard, "Signal: Unknown", 14, C_MUTED);

    lv_obj_t *controlCard = makeCard(page);

    makeLabel(controlCard, "Wi-Fi Controls", 20, C_TEXT);

    makeSwitch(
        controlCard,
        "Enable Wi-Fi",
        wifiEnabled,
        wifiToggleEvent
    );

    makeButton(
        controlCard,
        "Scan Networks",
        C_BLUE,
        wifiScanEvent
    );

    makeButton(
        controlCard,
        "Disconnect",
        C_RED,
        wifiDisconnectEvent
    );

    wifiScanStatusLabel =
        makeLabel(controlCard, "Ready to scan.", 14, C_MUTED);

    lv_obj_t *networkCard = makeCard(page);

    makeLabel(
        networkCard,
        "Available Networks",
        20,
        C_TEXT
    );

    wifiNetworkList = lv_obj_create(networkCard);

    lv_obj_set_width(wifiNetworkList, LV_PCT(100));
    lv_obj_set_height(wifiNetworkList, LV_SIZE_CONTENT);

    lv_obj_set_style_bg_opa(wifiNetworkList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wifiNetworkList, 0, 0);

    lv_obj_set_flex_flow(
        wifiNetworkList,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_row(wifiNetworkList, 6, 0);

    lv_obj_t *passwordCard = makeCard(page);

    makeLabel(
        passwordCard,
        "Network Password",
        20,
        C_TEXT
    );

    selectedNetworkLabel =
        makeLabel(
            passwordCard,
            "Select a network",
            14,
            C_MUTED
        );

    selectedNetworkSecurityLabel =
        makeLabel(
            passwordCard,
            "Network security unknown",
            14,
            C_MUTED
        );

    wifiPasswordInput =
        lv_textarea_create(passwordCard);

    lv_obj_set_width(wifiPasswordInput, LV_PCT(100));

    lv_textarea_set_one_line(wifiPasswordInput, true);
    lv_textarea_set_password_mode(wifiPasswordInput, true);

    lv_textarea_set_placeholder_text(
        wifiPasswordInput,
        "Enter network password"
    );

    makeButton(
        passwordCard,
        "Show / Hide Password",
        C_PURPLE,
        wifiPasswordToggleEvent
    );

    makeButton(
        passwordCard,
        "Connect",
        C_GREEN,
        wifiConnectEvent
    );

    lv_obj_t *savedCard = makeCard(page);

    makeLabel(savedCard, "Saved Networks", 20, C_TEXT);

    savedNetworkList = lv_obj_create(savedCard);

    lv_obj_set_width(savedNetworkList, LV_PCT(100));
    lv_obj_set_height(savedNetworkList, LV_SIZE_CONTENT);

    lv_obj_set_style_bg_opa(savedNetworkList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(savedNetworkList, 0, 0);

    lv_obj_set_flex_flow(
        savedNetworkList,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_row(savedNetworkList, 8, 0);

    makeButton(
        page,
        "Advanced Wi-Fi Settings",
        C_PURPLE,
        [](lv_event_t *event) {
            (void)event;
            showWiFiAdvanced();
        }
    );

    updateWiFiStatus();
    updateNetworkList();
    updateSavedNetworkList();
    updateSignalAnalysis();
}
// ============================================================
// PART 3-C/3 — HOTSPOT, REPEATER AND CLIENT MANAGEMENT
// ============================================================

// ------------------------------------------------------------
// Advanced Wi-Fi page
// ------------------------------------------------------------

static void showWiFiAdvanced() {
    lv_obj_t *page = makeScrollPage("Advanced Wi-Fi");

    if (page == nullptr) return;

    lv_obj_t *statusCard = makeCard(page);

    makeLabel(statusCard, "Network Overview", 20, C_TEXT);

    advancedWiFiStatusLabel =
        makeLabel(statusCard, "Loading...", 14, C_MUTED);

    lv_obj_t *signalCard = makeCard(page);

    makeLabel(signalCard, "Signal Analysis", 20, C_TEXT);

    signalAnalysisLabel =
        makeLabel(
            signalCard,
            "Checking signal...",
            14,
            C_MUTED
        );

    makeButton(
        signalCard,
        "Refresh Signal Analysis",
        C_BLUE,
        [](lv_event_t *event) {
            (void)event;
            updateSignalAnalysis();
        }
    );

    // Hotspot configuration
    lv_obj_t *hotspotCard = makeCard(page);

    makeLabel(
        hotspotCard,
        "Hotspot Configuration",
        20,
        C_TEXT
    );

    hotspotStatusLabel =
        makeLabel(
            hotspotCard,
            "Hotspot inactive",
            14,
            C_MUTED
        );

    hotspotSSIDInput = lv_textarea_create(hotspotCard);

    lv_obj_set_width(hotspotSSIDInput, LV_PCT(100));

    lv_textarea_set_one_line(hotspotSSIDInput, true);

    lv_textarea_set_placeholder_text(
        hotspotSSIDInput,
        "Hotspot name"
    );

    lv_textarea_set_text(
        hotspotSSIDInput,
        configuredHotspotSSID.c_str()
    );

    hotspotPasswordInput =
        lv_textarea_create(hotspotCard);

    lv_obj_set_width(hotspotPasswordInput, LV_PCT(100));

    lv_textarea_set_one_line(hotspotPasswordInput, true);

    lv_textarea_set_password_mode(
        hotspotPasswordInput,
        true
    );

    lv_textarea_set_placeholder_text(
        hotspotPasswordInput,
        "Password (minimum 8 characters)"
    );

    makeButton(
        hotspotCard,
        "Start / Update Hotspot",
        C_GREEN,
        [](lv_event_t *event) {
            (void)event;

            configuredHotspotSSID =
                lv_textarea_get_text(hotspotSSIDInput);

            configuredHotspotPassword =
                lv_textarea_get_text(hotspotPasswordInput);

            startHotspot();
        }
    );

    makeButton(
        hotspotCard,
        "Stop Hotspot",
        C_RED,
        [](lv_event_t *event) {
            (void)event;
            stopHotspot();
        }
    );

    // Repeater configuration
    lv_obj_t *repeaterCard = makeCard(page);

    makeLabel(
        repeaterCard,
        "Wi-Fi Repeater",
        20,
        C_TEXT
    );

    repeaterStatusLabel =
        makeLabel(
            repeaterCard,
            "Repeater inactive",
            14,
            C_MUTED
        );

    upstreamSSIDInput =
        lv_textarea_create(repeaterCard);

    lv_obj_set_width(upstreamSSIDInput, LV_PCT(100));

    lv_textarea_set_one_line(upstreamSSIDInput, true);

    lv_textarea_set_placeholder_text(
        upstreamSSIDInput,
        "Upstream Wi-Fi name"
    );

    upstreamPasswordInput =
        lv_textarea_create(repeaterCard);

    lv_obj_set_width(upstreamPasswordInput, LV_PCT(100));

    lv_textarea_set_one_line(upstreamPasswordInput, true);

    lv_textarea_set_password_mode(
        upstreamPasswordInput,
        true
    );

    lv_textarea_set_placeholder_text(
        upstreamPasswordInput,
        "Upstream Wi-Fi password"
    );

    repeaterPasswordInput =
        lv_textarea_create(repeaterCard);

    lv_obj_set_width(repeaterPasswordInput, LV_PCT(100));

    lv_textarea_set_one_line(repeaterPasswordInput, true);

    lv_textarea_set_password_mode(
        repeaterPasswordInput,
        true
    );

    lv_textarea_set_placeholder_text(
        repeaterPasswordInput,
        "New PICO hotspot password"
    );

    makeButton(
        repeaterCard,
        "Start Repeater",
        C_GREEN,
        repeaterStartEvent
    );

    makeButton(
        repeaterCard,
        "Stop Repeater",
        C_RED,
        repeaterStopEvent
    );

    makeButton(
        page,
        "Connected Devices",
        C_BLUE,
        [](lv_event_t *event) {
            (void)event;
            showConnectedDevices();
        }
    );

    updateWiFiStatus();
    updateSignalAnalysis();
}

// ------------------------------------------------------------
// Hotspot start
// ------------------------------------------------------------

static void startHotspot() {
    if (configuredHotspotSSID.isEmpty() ||
        configuredHotspotPassword.length() < 8) {

        setLabelText(
            hotspotStatusLabel,
            "Enter a valid SSID and password."
        );

        return;
    }

    bool configured =
        WiFiManagerPico::setHotspotConfig(
            configuredHotspotSSID.c_str(),
            configuredHotspotPassword.c_str()
        );

    if (!configured) {
        setLabelText(
            hotspotStatusLabel,
            "Hotspot configuration failed."
        );
        return;
    }

    hotspotRunning =
        WiFiManagerPico::startHotspot(
            configuredHotspotSSID.c_str(),
            configuredHotspotPassword.c_str()
        );

    setLabelText(
        hotspotStatusLabel,
        hotspotRunning
            ? "Hotspot started."
            : "Hotspot could not start."
    );

    updateWiFiStatus();
}

// ------------------------------------------------------------
// Hotspot stop
// ------------------------------------------------------------

static void stopHotspot() {
    WiFiManagerPico::stopHotspot();

    hotspotRunning = false;

    updateWiFiStatus();
}

// ------------------------------------------------------------
// Repeater start
// ------------------------------------------------------------

static void startRepeater() {
    if (upstreamSSIDInput == nullptr ||
        upstreamPasswordInput == nullptr ||
        repeaterPasswordInput == nullptr) {
        return;
    }

    configuredUpstreamSSID =
        lv_textarea_get_text(upstreamSSIDInput);

    configuredUpstreamPassword =
        lv_textarea_get_text(upstreamPasswordInput);

    repeaterPassword =
        lv_textarea_get_text(repeaterPasswordInput);

    if (configuredUpstreamSSID.isEmpty()) {
        setLabelText(
            repeaterStatusLabel,
            "Enter upstream Wi-Fi name."
        );
        return;
    }

    if (repeaterPassword.length() < 8) {
        setLabelText(
            repeaterStatusLabel,
            "PICO password must be at least 8 characters."
        );
        return;
    }

    repeaterRunning =
        WiFiManagerPico::startRepeater(
            configuredUpstreamSSID.c_str(),
            configuredUpstreamPassword.c_str(),
            "PICO-REPEATER",
            repeaterPassword.c_str()
        );

    setLabelText(
        repeaterStatusLabel,
        repeaterRunning
            ? "Repeater start requested."
            : "Repeater could not start."
    );

    updateWiFiStatus();
}

// ------------------------------------------------------------
// Repeater stop
// ------------------------------------------------------------

static void stopRepeater() {
    WiFiManagerPico::stopRepeater();

    repeaterRunning = false;

    updateWiFiStatus();
}

// ------------------------------------------------------------
// Repeater callbacks
// ------------------------------------------------------------

static void repeaterStartEvent(lv_event_t *event) {
    (void)event;
    startRepeater();
}

static void repeaterStopEvent(lv_event_t *event) {
    (void)event;
    stopRepeater();
}

// ------------------------------------------------------------
// Connected devices page
// ------------------------------------------------------------

static void showConnectedDevices() {
    lv_obj_t *page =
        makeScrollPage("Connected Devices");

    if (page == nullptr) return;

    lv_obj_t *card = makeCard(page);

    makeLabel(
        card,
        "Wi-Fi Client Information",
        20,
        C_TEXT
    );

    clientCountLabel =
        makeLabel(
            card,
            "Connected devices: 0",
            14,
            C_MUTED
        );

    connectedDevicesLabel =
        makeLabel(
            card,
            "Device information",
            14,
            C_MUTED
        );

    clientListContainer = lv_obj_create(card);

    lv_obj_set_width(
        clientListContainer,
        LV_PCT(100)
    );

    lv_obj_set_height(
        clientListContainer,
        LV_SIZE_CONTENT
    );

    lv_obj_set_style_bg_opa(
        clientListContainer,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_set_style_border_width(
        clientListContainer,
        0,
        0
    );

    lv_obj_set_flex_flow(
        clientListContainer,
        LV_FLEX_FLOW_COLUMN
    );

    makeButton(
        page,
        "Refresh Devices",
        C_BLUE,
        [](lv_event_t *event) {
            (void)event;
            updateConnectedDevices();
        }
    );

    updateConnectedDevices();
}

// ------------------------------------------------------------
// Refresh devices
// ------------------------------------------------------------

static void updateConnectedDevices() {
    if (clientListContainer == nullptr) return;

    lv_obj_clean(clientListContainer);

    int count =
        WiFiManagerPico::getClientCount();

    if (clientCountLabel != nullptr) {
        String text = "Connected devices: ";
        text += String(count);

        setLabelText(clientCountLabel, text);
    }

    if (count <= 0) {
        makeLabel(
            clientListContainer,
            "No connected devices.",
            14,
            C_MUTED
        );
        return;
    }

    int displayCount =
        count > MAX_CLIENTS
            ? MAX_CLIENTS
            : count;

    for (int i = 0; i < displayCount; i++) {
        WiFiManagerPico::ClientInfo info;

        if (!WiFiManagerPico::getClientInfo(i, info)) {
            continue;
        }

        char mac[24];

        snprintf(
            mac,
            sizeof(mac),
            "%02X:%02X:%02X:%02X:%02X:%02X",
            info.mac[0],
            info.mac[1],
            info.mac[2],
            info.mac[3],
            info.mac[4],
            info.mac[5]
        );

        char text[96];

        snprintf(
            text,
            sizeof(text),
            "Device %d\nMAC: %s\nSignal: %d dBm",
            i + 1,
            mac,
            info.rssi
        );

        lv_obj_t *deviceCard =
            makeCard(clientListContainer);

        if (deviceCard != nullptr) {
            makeLabel(
                deviceCard,
                text,
                14,
                C_TEXT
            );
        }
    }
}
// ============================================================
// PART 4/7 — STORAGE AND FILE MANAGER
// ============================================================

// ------------------------------------------------------------
// Storage information refresh
// ------------------------------------------------------------

static void updateStorageInformation() {
    if (storageStatusLabel == nullptr ||
        storageCapacityLabel == nullptr ||
        storageUsedLabel == nullptr ||
        storageFreeLabel == nullptr) {
        return;
    }

    PicoStorage::StorageInfo info;

    if (!PicoStorage::getStorageInfo(info) || !info.ready) {
        setLabelText(
            storageStatusLabel,
            "SD Card is not ready."
        );

        setLabelText(
            storageCapacityLabel,
            "Total: Unavailable"
        );

        setLabelText(
            storageUsedLabel,
            "Used: Unavailable"
        );

        setLabelText(
            storageFreeLabel,
            "Free: Unavailable"
        );

        return;
    }

    auto formatStorageSize = [](uint64_t bytes) -> String {
        const double KB = 1024.0;
        const double MB = 1024.0 * 1024.0;
        const double GB = 1024.0 * 1024.0 * 1024.0;

        if (bytes >= GB) {
            return String(
                (double)bytes / GB,
                2
            ) + " GB";
        }

        if (bytes >= MB) {
            return String(
                (double)bytes / MB,
                2
            ) + " MB";
        }

        if (bytes >= KB) {
            return String(
                (double)bytes / KB,
                2
            ) + " KB";
        }

        return String((unsigned long)bytes) + " Bytes";
    };

    setLabelText(
        storageStatusLabel,
        "SD Card Ready"
    );

    setLabelText(
        storageCapacityLabel,
        "Total: " + formatStorageSize(info.totalBytes)
    );

    setLabelText(
        storageUsedLabel,
        "Used: " + formatStorageSize(info.usedBytes)
    );

    setLabelText(
        storageFreeLabel,
        "Free: " + formatStorageSize(info.freeBytes)
    );
}

// ------------------------------------------------------------
// Storage refresh callback
// ------------------------------------------------------------

static void storageRefreshEvent(lv_event_t *event) {
    (void)event;

    PicoStorage::update();

    updateStorageInformation();
}

// ------------------------------------------------------------
// Open File Manager callback
// ------------------------------------------------------------

static void openFileManagerEvent(lv_event_t *event) {
    (void)event;

    navigateTo(PicoUI::Page::FILE_MANAGER);
}

// ------------------------------------------------------------
// Storage page
// ------------------------------------------------------------

static void showStorage() {
    lv_obj_t *page = makeScrollPage("Storage");

    if (page == nullptr) return;

    lv_obj_t *statusCard = makeCard(page);

    makeLabel(
        statusCard,
        "SD Card Status",
        20,
        C_TEXT
    );

    storageStatusLabel =
        makeLabel(
            statusCard,
            "Checking SD Card...",
            14,
            C_MUTED
        );

    lv_obj_t *capacityCard = makeCard(page);

    makeLabel(
        capacityCard,
        "Storage Information",
        20,
        C_TEXT
    );

    storageCapacityLabel =
        makeLabel(
            capacityCard,
            "Total: Checking...",
            14,
            C_TEXT
        );

    storageUsedLabel =
        makeLabel(
            capacityCard,
            "Used: Checking...",
            14,
            C_TEXT
        );

    storageFreeLabel =
        makeLabel(
            capacityCard,
            "Free: Checking...",
            14,
            C_TEXT
        );

    makeButton(
        capacityCard,
        "Refresh Storage",
        C_BLUE,
        storageRefreshEvent
    );

    lv_obj_t *managerCard = makeCard(page);

    makeLabel(
        managerCard,
        "File Management",
        20,
        C_TEXT
    );

    makeLabel(
        managerCard,
        "Browse folders, view files, create folders, rename, copy, move and delete supported files.",
        13,
        C_MUTED
    );

    makeButton(
        managerCard,
        "Open File Manager",
        C_GREEN,
        openFileManagerEvent
    );

    makeButton(
        page,
        "Back to Settings",
        C_PURPLE,
        [](lv_event_t *event) {
            (void)event;
            navigateTo(PicoUI::Page::SETTINGS);
        }
    );

    updateStorageInformation();
}

// ------------------------------------------------------------
// File Manager page
// ------------------------------------------------------------

static void showFileManager() {
    lv_obj_t *page = makeScrollPage("My Files");

    if (page == nullptr) return;

    if (!PicoStorage::isReady()) {
        makeLabel(
            page,
            "SD Card is not ready. Check the SD Card and restart PICO.",
            15,
            C_RED
        );

        makeButton(
            page,
            "Refresh Storage",
            C_BLUE,
            storageRefreshEvent
        );

        return;
    }

    // Main File Manager interface
    PicoFileManager::show(page);
}
// ============================================================
// PART 5/7 — DISPLAY, SOUND AND SYSTEM SETTINGS
// ============================================================

// ------------------------------------------------------------
// Settings state
// ------------------------------------------------------------

static int picoBrightness = 100;
static int picoVolume = 70;

static bool picoMute = false;
static bool picoAutoBrightness = false;
static bool picoScreenTimeoutEnabled = true;

static lv_obj_t *brightnessValueLabel = nullptr;
static lv_obj_t *volumeValueLabel = nullptr;
static lv_obj_t *soundStatusLabel = nullptr;
static lv_obj_t *displayStatusLabel = nullptr;
static lv_obj_t *systemStatusLabel = nullptr;

// ------------------------------------------------------------
// Apply display brightness
// ------------------------------------------------------------

static void applyBrightness(int brightness) {
    picoBrightness = constrain(brightness, 5, 100);

    // ESP32 Arduino Core 3.x analogWrite support.
    // Actual brightness depends on the board's backlight circuit.
    int pwmValue = map(picoBrightness, 0, 100, 0, 255);

    analogWrite(
        PicoBoard::PIN_BACKLIGHT,
        pwmValue
    );

    if (brightnessValueLabel != nullptr) {
        String text = String(picoBrightness);
        text += "%";

        setLabelText(
            brightnessValueLabel,
            text
        );
    }
}

// ------------------------------------------------------------
// Brightness slider callback
// ------------------------------------------------------------

static void brightnessSliderEvent(lv_event_t *event) {
    lv_obj_t *slider = lv_event_get_target(event);

    int value = lv_slider_get_value(slider);

    applyBrightness(value);
}

// ------------------------------------------------------------
// Brightness preset callbacks
// ------------------------------------------------------------

static void brightnessLowEvent(lv_event_t *event) {
    (void)event;

    applyBrightness(30);
}

static void brightnessMediumEvent(lv_event_t *event) {
    (void)event;

    applyBrightness(60);
}

static void brightnessHighEvent(lv_event_t *event) {
    (void)event;

    applyBrightness(100);
}

// ------------------------------------------------------------
// Display settings page
// ------------------------------------------------------------

static void showDisplaySettings() {
    lv_obj_t *page = makeScrollPage("Display Settings");

    if (page == nullptr) return;

    lv_obj_t *brightnessCard = makeCard(page);

    makeLabel(
        brightnessCard,
        "Screen Brightness",
        20,
        C_TEXT
    );

    brightnessValueLabel =
        makeLabel(
            brightnessCard,
            String(picoBrightness).c_str(),
            16,
            C_BLUE
        );

    lv_obj_t *brightnessSlider =
        lv_slider_create(brightnessCard);

    lv_obj_set_width(
        brightnessSlider,
        LV_PCT(100)
    );

    lv_slider_set_range(
        brightnessSlider,
        5,
        100
    );

    lv_slider_set_value(
        brightnessSlider,
        picoBrightness,
        LV_ANIM_OFF
    );

    lv_obj_add_event_cb(
        brightnessSlider,
        brightnessSliderEvent,
        LV_EVENT_VALUE_CHANGED,
        nullptr
    );

    makeButton(
        brightnessCard,
        "Low Brightness",
        C_BLUE,
        brightnessLowEvent
    );

    makeButton(
        brightnessCard,
        "Medium Brightness",
        C_PURPLE,
        brightnessMediumEvent
    );

    makeButton(
        brightnessCard,
        "Maximum Brightness",
        C_GREEN,
        brightnessHighEvent
    );

    lv_obj_t *optionsCard = makeCard(page);

    makeLabel(
        optionsCard,
        "Display Options",
        20,
        C_TEXT
    );

    makeSwitch(
        optionsCard,
        "Auto Brightness (UI only)",
        picoAutoBrightness,
        [](lv_event_t *event) {
            lv_obj_t *toggle = lv_event_get_target(event);

            picoAutoBrightness =
                lv_obj_has_state(
                    toggle,
                    LV_STATE_CHECKED
                );
        }
    );

    makeSwitch(
        optionsCard,
        "Screen Timeout Option",
        picoScreenTimeoutEnabled,
        [](lv_event_t *event) {
            lv_obj_t *toggle = lv_event_get_target(event);

            picoScreenTimeoutEnabled =
                lv_obj_has_state(
                    toggle,
                    LV_STATE_CHECKED
                );
        }
    );

    displayStatusLabel =
        makeLabel(
            page,
            "Brightness control ready.",
            13,
            C_MUTED
        );

    makeButton(
        page,
        "Back to Settings",
        C_PURPLE,
        [](lv_event_t *event) {
            (void)event;
            navigateTo(PicoUI::Page::SETTINGS);
        }
    );

    applyBrightness(picoBrightness);
}

// ------------------------------------------------------------
// Volume state
// ------------------------------------------------------------

static void applyVolume(int volume) {
    picoVolume = constrain(volume, 0, 100);

    if (volumeValueLabel != nullptr) {
        String text = String(picoVolume);
        text += "%";

        setLabelText(
            volumeValueLabel,
            text
        );
    }

    if (soundStatusLabel != nullptr) {
        if (picoMute) {
            setLabelText(
                soundStatusLabel,
                "Muted. Audio hardware is required for sound output."
            );
        } else {
            setLabelText(
                soundStatusLabel,
                "Volume setting updated. Audio output requires compatible hardware."
            );
        }
    }
}

// ------------------------------------------------------------
// Volume slider callback
// ------------------------------------------------------------

static void volumeSliderEvent(lv_event_t *event) {
    lv_obj_t *slider = lv_event_get_target(event);

    applyVolume(
        lv_slider_get_value(slider)
    );
}

// ------------------------------------------------------------
// Mute callback
// ------------------------------------------------------------

static void muteToggleEvent(lv_event_t *event) {
    lv_obj_t *toggle = lv_event_get_target(event);

    picoMute = lv_obj_has_state(
        toggle,
        LV_STATE_CHECKED
    );

    applyVolume(picoVolume);
}

// ------------------------------------------------------------
// Sound settings page
// ------------------------------------------------------------

static void showSound() {
    lv_obj_t *page = makeScrollPage("Sound Settings");

    if (page == nullptr) return;

    lv_obj_t *volumeCard = makeCard(page);

    makeLabel(
        volumeCard,
        "Volume Control",
        20,
        C_TEXT
    );

    volumeValueLabel =
        makeLabel(
            volumeCard,
            String(picoVolume).c_str(),
            16,
            C_BLUE
        );

    lv_obj_t *volumeSlider =
        lv_slider_create(volumeCard);

    lv_obj_set_width(
        volumeSlider,
        LV_PCT(100)
    );

    lv_slider_set_range(
        volumeSlider,
        0,
        100
    );

    lv_slider_set_value(
        volumeSlider,
        picoVolume,
        LV_ANIM_OFF
    );

    lv_obj_add_event_cb(
        volumeSlider,
        volumeSliderEvent,
        LV_EVENT_VALUE_CHANGED,
        nullptr
    );

    makeSwitch(
        volumeCard,
        "Mute",
        picoMute,
        muteToggleEvent
    );

    soundStatusLabel =
        makeLabel(
            volumeCard,
            "Audio hardware status: Not configured.",
            13,
            C_MUTED
        );

    lv_obj_t *audioCard = makeCard(page);

    makeLabel(
        audioCard,
        "Audio Hardware",
        20,
        C_TEXT
    );

    makeLabel(
        audioCard,
        "PICO can prepare volume controls now. Actual microphone and speaker operation requires compatible I2S hardware and its driver.",
        13,
        C_MUTED
    );

    makeLabel(
        audioCard,
        "Planned microphone: INMP441",
        13,
        C_TEXT
    );

    makeLabel(
        audioCard,
        "Planned amplifier: MAX98357A",
        13,
        C_TEXT
    );

    makeButton(
        page,
        "Back to Settings",
        C_PURPLE,
        [](lv_event_t *event) {
            (void)event;
            navigateTo(PicoUI::Page::SETTINGS);
        }
    );

    applyVolume(picoVolume);
}

// ------------------------------------------------------------
// General system information
// ------------------------------------------------------------

static void showSystem() {
    lv_obj_t *page = makeScrollPage("System Settings");

    if (page == nullptr) return;

    lv_obj_t *systemCard = makeCard(page);

    makeLabel(
        systemCard,
        "PICO System",
        20,
        C_TEXT
    );

    makeLabel(
        systemCard,
        "Personal Intelligence & Creative Operator",
        14,
        C_MUTED
    );

    makeLabel(
        systemCard,
        "Device: ESP32-S3",
        14,
        C_TEXT
    );

    makeLabel(
        systemCard,
        "Display: 320 x 480",
        14,
        C_TEXT
    );

    makeLabel(
        systemCard,
        "Firmware: PICO",
        14,
        C_TEXT
    );

    lv_obj_t *memoryCard = makeCard(page);

    makeLabel(
        memoryCard,
        "Memory Information",
        20,
        C_TEXT
    );

    size_t freeHeap = ESP.getFreeHeap();
    size_t totalHeap = ESP.getHeapSize();
    size_t freePsram = ESP.getFreePsram();

    String heapText = "Free Heap: ";
    heapText += String(freeHeap / 1024);
    heapText += " KB";

    makeLabel(
        memoryCard,
        heapText.c_str(),
        14,
        C_TEXT
    );

    String totalText = "Total Heap: ";
    totalText += String(totalHeap / 1024);
    totalText += " KB";

    makeLabel(
        memoryCard,
        totalText.c_str(),
        14,
        C_TEXT
    );

    String psramText = "Free PSRAM: ";
    psramText += String(freePsram / 1024);
    psramText += " KB";

    makeLabel(
        memoryCard,
        psramText.c_str(),
        14,
        C_TEXT
    );

    lv_obj_t *statusCard = makeCard(page);

    makeLabel(
        statusCard,
        "System Status",
        20,
        C_TEXT
    );

    systemStatusLabel =
        makeLabel(
            statusCard,
            "System running.",
            14,
            C_GREEN
        );

    makeButton(
        page,
        "Refresh System Information",
        C_BLUE,
        [](lv_event_t *event) {
            (void)event;
            showSystem();
        }
    );

    makeButton(
        page,
        "Back to Settings",
        C_PURPLE,
        [](lv_event_t *event) {
            (void)event;
            navigateTo(PicoUI::Page::SETTINGS);
        }
    );
}
// ============================================================
// PART 6/7 — SECURITY, PRIVACY, POWER AND SETTINGS
// ============================================================

// ------------------------------------------------------------
// Security and privacy settings state
// ------------------------------------------------------------

static bool picoOwnerMode = true;
static bool picoPrivacyEnabled = true;
static bool picoHistoryEnabled = true;
static bool picoPermissionRequired = true;

static lv_obj_t *securityStatusLabel = nullptr;
static lv_obj_t *privacyStatusLabel = nullptr;
static lv_obj_t *powerStatusLabel = nullptr;

// ------------------------------------------------------------
// Owner mode
// ------------------------------------------------------------

static void switchOwnerModeEvent(lv_event_t *event) {
    (void)event;

    PicoUI::setMode(PicoUI::Mode::OWNER);

    picoOwnerMode = true;

    if (securityStatusLabel != nullptr) {
        setLabelText(
            securityStatusLabel,
            "Owner Mode selected."
        );
    }

    navigateTo(PicoUI::Page::HOME);
}

// ------------------------------------------------------------
// Public mode
// ------------------------------------------------------------

static void switchPublicModeEvent(lv_event_t *event) {
    (void)event;

    PicoUI::setMode(PicoUI::Mode::PUBLIC);

    picoOwnerMode = false;

    if (securityStatusLabel != nullptr) {
        setLabelText(
            securityStatusLabel,
            "Public Mode selected."
        );
    }

    navigateTo(PicoUI::Page::HOME);
}

// ------------------------------------------------------------
// Security permission setting
// ------------------------------------------------------------

static void permissionToggleEvent(lv_event_t *event) {
    lv_obj_t *toggle = lv_event_get_target(event);

    picoPermissionRequired =
        lv_obj_has_state(
            toggle,
            LV_STATE_CHECKED
        );

    if (securityStatusLabel != nullptr) {
        setLabelText(
            securityStatusLabel,
            picoPermissionRequired
                ? "Permission protection enabled."
                : "Permission protection disabled."
        );
    }
}

// ------------------------------------------------------------
// Security page
// ------------------------------------------------------------

static void showSecurity() {
    lv_obj_t *page = makeScrollPage("Security & Owner");

    if (page == nullptr) return;

    lv_obj_t *modeCard = makeCard(page);

    makeLabel(
        modeCard,
        "PICO Operating Mode",
        20,
        C_TEXT
    );

    makeLabel(
        modeCard,
        "Owner Mode provides access to owner features. Public Mode provides a limited interface.",
        13,
        C_MUTED
    );

    makeButton(
        modeCard,
        "Switch to Owner Mode",
        C_BLUE,
        switchOwnerModeEvent
    );

    makeButton(
        modeCard,
        "Switch to Public Mode",
        C_PURPLE,
        switchPublicModeEvent
    );

    lv_obj_t *permissionCard = makeCard(page);

    makeLabel(
        permissionCard,
        "Permission Controls",
        20,
        C_TEXT
    );

    makeSwitch(
        permissionCard,
        "Require permission for important actions",
        picoPermissionRequired,
        permissionToggleEvent
    );

    makeLabel(
        permissionCard,
        "Important file operations should request confirmation. Full voice-based owner verification requires a microphone and a separate authentication module.",
        13,
        C_MUTED
    );

    securityStatusLabel =
        makeLabel(
            page,
            "Security settings ready.",
            14,
            C_GREEN
        );

    makeButton(
        page,
        "Back to Settings",
        C_PURPLE,
        [](lv_event_t *event) {
            (void)event;
            navigateTo(PicoUI::Page::SETTINGS);
        }
    );
}

// ------------------------------------------------------------
// Privacy settings callbacks
// ------------------------------------------------------------

static void privacyToggleEvent(lv_event_t *event) {
    lv_obj_t *toggle = lv_event_get_target(event);

    picoPrivacyEnabled =
        lv_obj_has_state(
            toggle,
            LV_STATE_CHECKED
        );

    if (privacyStatusLabel != nullptr) {
        setLabelText(
            privacyStatusLabel,
            picoPrivacyEnabled
                ? "Privacy protection enabled."
                : "Privacy protection disabled."
        );
    }
}

// ------------------------------------------------------------
// History toggle
// ------------------------------------------------------------

static void historyToggleEvent(lv_event_t *event) {
    lv_obj_t *toggle = lv_event_get_target(event);

    picoHistoryEnabled =
        lv_obj_has_state(
            toggle,
            LV_STATE_CHECKED
        );

    if (privacyStatusLabel != nullptr) {
        setLabelText(
            privacyStatusLabel,
            picoHistoryEnabled
                ? "History option enabled."
                : "History option disabled."
        );
    }
}

// ------------------------------------------------------------
// Privacy page
// ------------------------------------------------------------

static void showPrivacy() {
    lv_obj_t *page = makeScrollPage("Privacy & History");

    if (page == nullptr) return;

    lv_obj_t *privacyCard = makeCard(page);

    makeLabel(
        privacyCard,
        "Privacy Controls",
        20,
        C_TEXT
    );

    makeSwitch(
        privacyCard,
        "Privacy Protection",
        picoPrivacyEnabled,
        privacyToggleEvent
    );

    makeSwitch(
        privacyCard,
        "Conversation History",
        picoHistoryEnabled,
        historyToggleEvent
    );

    lv_obj_t *permissionCard = makeCard(page);

    makeLabel(
        permissionCard,
        "Data and Permissions",
        20,
        C_TEXT
    );

    makeLabel(
        permissionCard,
        "PICO should request permission before important file creation, modification or deletion.",
        13,
        C_MUTED
    );

    makeLabel(
        permissionCard,
        "History storage and deletion require a dedicated SD-card history module.",
        13,
        C_MUTED
    );

    privacyStatusLabel =
        makeLabel(
            page,
            "Privacy settings ready.",
            14,
            C_GREEN
        );

    makeButton(
        page,
        "Back to Settings",
        C_PURPLE,
        [](lv_event_t *event) {
            (void)event;
            navigateTo(PicoUI::Page::SETTINGS);
        }
    );
}

// ------------------------------------------------------------
// Power page
// ------------------------------------------------------------

static void showPower() {
    lv_obj_t *page = makeScrollPage("Power Settings");

    if (page == nullptr) return;

    lv_obj_t *powerCard = makeCard(page);

    makeLabel(
        powerCard,
        "Power Management",
        20,
        C_TEXT
    );

    makeLabel(
        powerCard,
        "PICO uses an external power bank. Actual power on/off control depends on the power bank and physical power circuit.",
        13,
        C_MUTED
    );

    powerStatusLabel =
        makeLabel(
            powerCard,
            "Device is running.",
            14,
            C_GREEN
        );

    makeLabel(
        powerCard,
        "Use the physical power button to turn the device on or off.",
        13,
        C_MUTED
    );

    makeButton(
        powerCard,
        "Restart PICO",
        C_ORANGE,
        [](lv_event_t *event) {
            (void)event;

            lv_obj_t *message = lv_msgbox_create(
                nullptr,
                "Restart PICO",
                "Are you sure you want to restart?",
                nullptr,
                true
            );

            if (message == nullptr) return;

            lv_obj_t *restartButton =
                lv_msgbox_add_footer_button(
                    message,
                    "Restart"
                );

            lv_obj_t *cancelButton =
                lv_msgbox_add_footer_button(
                    message,
                    "Cancel"
                );

            lv_obj_add_event_cb(
                restartButton,
                [](lv_event_t *e) {
                    (void)e;
                    ESP.restart();
                },
                LV_EVENT_CLICKED,
                nullptr
            );

            lv_obj_add_event_cb(
                cancelButton,
                [](lv_event_t *e) {
                    (void)e;

                    lv_obj_t *msg =
                        lv_event_get_current_target(e);

                    lv_obj_t *parent =
                        lv_obj_get_parent(msg);

                    if (parent != nullptr) {
                        lv_msgbox_close(parent);
                    }
                },
                LV_EVENT_CLICKED,
                nullptr
            );
        }
    );

    makeLabel(
        powerCard,
        "Deep sleep and automatic shutdown are not enabled in this version.",
        13,
        C_MUTED
    );

    makeButton(
        page,
        "Back to Settings",
        C_PURPLE,
        [](lv_event_t *event) {
            (void)event;
            navigateTo(PicoUI::Page::SETTINGS);
        }
    );
}

// ------------------------------------------------------------
// About page
// ------------------------------------------------------------

static void showAbout() {
    lv_obj_t *page = makeScrollPage("About PICO");

    if (page == nullptr) return;

    lv_obj_t *aboutCard = makeCard(page);

    makeLabel(
        aboutCard,
        "PICO",
        25,
        C_BLUE
    );

    makeLabel(
        aboutCard,
        "Personal Intelligence & Creative Operator",
        15,
        C_TEXT
    );

    makeLabel(
        aboutCard,
        "Project: YEASIN AI POCKET",
        14,
        C_TEXT
    );

    makeLabel(
        aboutCard,
        "Hardware: ESP32-S3",
        14,
        C_TEXT
    );

    makeLabel(
        aboutCard,
        "Display: 320 x 480 Capacitive Touchscreen",
        14,
        C_TEXT
    );

    makeLabel(
        aboutCard,
        "Storage: External microSD card",
        14,
        C_TEXT
    );

    makeLabel(
        aboutCard,
        "Firmware: PICO Firmware",
        14,
        C_TEXT
    );

    makeLabel(
        aboutCard,
        "Advanced AI, voice interaction, browser and media functions require their respective software modules and hardware or internet access.",
        13,
        C_MUTED
    );

    makeButton(
        page,
        "Back to Settings",
        C_PURPLE,
        [](lv_event_t *event) {
            (void)event;
            navigateTo(PicoUI::Page::SETTINGS);
        }
    );
}

// ------------------------------------------------------------
// Settings navigation helper
// ------------------------------------------------------------

static void addSettingsButton(
    lv_obj_t *parent,
    const char *title,
    const char *description,
    lv_color_t color,
    PicoUI::Page destination
) {
    lv_obj_t *card = makeCard(parent);

    if (card == nullptr) return;

    makeLabel(
        card,
        title,
        17,
        C_TEXT
    );

    if (description != nullptr) {
        makeLabel(
            card,
            description,
            12,
            C_MUTED
        );
    }

    makeButton(
        card,
        "Open",
        color,
        [](lv_event_t *event) {
            PicoUI::Page page =
                (PicoUI::Page)(intptr_t)
                lv_event_get_user_data(event);

            navigateTo(page);
        },
        (void *)(intptr_t)destination
    );
}

// ------------------------------------------------------------
// Main settings page
// ------------------------------------------------------------

static void showSettings() {
    lv_obj_t *page = makeScrollPage("Settings");

    if (page == nullptr) return;

    makeLabel(
        page,
        "Configure your PICO device.",
        14,
        C_MUTED
    );

    addSettingsButton(
        page,
        "Wi-Fi & Network",
        "Connect to Wi-Fi and manage networks.",
        C_BLUE,
        PicoUI::Page::NETWORK
    );

    addSettingsButton(
        page,
        "Display",
        "Brightness and screen options.",
        C_PURPLE,
        PicoUI::Page::DISPLAY_SETTINGS
    );

    addSettingsButton(
        page,
        "Sound",
        "Volume and audio configuration.",
        C_GREEN,
        PicoUI::Page::SOUND
    );

    addSettingsButton(
        page,
        "Storage",
        "SD card information and file manager.",
        C_BLUE,
        PicoUI::Page::STORAGE
    );

    addSettingsButton(
        page,
        "Security & Owner",
        "Owner Mode, Public Mode and permissions.",
        C_ORANGE,
        PicoUI::Page::SECURITY
    );

    addSettingsButton(
        page,
        "Privacy & History",
        "Privacy and conversation history settings.",
        C_PURPLE,
        PicoUI::Page::PRIVACY
    );

    addSettingsButton(
        page,
        "Power",
        "Power management and restart.",
        C_RED,
        PicoUI::Page::POWER
    );

    addSettingsButton(
        page,
        "System",
        "Hardware, memory and system information.",
        C_BLUE,
        PicoUI::Page::SYSTEM
    );

    addSettingsButton(
        page,
        "About PICO",
        "Firmware and device information.",
        C_GREEN,
        PicoUI::Page::ABOUT
    );
}
// ============================================================
// PART 7/7 — MAIN NAVIGATION AND PICO CORE SYSTEM
// ============================================================

// ------------------------------------------------------------
// Navigation state
// ------------------------------------------------------------

static PicoUI::Page picoActivePage = PicoUI::Page::HOME;
static PicoUI::Page picoPreviousPage = PicoUI::Page::HOME;

static PicoUI::Mode picoActiveMode = PicoUI::Mode::OWNER;

static bool picoUIInitialized = false;

static uint32_t lastWiFiUIUpdate = 0;
static uint32_t lastStorageUIUpdate = 0;

static const uint32_t WIFI_UPDATE_INTERVAL = 2000;
static const uint32_t STORAGE_UPDATE_INTERVAL = 5000;

// ------------------------------------------------------------
// Page routing
// ------------------------------------------------------------

static void showCurrentPage() {

    switch (picoActivePage) {

        case PicoUI::Page::HOME:
            showHome();
            break;

        case PicoUI::Page::SETTINGS:
            showSettings();
            break;

        case PicoUI::Page::NETWORK:
            showWiFi();
            break;

        case PicoUI::Page::DISPLAY_SETTINGS:
            showDisplaySettings();
            break;

        case PicoUI::Page::SOUND:
            showSound();
            break;

        case PicoUI::Page::STORAGE:
            showStorage();
            break;

        case PicoUI::Page::FILE_MANAGER:
            showFileManager();
            break;

        case PicoUI::Page::SECURITY:
            showSecurity();
            break;

        case PicoUI::Page::PRIVACY:
            showPrivacy();
            break;

        case PicoUI::Page::POWER:
            showPower();
            break;

        case PicoUI::Page::SYSTEM:
            showSystem();
            break;

        case PicoUI::Page::ABOUT:
            showAbout();
            break;

        case PicoUI::Page::BLUETOOTH:
            showConnectedDevices();
            break;

        // ----------------------------------------------------
        // Applications requiring additional modules
        // ----------------------------------------------------

        case PicoUI::Page::AI_ASSISTANT:
            showPlaceholder(
                "AI Assistant",
                "AI voice and cloud assistant module is not connected yet."
            );
            break;

        case PicoUI::Page::BROWSER:
            showPlaceholder(
                "Browser",
                "Browser module requires an internet interface."
            );
            break;

        case PicoUI::Page::GALLERY:
            showPlaceholder(
                "Gallery",
                "Image gallery module is not connected yet."
            );
            break;

        case PicoUI::Page::VIDEO_PLAYER:
            showPlaceholder(
                "Video Player",
                "Video playback module requires compatible media decoding."
            );
            break;

        case PicoUI::Page::MUSIC_PLAYER:
            showPlaceholder(
                "Music Player",
                "Music playback requires compatible audio hardware."
            );
            break;

        case PicoUI::Page::GAMES:
            showPlaceholder(
                "Games",
                "Game launcher module is not connected yet."
            );
            break;

        case PicoUI::Page::MODELS:
            showPlaceholder(
                "3D Models",
                "3D model viewer module is not connected yet."
            );
            break;

        case PicoUI::Page::STUDY:
            showPlaceholder(
                "Study",
                "Offline study library module is not connected yet."
            );
            break;

        case PicoUI::Page::NOTES:
            showPlaceholder(
                "Notes",
                "Notes storage module is not connected yet."
            );
            break;

        case PicoUI::Page::CALCULATOR:
            showPlaceholder(
                "Calculator",
                "Calculator application is not connected yet."
            );
            break;

        case PicoUI::Page::CALENDAR:
            showPlaceholder(
                "Calendar",
                "Calendar module is not connected yet."
            );
            break;

        case PicoUI::Page::CLOCK:
            showPlaceholder(
                "Clock",
                "Clock application is not connected yet."
            );
            break;

        case PicoUI::Page::WEATHER:
            showPlaceholder(
                "Weather",
                "Weather information requires an internet connection."
            );
            break;

        case PicoUI::Page::PHONE_LINK:
            showPlaceholder(
                "Phone Link",
                "Phone connection module is not connected yet."
            );
            break;

        case PicoUI::Page::APPS:
            showPlaceholder(
                "Applications",
                "Application manager is not connected yet."
            );
            break;

        default:
            picoActivePage = PicoUI::Page::HOME;
            showHome();
            break;
    }
}

// ------------------------------------------------------------
// Placeholder page
// ------------------------------------------------------------

static void showPlaceholder(
    const char *title,
    const char *description
) {
    lv_obj_t *page = makeScrollPage(title);

    if (page == nullptr) return;

    lv_obj_t *card = makeCard(page);

    makeLabel(
        card,
        title,
        21,
        C_TEXT
    );

    makeLabel(
        card,
        description,
        14,
        C_MUTED
    );

    makeLabel(
        card,
        "This application will be activated when its required module is integrated.",
        13,
        C_MUTED
    );

    makeButton(
        page,
        "Back to Home",
        C_BLUE,
        [](lv_event_t *event) {
            (void)event;
            navigateTo(PicoUI::Page::HOME);
        }
    );
}

// ------------------------------------------------------------
// Main navigation function
// ------------------------------------------------------------

static void navigateTo(PicoUI::Page page) {

    if (!picoUIInitialized && page != PicoUI::Page::HOME) {
        return;
    }

    picoPreviousPage = picoActivePage;
    picoActivePage = page;

    showCurrentPage();
}

// ------------------------------------------------------------
// Back navigation
// ------------------------------------------------------------

static void goBackInternal() {

    if (picoActivePage == PicoUI::Page::HOME) {
        return;
    }

    if (picoActivePage == PicoUI::Page::FILE_MANAGER ||
        picoActivePage == PicoUI::Page::NETWORK ||
        picoActivePage == PicoUI::Page::SETTINGS ||
        picoActivePage == PicoUI::Page::AI_ASSISTANT ||
        picoActivePage == PicoUI::Page::BROWSER ||
        picoActivePage == PicoUI::Page::GAMES ||
        picoActivePage == PicoUI::Page::MODELS ||
        picoActivePage == PicoUI::Page::STUDY ||
        picoActivePage == PicoUI::Page::GALLERY ||
        picoActivePage == PicoUI::Page::VIDEO_PLAYER ||
        picoActivePage == PicoUI::Page::MUSIC_PLAYER) {

        navigateTo(PicoUI::Page::HOME);
        return;
    }

    navigateTo(PicoUI::Page::SETTINGS);
}

// ------------------------------------------------------------
// Public PICO UI API
// ------------------------------------------------------------

namespace PicoUI {

// ------------------------------------------------------------
// Initialize
// ------------------------------------------------------------

void begin() {

    if (picoUIInitialized) {
        return;
    }

    // Display and LVGL initialization must be completed
    // by the display initialization code in this file.

    picoActiveMode = Mode::OWNER;
    picoActivePage = Page::HOME;

    picoOwnerMode = true;

    lastWiFiUIUpdate = millis();
    lastStorageUIUpdate = millis();

    picoUIInitialized = true;

    showHome();

    Serial.println("[PICO UI] Initialized.");
}

// ------------------------------------------------------------
// Update
// ------------------------------------------------------------

void update() {

    if (!picoUIInitialized) {
        return;
    }

    uint32_t now = millis();

    // Wi-Fi UI status refresh
    if (now - lastWiFiUIUpdate >= WIFI_UPDATE_INTERVAL) {

        lastWiFiUIUpdate = now;

        updateWiFiStatus();

        if (picoActivePage == Page::NETWORK ||
            picoActivePage == Page::BLUETOOTH) {

            updateSignalAnalysis();
        }
    }

    // Storage status refresh
    if (now - lastStorageUIUpdate >= STORAGE_UPDATE_INTERVAL) {

        lastStorageUIUpdate = now;

        if (picoActivePage == Page::STORAGE) {
            updateStorageInformation();
        }
    }

    // Complete pending Wi-Fi connection and save credentials.
    if (pendingWiFiConnection &&
        WiFiManagerPico::isConnected()) {

        pendingWiFiConnection = false;

        if (pendingWiFiSave) {

            WiFiManagerPico::saveNetwork(
                selectedSSID.c_str(),
                pendingWiFiPassword.c_str()
            );

            pendingWiFiSave = false;
        }

        updateWiFiStatus();
        updateSavedNetworkList();
    }

    // LVGL event and rendering handler.
    lv_timer_handler();
}

// ------------------------------------------------------------
// Change operating mode
// ------------------------------------------------------------

void setMode(Mode mode) {

    picoActiveMode = mode;

    picoOwnerMode = (mode == Mode::OWNER);

    showHome();

    Serial.println(
        picoOwnerMode
            ? "[PICO] Owner Mode"
            : "[PICO] Public Mode"
    );
}

// ------------------------------------------------------------
// Get current mode
// ------------------------------------------------------------

Mode getMode() {
    return picoActiveMode;
}

// ------------------------------------------------------------
// Open page
// ------------------------------------------------------------

void openPage(Page page) {
    navigateTo(page);
}

// ------------------------------------------------------------
// Get current page
// ------------------------------------------------------------

Page getCurrentPage() {
    return picoActivePage;
}

// ------------------------------------------------------------
// Go to home
// ------------------------------------------------------------

void goHome() {
    navigateTo(Page::HOME);
}

// ------------------------------------------------------------
// Go back
// ------------------------------------------------------------

void goBack() {
    goBackInternal();
}

} // namespace PicoUI
