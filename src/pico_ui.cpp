// ============================================================
// YEASIN AI POCKET - PICO
// PICO = Personal Intelligence & Creative Operator
//
// FILE: src/pico_ui.cpp
// PART 1 / 10
// FOUNDATION, SYSTEM STRUCTURE AND DECLARATIONS
//
// Startup Policy:
// 1. Device starts in PUBLIC MODE.
// 2. OWNER MODE requires password authentication.
// 3. Default temporary password: 1234.
// 4. Restart always returns to PUBLIC MODE.
// ============================================================


// ============================================================
// 1. LIBRARIES
// ============================================================

#include <Arduino.h>
#include <lvgl.h>

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <WiFi.h>
#include <time.h>

#include "board_config.h"
#include "JC3248W535_Touch.h"

#include "wifi_manager.h"
#include "storage_manager.h"
#include "pico_file_manager.h"
#include "pico_theme.h"
#include "wifi_signal_tools.h"


// ============================================================
// 2. SYSTEM CONSTANTS
// ============================================================

namespace {

constexpr uint16_t PICO_SCREEN_WIDTH  = 320;
constexpr uint16_t PICO_SCREEN_HEIGHT = 480;

constexpr uint8_t PICO_MAX_NOTIFICATIONS = 8;

constexpr uint8_t PICO_MAX_NAV_HISTORY = 20;

constexpr uint32_t PICO_CLOCK_UPDATE_MS = 1000;

constexpr uint32_t PICO_UI_UPDATE_MS = 30;

constexpr uint32_t PICO_NOTIFICATION_DURATION_MS = 3000;

constexpr uint8_t PICO_DEFAULT_BRIGHTNESS = 80;

constexpr uint8_t PICO_DEFAULT_VOLUME = 70;

constexpr size_t PICO_PASSWORD_MAX_LENGTH = 31;

constexpr size_t PICO_PASSWORD_MIN_LENGTH = 4;


// ============================================================
// 3. UI MODE
// ============================================================

enum class UIMode : uint8_t {

    OWNER = 0,

    PUBLIC = 1
};


// ============================================================
// 4. UI PAGES
// ============================================================

enum class UIPage : uint8_t {

    HOME,

    AI_ASSISTANT,

    VOICE_CONTROL,

    WIFI,

    WIFI_SCAN,

    WIFI_CONNECT,

    WIFI_HOTSPOT,

    WIFI_REPEATER,

    WIFI_CLIENTS,

    FILE_MANAGER,

    STORAGE_INFO,

    SETTINGS,

    DISPLAY_SETTINGS,

    SOUND_SETTINGS,

    SYSTEM_SETTINGS,

    CODE_STUDIO,

    CODE_EDITOR,

    CODE_PROJECTS,

    CODE_PASSWORD,

    FIRMWARE_MANAGER,

    FIRMWARE_HISTORY,

    FIRMWARE_BACKUP,

    FIRMWARE_RESTORE,

    BROWSER,

    GOOGLE,

    YOUTUBE,

    MODELS_3D,

    GAMES,

    STUDY,

    MEDIA_PLAYER,

    GALLERY,

    VIDEO_PLAYER,

    MUSIC_PLAYER,

    NOTES,

    CALCULATOR,

    CLOCK,

    WEATHER,

    PHONE_LINK,

    ABOUT,

    SYSTEM_STATUS,

    CONFIRMATION,

    NOTIFICATIONS
};


// ============================================================
// 5. UI EVENTS
// ============================================================

enum class UIEvent : uint8_t {

    NONE,

    NAVIGATE_HOME,

    NAVIGATE_BACK,

    OPEN_APP,

    OPEN_SETTINGS,

    OPEN_WIFI,

    CONNECT_WIFI,

    DISCONNECT_WIFI,

    ENABLE_HOTSPOT,

    DISABLE_HOTSPOT,

    ENABLE_REPEATER,

    DISABLE_REPEATER,

    OPEN_FILE,

    CREATE_FILE,

    DELETE_FILE,

    RENAME_FILE,

    COPY_FILE,

    MOVE_FILE,

    CHANGE_BRIGHTNESS,

    CHANGE_VOLUME,

    CHANGE_MODE,

    OWNER_AUTHENTICATION,

    PASSWORD_CHANGE,

    POWER_REQUEST,

    CONFIRM_ACTION,

    CANCEL_ACTION
};


// ============================================================
// 6. PERMISSION LEVEL
// ============================================================

enum class PermissionLevel : uint8_t {

    PUBLIC = 0,

    OWNER = 1,

    CONFIRMATION_REQUIRED = 2
};


// ============================================================
// 7. SYSTEM STATUS
// ============================================================

enum class SystemStatus : uint8_t {

    INITIALIZING,

    READY,

    WARNING,

    ERROR,

    STORAGE_ERROR,

    WIFI_ERROR,

    DISPLAY_ERROR
};


// ============================================================
// 8. SYSTEM STATE
// ============================================================

struct PicoSystemState {

    // Current mode

    UIMode mode = UIMode::PUBLIC;


    // Current navigation

    UIPage currentPage = UIPage::HOME;

    UIPage previousPage = UIPage::HOME;


    // System status

    SystemStatus status = SystemStatus::INITIALIZING;


    // Hardware readiness

    bool displayReady = false;

    bool touchReady = false;

    bool storageReady = false;

    bool wifiReady = false;

    bool audioReady = false;


    // Audio hardware

    bool micAvailable = false;

    bool speakerAvailable = false;


    // AI services

    bool aiAvailable = false;

    bool cloudAvailable = false;

    bool voiceAvailable = false;

    bool wakeWordAvailable = false;


    // Network features

    bool hotspotEnabled = false;

    bool repeaterEnabled = false;


    // Authentication

    // IMPORTANT:
    // Startup is PUBLIC MODE.
    // Owner authentication is initially false.

    bool ownerAuthenticated = false;


    // Security and interface

    bool screenLocked = false;

    bool notificationAvailable = false;


    // Display and sound

    bool brightnessControlAvailable = false;

    bool soundControlAvailable = false;

    uint8_t brightness = PICO_DEFAULT_BRIGHTNESS;

    uint8_t volume = PICO_DEFAULT_VOLUME;


    // Time and date

    char timeText[16] = "00:00";

    char dateText[32] = "Loading...";


    // Status message

    char statusText[64] = "Starting PICO...";
};


// ============================================================
// 9. UI OBJECT REFERENCES
// ============================================================

struct PicoUIObjects {

    // Main objects

    lv_obj_t *root = nullptr;

    lv_obj_t *background = nullptr;


    // Header

    lv_obj_t *header = nullptr;

    lv_obj_t *coreButton = nullptr;

    lv_obj_t *coreLabel = nullptr;

    lv_obj_t *clockLabel = nullptr;

    lv_obj_t *dateLabel = nullptr;

    lv_obj_t *greetingLabel = nullptr;


    // Main content

    lv_obj_t *content = nullptr;


    // Footer

    lv_obj_t *footer = nullptr;

    lv_obj_t *settingsButton = nullptr;

    lv_obj_t *wifiButton = nullptr;

    lv_obj_t *powerButton = nullptr;


    // Notifications

    lv_obj_t *notificationContainer = nullptr;


    // Dialog and keyboard

    lv_obj_t *dialog = nullptr;

    lv_obj_t *keyboard = nullptr;

    lv_obj_t *textarea = nullptr;


    // Status

    lv_obj_t *statusLabel = nullptr;
};


// ============================================================
// 10. NAVIGATION STATE
// ============================================================

struct NavigationState {

    UIPage history[PICO_MAX_NAV_HISTORY];

    uint8_t count = 0;

    int8_t currentIndex = -1;
};


// ============================================================
// 11. NOTIFICATION STRUCTURE
// ============================================================

struct NotificationItem {

    char title[40];

    char message[120];

    uint8_t type;

    uint32_t createdAt;

    bool active;
};


// ============================================================
// 12. STYLE REFERENCES
// ============================================================

struct PicoStyles {

    lv_style_t glass;

    lv_style_t glassBorder;

    lv_style_t primaryButton;

    lv_style_t secondaryButton;

    lv_style_t heading;

    lv_style_t body;

    lv_style_t secondaryText;

    lv_style_t footerButton;

