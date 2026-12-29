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
#include <esp_heap_caps.h>
#include <WiFi.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace PicoUI {

// ============================================================
// CONFIGURATION
// ============================================================

static constexpr int SCREEN_W = 320;
static constexpr int SCREEN_H = 480;
static constexpr int BUFFER_LINES = 30;

// ============================================================
// COLORS
// ============================================================

static const lv_color_t PICO_WHITE  = lv_color_hex(0xFFFFFF);
static const lv_color_t PICO_BG     = lv_color_hex(0xF4F6FA);
static const lv_color_t PICO_TEXT   = lv_color_hex(0x202633);
static const lv_color_t PICO_MUTED  = lv_color_hex(0x778091);
static const lv_color_t PICO_BLUE   = lv_color_hex(0x3978E8);
static const lv_color_t PICO_PURPLE = lv_color_hex(0x8062D6);
static const lv_color_t PICO_CYAN   = lv_color_hex(0x36AFC5);
static const lv_color_t PICO_GREEN  = lv_color_hex(0x35A875);
static const lv_color_t PICO_ORANGE = lv_color_hex(0xE99A43);
static const lv_color_t PICO_BORDER = lv_color_hex(0xE1E5EC);

// ============================================================
// STATE
// ============================================================

static Mode currentMode = Mode::OWNER;
static Page currentPage = Page::HOME;
static Page previousPage = Page::HOME;

static bool displayReady = false;
static bool touchReady = false;

static unsigned long lastUpdate = 0;
static lv_display_t* lvDisplay = nullptr;
static uint16_t* drawBuffer = nullptr;

// Wi-Fi Password UI
static lv_obj_t* wifiPasswordPanel = nullptr;
static lv_obj_t* wifiSelectedSSIDLabel = nullptr;
static lv_obj_t* wifiPasswordInput = nullptr;
static String selectedWifiSSID = "";

static bool wifiSavePending = false;
static String pendingWifiSSID = "";
static String pendingWifiPassword = "";

// ============================================================
// DISPLAY OBJECTS
// ============================================================

static Arduino_DataBus* bus = nullptr;
static Arduino_GFX* panel = nullptr;
static Arduino_GFX* canvas = nullptr;

// ============================================================
// TOUCH OBJECT
// ============================================================

static JC3248W535_Touch touch;
static lv_indev_t* touchInput = nullptr;

// ============================================================
// PAGE OBJECTS
// ============================================================

static lv_obj_t* networkList = nullptr;
static lv_obj_t* wifiStatusLabel = nullptr;

// ============================================================
// FORWARD DECLARATIONS
// ============================================================

static void renderPage(Page page);

static void showHome();
static void showSettings();
static void showWiFi();
static void showGenericPage(Page page);
static void showRemainingPage(Page page);

static void updateNetworkList();
static void updateWiFiStatus();

static const char* getPageTitle(Page page);

static lv_obj_t* makeScrollPage();

static void addAppHeader(
    lv_obj_t* parent,
    const char* title
);

static void addInfoCard(
    lv_obj_t* parent,
    const char* title,
    const char* value
);

// ============================================================
// BASIC STYLE HELPERS
// ============================================================

static void styleCard(lv_obj_t* obj) {
    lv_obj_set_style_bg_color(
        obj,
        PICO_WHITE,
        0
    );

    lv_obj_set_style_bg_opa(
        obj,
        LV_OPA_COVER,
        0
    );

    lv_obj_set_style_border_color(
        obj,
        PICO_BORDER,
        0
    );

    lv_obj_set_style_border_width(
        obj,
        1,
        0
    );

    lv_obj_set_style_radius(
        obj,
        14,
        0
    );

    lv_obj_set_style_pad_all(
        obj,
        10,
        0
    );
}

static void styleLabel(
    lv_obj_t* label,
    const lv_color_t& color
) {
    lv_obj_set_style_text_color(
        label,
        color,
        0
    );

    lv_obj_set_style_text_font(
        label,
        &lv_font_montserrat_14,
        0
    );
}

// ============================================================
// SCROLL PAGE
// ============================================================