    lv_style_t coreStyle;
};


// ============================================================
// 13. GLOBAL SYSTEM OBJECTS
// ============================================================

PicoSystemState systemState;

PicoUIObjects ui;

NavigationState navigationState;

PicoStyles styles;

NotificationItem notifications[
    PICO_MAX_NOTIFICATIONS
];

JC3248W535_Touch touchDriver;


// ============================================================
// 14. SYSTEM RUNTIME VARIABLES
// ============================================================

uint32_t lastClockUpdate = 0;

uint32_t lastUIUpdate = 0;

uint32_t lastNotificationUpdate = 0;

bool uiInitialized = false;

bool displayInitialized = false;

bool touchInitialized = false;


// ============================================================
// 15. PASSWORD SYSTEM RUNTIME VARIABLES
// ============================================================

// The actual temporary password value will be initialized
// in the password-system section.
//
// Do not authenticate the owner during startup.

bool passwordDialogOpen = false;


// ============================================================
// 16. FUNCTION DECLARATIONS
// ============================================================


// ------------------------------------------------------------
// INITIALIZATION
// ------------------------------------------------------------

void initializeUIState();

void initializeUIStyles();

void initializeDisplayObjects();

void initializeTouchInput();


// ------------------------------------------------------------
// HOME SCREEN
// ------------------------------------------------------------

void createHomeScreen();

void updateHomeScreen();

void createOwnerDashboard();

void createPublicDashboard();

void updateDashboardGreeting();


// ------------------------------------------------------------
// NAVIGATION
// ------------------------------------------------------------

void navigateTo(UIPage page);

void navigateHome();

void navigateBack();

void clearContent();


// ------------------------------------------------------------
// STATUS AND CLOCK
// ------------------------------------------------------------

void updateStatus();

void updateClock();

void updateSystemState();

void checkSystemReadiness();


// ------------------------------------------------------------
// MODE AND AUTHENTICATION
// ------------------------------------------------------------

void switchMode(UIMode newMode);

bool isOwnerMode();

bool checkModePageAccess(UIPage page);

bool verifyOwnerPassword(const char *password);

bool changeOwnerPassword(
    const char *oldPassword,
    const char *newPassword
);

void showOwnerPasswordDialog();

void closeOwnerPasswordDialog();

void authenticateOwner(const char *password);


// ------------------------------------------------------------
// PERMISSIONS
// ------------------------------------------------------------

bool checkPermission(
    PermissionLevel permission
);


// ------------------------------------------------------------
// NOTIFICATIONS
// ------------------------------------------------------------

void showNotification(
    const char *title,
    const char *message,
    uint8_t type = 0
);

void closeActiveDialog();


// ------------------------------------------------------------
// CONFIRMATION DIALOG
// ------------------------------------------------------------

void showConfirmationDialog(
    const char *title,
    const char *message
);


// ------------------------------------------------------------
// EVENT SYSTEM
// ------------------------------------------------------------

void handleUIEvent(UIEvent event);

void processUIEvents();

void processTouchInput();


// ------------------------------------------------------------
// DASHBOARD CALLBACKS
// ------------------------------------------------------------

void appCardEventCallback(lv_event_t *event);

void footerButtonEventCallback(lv_event_t *event);

void picoCoreEventCallback(lv_event_t *event);

void modeButtonEventCallback(lv_event_t *event);


// ------------------------------------------------------------
// DASHBOARD COMPONENTS
// ------------------------------------------------------------

lv_obj_t *createAppCard(
    lv_obj_t *parent,
    const char *title,
    const char *description,
    const char *symbol,
    UIPage targetPage,
    uint32_t accentColor
);

lv_obj_t *createFooterButton(
    lv_obj_t *parent,
    const char *symbol,
    const char *title,
    uint8_t action
);

lv_obj_t *createModeButton(
    lv_obj_t *parent
);


// ------------------------------------------------------------
// PASSWORD DIALOG CALLBACKS
// ------------------------------------------------------------

void ownerPasswordCallback(lv_event_t *event);

void cancelPasswordCallback(lv_event_t *event);


// ============================================================
// 17. HELPER FUNCTION
// COLOR CONVERSION
// ============================================================

lv_color_t picoColor(uint32_t hexColor) {

    return lv_color_hex(hexColor);
}


// ============================================================
// END OF PART 1
// ============================================================
// ============================================================
// YEASIN AI POCKET - PICO
// PART 2 / 10
// UI INITIALIZATION AND MAIN LAYOUT
// Compatible target: LVGL 9.2.2
// ============================================================


// ============================================================
// 1. INTERNAL INITIALIZATION FLAGS
// ============================================================

bool picoStylesInitialized = false;


// ============================================================
// 2. INITIALIZE SYSTEM STATE
// ============================================================

void initializeUIState() {

    // --------------------------------------------------------
    // STARTUP MODE
    // --------------------------------------------------------

    systemState.mode = UIMode::PUBLIC;

    systemState.currentPage = UIPage::HOME;

    systemState.previousPage = UIPage::HOME;

    systemState.status = SystemStatus::INITIALIZING;


    // --------------------------------------------------------
    // HARDWARE STATUS
    // --------------------------------------------------------

    systemState.displayReady = false;

    systemState.touchReady = false;

    systemState.storageReady = false;

    systemState.wifiReady = false;

    systemState.audioReady = false;


    // --------------------------------------------------------
    // AUDIO STATUS
    // --------------------------------------------------------

    systemState.micAvailable = false;

    systemState.speakerAvailable = false;


    // --------------------------------------------------------
    // AI STATUS
    // --------------------------------------------------------

    systemState.aiAvailable = false;

    systemState.cloudAvailable = false;

    systemState.voiceAvailable = false;

    systemState.wakeWordAvailable = false;


    // --------------------------------------------------------
    // NETWORK STATUS
    // --------------------------------------------------------

    systemState.hotspotEnabled = false;

    systemState.repeaterEnabled = false;


    // --------------------------------------------------------
    // OWNER AUTHENTICATION
    // --------------------------------------------------------

    // Owner Mode must not be authenticated at startup.

    systemState.ownerAuthenticated = false;


    // --------------------------------------------------------
    // INTERFACE STATUS
    // --------------------------------------------------------

    systemState.screenLocked = false;

    systemState.notificationAvailable = false;


    // --------------------------------------------------------
    // DISPLAY SETTINGS
    // --------------------------------------------------------

    systemState.brightness = PICO_DEFAULT_BRIGHTNESS;

    systemState.brightnessControlAvailable = true;


    // --------------------------------------------------------
    // SOUND SETTINGS
    // --------------------------------------------------------

    systemState.volume = PICO_DEFAULT_VOLUME;

    // Actual sound control requires compatible audio hardware.

    systemState.soundControlAvailable = false;


    // --------------------------------------------------------
    // TEXT STATUS
    // --------------------------------------------------------

    strncpy(
        systemState.timeText,
        "00:00",
        sizeof(systemState.timeText) - 1
    );

    strncpy(
        systemState.dateText,
        "Loading...",
        sizeof(systemState.dateText) - 1
    );

    strncpy(
        systemState.statusText,
        "Starting PICO...",
        sizeof(systemState.statusText) - 1
    );


    // --------------------------------------------------------
    // RESET NAVIGATION
    // --------------------------------------------------------

    navigationState.count = 0;

    navigationState.currentIndex = -1;

    for (
        uint8_t i = 0;
        i < PICO_MAX_NAV_HISTORY;
        i++
    ) {

        navigationState.history[i] = UIPage::HOME;
    }


    // --------------------------------------------------------
    // RESET NOTIFICATIONS
    // --------------------------------------------------------

    for (
        uint8_t i = 0;
        i < PICO_MAX_NOTIFICATIONS;
        i++
    ) {

        notifications[i].title[0] = '\0';

        notifications[i].message[0] = '\0';

        notifications[i].type = 0;

        notifications[i].createdAt = 0;

        notifications[i].active = false;
    }


    // --------------------------------------------------------
    // RESET RUNTIME FLAGS
    // --------------------------------------------------------

    lastClockUpdate = 0;

    lastUIUpdate = 0;

    lastNotificationUpdate = 0;

    uiInitialized = false;

    displayInitialized = false;

    touchInitialized = false;

    passwordDialogOpen = false;
}


// ============================================================
// 3. INITIALIZE UI STYLES
// ============================================================

void initializeUIStyles() {

    if (picoStylesInitialized) {
        return;
    }


    // --------------------------------------------------------
    // GLASS STYLE
    // --------------------------------------------------------

    lv_style_init(&styles.glass);

    lv_style_set_bg_color(
        &styles.glass,
        picoColor(0xFFFFFF)
    );

    lv_style_set_bg_opa(
        &styles.glass,
        LV_OPA_80
    );

    lv_style_set_radius(
        &styles.glass,
        18
    );

    lv_style_set_border_width(
        &styles.glass,
        1
    );

    lv_style_set_border_color(
        &styles.glass,
        picoColor(0xE4EAF4)
    );

    lv_style_set_pad_all(
        &styles.glass,
        8
    );


    // --------------------------------------------------------
    // GLASS BORDER STYLE
    // --------------------------------------------------------

    lv_style_init(&styles.glassBorder);

    lv_style_set_border_width(
        &styles.glassBorder,
        1
    );

    lv_style_set_border_color(
        &styles.glassBorder,
        picoColor(0xE4EAF4)
    );

    lv_style_set_radius(
        &styles.glassBorder,
        16
    );


    // --------------------------------------------------------
    // PRIMARY BUTTON STYLE
    // --------------------------------------------------------

    lv_style_init(&styles.primaryButton);

    lv_style_set_bg_color(
        &styles.primaryButton,
        picoColor(0x4A8DFF)
    );

    lv_style_set_bg_opa(
        &styles.primaryButton,
        LV_OPA_COVER
    );

    lv_style_set_radius(
        &styles.primaryButton,
        14
    );

    lv_style_set_border_width(
        &styles.primaryButton,
        0
    );

    lv_style_set_text_color(
        &styles.primaryButton,
        picoColor(0xFFFFFF)
    );


    // --------------------------------------------------------
    // SECONDARY BUTTON STYLE
    // --------------------------------------------------------

    lv_style_init(&styles.secondaryButton);

    lv_style_set_bg_color(
        &styles.secondaryButton,
        picoColor(0xFFFFFF)
    );

    lv_style_set_bg_opa(
        &styles.secondaryButton,
        LV_OPA_COVER
    );

    lv_style_set_border_width(
        &styles.secondaryButton,
        1
    );

    lv_style_set_border_color(
        &styles.secondaryButton,
        picoColor(0xE4EAF4)
    );

    lv_style_set_radius(
        &styles.secondaryButton,
        14
    );

    lv_style_set_text_color(
        &styles.secondaryButton,
        picoColor(0x202A44)
    );


    // --------------------------------------------------------
    // HEADING STYLE
    // --------------------------------------------------------

    lv_style_init(&styles.heading);

    lv_style_set_text_color(
        &styles.heading,
        picoColor(0x202A44)
    );

    lv_style_set_text_font(
        &styles.heading,
        &lv_font_montserrat_18
    );


    // --------------------------------------------------------
    // BODY STYLE
    // --------------------------------------------------------

    lv_style_init(&styles.body);

    lv_style_set_text_color(
        &styles.body,
        picoColor(0x202A44)
    );

    lv_style_set_text_font(
        &styles.body,
        &lv_font_montserrat_14
    );


    // --------------------------------------------------------
    // SECONDARY TEXT STYLE
    // --------------------------------------------------------

    lv_style_init(&styles.secondaryText);

    lv_style_set_text_color(
        &styles.secondaryText,
        picoColor(0x77839A)
    );

    lv_style_set_text_font(
        &styles.secondaryText,
        &lv_font_montserrat_14
    );


    // --------------------------------------------------------
    // FOOTER BUTTON STYLE
    // --------------------------------------------------------

    lv_style_init(&styles.footerButton);

    lv_style_set_bg_color(
        &styles.footerButton,
        picoColor(0xFFFFFF)
    );

    lv_style_set_bg_opa(
        &styles.footerButton,
        LV_OPA_80
    );

    lv_style_set_border_width(
        &styles.footerButton,
        1
    );

    lv_style_set_border_color(
        &styles.footerButton,
        picoColor(0xE4EAF4)
    );

    lv_style_set_radius(
        &styles.footerButton,
        12
    );

    lv_style_set_text_color(
        &styles.footerButton,
        picoColor(0x202A44)
    );


    // --------------------------------------------------------
    // PICO CORE STYLE
    // --------------------------------------------------------

    lv_style_init(&styles.coreStyle);

    lv_style_set_bg_color(
        &styles.coreStyle,
        picoColor(0xFFFFFF)
    );

    lv_style_set_bg_opa(
        &styles.coreStyle,
        LV_OPA_COVER
    );

    lv_style_set_radius(
        &styles.coreStyle,
        LV_RADIUS_CIRCLE
    );

    lv_style_set_border_width(
        &styles.coreStyle,
        2
    );

    lv_style_set_border_color(
        &styles.coreStyle,
        picoColor(0x4A8DFF)
    );

    lv_style_set_shadow_width(
        &styles.coreStyle,
        12
    );

    lv_style_set_shadow_color(
        &styles.coreStyle,
        picoColor(0xCBD5E5)
    );


    picoStylesInitialized = true;
}


// ============================================================
// 4. INITIALIZE DISPLAY OBJECTS
// ============================================================

void initializeDisplayObjects() {

    if (displayInitialized) {
        return;
    }

    initializeUIStyles();


    // --------------------------------------------------------
    // ACTIVE SCREEN
    // --------------------------------------------------------

    ui.root = lv_screen_active();

    if (ui.root == nullptr) {

        systemState.displayReady = false;

        systemState.status = SystemStatus::DISPLAY_ERROR;

        strncpy(
            systemState.statusText,
            "Display screen unavailable",
            sizeof(systemState.statusText) - 1
        );

        return;
    }


    // --------------------------------------------------------
    // ROOT SCREEN STYLE
    // --------------------------------------------------------

    lv_obj_set_style_bg_color(
        ui.root,
        picoColor(0xF4F7FC),
        0
    );

    lv_obj_set_style_bg_opa(
        ui.root,
        LV_OPA_COVER,
        0
    );

    lv_obj_clear_flag(
        ui.root,
        LV_OBJ_FLAG_SCROLLABLE
    );


    // --------------------------------------------------------
    // BACKGROUND
    // --------------------------------------------------------

    ui.background = lv_obj_create(ui.root);

    lv_obj_set_size(
        ui.background,
        PICO_SCREEN_WIDTH,
        PICO_SCREEN_HEIGHT
    );

    lv_obj_set_pos(
        ui.background,
        0,
        0
    );

    lv_obj_set_style_bg_color(
        ui.background,
        picoColor(0xF4F7FC),
        0
    );

    lv_obj_set_style_bg_opa(
        ui.background,
        LV_OPA_COVER,
        0
    );

    lv_obj_set_style_border_width(
        ui.background,
        0,
        0
    );

    lv_obj_clear_flag(
        ui.background,
        LV_OBJ_FLAG_SCROLLABLE
    );


    // --------------------------------------------------------
    // HEADER
    // --------------------------------------------------------

    ui.header = lv_obj_create(ui.root);

    lv_obj_set_size(
        ui.header,
        PICO_SCREEN_WIDTH,
        100
    );

    lv_obj_set_pos(
        ui.header,
        0,
        0
    );

    lv_obj_add_style(
        ui.header,
        &styles.glass,
        0
    );

    lv_obj_set_style_radius(
        ui.header,
        0,
        0
    );

    lv_obj_set_style_pad_all(
        ui.header,
        6,
        0
    );

    lv_obj_clear_flag(
        ui.header,
        LV_OBJ_FLAG_SCROLLABLE
    );


    // --------------------------------------------------------
    // CLOCK LABEL
    // --------------------------------------------------------

    ui.clockLabel = lv_label_create(ui.header);

    lv_label_set_text(
        ui.clockLabel,
        "00:00"
    );

    lv_obj_set_style_text_font(
        ui.clockLabel,
        &lv_font_montserrat_20,
        0
    );

    lv_obj_set_style_text_color(
        ui.clockLabel,
        picoColor(0x202A44),
        0
    );

    lv_obj_align(
        ui.clockLabel,
        LV_ALIGN_TOP_LEFT,
        8,
        5
    );


    // --------------------------------------------------------
    // DATE LABEL
    // --------------------------------------------------------

    ui.dateLabel = lv_label_create(ui.header);

    lv_label_set_text(
        ui.dateLabel,
        "Loading..."
    );

    lv_obj_set_style_text_font(
        ui.dateLabel,
        &lv_font_montserrat_14,
        0
    );

    lv_obj_set_style_text_color(
        ui.dateLabel,
        picoColor(0x77839A),
        0
    );

    lv_obj_align(
        ui.dateLabel,
        LV_ALIGN_TOP_LEFT,
        8,
        31
    );


    // --------------------------------------------------------
    // GREETING LABEL
    // --------------------------------------------------------

    ui.greetingLabel = lv_label_create(ui.header);

    lv_label_set_text(
        ui.greetingLabel,
        "Welcome to PICO"
    );

    lv_obj_set_width(
        ui.greetingLabel,
        190
    );

    lv_obj_set_style_text_font(
        ui.greetingLabel,
        &lv_font_montserrat_14,
        0
    );

    lv_obj_set_style_text_color(
        ui.greetingLabel,
        picoColor(0x202A44),
        0
    );

    lv_label_set_long_mode(
        ui.greetingLabel,
        LV_LABEL_LONG_DOT
    );

    lv_obj_align(
        ui.greetingLabel,
        LV_ALIGN_BOTTOM_LEFT,
        8,
        -8
    );


    // --------------------------------------------------------
    // PICO CORE BUTTON
    // --------------------------------------------------------

    ui.coreButton = lv_button_create(ui.header);

    lv_obj_set_size(
        ui.coreButton,
        58,
        58
    );

    lv_obj_align(
        ui.coreButton,
        LV_ALIGN_RIGHT_MID,
        -8,
        0
    );

    lv_obj_add_style(
        ui.coreButton,
        &styles.coreStyle,
        0
    );

    ui.coreLabel = lv_label_create(ui.coreButton);

    lv_label_set_text(
        ui.coreLabel,
        "PICO"
    );

    lv_obj_set_style_text_font(
        ui.coreLabel,
        &lv_font_montserrat_14,
        0
    );

    lv_obj_set_style_text_color(
        ui.coreLabel,
        picoColor(0x4A8DFF),
        0
    );

    lv_obj_center(ui.coreLabel);


    // --------------------------------------------------------
    // CONTENT AREA
    // --------------------------------------------------------

    ui.content = lv_obj_create(ui.root);

    lv_obj_set_size(
        ui.content,
        304,
        292
    );

    lv_obj_set_pos(
        ui.content,
        8,
        108
    );

    lv_obj_set_style_bg_opa(
        ui.content,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_set_style_border_width(
        ui.content,
        0,
        0
    );

    lv_obj_set_style_pad_all(
        ui.content,
        4,
        0
    );

    lv_obj_set_style_pad_row(
        ui.content,
        8,
        0
    );

    lv_obj_set_flex_flow(
        ui.content,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_flex_align(
        ui.content,
        LV_FLEX_ALIGN_START,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_START
    );

    lv_obj_set_scroll_dir(
        ui.content,
        LV_DIR_VER
    );

    lv_obj_set_scrollbar_mode(
        ui.content,
        LV_SCROLLBAR_MODE_AUTO
    );


    // --------------------------------------------------------
    // STATUS LABEL
    // --------------------------------------------------------

    ui.statusLabel = lv_label_create(ui.root);

    lv_label_set_text(
        ui.statusLabel,
        "PICO is starting..."
    );

    lv_obj_set_width(
        ui.statusLabel,
        304
    );

    lv_obj_set_style_text_font(
        ui.statusLabel,
        &lv_font_montserrat_14,
        0
    );

    lv_obj_set_style_text_color(
        ui.statusLabel,
        picoColor(0x77839A),
        0
    );

    lv_obj_align(
        ui.statusLabel,
        LV_ALIGN_BOTTOM_MID,
        0,
        -65
    );


    // --------------------------------------------------------
    // FOOTER
    // --------------------------------------------------------

    ui.footer = lv_obj_create(ui.root);

    lv_obj_set_size(
        ui.footer,
        PICO_SCREEN_WIDTH,
        62
    );

    lv_obj_align(
        ui.footer,
        LV_ALIGN_BOTTOM_MID,
        0,
        0
    );

    lv_obj_add_style(
        ui.footer,
        &styles.glass,
        0
    );

    lv_obj_set_style_radius(
        ui.footer,
        0,
        0
    );

    lv_obj_set_style_pad_all(
        ui.footer,
        4,
        0
    );

    lv_obj_clear_flag(
        ui.footer,
        LV_OBJ_FLAG_SCROLLABLE
    );


    // --------------------------------------------------------
    // DIALOG REFERENCES
    // --------------------------------------------------------

    ui.dialog = nullptr;

    ui.keyboard = nullptr;

    ui.textarea = nullptr;


    // --------------------------------------------------------
    // NOTIFICATION CONTAINER
    // --------------------------------------------------------

    ui.notificationContainer = nullptr;


    // --------------------------------------------------------
    // INITIALIZATION COMPLETE
    // --------------------------------------------------------

    systemState.displayReady = true;

    displayInitialized = true;
}


// ============================================================
// 5. INITIALIZE TOUCH INPUT
// ============================================================

void initializeTouchInput() {

    if (touchInitialized) {
        return;
    }

    if (!systemState.displayReady) {

        systemState.touchReady = false;

        return;
    }


    // Configure touchscreen coordinate orientation.

    touchDriver.setRotation(
        0,
        PICO_SCREEN_WIDTH,
        PICO_SCREEN_HEIGHT
    );


    // Initialize touchscreen hardware.

    if (touchDriver.begin()) {

        systemState.touchReady = true;

        touchInitialized = true;

    } else {

        systemState.touchReady = false;

        strncpy(
            systemState.statusText,
            "Touchscreen initialization failed",
            sizeof(systemState.statusText) - 1
        );
    }
}


// ============================================================
// END OF PART 2
// ============================================================
// ============================================================
// YEASIN AI POCKET - PICO
// PART 3-A / 3
// PAGE TITLE, ACCESS CONTROL AND CONTENT MANAGEMENT
// ============================================================


// ============================================================
// 1. GET PAGE TITLE
// ============================================================

const char *getPageTitle(UIPage page) {

    switch (page) {

        case UIPage::HOME:
            return "Home";

        case UIPage::AI_ASSISTANT:
            return "AI Assistant";

        case UIPage::VOICE_CONTROL:
            return "Voice Control";

        case UIPage::WIFI:
            return "Wi-Fi";

        case UIPage::WIFI_SCAN:
            return "Wi-Fi Scan";

        case UIPage::WIFI_CONNECT:
            return "Wi-Fi Connect";

        case UIPage::WIFI_HOTSPOT:
            return "Hotspot";

        case UIPage::WIFI_REPEATER:
            return "Wi-Fi Repeater";

        case UIPage::WIFI_CLIENTS:
            return "Connected Devices";

        case UIPage::FILE_MANAGER:
            return "My Files";

        case UIPage::STORAGE_INFO:
            return "Storage";

        case UIPage::SETTINGS:
            return "Settings";

        case UIPage::DISPLAY_SETTINGS:
            return "Display Settings";

        case UIPage::SOUND_SETTINGS:
            return "Sound Settings";

        case UIPage::SYSTEM_SETTINGS:
            return "System Settings";

        case UIPage::CODE_STUDIO:
            return "Code Studio";

        case UIPage::CODE_EDITOR:
            return "Code Editor";

        case UIPage::CODE_PROJECTS:
            return "Projects";

        case UIPage::CODE_PASSWORD:
            return "Code Password";

        case UIPage::FIRMWARE_MANAGER:
            return "Firmware Manager";

        case UIPage::FIRMWARE_HISTORY:
            return "Firmware History";

        case UIPage::FIRMWARE_BACKUP:
            return "Firmware Backup";

        case UIPage::FIRMWARE_RESTORE:
            return "Firmware Restore";

        case UIPage::BROWSER:
            return "Browser";

        case UIPage::GOOGLE:
            return "Google";

        case UIPage::YOUTUBE:
            return "YouTube";

        case UIPage::MODELS_3D:
            return "3D Models";

        case UIPage::GAMES:
            return "Games";

        case UIPage::STUDY:
            return "Study";

        case UIPage::MEDIA_PLAYER:
            return "Media Player";

        case UIPage::GALLERY:
            return "Gallery";

        case UIPage::VIDEO_PLAYER:
            return "Video Player";

        case UIPage::MUSIC_PLAYER:
            return "Music Player";

        case UIPage::NOTES:
            return "Notes";

        case UIPage::CALCULATOR:
            return "Calculator";

        case UIPage::CLOCK:
            return "Clock";

        case UIPage::WEATHER:
            return "Weather";

        case UIPage::PHONE_LINK:
            return "Phone Link";

        case UIPage::ABOUT:
            return "About PICO";

        case UIPage::SYSTEM_STATUS:
            return "System Status";

        case UIPage::CONFIRMATION:
            return "Confirmation";

        case UIPage::NOTIFICATIONS:
            return "Notifications";

        default:
            return "PICO";
    }
}


// ============================================================
// 2. CHECK OWNER / PUBLIC PAGE ACCESS
// ============================================================

bool checkModePageAccess(UIPage page) {

    // Authenticated Owner Mode.

    if (isOwnerMode()) {
        return true;
    }

    // Public Mode permissions.

    switch (page) {

        case UIPage::HOME:
        case UIPage::YOUTUBE:
        case UIPage::GOOGLE:
        case UIPage::FILE_MANAGER:

            return true;

        default:

            return false;
    }
}


// ============================================================
// 3. CHECK PERMISSION LEVEL
// ============================================================

bool checkPermission(PermissionLevel permission) {

    switch (permission) {

        case PermissionLevel::PUBLIC:

            return true;


        case PermissionLevel::OWNER:

            return isOwnerMode();


        case PermissionLevel::CONFIRMATION_REQUIRED:

            return isOwnerMode();


        default:

            return false;
    }
}


// ============================================================
// 4. CLEAR CONTENT AREA
// ============================================================

void clearContent() {

    if (ui.content == nullptr) {
        return;
    }

    lv_obj_clean(ui.content);

    // Restore original content layout.

    lv_obj_set_flex_flow(
        ui.content,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_flex_align(
        ui.content,
        LV_FLEX_ALIGN_START,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_START
    );

    lv_obj_set_style_pad_all(
        ui.content,
        4,
        0
    );

    lv_obj_set_style_pad_row(
        ui.content,
        8,
        0
    );
}


// ============================================================
// 5. UPDATE PAGE HEADER
// ============================================================

void updatePageHeader() {

    if (ui.greetingLabel == nullptr) {
        return;
    }

    if (systemState.currentPage == UIPage::HOME) {

        updateDashboardGreeting();

    } else {

        lv_label_set_text(
            ui.greetingLabel,
            getPageTitle(systemState.currentPage)
        );
    }
}


// ============================================================
// END OF PART 3-A
// NEXT: PART 3-B
// ============================================================

// ============================================================
// PART 3-B/3
// NAVIGATION HISTORY & PAGE NAVIGATION
// ============================================================

void addNavigationHistory(UIPage page) {
    // একই পেজ পরপর history-তে যোগ হবে না।
    if (navigationState.count > 0) {
        int lastIndex = navigationState.count - 1;

        if (navigationState.history[lastIndex] == page) {
            return;
        }
    }

    // History পূর্ণ হলে পুরোনো entry সরিয়ে জায়গা তৈরি।
    if (navigationState.count >= PICO_MAX_NAV_HISTORY) {
        for (int i = 1; i < PICO_MAX_NAV_HISTORY; i++) {
            navigationState.history[i - 1] =
                navigationState.history[i];
        }

        navigationState.count = PICO_MAX_NAV_HISTORY - 1;
    }

    navigationState.history[navigationState.count] = page;
    navigationState.count++;
}

void navigateTo(UIPage page) {
    if (!systemState.displayReady) {
        return;
    }

    // Public Mode-এ অনুমোদিত নয় এমন পেজ বন্ধ থাকবে।
    if (!checkModePageAccess(page)) {
        showNotification(
            "Access denied",
            "This page requires Owner Mode",
            NOTIFICATION_WARNING
        );
        return;
    }

    // একই পেজে থাকলে Home refresh করা যাবে।
    if (systemState.currentPage == page) {
        if (page == UIPage::HOME) {
            clearContent();
            updatePageHeader();
            createHomeScreen();
        }
        return;
    }

    systemState.previousPage = systemState.currentPage;

    addNavigationHistory(systemState.currentPage);

    systemState.currentPage = page;

    clearContent();
    updatePageHeader();

    if (page == UIPage::HOME) {
        createHomeScreen();
        return;
    }

    // অন্যান্য পেজের প্রাথমিক placeholder।
    // পরবর্তী অংশগুলোতে সংশ্লিষ্ট পেজের UI যুক্ত হবে।
    lv_obj_t *pageContainer = lv_obj_create(ui.content);

    lv_obj_set_width(pageContainer, LV_PCT(100));
    lv_obj_set_height(pageContainer, LV_SIZE_CONTENT);

    lv_obj_set_flex_flow(
        pageContainer,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_flex_align(
        pageContainer,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    lv_obj_set_style_bg_opa(
        pageContainer,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_set_style_border_width(
        pageContainer,
        0,
        0
    );

    lv_obj_set_style_pad_all(
        pageContainer,
        12,
        0
    );

    lv_obj_t *titleLabel = lv_label_create(pageContainer);

    lv_label_set_text(
        titleLabel,
        getPageTitle(page)
    );

    lv_obj_add_style(
        titleLabel,
        &styles.heading,
        0
    );

    lv_obj_set_width(titleLabel, LV_PCT(100));

    lv_obj_set_style_text_align(
        titleLabel,
        LV_TEXT_ALIGN_CENTER,
        0
    );

    lv_obj_t *messageLabel = lv_label_create(pageContainer);

    lv_label_set_text(
        messageLabel,
        "This section is being prepared."
    );

    lv_obj_add_style(
        messageLabel,
        &styles.body,
        0
    );

    lv_obj_set_width(messageLabel, LV_PCT(100));

    lv_obj_set_style_text_align(
        messageLabel,
        LV_TEXT_ALIGN_CENTER,
        0
    );
}

void navigateHome() {
    if (!systemState.displayReady) {
        return;
    }

    if (systemState.currentPage == UIPage::HOME) {
        clearContent();
        updatePageHeader();
        createHomeScreen();
        return;
    }

    navigateTo(UIPage::HOME);
}

void navigateBack() {
    if (!systemState.displayReady) {
        return;
    }

    // History থেকে আগের অনুমোদিত পেজ খুঁজে বের করা।
    while (navigationState.count > 0) {
        UIPage targetPage =
            navigationState.history[navigationState.count - 1];

        navigationState.count--;

        if (targetPage == systemState.currentPage) {
            continue;
        }

        if (!checkModePageAccess(targetPage)) {
            continue;
        }

        systemState.previousPage = systemState.currentPage;
        systemState.currentPage = targetPage;

        clearContent();
        updatePageHeader();

        if (targetPage == UIPage::HOME) {
            createHomeScreen();
            return;
        }

        // সংশ্লিষ্ট পেজের পূর্ণ UI পরবর্তী integration-এ যুক্ত হবে।
        lv_obj_t *pageContainer = lv_obj_create(ui.content);

        lv_obj_set_width(pageContainer, LV_PCT(100));
        lv_obj_set_height(pageContainer, LV_SIZE_CONTENT);

        lv_obj_set_flex_flow(
            pageContainer,
            LV_FLEX_FLOW_COLUMN
        );

        lv_obj_set_flex_align(
            pageContainer,
            LV_FLEX_ALIGN_CENTER,
            LV_FLEX_ALIGN_CENTER,
            LV_FLEX_ALIGN_CENTER
        );

        lv_obj_set_style_bg_opa(
            pageContainer,
            LV_OPA_TRANSP,
            0
        );

        lv_obj_set_style_border_width(
            pageContainer,
            0,
            0
        );

        lv_obj_set_style_pad_all(
            pageContainer,
            12,
            0
        );

        lv_obj_t *titleLabel = lv_label_create(pageContainer);

        lv_label_set_text(
            titleLabel,
            getPageTitle(targetPage)
        );

        lv_obj_add_style(
            titleLabel,
            &styles.heading,
            0
        );

        lv_obj_set_width(titleLabel, LV_PCT(100));

        lv_obj_set_style_text_align(
            titleLabel,
            LV_TEXT_ALIGN_CENTER,
            0
        );

        return;
    }

    // History-তে আর কোনো পেজ না থাকলে Home-এ ফিরে যাবে।
    if (systemState.currentPage != UIPage::HOME) {
        navigateHome();
    }
}

// ============================================================
// END OF PART 3-B/3
// NEXT: PART 3-C/3
// ============================================================

// ============================================================
// PART 3-C/3
// SYSTEM STATUS, READINESS & BANGLADESH CLOCK
// ============================================================

// Bangladesh timezone: UTC +06:00
static const char *PICO_TIMEZONE = "Asia/Dhaka";

// NTP servers
static const char *PICO_NTP_SERVER_1 = "pool.ntp.org";
static const char *PICO_NTP_SERVER_2 = "time.google.com";
static const char *PICO_NTP_SERVER_3 = "time.cloudflare.com";

// NTP configuration state
static bool picoNtpConfigured = false;

// Last successful time synchronization
static bool picoTimeAvailable = false;


// ------------------------------------------------------------
// SYSTEM READINESS
// ------------------------------------------------------------

void checkSystemReadiness() {
    if (!displayInitialized || !systemState.displayReady) {
        systemState.status = SystemStatus::DISPLAY_ERROR;
        return;
    }

    systemState.storageReady = PicoStorage::isReady();

    if (!systemState.storageReady) {
        systemState.status = SystemStatus::STORAGE_ERROR;
        return;
    }

    // Wi-Fi is optional for basic system operation.
    systemState.status = SystemStatus::READY;
}


// ------------------------------------------------------------
// SYSTEM STATUS UPDATE
// ------------------------------------------------------------

void updateSystemState() {
    checkSystemReadiness();

    switch (systemState.status) {
        case SystemStatus::INITIALIZING:
            systemState.statusText = "Initializing";
            break;

        case SystemStatus::READY:
            systemState.statusText = "System Ready";
            break;

        case SystemStatus::WARNING:
            systemState.statusText = "System Warning";
            break;

        case SystemStatus::ERROR:
            systemState.statusText = "System Error";
            break;

        case SystemStatus::STORAGE_ERROR:
            systemState.statusText = "Storage Not Ready";
            break;

        case SystemStatus::WIFI_ERROR:
            systemState.statusText = "WiFi Error";
            break;

        case SystemStatus::DISPLAY_ERROR:
            systemState.statusText = "Display Error";
            break;

        default:
            systemState.statusText = "Unknown Status";
            break;
    }

    if (ui.statusLabel != nullptr) {
        lv_label_set_text(
            ui.statusLabel,
            systemState.statusText.c_str()
        );
    }
}


// ------------------------------------------------------------
// CONFIGURE NTP TIME
// ------------------------------------------------------------

void configurePicoTime() {
    if (WiFi.status() != WL_CONNECTED) {
        return;
    }

    if (picoNtpConfigured) {
        return;
    }

    configTzTime(
        PICO_TIMEZONE,
        PICO_NTP_SERVER_1,
        PICO_NTP_SERVER_2,
        PICO_NTP_SERVER_3
    );

    picoNtpConfigured = true;
}


// ------------------------------------------------------------
// UPDATE LOCAL TIME AND DATE
// ------------------------------------------------------------

void updateClock() {
    // Configure NTP when Wi-Fi becomes connected.
    if (WiFi.status() == WL_CONNECTED) {
        configurePicoTime();
    } else {
        picoNtpConfigured = false;
    }

    struct tm timeInfo;

    // Do not block the UI while waiting for NTP.
    if (getLocalTime(&timeInfo, 10)) {

        char timeBuffer[16];
        char dateBuffer[32];

        // 12-hour clock with AM/PM
        strftime(
            timeBuffer,
            sizeof(timeBuffer),
            "%I:%M %p",
            &timeInfo
        );

        // Bangladesh local date
        strftime(
            dateBuffer,
            sizeof(dateBuffer),
            "%d %B %Y",
            &timeInfo
        );

        systemState.clockText = timeBuffer;
        systemState.dateText = dateBuffer;

        picoTimeAvailable = true;

    } else if (!picoTimeAvailable) {

        systemState.clockText = "--:--";
        systemState.dateText = "Syncing time...";
    }

    // Update display labels.
    if (ui.clockLabel != nullptr) {
        lv_label_set_text(
            ui.clockLabel,
            systemState.clockText.c_str()
        );
    }

    if (ui.dateLabel != nullptr) {
        lv_label_set_text(
            ui.dateLabel,
            systemState.dateText.c_str()
        );
    }
}


// ------------------------------------------------------------
// COMPLETE STATUS UPDATE
// ------------------------------------------------------------

void updateSystemStatus() {
    updateSystemState();
    updateClock();
}


// ============================================================
// END OF PART 3-C/3
// END OF PART 3
// ============================================================

// ============================================================
// PART 4/10
// FILE MANAGER, STORAGE & FILE OPERATIONS UI
// ============================================================

// ------------------------------------------------------------
// STORAGE INFORMATION PAGE
// ------------------------------------------------------------

void showStoragePage() {
    if (ui.content == nullptr) {
        return;
    }

    clearContent();

    lv_obj_t *container = lv_obj_create(ui.content);

    lv_obj_set_width(container, LV_PCT(100));
    lv_obj_set_height(container, LV_SIZE_CONTENT);

    lv_obj_set_flex_flow(
        container,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_all(container, 12, 0);
    lv_obj_set_style_pad_gap(container, 12, 0);
    lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(container, 0, 0);

    lv_obj_t *title = lv_label_create(container);
    lv_label_set_text(title, "Storage Information");
    lv_obj_add_style(title, &styles.heading, 0);

    PicoStorage::StorageInfo info = {};

    if (!PicoStorage::getStorageInfo(info) || !info.ready) {
        lv_obj_t *errorLabel = lv_label_create(container);

        lv_label_set_text(
            errorLabel,
            "SD Card is not ready."
        );

        lv_obj_add_style(
            errorLabel,
            &styles.body,
            0
        );

        return;
    }

    char totalBuffer[64];
    char usedBuffer[64];
    char freeBuffer[64];

    auto formatStorageSize = [](uint64_t bytes, char *buffer, size_t length) {
        const double kb = 1024.0;
        const double mb = kb * 1024.0;
        const double gb = mb * 1024.0;

        if (bytes >= (uint64_t)gb) {
            snprintf(
                buffer,
                length,
                "%.2f GB",
                (double)bytes / gb
            );
        } else if (bytes >= (uint64_t)mb) {
            snprintf(
                buffer,
                length,
                "%.2f MB",
                (double)bytes / mb
            );
        } else if (bytes >= (uint64_t)kb) {
            snprintf(
                buffer,
                length,
                "%.2f KB",
                (double)bytes / kb
            );
        } else {
            snprintf(
                buffer,
                length,
                "%llu Bytes",
                (unsigned long long)bytes
            );
        }
    };

    formatStorageSize(
        info.totalBytes,
        totalBuffer,
        sizeof(totalBuffer)
    );

    formatStorageSize(
        info.usedBytes,
        usedBuffer,
        sizeof(usedBuffer)
    );

    formatStorageSize(
        info.freeBytes,
        freeBuffer,
        sizeof(freeBuffer)
    );

    auto createStorageRow = [&](const char *labelText,
                                const char *valueText) {
        lv_obj_t *row = lv_obj_create(container);

        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);

        lv_obj_set_flex_flow(
            row,
            LV_FLEX_FLOW_ROW
        );

        lv_obj_set_flex_align(
            row,
            LV_FLEX_ALIGN_SPACE_BETWEEN,
            LV_FLEX_ALIGN_CENTER,
            LV_FLEX_ALIGN_CENTER
        );

        lv_obj_set_style_pad_all(row, 10, 0);
        lv_obj_set_style_bg_color(
            row,
            picoColor(0xFFFFFF),
            0
        );

        lv_obj_set_style_bg_opa(
            row,
            LV_OPA_COVER,
            0
        );

        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_color(
            row,
            picoColor(0xE4EAF4),
            0
        );

        lv_obj_set_style_radius(row, 10, 0);

        lv_obj_t *label = lv_label_create(row);
        lv_label_set_text(label, labelText);
        lv_obj_add_style(label, &styles.body, 0);

        lv_obj_t *value = lv_label_create(row);
        lv_label_set_text(value, valueText);
        lv_obj_add_style(value, &styles.heading, 0);
    };

    createStorageRow("Total Storage", totalBuffer);
    createStorageRow("Used Storage", usedBuffer);
    createStorageRow("Free Storage", freeBuffer);

    // Storage usage percentage
    lv_obj_t *usageLabel = lv_label_create(container);

    uint64_t percentage = 0;

    if (info.totalBytes > 0) {
        percentage =
            (info.usedBytes * 100ULL) / info.totalBytes;

        if (percentage > 100) {
            percentage = 100;
        }
    }

    char usageText[48];

    snprintf(
        usageText,
        sizeof(usageText),
        "Storage Used: %llu%%",
        (unsigned long long)percentage
    );

    lv_label_set_text(usageLabel, usageText);
    lv_obj_add_style(usageLabel, &styles.body, 0);

    lv_obj_t *bar = lv_bar_create(container);

    lv_obj_set_width(bar, LV_PCT(100));
    lv_obj_set_height(bar, 12);

    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, (int)percentage, LV_ANIM_OFF);

    lv_obj_set_style_radius(bar, 6, 0);
    lv_obj_set_style_radius(bar, 6, LV_PART_INDICATOR);

    lv_obj_set_style_bg_color(
        bar,
        picoColor(0xE4EAF4),
        LV_PART_MAIN
    );

    lv_obj_set_style_bg_color(
        bar,
        picoColor(0x4A8DFF),
        LV_PART_INDICATOR
    );
}


// ------------------------------------------------------------
// FILE MANAGER PAGE
// ------------------------------------------------------------

void showFileManagerPage() {
    if (ui.content == nullptr) {
        return;
    }

    clearContent();

    if (!PicoStorage::isReady()) {
        lv_obj_t *message = lv_label_create(ui.content);

        lv_label_set_text(
            message,
            "SD Card is not available."
        );

        lv_obj_add_style(
            message,
            &styles.body,
            0
        );

        return;
    }

    // Existing File Manager module renders its UI here.
    PicoFileManager::show(ui.content);
}


// ------------------------------------------------------------
// FILE MANAGER REFRESH
// ------------------------------------------------------------

void refreshFileManager() {
    if (systemState.currentPage != UIPage::FILE_MANAGER) {
        return;
    }

    showFileManagerPage();
}


// ------------------------------------------------------------
// STORAGE PAGE REFRESH
// ------------------------------------------------------------

void refreshStoragePage() {
    if (systemState.currentPage != UIPage::STORAGE_INFO) {
        return;
    }

    showStoragePage();
}


// ============================================================
// END OF PART 4/10
// ============================================================

// ============================================================
// PART 5/10
// SETTINGS, DISPLAY & SOUND CONTROLS
// ============================================================

// ------------------------------------------------------------
// SETTINGS UI REFERENCES
// ------------------------------------------------------------

static lv_obj_t *picoBrightnessValueLabel = nullptr;
static lv_obj_t *picoVolumeValueLabel = nullptr;


// ------------------------------------------------------------
// SETTINGS CONTAINER
// ------------------------------------------------------------

static lv_obj_t *createSettingsContainer(
    const char *titleText
) {
    if (ui.content == nullptr) {
        return nullptr;
    }

    clearContent();

    lv_obj_t *container = lv_obj_create(ui.content);

    lv_obj_set_width(container, LV_PCT(100));
    lv_obj_set_height(container, LV_SIZE_CONTENT);

    lv_obj_set_flex_flow(
        container,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_flex_align(
        container,
        LV_FLEX_ALIGN_START,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    lv_obj_set_style_pad_all(container, 12, 0);
    lv_obj_set_style_pad_gap(container, 14, 0);
    lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(container, 0, 0);

    lv_obj_t *title = lv_label_create(container);

    lv_label_set_text(title, titleText);
    lv_obj_add_style(title, &styles.heading, 0);

    return container;
}


// ------------------------------------------------------------
// SETTINGS BUTTON
// ------------------------------------------------------------

static void settingsButtonEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    UIPage *targetPage =
        static_cast<UIPage *>(lv_event_get_user_data(event));

    if (targetPage != nullptr) {
        navigateTo(*targetPage);
    }
}

static void createSettingsButton(
    lv_obj_t *parent,
    const char *buttonText,
    UIPage targetPage
) {
    if (parent == nullptr) {
        return;
    }

    lv_obj_t *button = lv_button_create(parent);

    lv_obj_set_width(button, LV_PCT(100));
    lv_obj_set_height(button, 48);

    lv_obj_add_style(
        button,
        &styles.secondaryButton,
        0
    );

    lv_obj_t *label = lv_label_create(button);

    lv_label_set_text(label, buttonText);
    lv_obj_center(label);

    static UIPage pageTargets[3];
    static uint8_t pageTargetCount = 0;

    // Keep callback data valid for the lifetime of the UI.
    if (pageTargetCount < 3) {
        pageTargets[pageTargetCount] = targetPage;

        lv_obj_add_event_cb(
            button,
            settingsButtonEvent,
            LV_EVENT_CLICKED,
            &pageTargets[pageTargetCount]
        );

        pageTargetCount++;
    }
}


// ------------------------------------------------------------
// MAIN SETTINGS PAGE
// ------------------------------------------------------------

void showSettingsPage() {
    lv_obj_t *container =
        createSettingsContainer("Settings");

    if (container == nullptr) {
        return;
    }

    createSettingsButton(
        container,
        "Display Settings",
        UIPage::DISPLAY_SETTINGS
    );

    createSettingsButton(
        container,
        "Sound Settings",
        UIPage::SOUND_SETTINGS
    );

    createSettingsButton(
        container,
        "System Settings",
        UIPage::SYSTEM_SETTINGS
    );
}


// ------------------------------------------------------------
// BRIGHTNESS SLIDER CALLBACK
// ------------------------------------------------------------

static void brightnessSliderEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) {
        return;
    }

    lv_obj_t *slider =
        static_cast<lv_obj_t *>(lv_event_get_target(event));

    int value = lv_slider_get_value(slider);

    if (value < 0) value = 0;
    if (value > 100) value = 100;

    systemState.brightness = (uint8_t)value;

    if (picoBrightnessValueLabel != nullptr) {
        char textBuffer[16];

        snprintf(
            textBuffer,
            sizeof(textBuffer),
            "%d%%",
            value
        );

        lv_label_set_text(
            picoBrightnessValueLabel,
            textBuffer
        );
    }

    // Physical display brightness control will be connected
    // to the exact board display driver in hardware integration.
}


// ------------------------------------------------------------
// DISPLAY SETTINGS PAGE
// ------------------------------------------------------------

void showDisplaySettingsPage() {
    lv_obj_t *container =
        createSettingsContainer("Display Settings");

    if (container == nullptr) {
        return;
    }

    lv_obj_t *brightnessTitle = lv_label_create(container);

    lv_label_set_text(
        brightnessTitle,
        "Screen Brightness"
    );

    lv_obj_add_style(
        brightnessTitle,
        &styles.body,
        0
    );

    char brightnessText[16];

    snprintf(
        brightnessText,
        sizeof(brightnessText),
        "%u%%",
        (unsigned int)systemState.brightness
    );

    picoBrightnessValueLabel = lv_label_create(container);

    lv_label_set_text(
        picoBrightnessValueLabel,
        brightnessText
    );

    lv_obj_add_style(
        picoBrightnessValueLabel,
        &styles.heading,
        0
    );

    lv_obj_t *slider = lv_slider_create(container);

    lv_obj_set_width(slider, LV_PCT(100));
    lv_obj_set_height(slider, 16);

    lv_slider_set_range(slider, 0, 100);

    lv_slider_set_value(
        slider,
        systemState.brightness,
        LV_ANIM_OFF
    );

    lv_obj_add_event_cb(
        slider,
        brightnessSliderEvent,
        LV_EVENT_VALUE_CHANGED,
        nullptr
    );

    lv_obj_t *minimumLabel = lv_label_create(container);

    lv_label_set_text(
        minimumLabel,
        "0%                         100%"
    );

    lv_obj_add_style(
        minimumLabel,
        &styles.secondaryText,
        0
    );
}


// ------------------------------------------------------------
// VOLUME SLIDER CALLBACK
// ------------------------------------------------------------

static void volumeSliderEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) {
        return;
    }

    lv_obj_t *slider =
        static_cast<lv_obj_t *>(lv_event_get_target(event));

    int value = lv_slider_get_value(slider);

    if (value < 0) value = 0;
    if (value > 100) value = 100;

    systemState.volume = (uint8_t)value;

    if (picoVolumeValueLabel != nullptr) {
        char textBuffer[16];

        snprintf(
            textBuffer,
            sizeof(textBuffer),
            "%d%%",
            value
        );

        lv_label_set_text(
            picoVolumeValueLabel,
            textBuffer
        );
    }

    // Physical speaker volume control will be connected
    // when the compatible audio driver is integrated.
}


// ------------------------------------------------------------
// SOUND SETTINGS PAGE
// ------------------------------------------------------------

void showSoundSettingsPage() {
    lv_obj_t *container =
        createSettingsContainer("Sound Settings");

    if (container == nullptr) {
        return;
    }

    lv_obj_t *volumeTitle = lv_label_create(container);

    lv_label_set_text(
        volumeTitle,
        "Speaker Volume"
    );

    lv_obj_add_style(
        volumeTitle,
        &styles.body,
        0
    );

    char volumeText[16];

    snprintf(
        volumeText,
        sizeof(volumeText),
        "%u%%",
        (unsigned int)systemState.volume
    );

    picoVolumeValueLabel = lv_label_create(container);

    lv_label_set_text(
        picoVolumeValueLabel,
        volumeText
    );

    lv_obj_add_style(
        picoVolumeValueLabel,
        &styles.heading,
        0
    );

    lv_obj_t *slider = lv_slider_create(container);

    lv_obj_set_width(slider, LV_PCT(100));
    lv_obj_set_height(slider, 16);

    lv_slider_set_range(slider, 0, 100);

    lv_slider_set_value(
        slider,
        systemState.volume,
        LV_ANIM_OFF
    );

    lv_obj_add_event_cb(
        slider,
        volumeSliderEvent,
        LV_EVENT_VALUE_CHANGED,
        nullptr
    );

    lv_obj_t *minimumLabel = lv_label_create(container);

    lv_label_set_text(
        minimumLabel,
        "0%                         100%"
    );

    lv_obj_add_style(
        minimumLabel,
        &styles.secondaryText,
        0
    );
}


// ------------------------------------------------------------
// SYSTEM SETTINGS PAGE
// ------------------------------------------------------------

void showSystemSettingsPage() {
    lv_obj_t *container =
        createSettingsContainer("System Settings");

    if (container == nullptr) {
        return;
    }

    lv_obj_t *modeLabel = lv_label_create(container);

    lv_label_set_text(
        modeLabel,
        isOwnerMode()
            ? "Current Mode: Owner Mode"
            : "Current Mode: Public Mode"
    );

    lv_obj_add_style(
        modeLabel,
        &styles.body,
        0
    );

    lv_obj_t *statusLabel = lv_label_create(container);

    lv_label_set_text(
        statusLabel,
        systemState.statusText.c_str()
    );

    lv_obj_add_style(
        statusLabel,
        &styles.secondaryText,
        0
    );
}


// ============================================================
// END OF PART 5/10
// ============================================================

// ============================================================
// PART 6/10
// WIFI SETTINGS & NETWORK CONTROL
// ============================================================

static lv_obj_t *picoWiFiStatusLabel = nullptr;
static lv_obj_t *picoWiFiSSIDInput = nullptr;
static lv_obj_t *picoWiFiPasswordInput = nullptr;
static lv_obj_t *picoWiFiScanContainer = nullptr;


// ------------------------------------------------------------
// WIFI STATUS TEXT
// ------------------------------------------------------------

static const char *getWiFiStatusText() {
    switch (WiFi.status()) {
        case WL_CONNECTED:
            return "Connected";

        case WL_NO_SSID_AVAIL:
            return "Network not found";

        case WL_CONNECT_FAILED:
            return "Connection failed";

        case WL_CONNECTION_LOST:
            return "Connection lost";

        case WL_DISCONNECTED:
            return "Disconnected";

        case WL_IDLE_STATUS:
            return "Connecting...";

        default:
            return "WiFi unavailable";
    }
}


// ------------------------------------------------------------
// WIFI STATUS DISPLAY
// ------------------------------------------------------------

static void updateWiFiStatusLabel() {
    if (picoWiFiStatusLabel == nullptr) {
        return;
    }

    char statusText[100];

    if (WiFi.status() == WL_CONNECTED) {
        snprintf(
            statusText,
            sizeof(statusText),
            "Connected\nSSID: %s\nIP: %s",
            WiFi.SSID().c_str(),
            WiFi.localIP().toString().c_str()
        );
    } else {
        snprintf(
            statusText,
            sizeof(statusText),
            "WiFi: %s",
            getWiFiStatusText()
        );
    }

    lv_label_set_text(
        picoWiFiStatusLabel,
        statusText
    );
}


// ------------------------------------------------------------
// WIFI PAGE BUTTON CALLBACKS
// ------------------------------------------------------------

static void wifiScanButtonEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    navigateTo(UIPage::WIFI_SCAN);
}

static void wifiConnectButtonEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    navigateTo(UIPage::WIFI_CONNECT);
}

static void wifiDisconnectButtonEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    WiFi.disconnect();

    updateWiFiStatusLabel();

    showNotification(
        "WiFi",
        "Disconnect requested",
        NOTIFICATION_INFO
    );
}


// ------------------------------------------------------------
// WIFI BUTTON CREATOR
// ------------------------------------------------------------

static lv_obj_t *createWiFiButton(
    lv_obj_t *parent,
    const char *text,
    lv_event_cb_t callback
) {
    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t *button = lv_button_create(parent);

    lv_obj_set_width(button, LV_PCT(100));
    lv_obj_set_height(button, 46);

    lv_obj_add_style(
        button,
        &styles.secondaryButton,
        0
    );

    lv_obj_t *label = lv_label_create(button);

    lv_label_set_text(label, text);
    lv_obj_center(label);

    lv_obj_add_event_cb(
        button,
        callback,
        LV_EVENT_CLICKED,
        nullptr
    );

    return button;
}


// ------------------------------------------------------------
// MAIN WIFI PAGE
// ------------------------------------------------------------

void showWiFiPage() {
    lv_obj_t *container =
        createSettingsContainer("WiFi Settings");

    if (container == nullptr) {
        return;
    }

    picoWiFiStatusLabel = lv_label_create(container);

    lv_obj_add_style(
        picoWiFiStatusLabel,
        &styles.body,
        0
    );

    lv_label_set_long_mode(
        picoWiFiStatusLabel,
        LV_LABEL_LONG_WRAP
    );

    lv_obj_set_width(
        picoWiFiStatusLabel,
        LV_PCT(100)
    );

    updateWiFiStatusLabel();

    createWiFiButton(
        container,
        "Scan Networks",
        wifiScanButtonEvent
    );

    createWiFiButton(
        container,
        "Connect to WiFi",
        wifiConnectButtonEvent
    );

    createWiFiButton(
        container,
        "Disconnect",
        wifiDisconnectButtonEvent
    );
}