static lv_obj_t* makeScrollPage() {
    lv_obj_t* screen = lv_screen_active();

    lv_obj_clean(screen);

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

    lv_obj_t* scroll = lv_obj_create(screen);

    lv_obj_set_size(
        scroll,
        SCREEN_W - 20,
        SCREEN_H - 20
    );

    lv_obj_align(
        scroll,
        LV_ALIGN_TOP_MID,
        0,
        10
    );

    lv_obj_set_style_bg_opa(
        scroll,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_set_style_border_width(
        scroll,
        0,
        0
    );

    lv_obj_set_style_pad_all(
        scroll,
        4,
        0
    );

    lv_obj_set_style_pad_row(
        scroll,
        10,
        0
    );

    lv_obj_set_scroll_dir(
        scroll,
        LV_DIR_VER
    );

    lv_obj_set_flex_flow(
        scroll,
        LV_FLEX_FLOW_COLUMN
    );

    return scroll;
}

// ============================================================
// APP HEADER
// ============================================================

static void addAppHeader(
    lv_obj_t* parent,
    const char* title
) {
    lv_obj_t* header = lv_obj_create(parent);

    lv_obj_set_width(
        header,
        LV_PCT(100)
    );

    lv_obj_set_height(
        header,
        54
    );

    lv_obj_set_style_bg_opa(
        header,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_set_style_border_width(
        header,
        0,
        0
    );

    lv_obj_set_style_pad_all(
        header,
        4,
        0
    );

    lv_obj_t* titleLabel = lv_label_create(header);

    lv_label_set_text(
        titleLabel,
        title
    );

    styleLabel(
        titleLabel,
        PICO_TEXT
    );

    lv_obj_align(
        titleLabel,
        LV_ALIGN_LEFT_MID,
        0,
        0
    );

    lv_obj_t* picoLabel = lv_label_create(header);

    lv_label_set_text(
        picoLabel,
        "PICO"
    );

    styleLabel(
        picoLabel,
        PICO_BLUE
    );

    lv_obj_align(
        picoLabel,
        LV_ALIGN_RIGHT_MID,
        0,
        0
    );
}

// ============================================================
// NAVIGATION
// ============================================================

static void navigationEvent(lv_event_t* e) {
    Page target = static_cast<Page>(
        (intptr_t)lv_event_get_user_data(e)
    );

    previousPage = currentPage;
    currentPage = target;

    renderPage(currentPage);
}

static void backEvent(lv_event_t* e) {
    (void)e;

    currentPage = previousPage;

    renderPage(currentPage);
}

static void homeEvent(lv_event_t* e) {
    (void)e;

    previousPage = currentPage;
    currentPage = Page::HOME;

    renderPage(currentPage);
}

// ============================================================
// HOME BUTTON
// ============================================================

static void addHomeButton(
    lv_obj_t* parent,
    const char* title,
    Page target,
    const lv_color_t& color
) {
    lv_obj_t* button = lv_btn_create(parent);

    lv_obj_set_width(
        button,
        LV_PCT(100)
    );

    lv_obj_set_height(
        button,
        48
    );

    lv_obj_set_style_bg_color(
        button,
        color,
        0
    );

    lv_obj_set_style_radius(
        button,
        13,
        0
    );

    lv_obj_add_event_cb(
        button,
        navigationEvent,
        LV_EVENT_CLICKED,
        (void*)(intptr_t)target
    );

    lv_obj_t* label = lv_label_create(button);

    lv_label_set_text(
        label,
        title
    );

    styleLabel(
        label,
        PICO_WHITE
    );

    lv_obj_center(label);
}

// ============================================================
// HOME PAGE
// ============================================================

static void showHome() {
    lv_obj_t* scroll = makeScrollPage();

    addAppHeader(
        scroll,
        "YEASIN AI POCKET"
    );

    lv_obj_t* greeting = lv_label_create(scroll);

    lv_label_set_text(
        greeting,
        currentMode == Mode::OWNER
            ? "Welcome to PICO"
            : "Welcome"
    );

    styleLabel(
        greeting,
        PICO_TEXT
    );

    // Main assistant section
    lv_obj_t* core = lv_obj_create(scroll);

    lv_obj_set_width(
        core,
        LV_PCT(100)
    );

    lv_obj_set_height(
        core,
        88
    );

    lv_obj_set_style_bg_color(
        core,
        PICO_BLUE,
        0
    );

    lv_obj_set_style_bg_opa(
        core,
        LV_OPA_COVER,
        0
    );

    lv_obj_set_style_radius(
        core,
        18,
        0
    );

    lv_obj_set_style_border_width(
        core,
        0,
        0
    );

    lv_obj_t* coreTitle = lv_label_create(core);

    lv_label_set_text(
        coreTitle,
        "PICO CORE"
    );

    styleLabel(
        coreTitle,
        PICO_WHITE
    );

    lv_obj_align(
        coreTitle,
        LV_ALIGN_CENTER,
        0,
        -12
    );

    lv_obj_t* coreSubtitle = lv_label_create(core);

    lv_label_set_text(
        coreSubtitle,
        "Personal Intelligence Assistant"
    );

    styleLabel(
        coreSubtitle,
        PICO_WHITE
    );

    lv_obj_align(
        coreSubtitle,
        LV_ALIGN_CENTER,
        0,
        13
    );

    if (currentMode == Mode::OWNER) {
        addHomeButton(
            scroll,
            "AI Assistant",
            Page::AI_ASSISTANT,
            PICO_BLUE
        );

        addHomeButton(
            scroll,
            "Browser",
            Page::BROWSER,
            PICO_PURPLE
        );

        addHomeButton(
            scroll,
            "3D Models",
            Page::MODELS,
            PICO_CYAN
        );

        addHomeButton(
            scroll,
            "Games",
            Page::GAMES,
            PICO_GREEN
        );

        addHomeButton(
            scroll,
            "Study",
            Page::STUDY,
            PICO_ORANGE
        );

        addHomeButton(
            scroll,
            "My Files",
            Page::FILE_MANAGER,
            PICO_BLUE
        );
    } else {
        addHomeButton(
            scroll,
            "YouTube",
            Page::VIDEO_PLAYER,
            PICO_ORANGE
        );

        addHomeButton(
            scroll,
            "Google",
            Page::BROWSER,
            PICO_BLUE
        );

        addHomeButton(
            scroll,
            "My Files",
            Page::FILE_MANAGER,
            PICO_GREEN
        );
    }

    // Bottom controls
    addHomeButton(
        scroll,
        "Settings",
        Page::SETTINGS,
        PICO_PURPLE
    );

    addHomeButton(
        scroll,
        "Network & Internet",
        Page::NETWORK,
        PICO_CYAN
    );
}
// ============================================================
// PART 2/5 — SETTINGS AND NETWORK
// ============================================================

static void addSettingsItem(
    lv_obj_t* parent,
    const char* title,
    const char* subtitle,
    Page target
) {
    lv_obj_t* card = lv_obj_create(parent);

    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, 64);
    styleCard(card);

    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_add_event_cb(
        card,
        navigationEvent,
        LV_EVENT_CLICKED,
        (void*)(intptr_t)target
    );

    lv_obj_t* titleLabel = lv_label_create(card);
    lv_label_set_text(titleLabel, title);
    styleLabel(titleLabel, PICO_TEXT);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t* subLabel = lv_label_create(card);
    lv_label_set_text(subLabel, subtitle);
    styleLabel(subLabel, PICO_MUTED);
    lv_obj_align(subLabel, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

static void showSettings() {
    lv_obj_t* scroll = makeScrollPage();

    addAppHeader(scroll, "Settings");

    addSettingsItem(
        scroll, "Network & Internet",
        "Wi-Fi and network settings",
        Page::NETWORK
    );

    addSettingsItem(
        scroll, "Connected Devices",
        "Device connection settings",
        Page::BLUETOOTH
    );

    addSettingsItem(
        scroll, "Display",
        "Screen settings",
        Page::DISPLAY_SETTINGS
    );

    addSettingsItem(
        scroll, "Sound",
        "Audio settings",
        Page::SOUND
    );

    addSettingsItem(
        scroll, "Storage",
        "SD card information",
        Page::STORAGE
    );

    addSettingsItem(
        scroll, "Apps",
        "Installed apps",
        Page::APPS
    );

    addSettingsItem(
        scroll, "Security & Owner",
        "Owner and public mode",
        Page::SECURITY
    );

    addSettingsItem(
        scroll, "Privacy & History",
        "Privacy controls",
        Page::PRIVACY
    );

    addSettingsItem(
        scroll, "Power",
        "Power information",
        Page::POWER
    );

    addSettingsItem(
        scroll, "System",
        "System information",
        Page::SYSTEM
    );

    addSettingsItem(
        scroll, "About PICO",
        "Device information",
        Page::ABOUT
    );
}

// ============================================================
// NETWORK EVENTS
// ============================================================

static const char* getWiFiStatusText();

static void wifiToggleEvent(lv_event_t* e);
static void wifiScanEvent(lv_event_t* e);
static void wifiDisconnectEvent(lv_event_t* e);

static void updateNetworkList();

static void wifiPasswordToggleEvent(lv_event_t* e) {
    lv_obj_t* input = (lv_obj_t*)lv_event_get_user_data(e);

    bool hidden = lv_textarea_get_password_mode(input);

    lv_textarea_set_password_mode(input, !hidden);
}

static void wifiConnectEvent(lv_event_t* e) {
    (void)e;

    if (selectedWifiSSID.length() == 0 ||
        wifiPasswordInput == nullptr) {
        return;
    }

    pendingWifiSSID = selectedWifiSSID;
    pendingWifiPassword =
        lv_textarea_get_text(wifiPasswordInput);

    wifiSavePending = false;

    if (WiFiManagerPico::connect(
        pendingWifiSSID.c_str(),
        pendingWifiPassword.c_str()
    )) {
        wifiSavePending = true;

        if (wifiStatusLabel != nullptr) {
            lv_label_set_text(
                wifiStatusLabel,
                "Connecting..."
            );
        }
    } else {
        pendingWifiSSID = "";
        pendingWifiPassword = "";

        if (wifiStatusLabel != nullptr) {
            lv_label_set_text(
                wifiStatusLabel,
                "Connection failed"
            );
        }
    }
}

static void wifiToggleEvent(lv_event_t* e) {
    (void)e;

    bool enabled = !WiFiManagerPico::isEnabled();
    WiFiManagerPico::setEnabled(enabled);

    if (wifiStatusLabel != nullptr) {
        lv_label_set_text(
            wifiStatusLabel,
            enabled ? "Wi-Fi enabled" : "Wi-Fi disabled"
        );
    }

    if (enabled) {
        updateNetworkList();
    }
}

static void wifiScanEvent(lv_event_t* e) {
    (void)e;

    if (!WiFiManagerPico::isEnabled()) {
        WiFiManagerPico::setEnabled(true);
    }

    int count = WiFiManagerPico::scan();

    updateNetworkList();

    if (wifiStatusLabel != nullptr) {
        lv_label_set_text(
            wifiStatusLabel,
            count >= 0 ? "Scanning networks..." : "Scan failed"
        );
    }
}

static void wifiDisconnectEvent(lv_event_t* e) {
    (void)e;

    WiFiManagerPico::disconnect();

    if (wifiStatusLabel != nullptr) {
        lv_label_set_text(wifiStatusLabel, "Disconnected");
    }
}

static void wifiNetworkSelectEvent(lv_event_t* e) {
    int index = (int)(intptr_t)lv_event_get_user_data(e);

    if (index < 0 ||
        index >= WiFiManagerPico::getNetworkCount()) {
        return;
    }

    selectedWifiSSID = WiFiManagerPico::getNetworkSSID(index);

    if (wifiSelectedSSIDLabel != nullptr) {
        lv_label_set_text(
            wifiSelectedSSIDLabel,
            selectedWifiSSID.c_str()
        );
    }

    if (wifiPasswordPanel != nullptr) {
        lv_obj_remove_flag(
            wifiPasswordPanel,
            LV_OBJ_FLAG_HIDDEN
        );
    }

    if (wifiPasswordInput != nullptr) {
        lv_textarea_set_text(wifiPasswordInput, "");
    }
}

static lv_obj_t* advancedWiFiStatusLabel = nullptr;
static lv_obj_t* connectedDevicesLabel = nullptr;

static void hotspotToggleEvent(lv_event_t* e) {
    if (WiFiManagerPico::isHotspotActive()) {
        WiFiManagerPico::stopHotspot();
    } else {
        WiFiManagerPico::startHotspot(
            "PICO-Hotspot",
            "PICO12345"
        );
    }

    if (advancedWiFiStatusLabel) {
        lv_label_set_text(
            advancedWiFiStatusLabel,
            WiFiManagerPico::isHotspotActive()
                ? "Hotspot: ON"
                : "Hotspot: OFF"
        );
    }
}

static void repeaterStartEvent(lv_event_t* e) {
    lv_obj_t* passwordBox =
        (lv_obj_t*)lv_event_get_user_data(e);

    if (!passwordBox || selectedWifiSSID.length() == 0) {
        return;
    }

    const char* password =
        lv_textarea_get_text(passwordBox);

    WiFiManagerPico::startRepeater(
        selectedWifiSSID.c_str(),
        password,
        "PICO-Extender",
        "PICO12345"
    );

    if (advancedWiFiStatusLabel) {
        lv_label_set_text(
            advancedWiFiStatusLabel,
            "Repeater starting..."
        );
    }
}

static void refreshClientsEvent(lv_event_t* e) {
    if (!connectedDevicesLabel) return;

    String output = "Connected Devices:\n";
    int count = WiFiManagerPico::getClientCount();

    if (count == 0) {
        output += "No connected devices";
    }

    for (int i = 0; i < count; i++) {
        WiFiManagerPico::ClientInfo info;

        if (WiFiManagerPico::getClientInfo(i, info)) {
            char mac[20];

            snprintf(
                mac,
                sizeof(mac),
                "%02X:%02X:%02X:%02X:%02X:%02X",
                info.mac[0], info.mac[1],
                info.mac[2], info.mac[3],
                info.mac[4], info.mac[5]
            );

            output += String(i + 1);
            output += ". ";
            output += mac;
            output += " | RSSI: ";
            output += String(info.rssi);
            output += " dBm\n";
        }
    }

    lv_label_set_text(
        connectedDevicesLabel,
        output.c_str()
    );
}

static void showWiFi() {
    lv_obj_t* scroll = makeScrollPage();

    addAppHeader(scroll, "Network & Internet");

    lv_obj_t* statusCard = lv_obj_create(scroll);
    lv_obj_set_width(statusCard, LV_PCT(100));
    lv_obj_set_height(statusCard, 66);
    styleCard(statusCard);

    lv_obj_t* statusTitle = lv_label_create(statusCard);
    lv_label_set_text(statusTitle, "Wi-Fi Status");
    styleLabel(statusTitle, PICO_MUTED);
    lv_obj_align(statusTitle, LV_ALIGN_TOP_LEFT, 0, 0);

    wifiStatusLabel = lv_label_create(statusCard);
    lv_label_set_text(
        wifiStatusLabel,
        getWiFiStatusText()
    );
    styleLabel(wifiStatusLabel, PICO_BLUE);
    lv_obj_align(
        wifiStatusLabel,
        LV_ALIGN_BOTTOM_LEFT,
        0,
        0
    );

    lv_obj_t* toggleButton = lv_btn_create(scroll);
    lv_obj_set_width(toggleButton, LV_PCT(100));
    lv_obj_set_height(toggleButton, 44);
    lv_obj_set_style_bg_color(
        toggleButton, PICO_BLUE, 0
    );
    lv_obj_add_event_cb(
        toggleButton,
        wifiToggleEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t* toggleLabel = lv_label_create(toggleButton);
    lv_label_set_text(toggleLabel, "Toggle Wi-Fi");
    styleLabel(toggleLabel, PICO_WHITE);
    lv_obj_center(toggleLabel);

    lv_obj_t* scanButton = lv_btn_create(scroll);
    lv_obj_set_width(scanButton, LV_PCT(100));
    lv_obj_set_height(scanButton, 44);
    lv_obj_set_style_bg_color(
        scanButton, PICO_PURPLE, 0
    );
    lv_obj_add_event_cb(
        scanButton,
        wifiScanEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t* scanLabel = lv_label_create(scanButton);
    lv_label_set_text(scanLabel, "Scan Networks");
    styleLabel(scanLabel, PICO_WHITE);
    lv_obj_center(scanLabel);

    lv_obj_t* disconnectButton = lv_btn_create(scroll);
    lv_obj_set_width(disconnectButton, LV_PCT(100));
    lv_obj_set_height(disconnectButton, 44);
    lv_obj_set_style_bg_color(
        disconnectButton, PICO_ORANGE, 0
    );
    lv_obj_add_event_cb(
        disconnectButton,
        wifiDisconnectEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t* disconnectLabel =
        lv_label_create(disconnectButton);

    lv_label_set_text(disconnectLabel, "Disconnect");
    styleLabel(disconnectLabel, PICO_WHITE);
    lv_obj_center(disconnectLabel);

    lv_obj_t* heading = lv_label_create(scroll);
    lv_label_set_text(heading, "Available Networks");
    styleLabel(heading, PICO_TEXT);

    networkList = lv_obj_create(scroll);
    lv_obj_set_width(networkList, LV_PCT(100));
    lv_obj_set_height(networkList, LV_SIZE_CONTENT);

    lv_obj_set_flex_flow(
        networkList,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_all(networkList, 4, 0);
    lv_obj_set_style_pad_row(networkList, 6, 0);
    lv_obj_set_style_bg_opa(
        networkList, LV_OPA_TRANSP, 0
    );
    lv_obj_set_style_border_width(networkList, 0, 0);

    updateNetworkList();

        // ========================================================
    // SAVED WI-FI NETWORKS
    // ========================================================

    lv_obj_t* savedHeading = lv_label_create(scroll);
    lv_label_set_text(savedHeading, "Saved Wi-Fi Networks");
    styleLabel(savedHeading, PICO_TEXT);

    lv_obj_t* savedList = lv_obj_create(scroll);
    lv_obj_set_width(savedList, LV_PCT(100));
    lv_obj_set_height(savedList, LV_SIZE_CONTENT);

    lv_obj_set_flex_flow(savedList, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(savedList, 4, 0);
    lv_obj_set_style_pad_row(savedList, 6, 0);
    lv_obj_set_style_bg_opa(savedList, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(savedList, 0, 0);

    int savedCount = WiFiManagerPico::getSavedNetworkCount();

    if (savedCount == 0) {
        lv_obj_t* emptyLabel = lv_label_create(savedList);
        lv_label_set_text(emptyLabel, "No saved networks");
        styleLabel(emptyLabel, PICO_MUTED);
    }

    for (int i = 0; i < savedCount; i++) {
        String ssid = WiFiManagerPico::getSavedNetworkSSID(i);

        lv_obj_t* row = lv_obj_create(savedList);
        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, 42);

        lv_obj_t* name = lv_label_create(row);
        lv_label_set_text(name, ssid.c_str());
        styleLabel(name, PICO_TEXT);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 5, 0);

            lv_obj_t* connectSaved = lv_btn_create(row);
        lv_obj_set_size(connectSaved, 75, 32);
        lv_obj_align(connectSaved, LV_ALIGN_RIGHT_MID, -82, 0);

        lv_obj_add_event_cb(
            connectSaved,
            [](lv_event_t* e) {
                int index = (int)(intptr_t)lv_event_get_user_data(e);
                WiFiManagerPico::connectSavedNetwork(index);

                if (wifiStatusLabel != nullptr) {
                    lv_label_set_text(wifiStatusLabel, "Connecting...");
                }
            },
            LV_EVENT_CLICKED,
            (void*)(intptr_t)i
        );

        lv_obj_t* connectText = lv_label_create(connectSaved);
        lv_label_set_text(connectText, "Connect");
        lv_obj_center(connectText);

        lv_obj_t* deleteSaved = lv_btn_create(row);
        lv_obj_set_size(deleteSaved, 65, 32);
        lv_obj_align(deleteSaved, LV_ALIGN_RIGHT_MID, 0, 0);

        lv_obj_set_style_bg_color(deleteSaved, PICO_ORANGE, 0);

        lv_obj_add_event_cb(
            deleteSaved,
            [](lv_event_t* e) {
                int index = (int)(intptr_t)lv_event_get_user_data(e);
                String ssid = WiFiManagerPico::getSavedNetworkSSID(index);

                WiFiManagerPico::removeSavedNetwork(ssid.c_str());

                openPage(Page::NETWORK);
            },
            LV_EVENT_CLICKED,
            (void*)(intptr_t)i
        );

        lv_obj_t* deleteText = lv_label_create(deleteSaved);
        lv_label_set_text(deleteText, "Delete");
        lv_obj_center(deleteText);
        
    }
    
    // Wi-Fi Password Panel
    wifiPasswordPanel = lv_obj_create(scroll);
    lv_obj_set_width(wifiPasswordPanel, LV_PCT(100));
    lv_obj_set_height(wifiPasswordPanel, 150);
    styleCard(wifiPasswordPanel);

    lv_obj_add_flag(
        wifiPasswordPanel,
        LV_OBJ_FLAG_HIDDEN
    );

    wifiSelectedSSIDLabel =
        lv_label_create(wifiPasswordPanel);

    lv_label_set_text(
        wifiSelectedSSIDLabel,
        "Selected Network"
    );
    styleLabel(wifiSelectedSSIDLabel, PICO_BLUE);

    lv_obj_align(
        wifiSelectedSSIDLabel,
        LV_ALIGN_TOP_LEFT,
        0,
        5
    );

    wifiPasswordInput = lv_textarea_create(wifiPasswordPanel);
    lv_obj_set_width(wifiPasswordInput, LV_PCT(100));
    lv_obj_set_height(wifiPasswordInput, 42);
    lv_textarea_set_one_line(wifiPasswordInput, true);
    lv_textarea_set_password_mode(wifiPasswordInput, true);

    lv_textarea_set_placeholder_text(
        wifiPasswordInput,
        "Enter Wi-Fi Password"
    );

    lv_obj_align(
        wifiPasswordInput,
        LV_ALIGN_TOP_LEFT,
        0,
        35
    );

    // Show / Hide Password Button
    lv_obj_t* showPasswordButton =
        lv_btn_create(wifiPasswordPanel);

    lv_obj_set_size(showPasswordButton, 125, 38);

    lv_obj_align(
        showPasswordButton,
        LV_ALIGN_BOTTOM_LEFT,
        0,
        -5
    );

    lv_obj_add_event_cb(
        showPasswordButton,
        wifiPasswordToggleEvent,
        LV_EVENT_CLICKED,
        wifiPasswordInput
    );

    lv_obj_t* showPasswordLabel =
        lv_label_create(showPasswordButton);

    lv_label_set_text(showPasswordLabel, "Show / Hide");
    lv_obj_center(showPasswordLabel);

    // Connect Button
    lv_obj_t* connectButton =
        lv_btn_create(wifiPasswordPanel);

    lv_obj_set_size(connectButton, 125, 38);

    lv_obj_align(
        connectButton,
        LV_ALIGN_BOTTOM_RIGHT,
        0,
        -5
    );

    lv_obj_add_event_cb(
        connectButton,
        wifiConnectEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t* connectLabel =
        lv_label_create(connectButton);

    lv_label_set_text(connectLabel, "Connect");
    lv_obj_center(connectLabel);
    // ADVANCED WI-FI SECTION

    lv_obj_t* advancedTitle = lv_label_create(scroll);
    lv_label_set_text(advancedTitle, "Advanced Wi-Fi");
    styleLabel(advancedTitle, PICO_TEXT);

    advancedWiFiStatusLabel = lv_label_create(scroll);

    String advancedStatus =
        String("Hotspot: ") +
        (WiFiManagerPico::isHotspotActive() ? "ON" : "OFF") +
        "\nRepeater: " +
        (WiFiManagerPico::isRepeaterEnabled() ? "ON" : "OFF") +
        "\nInternet Sharing: " +
        (WiFiManagerPico::isInternetSharingActive() ? "ON" : "OFF");

    lv_label_set_text(
        advancedWiFiStatusLabel,
        advancedStatus.c_str()
    );
    styleLabel(advancedWiFiStatusLabel, PICO_BLUE);

    lv_obj_t* hotspotButton = lv_btn_create(scroll);
    lv_obj_set_width(hotspotButton, LV_PCT(100));
    lv_obj_set_height(hotspotButton, 44);
    lv_obj_set_style_bg_color(hotspotButton, PICO_PURPLE, 0);

    lv_obj_add_event_cb(
        hotspotButton,
        hotspotToggleEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t* hotspotLabel = lv_label_create(hotspotButton);
    lv_label_set_text(hotspotLabel, "Toggle PICO Hotspot");
    styleLabel(hotspotLabel, PICO_WHITE);
    lv_obj_center(hotspotLabel);

    lv_obj_t* repeaterTitle = lv_label_create(scroll);
    lv_label_set_text(repeaterTitle, "Wi-Fi Repeater");
    styleLabel(repeaterTitle, PICO_TEXT);

    lv_obj_t* repeaterPassword = lv_textarea_create(scroll);
    lv_obj_set_width(repeaterPassword, LV_PCT(100));
    lv_textarea_set_one_line(repeaterPassword, true);
    lv_textarea_set_password_mode(repeaterPassword, true);
    lv_textarea_set_placeholder_text(
        repeaterPassword,
        "Selected Wi-Fi password"
    );

    lv_obj_t* repeaterButton = lv_btn_create(scroll);
    lv_obj_set_width(repeaterButton, LV_PCT(100));
    lv_obj_set_height(repeaterButton, 44);

    lv_obj_add_event_cb(
        repeaterButton,
        repeaterStartEvent,
        LV_EVENT_CLICKED,
        repeaterPassword
    );

    lv_obj_t* repeaterLabel = lv_label_create(repeaterButton);
    lv_label_set_text(
        repeaterLabel,
        "Start Repeater with Selected Network"
    );
    styleLabel(repeaterLabel, PICO_WHITE);
    lv_obj_center(repeaterLabel);

    lv_obj_t* clientsTitle = lv_label_create(scroll);
    lv_label_set_text(clientsTitle, "Connected Devices");
    styleLabel(clientsTitle, PICO_TEXT);

    connectedDevicesLabel = lv_label_create(scroll);
    styleLabel(connectedDevicesLabel, PICO_MUTED);
    lv_label_set_text(
        connectedDevicesLabel,
        "Press Refresh to view connected devices"
    );

    lv_obj_t* refreshButton = lv_btn_create(scroll);
    lv_obj_set_width(refreshButton, LV_PCT(100));
    lv_obj_set_height(refreshButton, 44);

    lv_obj_add_event_cb(
        refreshButton,
        refreshClientsEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    lv_obj_t* refreshLabel = lv_label_create(refreshButton);
    lv_label_set_text(refreshLabel, "Refresh Device List");
    styleLabel(refreshLabel, PICO_WHITE);
    lv_obj_center(refreshLabel);

}

static void updateNetworkList() {
    if (networkList == nullptr) {
        return;
    }

    lv_obj_clean(networkList);

    int count = WiFiManagerPico::getNetworkCount();

    if (count <= 0) {
        lv_obj_t* label = lv_label_create(networkList);
        lv_label_set_text(
            label,
            "No networks found. Scan again."
        );
        styleLabel(label, PICO_MUTED);
        return;
    }

    for (int i = 0; i < count; i++) {
        String ssid = WiFiManagerPico::getNetworkSSID(i);
        int rssi = WiFiManagerPico::getNetworkRSSI(i);
        bool secure = WiFiManagerPico::isNetworkSecure(i);

        char text[120];

        snprintf(
            text,
            sizeof(text),
            "%s  |  %d dBm  |  %s",
            ssid.length() > 0 ? ssid.c_str() : "Hidden Network",
            rssi,
            secure ? "Secured" : "Open"
        );

        lv_obj_t* item = lv_obj_create(networkList);

        lv_obj_add_flag(item, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_add_event_cb(
            item,
            wifiNetworkSelectEvent,
            LV_EVENT_CLICKED,
            (void*)(intptr_t)i
        );

        lv_obj_set_width(item, LV_PCT(100));
        lv_obj_set_height(item, 48);
        styleCard(item);

        lv_obj_t* label = lv_label_create(item);
        lv_label_set_text(label, text);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_width(label, LV_PCT(95));
        styleLabel(label, PICO_TEXT);
        lv_obj_center(label);
    }
}

// ============================================================
// NETWORK STATUS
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

static void updateWiFiStatus() {
    if (wifiStatusLabel == nullptr) {
        return;
    }

    if (WiFiManagerPico::isConnected()) {

        if (wifiSavePending) {

            if (WiFiManagerPico::getSSID() == pendingWifiSSID) {

                WiFiManagerPico::saveNetwork(
                    pendingWifiSSID.c_str(),
                    pendingWifiPassword.c_str()
                );

                pendingWifiSSID = "";
                pendingWifiPassword = "";
                wifiSavePending = false;
            }
        }
    }

    lv_label_set_text(
        wifiStatusLabel,
        getWiFiStatusText()
    );
}

// ============================================================
// PART 3/5 — PAGE CONTENT AND STORAGE
// ============================================================

static void addInfoCard(
    lv_obj_t* parent,
    const char* title,
    const char* value
) {
    lv_obj_t* card = lv_obj_create(parent);

    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, 66);
    styleCard(card);

    lv_obj_t* titleLabel = lv_label_create(card);
    lv_label_set_text(titleLabel, title);
    styleLabel(titleLabel, PICO_MUTED);
    lv_obj_align(titleLabel, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t* valueLabel = lv_label_create(card);
    lv_label_set_text(valueLabel, value);
    styleLabel(valueLabel, PICO_TEXT);
    lv_obj_align(valueLabel, LV_ALIGN_BOTTOM_LEFT, 0, 0);
}

static const char* getPageTitle(Page page) {
    switch (page) {
        case Page::HOME: return "Home";
        case Page::SETTINGS: return "Settings";
        case Page::NETWORK: return "Network & Internet";
        case Page::DISPLAY_SETTINGS: return "Display";
        case Page::SOUND: return "Sound";
        case Page::STORAGE: return "Storage";
        case Page::APPS: return "Apps";
        case Page::SECURITY: return "Security";
        case Page::PRIVACY: return "Privacy";
        case Page::POWER: return "Power";
        case Page::SYSTEM: return "System";
        case Page::ABOUT: return "About PICO";
        case Page::AI_ASSISTANT: return "AI Assistant";
        case Page::BROWSER: return "Browser";
        case Page::FILE_MANAGER: return "My Files";
        case Page::GALLERY: return "Gallery";
        case Page::VIDEO_PLAYER: return "Video Player";
        case Page::MUSIC_PLAYER: return "Music Player";
        case Page::GAMES: return "Games";
        case Page::MODELS: return "3D Models";
        case Page::STUDY: return "Study";
        case Page::NOTES: return "Notes";
        case Page::CALCULATOR: return "Calculator";
        case Page::CALENDAR: return "Calendar";
        case Page::CLOCK: return "Clock";
        case Page::WEATHER: return "Weather";
        case Page::BLUETOOTH: return "Connected Devices";
        case Page::PHONE_LINK: return "Phone Link";
        default: return "PICO";
    }
}

// ============================================================
// GENERIC PAGE
// ============================================================

static void showGenericPage(Page page) {
    lv_obj_t* scroll = makeScrollPage();

    addAppHeader(
        scroll,
        getPageTitle(page)
    );

    switch (page) {

        case Page::BLUETOOTH:
            addInfoCard(
                scroll,
                "Connected Devices",
                "Device connection support is being prepared."
            );
            addInfoCard(
                scroll,
                "Status",
                "No device connected."
            );
            break;

        case Page::DISPLAY_SETTINGS:
            addInfoCard(
                scroll,
                "Display",
                "320 x 480 touchscreen"
            );
            addInfoCard(
                scroll,
                "Brightness",
                "Brightness control requires backlight integration."
            );
            addInfoCard(
                scroll,
                "Screen",
                "Display controls are not active yet."
            );
            break;

        case Page::SOUND:
            addInfoCard(
                scroll,
                "Audio System",
                "Speaker is not installed."
            );
            addInfoCard(
                scroll,
                "Microphone",
                "Microphone is not installed."
            );
            addInfoCard(
                scroll,
                "Volume",
                "Volume control will be added after audio hardware setup."
            );
            break;

        case Page::STORAGE: {
            PicoStorage::StorageInfo info = {};

            if (PicoStorage::getStorageInfo(info) && info.ready) {
                char total[48];
                char used[48];
                char freeSpace[48];

                snprintf(
                    total,
                    sizeof(total),
                    "%llu MB",
                    (unsigned long long)(
                        info.totalBytes / (1024ULL * 1024ULL)
                    )
                );

                snprintf(
                    used,
                    sizeof(used),
                    "%llu MB",
                    (unsigned long long)(
                        info.usedBytes / (1024ULL * 1024ULL)
                    )
                );

                snprintf(
                    freeSpace,
                    sizeof(freeSpace),
                    "%llu MB",
                    (unsigned long long)(
                        info.freeBytes / (1024ULL * 1024ULL)
                    )
                );

                addInfoCard(scroll, "SD Card", "Ready");
                addInfoCard(scroll, "Total", total);
                addInfoCard(scroll, "Used", used);
                addInfoCard(scroll, "Free", freeSpace);
            } else {
                addInfoCard(
                    scroll,
                    "SD Card",
                    "Not available"
                );
            }
            break;
        }

        case Page::FILE_MANAGER:
            PicoFileManager::show(scroll);
            break;

        case Page::AI_ASSISTANT:
            addInfoCard(
                scroll,
                "PICO Assistant",
                "AI service integration is being prepared."
            );
            addInfoCard(
                scroll,
                "Voice",
                "Microphone and speaker are not installed."
            );
            break;

        case Page::BROWSER:
            addInfoCard(
                scroll,
                "Browser",
                "Online browser integration is not active yet."
            );
            break;

        case Page::GALLERY:
            addInfoCard(
                scroll,
                "Gallery",
                "Image browsing will be connected to SD storage."
            );
            break;

        case Page::VIDEO_PLAYER:
            addInfoCard(
                scroll,
                "Video Player",
                "Video playback is not active yet."
            );
            break;

        case Page::MUSIC_PLAYER:
            addInfoCard(
                scroll,
                "Music Player",
                "Audio playback requires speaker hardware."
            );
            break;

        case Page::GAMES:
            addInfoCard(
                scroll,
                "Games",
                "PICO games will be added here."
            );
            break;

        case Page::MODELS:
            addInfoCard(
                scroll,
                "3D Models",
                "3D model viewer is being prepared."
            );
            break;

        case Page::STUDY:
            addInfoCard(
                scroll,
                "Study",
                "Offline study materials will be available here."
            );
            break;

        case Page::NOTES:
            addInfoCard(
                scroll,
                "Notes",
                "PICO notes feature is being prepared."
            );
            break;

        case Page::CALCULATOR:
            addInfoCard(
                scroll,
                "Calculator",
                "Calculator feature is being prepared."
            );
            break;

        case Page::CALENDAR:
            addInfoCard(
                scroll,
                "Calendar",
                "Calendar feature is being prepared."
            );
            break;

        case Page::CLOCK:
            addInfoCard(
                scroll,
                "Clock",
                "Clock feature is being prepared."
            );
            break;

        case Page::WEATHER:
            addInfoCard(
                scroll,
                "Weather",
                "Weather requires an internet connection."
            );
            break;

        case Page::PHONE_LINK:
            addInfoCard(
                scroll,
                "Phone Link",
                "Phone connection is not configured yet."
            );
            break;

        default:
            addInfoCard(
                scroll,
                "PICO",
                "This feature is being prepared."
            );
            break;
    }
}
// ============================================================
// PART 4/5 — SECURITY, MODE AND PAGE RENDERING
// ============================================================

static void ownerModeEvent(lv_event_t* e) {
    (void)e;

    currentMode = Mode::OWNER;
    currentPage = Page::HOME;

    renderPage(currentPage);
}

static void publicModeEvent(lv_event_t* e) {
    (void)e;

    currentMode = Mode::PUBLIC;
    currentPage = Page::HOME;

    renderPage(currentPage);
}

// ============================================================
// REMAINING SETTINGS PAGES
// ============================================================

static void showRemainingPage(Page page) {
    lv_obj_t* scroll = makeScrollPage();

    addAppHeader(
        scroll,
        getPageTitle(page)
    );

    switch (page) {

        case Page::APPS:
            addInfoCard(
                scroll,
                "Installed Apps",
                "PICO built-in apps"
            );

            addInfoCard(
                scroll,
                "App Storage",
                "SD card storage will be used where supported."
            );

            addInfoCard(
                scroll,
                "Permissions",
                "App permissions will be managed here."
            );
            break;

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
                ownerButton, PICO_BLUE, 0
            );
            lv_obj_add_event_cb(
                ownerButton,
                ownerModeEvent,
                LV_EVENT_CLICKED,
                nullptr
            );

            lv_obj_t* ownerLabel =
                lv_label_create(ownerButton);

            lv_label_set_text(ownerLabel, "Owner Mode");
            styleLabel(ownerLabel, PICO_WHITE);
            lv_obj_center(ownerLabel);

            lv_obj_t* publicButton = lv_btn_create(scroll);
            lv_obj_set_width(publicButton, LV_PCT(100));
            lv_obj_set_height(publicButton, 46);
            lv_obj_set_style_bg_color(
                publicButton, PICO_PURPLE, 0
            );
            lv_obj_add_event_cb(
                publicButton,
                publicModeEvent,
                LV_EVENT_CLICKED,
                nullptr
            );

            lv_obj_t* publicLabel =
                lv_label_create(publicButton);

            lv_label_set_text(publicLabel, "Public Mode");
            styleLabel(publicLabel, PICO_WHITE);
            lv_obj_center(publicLabel);

            addInfoCard(
                scroll,
                "Voice Recognition",
                "Owner voice recognition is not configured."
            );
            break;
        }

        case Page::PRIVACY:
            addInfoCard(
                scroll,
                "Conversation History",
                "History storage integration is being prepared."
            );

            addInfoCard(
                scroll,
                "Permissions",
                "Important actions should request permission."
            );

            addInfoCard(
                scroll,
                "Privacy",
                "Privacy controls will be expanded later."
            );
            break;

        case Page::POWER:
            addInfoCard(
                scroll,
                "Power Source",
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
                "Power controls are not active yet."
            );
            break;

        case Page::SYSTEM:
            addInfoCard(
                scroll,
                "Device",
                "YEASIN AI POCKET"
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

        case Page::ABOUT:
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
            break;

        default:
            addInfoCard(
                scroll,
                "PICO",
                "This page is being prepared."
            );
            break;
    }
}

// ============================================================
// MAIN PAGE RENDERER
// ============================================================


static void renderPage(Page page) {
    if (!displayReady) {
        return;
    }

    networkList = nullptr;
    wifiStatusLabel = nullptr;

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

        case Page::FILE_MANAGER:
            showGenericPage(page);
            break;

        case Page::APPS:
        case Page::SECURITY:
        case Page::PRIVACY:
        case Page::POWER:
        case Page::SYSTEM:
        case Page::ABOUT:
            showRemainingPage(page);
            break;

        default:
            showGenericPage(page);
            break;
    }
}

// ============================================================
// PART 5/5 — DISPLAY AND LVGL INITIALIZATION
// ============================================================

// ------------------------------------------------------------
// DISPLAY FLUSH CALLBACK
// ------------------------------------------------------------

static void picoDisplayFlush(
    lv_display_t* display,
    const lv_area_t* area,
    uint8_t* colorData
) {
    if (canvas == nullptr) {
        lv_display_flush_ready(display);
        return;
    }

    int32_t width =
        area->x2 - area->x1 + 1;

    int32_t height =
        area->y2 - area->y1 + 1;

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
// DISPLAY INITIALIZATION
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
// LVGL INITIALIZATION
// ------------------------------------------------------------

static void touchReadCallback(
    lv_indev_t* indev,
    lv_indev_data_t* data
) {
    (void)indev;

    TouchPoint point;

    if (touchReady && touch.read(point) && point.touched) {
        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = point.x;
        data->point.y = point.y;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static bool initializeLVGL() {
    lv_init();

    const size_t bufferSize =
        SCREEN_W *
        BUFFER_LINES *
        sizeof(uint16_t);

    drawBuffer = (uint16_t*)heap_caps_malloc(
        bufferSize,
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );

    if (drawBuffer == nullptr) {
        drawBuffer = (uint16_t*)heap_caps_malloc(
            bufferSize,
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
        bufferSize,
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );

    touchInput = lv_indev_create();

    if (touchInput == nullptr) {
        return false;
    }

    lv_indev_set_type(
        touchInput,
        LV_INDEV_TYPE_POINTER
    );

    lv_indev_set_read_cb(
        touchInput,
        touchReadCallback
    );

    return true;
}

// ------------------------------------------------------------
// PUBLIC BEGIN
// ------------------------------------------------------------

void begin() {
    Serial.println();
    Serial.println("==============================");
    Serial.println("      PICO INITIALIZING");
    Serial.println("==============================");

    displayReady = false;
    touchReady = false;

    currentMode = Mode::OWNER;
    currentPage = Page::HOME;
    previousPage = Page::HOME;

    pinMode(PicoBoard::PIN_BACKLIGHT, OUTPUT);
    digitalWrite(PicoBoard::PIN_BACKLIGHT, HIGH);

    if (!initializeDisplay()) {
        Serial.println("[PICO] Display initialization failed");
        return;
    }

    Serial.println("[PICO] Display initialized");

    if (!initializeLVGL()) {
        Serial.println("[PICO] LVGL initialization failed");
        return;
    }

    Serial.println("[PICO] LVGL initialized");

    touch.setRotation(0, SCREEN_W, SCREEN_H);
    touchReady = touch.begin();

    if (touchReady) {
        Serial.println("[PICO] Touch initialized");
    } else {
        Serial.println("[PICO] Touch initialization failed");
    }

    displayReady = true;

    lv_obj_t* screen = lv_screen_active();

    lv_obj_set_style_bg_color(screen, PICO_BG, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    renderPage(currentPage);

    Serial.println("[PICO] UI initialization complete");
}
// ------------------------------------------------------------
// PUBLIC UPDATE
// ------------------------------------------------------------

void update() {
    if (!displayReady) return;

    lv_timer_handler();

    // Wi-Fi update is handled by main.cpp

    if (millis() - lastUpdate >= 2000) {
        lastUpdate = millis();

        if (currentPage == Page::NETWORK) {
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
        renderPage(currentPage);
    }
}

Mode getMode() {
    return currentMode;
}

// ------------------------------------------------------------
// PAGE CONTROL
// ------------------------------------------------------------

void openPage(Page page) {
    previousPage = currentPage;
    currentPage = page;

    if (displayReady) {
        renderPage(currentPage);
    }
}

Page getCurrentPage() {
    return currentPage;
}

void goHome() {
    previousPage = currentPage;
    currentPage = Page::HOME;

    if (displayReady) {
        renderPage(currentPage);
    }
}

void goBack() {
    Page oldPage = currentPage;

    currentPage = previousPage;
    previousPage = oldPage;

    if (displayReady) {
        renderPage(currentPage);
    }
}

} // namespace PicoUI