// ------------------------------------------------------------
// WIFI NETWORK SCAN
// ------------------------------------------------------------

static void scanWiFiNetworks() {
    if (picoWiFiScanContainer == nullptr) {
        return;
    }

    lv_obj_clean(picoWiFiScanContainer);

    lv_obj_t *loadingLabel =
        lv_label_create(picoWiFiScanContainer);

    lv_label_set_text(
        loadingLabel,
        "Scanning networks..."
    );

    // Synchronous scan using ESP32 Arduino WiFi API.
    int networkCount = WiFi.scanNetworks();

    lv_obj_clean(picoWiFiScanContainer);

    if (networkCount < 0) {
        lv_obj_t *errorLabel =
            lv_label_create(picoWiFiScanContainer);

        lv_label_set_text(
            errorLabel,
            "Network scan failed."
        );

        WiFi.scanDelete();
        return;
    }

    if (networkCount == 0) {
        lv_obj_t *emptyLabel =
            lv_label_create(picoWiFiScanContainer);

        lv_label_set_text(
            emptyLabel,
            "No networks found."
        );

        WiFi.scanDelete();
        return;
    }

    // Display at most 12 networks to limit UI memory use.
    int displayCount = networkCount;

    if (displayCount > 12) {
        displayCount = 12;
    }

    for (int i = 0; i < displayCount; i++) {
        String networkName = WiFi.SSID(i);
        int signalStrength = WiFi.RSSI(i);

        char networkText[100];

        if (networkName.length() == 0) {
            networkName = "Hidden Network";
        }

        snprintf(
            networkText,
            sizeof(networkText),
            "%s  |  %d dBm",
            networkName.c_str(),
            signalStrength
        );

        lv_obj_t *networkLabel =
            lv_label_create(picoWiFiScanContainer);

        lv_label_set_text(
            networkLabel,
            networkText
        );

        lv_obj_set_width(
            networkLabel,
            LV_PCT(100)
        );

        lv_label_set_long_mode(
            networkLabel,
            LV_LABEL_LONG_WRAP
        );

        lv_obj_add_style(
            networkLabel,
            &styles.body,
            0
        );
    }

    WiFi.scanDelete();
}


// ------------------------------------------------------------
// WIFI SCAN PAGE
// ------------------------------------------------------------

static void wifiRefreshScanEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    scanWiFiNetworks();
}

void showWiFiScanPage() {
    lv_obj_t *container =
        createSettingsContainer("Available Networks");

    if (container == nullptr) {
        return;
    }

    createWiFiButton(
        container,
        "Refresh Networks",
        wifiRefreshScanEvent
    );

    picoWiFiScanContainer = lv_obj_create(container);

    lv_obj_set_width(
        picoWiFiScanContainer,
        LV_PCT(100)
    );

    lv_obj_set_height(
        picoWiFiScanContainer,
        LV_SIZE_CONTENT
    );

    lv_obj_set_flex_flow(
        picoWiFiScanContainer,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_all(
        picoWiFiScanContainer,
        6,
        0
    );

    lv_obj_set_style_pad_gap(
        picoWiFiScanContainer,
        8,
        0
    );

    lv_obj_set_style_bg_opa(
        picoWiFiScanContainer,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_set_style_border_width(
        picoWiFiScanContainer,
        0,
        0
    );

    scanWiFiNetworks();
}


// ------------------------------------------------------------
// WIFI TEXTAREA FOCUS CALLBACK
// ------------------------------------------------------------

static void wifiInputFocusEvent(lv_event_t *event) {
    lv_event_code_t code = lv_event_get_code(event);

    if (code != LV_EVENT_FOCUSED) {
        return;
    }

    lv_obj_t *textarea =
        static_cast<lv_obj_t *>(lv_event_get_target(event));

    if (ui.keyboard != nullptr) {
        lv_keyboard_set_textarea(
            ui.keyboard,
            textarea
        );

        lv_obj_clear_flag(
            ui.keyboard,
            LV_OBJ_FLAG_HIDDEN
        );
    }
}


// ------------------------------------------------------------
// WIFI CONNECT CALLBACK
// ------------------------------------------------------------

static void wifiConnectSubmitEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (picoWiFiSSIDInput == nullptr ||
        picoWiFiPasswordInput == nullptr) {
        return;
    }

    const char *ssid =
        lv_textarea_get_text(picoWiFiSSIDInput);

    const char *password =
        lv_textarea_get_text(picoWiFiPasswordInput);

    if (ssid == nullptr || strlen(ssid) == 0) {
        showNotification(
            "WiFi",
            "Enter a network name",
            NOTIFICATION_WARNING
        );

        return;
    }

    if (ui.keyboard != nullptr) {
        lv_obj_add_flag(
            ui.keyboard,
            LV_OBJ_FLAG_HIDDEN
        );
    }

    WiFi.mode(WIFI_STA);

    WiFi.begin(ssid, password);

    showNotification(
        "WiFi",
        "Connection requested",
        NOTIFICATION_INFO
    );

    if (picoWiFiStatusLabel != nullptr) {
        lv_label_set_text(
            picoWiFiStatusLabel,
            "Connecting to WiFi..."
        );
    }
}


// ------------------------------------------------------------
// WIFI CONNECT PAGE
// ------------------------------------------------------------

void showWiFiConnectPage() {
    lv_obj_t *container =
        createSettingsContainer("Connect to WiFi");

    if (container == nullptr) {
        return;
    }

    lv_obj_t *ssidLabel = lv_label_create(container);

    lv_label_set_text(
        ssidLabel,
        "Network Name (SSID)"
    );

    lv_obj_add_style(
        ssidLabel,
        &styles.body,
        0
    );

    picoWiFiSSIDInput =
        lv_textarea_create(container);

    lv_obj_set_width(
        picoWiFiSSIDInput,
        LV_PCT(100)
    );

    lv_textarea_set_one_line(
        picoWiFiSSIDInput,
        true
    );

    lv_textarea_set_placeholder_text(
        picoWiFiSSIDInput,
        "Enter WiFi name"
    );

    lv_obj_add_event_cb(
        picoWiFiSSIDInput,
        wifiInputFocusEvent,
        LV_EVENT_FOCUSED,
        nullptr
    );

    lv_obj_t *passwordLabel =
        lv_label_create(container);

    lv_label_set_text(
        passwordLabel,
        "WiFi Password"
    );

    lv_obj_add_style(
        passwordLabel,
        &styles.body,
        0
    );

    picoWiFiPasswordInput =
        lv_textarea_create(container);

    lv_obj_set_width(
        picoWiFiPasswordInput,
        LV_PCT(100)
    );

    lv_textarea_set_one_line(
        picoWiFiPasswordInput,
        true
    );

    lv_textarea_set_password_mode(
        picoWiFiPasswordInput,
        true
    );

    lv_textarea_set_placeholder_text(
        picoWiFiPasswordInput,
        "Enter password"
    );

    lv_obj_add_event_cb(
        picoWiFiPasswordInput,
        wifiInputFocusEvent,
        LV_EVENT_FOCUSED,
        nullptr
    );

    lv_obj_t *connectButton =
        lv_button_create(container);

    lv_obj_set_width(
        connectButton,
        LV_PCT(100)
    );

    lv_obj_set_height(
        connectButton,
        46
    );

    lv_obj_add_style(
        connectButton,
        &styles.primaryButton,
        0
    );

    lv_obj_t *connectLabel =
        lv_label_create(connectButton);

    lv_label_set_text(
        connectLabel,
        "Connect"
    );

    lv_obj_center(connectLabel);

    lv_obj_add_event_cb(
        connectButton,
        wifiConnectSubmitEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Create a hidden on-screen keyboard.
    ui.keyboard = lv_keyboard_create(container);

    lv_keyboard_set_mode(
        ui.keyboard,
        LV_KEYBOARD_MODE_TEXT_LOWER
    );

    lv_obj_set_width(
        ui.keyboard,
        LV_PCT(100)
    );

    lv_obj_add_flag(
        ui.keyboard,
        LV_OBJ_FLAG_HIDDEN
    );
}


// ============================================================
// END OF PART 6/10
// ============================================================

// ============================================================
// PART 7/10
// PICO HOME DASHBOARD
// OWNER MODE & PUBLIC MODE
// ============================================================

// ------------------------------------------------------------
// DASHBOARD PAGE DATA
// ------------------------------------------------------------

struct PicoDashboardItem {
    const char *title;
    const char *description;
    UIPage page;
};

// ------------------------------------------------------------
// DASHBOARD BUTTON CALLBACK
// ------------------------------------------------------------

static void dashboardItemEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    UIPage *targetPage =
        static_cast<UIPage *>(lv_event_get_user_data(event));

    if (targetPage == nullptr) {
        return;
    }

    navigateTo(*targetPage);
}


// ------------------------------------------------------------
// DASHBOARD CARD CREATOR
// ------------------------------------------------------------

static void createDashboardCard(
    lv_obj_t *parent,
    const PicoDashboardItem &item
) {
    if (parent == nullptr) {
        return;
    }

    lv_obj_t *card = lv_button_create(parent);

    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, 64);

    lv_obj_set_style_bg_color(
        card,
        picoColor(0xFFFFFF),
        0
    );

    lv_obj_set_style_bg_opa(
        card,
        LV_OPA_COVER,
        0
    );

    lv_obj_set_style_border_width(card, 1, 0);

    lv_obj_set_style_border_color(
        card,
        picoColor(0xE4EAF4),
        0
    );

    lv_obj_set_style_radius(card, 14, 0);

    lv_obj_set_style_pad_all(card, 10, 0);

    lv_obj_set_flex_flow(
        card,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_flex_align(
        card,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_START,
        LV_FLEX_ALIGN_CENTER
    );

    lv_obj_t *title = lv_label_create(card);

    lv_label_set_text(
        title,
        item.title
    );

    lv_obj_add_style(
        title,
        &styles.heading,
        0
    );

    lv_obj_t *description = lv_label_create(card);

    lv_label_set_text(
        description,
        item.description
    );

    lv_obj_add_style(
        description,
        &styles.secondaryText,
        0
    );

    // Keep the destination page available to the event callback.
    UIPage *pageData = new UIPage(item.page);

    lv_obj_add_event_cb(
        card,
        dashboardItemEvent,
        LV_EVENT_CLICKED,
        pageData
    );

    // Release callback data when the card is deleted.
    lv_obj_add_event_cb(
        card,
        [](lv_event_t *deleteEvent) {
            if (lv_event_get_code(deleteEvent) == LV_EVENT_DELETE) {
                UIPage *data =
                    static_cast<UIPage *>(
                        lv_event_get_user_data(deleteEvent)
                    );

                delete data;
            }
        },
        LV_EVENT_DELETE,
        pageData
    );
}


// ------------------------------------------------------------
// DASHBOARD SECTION TITLE
// ------------------------------------------------------------

static void createDashboardSectionTitle(
    lv_obj_t *parent,
    const char *text
) {
    if (parent == nullptr) {
        return;
    }

    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(
        label,
        text
    );

    lv_obj_add_style(
        label,
        &styles.heading,
        0
    );

    lv_obj_set_width(
        label,
        LV_PCT(100)
    );
}


// ------------------------------------------------------------
// HOME DASHBOARD CREATOR
// ------------------------------------------------------------

void createHomeScreen() {
    if (ui.content == nullptr) {
        return;
    }

    clearContent();

    // Dashboard root container.
    lv_obj_t *dashboard = lv_obj_create(ui.content);

    lv_obj_set_width(
        dashboard,
        LV_PCT(100)
    );

    lv_obj_set_height(
        dashboard,
        LV_SIZE_CONTENT
    );

    lv_obj_set_flex_flow(
        dashboard,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_flex_align(
        dashboard,
        LV_FLEX_ALIGN_START,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    lv_obj_set_style_pad_all(
        dashboard,
        8,
        0
    );

    lv_obj_set_style_pad_gap(
        dashboard,
        10,
        0
    );

    lv_obj_set_style_bg_opa(
        dashboard,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_set_style_border_width(
        dashboard,
        0,
        0
    );

    // --------------------------------------------------------
    // WELCOME SECTION
    // --------------------------------------------------------

    lv_obj_t *welcome = lv_label_create(dashboard);

    if (isOwnerMode()) {
        lv_label_set_text(
            welcome,
            "Welcome to PICO"
        );
    } else {
        lv_label_set_text(
            welcome,
            "Welcome"
        );
    }

    lv_obj_add_style(
        welcome,
        &styles.heading,
        0
    );

    // --------------------------------------------------------
    // OWNER DASHBOARD
    // --------------------------------------------------------

    if (isOwnerMode()) {

        createDashboardSectionTitle(
            dashboard,
            "Owner Applications"
        );

        static const PicoDashboardItem ownerItems[] = {
            {
                "AI Assistant",
                "Talk with PICO",
                UIPage::AI_ASSISTANT
            },
            {
                "Browser",
                "Browse the Internet",
                UIPage::BROWSER
            },
            {
                "3D Models",
                "Explore 3D Models",
                UIPage::MODELS_3D
            },
            {
                "Games",
                "Open Games",
                UIPage::GAMES
            },
            {
                "Code Studio",
                "Create and manage code",
                UIPage::CODE_STUDIO
            },
            {
                "My Files",
                "Manage SD Card files",
                UIPage::FILE_MANAGER
            },
            {
                "Study",
                "Learning and study materials",
                UIPage::STUDY
            },
            {
                "Media Player",
                "Open media player",
                UIPage::MEDIA_PLAYER
            }
        };

        for (size_t i = 0;
             i < sizeof(ownerItems) / sizeof(ownerItems[0]);
             i++) {

            createDashboardCard(
                dashboard,
                ownerItems[i]
            );
        }

    } else {

        // ----------------------------------------------------
        // PUBLIC DASHBOARD
        // ----------------------------------------------------

        createDashboardSectionTitle(
            dashboard,
            "Available Applications"
        );

        static const PicoDashboardItem publicItems[] = {
            {
                "YouTube",
                "Watch videos",
                UIPage::YOUTUBE
            },
            {
                "Google",
                "Search the Internet",
                UIPage::GOOGLE
            },
            {
                "My Files",
                "Open public files",
                UIPage::FILE_MANAGER
            }
        };

        for (size_t i = 0;
             i < sizeof(publicItems) / sizeof(publicItems[0]);
             i++) {

            createDashboardCard(
                dashboard,
                publicItems[i]
            );
        }
    }
}


// ============================================================
// END OF PART 7/10
// ============================================================

// ============================================================
// PART 8/10
// APPS & MULTIMEDIA UI
// Browser, Google, YouTube, Gallery,
// Video Player, Music Player, Phone Link
// ============================================================

static lv_obj_t *picoBrowserUrlInput = nullptr;


// ------------------------------------------------------------
// COMMON APP PAGE
// ------------------------------------------------------------

static lv_obj_t *createAppPage(
    const char *titleText,
    const char *descriptionText
) {
    if (ui.content == nullptr) {
        return nullptr;
    }

    lv_obj_t *container =
        createSettingsContainer(titleText);

    if (container == nullptr) {
        return nullptr;
    }

    lv_obj_t *description = lv_label_create(container);

    lv_label_set_text(
        description,
        descriptionText
    );

    lv_label_set_long_mode(
        description,
        LV_LABEL_LONG_WRAP
    );

    lv_obj_set_width(
        description,
        LV_PCT(100)
    );

    lv_obj_add_style(
        description,
        &styles.body,
        0
    );

    return container;
}


// ------------------------------------------------------------
// APP INFORMATION LABEL
// ------------------------------------------------------------

static void createAppInformation(
    lv_obj_t *parent,
    const char *message
) {
    if (parent == nullptr) {
        return;
    }

    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(
        label,
        message
    );

    lv_label_set_long_mode(
        label,
        LV_LABEL_LONG_WRAP
    );

    lv_obj_set_width(
        label,
        LV_PCT(100)
    );

    lv_obj_add_style(
        label,
        &styles.secondaryText,
        0
    );
}


// ------------------------------------------------------------
// BROWSER PAGE
// ------------------------------------------------------------

void showBrowserPage() {
    lv_obj_t *container = createAppPage(
        "PICO Browser",
        "Enter a website address."
    );

    if (container == nullptr) {
        return;
    }

    picoBrowserUrlInput = lv_textarea_create(container);

    lv_obj_set_width(
        picoBrowserUrlInput,
        LV_PCT(100)
    );

    lv_textarea_set_one_line(
        picoBrowserUrlInput,
        true
    );

    lv_textarea_set_placeholder_text(
        picoBrowserUrlInput,
        "https://example.com"
    );

    createAppInformation(
        container,
        "A full web rendering engine is not available in this UI."
    );

    createAppInformation(
        container,
        "Website browsing requires a compatible external browser or web-rendering component."
    );
}


// ------------------------------------------------------------
// GOOGLE PAGE
// ------------------------------------------------------------

void showGooglePage() {
    lv_obj_t *container = createAppPage(
        "Google Search",
        "Google search access."
    );

    if (container == nullptr) {
        return;
    }

    lv_obj_t *searchInput = lv_textarea_create(container);

    lv_obj_set_width(
        searchInput,
        LV_PCT(100)
    );

    lv_textarea_set_one_line(
        searchInput,
        true
    );

    lv_textarea_set_placeholder_text(
        searchInput,
        "Search Google"
    );

    createAppInformation(
        container,
        "Search results require an internet-connected web component."
    );
}


// ------------------------------------------------------------
// YOUTUBE PAGE
// ------------------------------------------------------------

void showYouTubePage() {
    lv_obj_t *container = createAppPage(
        "YouTube",
        "Video viewing on PICO."
    );

    if (container == nullptr) {
        return;
    }

    createAppInformation(
        container,
        "YouTube playback requires a compatible video playback or web component."
    );

    createAppInformation(
        container,
        "The ESP32-S3 does not run the full Android YouTube application."
    );

    createAppInformation(
        container,
        "A compatible phone or external streaming solution can be integrated later."
    );
}


// ------------------------------------------------------------
// GALLERY PAGE
// ------------------------------------------------------------

void showGalleryPage() {
    lv_obj_t *container = createAppPage(
        "Gallery",
        "Browse images stored on the microSD card."
    );

    if (container == nullptr) {
        return;
    }

    if (!PicoStorage::isReady()) {
        createAppInformation(
            container,
            "SD Card is not ready."
        );

        return;
    }

    createAppInformation(
        container,
        "Image listing and thumbnail rendering require the gallery file-browser integration."
    );

    createAppInformation(
        container,
        "Storage is available."
    );
}


// ------------------------------------------------------------
// VIDEO PLAYER PAGE
// ------------------------------------------------------------

void showVideoPlayerPage() {
    lv_obj_t *container = createAppPage(
        "Video Player",
        "Play compatible video files."
    );

    if (container == nullptr) {
        return;
    }

    if (!PicoStorage::isReady()) {
        createAppInformation(
            container,
            "SD Card is not ready."
        );

        return;
    }

    createAppInformation(
        container,
        "Video decoding and playback are not implemented in this UI."
    );

    createAppInformation(
        container,
        "A compatible decoder and display pipeline are required."
    );
}


// ------------------------------------------------------------
// MUSIC PLAYER PAGE
// ------------------------------------------------------------

void showMusicPlayerPage() {
    lv_obj_t *container = createAppPage(
        "Music Player",
        "Listen to supported audio files."
    );

    if (container == nullptr) {
        return;
    }

    if (!PicoStorage::isReady()) {
        createAppInformation(
            container,
            "SD Card is not ready."
        );

        return;
    }

    createAppInformation(
        container,
        "Audio playback requires a compatible audio driver and speaker."
    );

    createAppInformation(
        container,
        "Audio file listing and playback controls will be integrated with the audio module."
    );
}


// ------------------------------------------------------------
// MEDIA PLAYER PAGE
// ------------------------------------------------------------

void showMediaPlayerPage() {
    lv_obj_t *container = createAppPage(
        "Media Player",
        "PICO multimedia center."
    );

    if (container == nullptr) {
        return;
    }

    createAppInformation(
        container,
        "Choose the media section you want to use."
    );

    createAppInformation(
        container,
        "Gallery, Video Player and Music Player are separate application pages."
    );
}


// ------------------------------------------------------------
// PHONE LINK PAGE
// ------------------------------------------------------------

void showPhoneLinkPage() {
    lv_obj_t *container = createAppPage(
        "Phone Link",
        "Connect PICO with a compatible phone."
    );

    if (container == nullptr) {
        return;
    }

    createAppInformation(
        container,
        "Phone connection requires a separate communication protocol and companion-phone integration."
    );

    createAppInformation(
        container,
        "No phone connection is currently active."
    );

    createAppInformation(
        container,
        "Phone data and file access must require user permission."
    );
}


// ============================================================
// END OF PART 8/10
// ============================================================

// ============================================================
// PART 9/10
// GAMES, 3D MODELS, STUDY & NOTES
// ============================================================


// ------------------------------------------------------------
// COMMON APPLICATION CONTAINER
// ------------------------------------------------------------

static lv_obj_t *createOwnerApplicationPage(
    const char *titleText,
    const char *descriptionText
) {
    if (!isOwnerMode()) {
        showNotification(
            "Access denied",
            "Owner Mode required",
            NOTIFICATION_WARNING
        );
        return nullptr;
    }

    lv_obj_t *container = createAppPage(
        titleText,
        descriptionText
    );

    return container;
}


// ------------------------------------------------------------
// GAMES PAGE
// ------------------------------------------------------------

void showGamesPage() {
    lv_obj_t *container = createOwnerApplicationPage(
        "PICO Games",
        "Games available on your device."
    );

    if (container == nullptr) {
        return;
    }

    createAppInformation(
        container,
        "Game library"
    );

    createAppInformation(
        container,
        "2D games can be integrated using LVGL."
    );

    createAppInformation(
        container,
        "Lightweight 3D games require a suitable rendering engine and memory management."
    );

    createAppInformation(
        container,
        "Game projects can be stored on the microSD card."
    );
}


// ------------------------------------------------------------
// 3D MODELS PAGE
// ------------------------------------------------------------

void show3DModelsPage() {
    lv_obj_t *container = createOwnerApplicationPage(
        "3D Models",
        "Explore and manage 3D models."
    );

    if (container == nullptr) {
        return;
    }

    createAppInformation(
        container,
        "Model library"
    );

    createAppInformation(
        container,
        "3D model files can be stored on the microSD card."
    );

    createAppInformation(
        container,
        "A compatible 3D renderer is required for model preview."
    );

    createAppInformation(
        container,
        "Large models may exceed available ESP32-S3 memory."
    );
}


// ------------------------------------------------------------
// STUDY PAGE
// ------------------------------------------------------------

void showStudyPage() {
    lv_obj_t *container = createOwnerApplicationPage(
        "PICO Study",
        "Study materials and learning resources."
    );

    if (container == nullptr) {
        return;
    }

    if (!PicoStorage::isReady()) {
        createAppInformation(
            container,
            "SD Card is not ready."
        );

        return;
    }

    createAppInformation(
        container,
        "Offline study materials can be stored on the microSD card."
    );

    createAppInformation(
        container,
        "Class 9 reference materials can be integrated here."
    );

    createAppInformation(
        container,
        "Offline question answering requires a compatible local knowledge system."
    );
}


// ------------------------------------------------------------
// NOTES PAGE
// ------------------------------------------------------------

static lv_obj_t *picoNotesTextarea = nullptr;

static void notesSaveEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (!isOwnerMode()) {
        showNotification(
            "Access denied",
            "Owner Mode required",
            NOTIFICATION_WARNING
        );
        return;
    }

    if (!PicoStorage::isReady()) {
        showNotification(
            "Notes",
            "SD Card is not ready",
            NOTIFICATION_WARNING
        );
        return;
    }

    if (picoNotesTextarea == nullptr) {
        return;
    }

    const char *noteText =
        lv_textarea_get_text(picoNotesTextarea);

    if (noteText == nullptr || strlen(noteText) == 0) {
        showNotification(
            "Notes",
            "Note is empty",
            NOTIFICATION_WARNING
        );
        return;
    }

    // Save notes to a fixed application file.
    const bool saved = PicoStorage::writeTextFile(
        "/PICO/notes.txt",
        noteText
    );

    if (saved) {
        showNotification(
            "Notes",
            "Note saved successfully",
            NOTIFICATION_INFO
        );
    } else {
        showNotification(
            "Notes",
            "Unable to save note",
            NOTIFICATION_WARNING
        );
    }
}

void showNotesPage() {
    lv_obj_t *container = createOwnerApplicationPage(
        "PICO Notes",
        "Create and save personal notes."
    );

    if (container == nullptr) {
        return;
    }

    if (!PicoStorage::isReady()) {
        createAppInformation(
            container,
            "SD Card is not ready."
        );

        return;
    }

    picoNotesTextarea = lv_textarea_create(container);

    lv_obj_set_width(
        picoNotesTextarea,
        LV_PCT(100)
    );

    lv_obj_set_height(
        picoNotesTextarea,
        180
    );

    lv_textarea_set_placeholder_text(
        picoNotesTextarea,
        "Write your note here..."
    );

    lv_textarea_set_text(
        picoNotesTextarea,
        ""
    );

    lv_textarea_set_max_length(
        picoNotesTextarea,
        4000
    );

    lv_obj_t *saveButton = lv_button_create(container);

    lv_obj_set_width(
        saveButton,
        LV_PCT(100)
    );

    lv_obj_set_height(
        saveButton,
        46
    );

    lv_obj_add_style(
        saveButton,
        &styles.primaryButton,
        0
    );

    lv_obj_t *saveLabel = lv_label_create(saveButton);

    lv_label_set_text(
        saveLabel,
        "Save Note"
    );

    lv_obj_center(saveLabel);

    lv_obj_add_event_cb(
        saveButton,
        notesSaveEvent,
        LV_EVENT_CLICKED,
        nullptr
    );
}


// ============================================================
// END OF PART 9/10
// ============================================================

// ============================================================
// PART 10/10
// PICO UI INTEGRATION & FINAL INITIALIZATION
// ============================================================


// ------------------------------------------------------------
// PAGE ROUTER
// ------------------------------------------------------------

static void renderCurrentPage() {
    clearContent();

    switch (systemState.currentPage) {

        case UIPage::HOME:
            createHomeScreen();
            break;

        case UIPage::SETTINGS:
            showSettingsPage();
            break;

        case UIPage::DISPLAY_SETTINGS:
            showDisplaySettingsPage();
            break;

        case UIPage::SOUND_SETTINGS:
            showSoundSettingsPage();
            break;

        case UIPage::SYSTEM_SETTINGS:
            showSystemSettingsPage();
            break;

        case UIPage::WIFI:
            showWiFiPage();
            break;

        case UIPage::WIFI_SCAN:
            showWiFiScanPage();
            break;

        case UIPage::FILE_MANAGER:
            showFileManagerPage();
            break;

        case UIPage::STORAGE_INFO:
            showStoragePage();
            break;

        case UIPage::BROWSER:
            showBrowserPage();
            break;

        case UIPage::GOOGLE:
            showGooglePage();
            break;

        case UIPage::YOUTUBE:
            showYouTubePage();
            break;

        case UIPage::GALLERY:
            showGalleryPage();
            break;

        case UIPage::VIDEO_PLAYER:
            showVideoPlayerPage();
            break;

        case UIPage::MUSIC_PLAYER:
            showMusicPlayerPage();
            break;

        case UIPage::MEDIA_PLAYER:
            showMediaPlayerPage();
            break;

        case UIPage::PHONE_LINK:
            showPhoneLinkPage();
            break;

        case UIPage::GAMES:
            showGamesPage();
            break;

        case UIPage::MODELS_3D:
            show3DModelsPage();
            break;

        case UIPage::STUDY:
            showStudyPage();
            break;

        case UIPage::NOTES:
            showNotesPage();
            break;

        default:
            createHomeScreen();
            systemState.currentPage = UIPage::HOME;
            break;
    }

    updatePageHeader();
}


// ------------------------------------------------------------
// NAVIGATION INTEGRATION
// ------------------------------------------------------------

static void refreshCurrentPage() {
    renderCurrentPage();
}

static void updateNavigationState() {
    if (ui.content == nullptr) {
        return;
    }

    if (!checkModePageAccess(systemState.currentPage)) {
        systemState.currentPage = UIPage::HOME;
        navigationState.count = 0;
        navigationState.currentIndex = 0;
        renderCurrentPage();
    }
}


// ------------------------------------------------------------
// FOOTER EVENT HANDLING
// ------------------------------------------------------------

static void footerSettingsEvent(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        navigateTo(UIPage::SETTINGS);
    }
}

static void footerWiFiEvent(lv_event_t *event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        navigateTo(UIPage::WIFI);
    }
}

static void footerPowerEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    showNotification(
        "PICO",
        "Use the physical power button to power off.",
        NOTIFICATION_INFO
    );
}


// ------------------------------------------------------------
// FOOTER CALLBACK REGISTRATION
// ------------------------------------------------------------

static void registerFooterEvents() {
    if (ui.settingsButton != nullptr) {
        lv_obj_add_event_cb(
            ui.settingsButton,
            footerSettingsEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    if (ui.wifiButton != nullptr) {
        lv_obj_add_event_cb(
            ui.wifiButton,
            footerWiFiEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    if (ui.powerButton != nullptr) {
        lv_obj_add_event_cb(
            ui.powerButton,
            footerPowerEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }
}


// ------------------------------------------------------------
// UI STATUS UPDATE
// ------------------------------------------------------------

static void updateUIStatus() {
    updateSystemStatus();

    if (ui.statusLabel != nullptr) {
        lv_label_set_text(
            ui.statusLabel,
            systemState.statusText.c_str()
        );
    }
}


// ------------------------------------------------------------
// UI CLOCK UPDATE
// ------------------------------------------------------------

static void updateUIClock() {
    updateClock();

    if (ui.clockLabel != nullptr) {
        lv_label_set_text(
            ui.clockLabel,
            systemState.clockText.c_str()
        );
    }

    if (ui.dateLabel != nullptr) {
        lv_label_set_text(
            ui.dateLabel,
            systemState.dateText.c_str()
        );
    }
}


// ------------------------------------------------------------
// UI INITIALIZATION
// ------------------------------------------------------------

static bool initializePicoUI() {

    initializeUIState();

    initializeUIStyles();

    initializeDisplayObjects();

    if (!displayInitialized) {
        return false;
    }

    initializeTouchInput();

    systemState.touchReady = touchInitialized;

    registerFooterEvents();

    systemState.currentPage = UIPage::HOME;
    systemState.previousPage = UIPage::HOME;

    navigationState.count = 0;
    navigationState.currentIndex = 0;

    addNavigationHistory(UIPage::HOME);

    renderCurrentPage();

    updateUIClock();

    updateUIStatus();

    uiInitialized = true;

    return true;
}


// ============================================================
// PICO UI PUBLIC API
// ============================================================

namespace PicoUI {

bool begin() {

    if (uiInitialized) {
        return true;
    }

    const bool initialized = initializePicoUI();

    if (!initialized) {
        return false;
    }

    showNotification(
        "PICO",
        "PICO interface initialized.",
        NOTIFICATION_INFO
    );

    return true;
}


void update() {

    if (!uiInitialized) {
        return;
    }

    const uint32_t now = millis();

    if (now - lastClockUpdate >= PICO_CLOCK_UPDATE_INTERVAL) {
        lastClockUpdate = now;
        updateUIClock();
    }

    if (now - lastUIUpdate >= PICO_UI_UPDATE_INTERVAL) {
        lastUIUpdate = now;

        updateNavigationState();

        updateUIStatus();
    }

    if (now - lastNotificationUpdate >=
        PICO_NOTIFICATION_UPDATE_INTERVAL) {

        lastNotificationUpdate = now;

        updateNotifications();
    }
}

} // namespace PicoUI


// ------------------------------------------------------------
// CLOSE ANONYMOUS NAMESPACE
// ------------------------------------------------------------

} // namespace


// ============================================================
// END OF PART 10/10
// ============================================================
