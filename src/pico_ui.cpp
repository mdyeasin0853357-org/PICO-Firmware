// ============================================================
// YEASIN AI POCKET - PICO
// PICO = Personal Intelligence & Creative Operator
//
// FILE: src/pico_ui.cpp
// PART 1 / 10
// PART 1-A: FOUNDATION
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

namespace {

// ============================================================
// 1. SYSTEM CONSTANTS
// ============================================================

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
// 2. UI MODE
// ============================================================

enum class UIMode : uint8_t {
    OWNER = 0,
    PUBLIC = 1
};

// ============================================================
// 3. UI PAGES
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
// 4. UI EVENTS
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
// 5. PERMISSION LEVEL
// ============================================================

enum class PermissionLevel : uint8_t {
    PUBLIC = 0,
    OWNER = 1,
    CONFIRMATION_REQUIRED = 2
};

// ============================================================
// 6. SYSTEM STATUS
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

    UIMode mode = UIMode::PUBLIC;

    UIPage currentPage = UIPage::HOME;
    UIPage previousPage = UIPage::HOME;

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

bool passwordDialogOpen = false;


// ============================================================
// 16. FUNCTION DECLARATIONS
// ============================================================

// INITIALIZATION

void initializeUIState();
void initializeUIStyles();
void initializeDisplayObjects();
void initializeTouchInput();


// HOME SCREEN

void createHomeScreen();
void updateHomeScreen();
void createOwnerDashboard();
void createPublicDashboard();
void updateDashboardGreeting();


// NAVIGATION

void navigateTo(UIPage page);
void navigateHome();
void navigateBack();
void clearContent();


// STATUS AND CLOCK

void updateStatus();
void updateClock();
void updateSystemState();
void checkSystemReadiness();


// MODE AND AUTHENTICATION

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


// PERMISSIONS

bool checkPermission(PermissionLevel permission);


// NOTIFICATIONS

void showNotification(
    const char *title,
    const char *message,
    uint8_t type = 0
);

void closeActiveDialog();


// CONFIRMATION DIALOG

void showConfirmationDialog(
    const char *title,
    const char *message
);


// EVENT SYSTEM

void handleUIEvent(UIEvent event);
void processUIEvents();
void processTouchInput();


// DASHBOARD CALLBACKS

void appCardEventCallback(lv_event_t *event);
void footerButtonEventCallback(lv_event_t *event);
void picoCoreEventCallback(lv_event_t *event);
void modeButtonEventCallback(lv_event_t *event);


// DASHBOARD COMPONENTS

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

lv_obj_t *createModeButton(lv_obj_t *parent);


// PASSWORD DIALOG CALLBACKS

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
// PART 2 / 10
// PART 2-A: INITIALIZE SYSTEM STATE
// ============================================================

bool picoStylesInitialized = false;


// ============================================================
// INITIALIZE SYSTEM STATE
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

    // Every restart starts in Public Mode.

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

    // Actual volume control requires compatible audio hardware.
    systemState.soundControlAvailable = false;


    // --------------------------------------------------------
    // TEXT STATUS
    // --------------------------------------------------------

    strncpy(
        systemState.timeText,
        "00:00",
        sizeof(systemState.timeText) - 1
    );

    systemState.timeText[
        sizeof(systemState.timeText) - 1
    ] = '\0';

    strncpy(
        systemState.dateText,
        "Loading...",
        sizeof(systemState.dateText) - 1
    );

    systemState.dateText[
        sizeof(systemState.dateText) - 1
    ] = '\0';

    strncpy(
        systemState.statusText,
        "Starting PICO...",
        sizeof(systemState.statusText) - 1
    );

    systemState.statusText[
        sizeof(systemState.statusText) - 1
    ] = '\0';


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
// END OF PART 2-A
// ============================================================
// ============================================================
// PART 2-B: INITIALIZE UI STYLES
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


    // --------------------------------------------------------
    // INITIALIZATION COMPLETE
    // --------------------------------------------------------

    picoStylesInitialized = true;
}


// ============================================================
// END OF PART 2-B
// ============================================================
// ============================================================
// PART 2-C: INITIALIZE DISPLAY OBJECTS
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

        systemState.statusText[
            sizeof(systemState.statusText) - 1
        ] = '\0';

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

    // Keep background behind other interface objects.
    lv_obj_move_background(ui.background);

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

    ui.coreLabel = lv_label_create(
        ui.coreButton
    );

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
}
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
// END OF initializeDisplayObjects()
// ============================================================
// ============================================================
// PART 2-E: INITIALIZE TOUCH INPUT
// ============================================================

void initializeTouchInput() {

    if (touchInitialized) {
        return;
    }

    // Display must be initialized first.
    if (!systemState.displayReady) {

        systemState.touchReady = false;

        return;
    }

    // --------------------------------------------------------
    // TOUCHSCREEN ROTATION
    // --------------------------------------------------------

    touchDriver.setRotation(
        0,
        PICO_SCREEN_WIDTH,
        PICO_SCREEN_HEIGHT
    );

    // --------------------------------------------------------
    // INITIALIZE TOUCH HARDWARE
    // --------------------------------------------------------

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

        systemState.statusText[
            sizeof(systemState.statusText) - 1
        ] = '\0';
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

    // Owner Mode access.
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

    // Restore the original content layout.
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
// ============================================================
// ============================================================
// YEASIN AI POCKET - PICO
// PART 3-B
// NAVIGATION HISTORY & PAGE NAVIGATION
// ============================================================

// renderCurrentPage() is implemented in the later UI section.
static void renderCurrentPage();


// ============================================================
// 1. ADD NAVIGATION HISTORY
// ============================================================

void addNavigationHistory(UIPage page) {

    // Prevent duplicate consecutive entries.
    if (navigationState.count > 0) {

        int lastIndex = navigationState.count - 1;

        if (navigationState.history[lastIndex] == page) {
            return;
        }
    }

    // Remove the oldest entry when history is full.
    if (navigationState.count >= PICO_MAX_NAV_HISTORY) {

        for (int i = 1; i < PICO_MAX_NAV_HISTORY; i++) {

            navigationState.history[i - 1] =
                navigationState.history[i];
        }

        navigationState.count =
            PICO_MAX_NAV_HISTORY - 1;
    }

    navigationState.history[navigationState.count] = page;

    navigationState.count++;
}


// ============================================================
// 2. NAVIGATE TO PAGE
// ============================================================

void navigateTo(UIPage page) {

    if (!systemState.displayReady || ui.content == nullptr) {
        return;
    }

    // Check Public / Owner Mode access.
    if (!checkModePageAccess(page)) {

        showNotification(
            "Access denied",
            "This page requires Owner Mode",
            0
        );

        return;
    }

    // Refresh the current page without adding history.
    if (systemState.currentPage == page) {

        clearContent();

        updatePageHeader();

        renderCurrentPage();

        return;
    }

    // Save current page before navigation.
    systemState.previousPage = systemState.currentPage;

    addNavigationHistory(systemState.currentPage);

    // Change active page.
    systemState.currentPage = page;

    // Clear old page content.
    clearContent();

    // Update header title.
    updatePageHeader();

    // Render selected page.
    renderCurrentPage();
}


// ============================================================
// 3. NAVIGATE HOME
// ============================================================

void navigateHome() {

    if (!systemState.displayReady || ui.content == nullptr) {
        return;
    }

    if (!checkModePageAccess(UIPage::HOME)) {
        return;
    }

    if (systemState.currentPage != UIPage::HOME) {

        systemState.previousPage = systemState.currentPage;

        addNavigationHistory(systemState.currentPage);
    }

    systemState.currentPage = UIPage::HOME;

    clearContent();

    updatePageHeader();

    renderCurrentPage();
}


// ============================================================
// 4. NAVIGATE BACK
// ============================================================

void navigateBack() {

    if (!systemState.displayReady || ui.content == nullptr) {
        return;
    }

    // Find the previous accessible page.
    while (navigationState.count > 0) {

        UIPage targetPage =
            navigationState.history[
                navigationState.count - 1
            ];

        navigationState.count--;

        // Ignore the current page.
        if (targetPage == systemState.currentPage) {
            continue;
        }

        // Ignore pages unavailable in current mode.
        if (!checkModePageAccess(targetPage)) {
            continue;
        }

        systemState.previousPage = systemState.currentPage;

        systemState.currentPage = targetPage;

        clearContent();

        updatePageHeader();

        renderCurrentPage();

        return;
    }

    // No usable history: return to Home.
    if (systemState.currentPage != UIPage::HOME) {
        navigateHome();
    }
}


// ============================================================
// END OF PART 3-B
// ============================================================
// ============================================================
// YEASIN AI POCKET - PICO
// PART 3-C
// SYSTEM STATUS, READINESS & BANGLADESH CLOCK
// ============================================================


// ------------------------------------------------------------
// 1. BANGLADESH TIME CONFIGURATION
// ------------------------------------------------------------

static const char *PICO_TIMEZONE = "Asia/Dhaka";

static const char *PICO_NTP_SERVER_1 = "pool.ntp.org";
static const char *PICO_NTP_SERVER_2 = "time.google.com";
static const char *PICO_NTP_SERVER_3 = "time.cloudflare.com";

static bool picoNtpConfigured = false;
static bool picoTimeAvailable = false;


// ------------------------------------------------------------
// 2. SYSTEM READINESS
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
// 3. SYSTEM STATUS UPDATE
// ------------------------------------------------------------

void updateSystemState() {

    checkSystemReadiness();

    const char *statusMessage = "Unknown Status";

    switch (systemState.status) {

        case SystemStatus::INITIALIZING:
            statusMessage = "Initializing";
            break;

        case SystemStatus::READY:
            statusMessage = "System Ready";
            break;

        case SystemStatus::WARNING:
            statusMessage = "System Warning";
            break;

        case SystemStatus::ERROR:
            statusMessage = "System Error";
            break;

        case SystemStatus::STORAGE_ERROR:
            statusMessage = "Storage Not Ready";
            break;

        case SystemStatus::WIFI_ERROR:
            statusMessage = "WiFi Error";
            break;

        case SystemStatus::DISPLAY_ERROR:
            statusMessage = "Display Error";
            break;

        default:
            statusMessage = "Unknown Status";
            break;
    }

    // statusText is a character array.
    snprintf(
        systemState.statusText,
        sizeof(systemState.statusText),
        "%s",
        statusMessage
    );

    if (ui.statusLabel != nullptr) {

        lv_label_set_text(
            ui.statusLabel,
            systemState.statusText
        );
    }
}


// ------------------------------------------------------------
// 4. CONFIGURE NTP TIME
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
// 5. UPDATE LOCAL TIME AND DATE
// ------------------------------------------------------------

void updateClock() {

    // Configure NTP when Wi-Fi is connected.
    if (WiFi.status() == WL_CONNECTED) {

        configurePicoTime();

    } else {

        picoNtpConfigured = false;
    }

    struct tm timeInfo = {};

    // Read local time without blocking the UI for long.
    bool validTime = getLocalTime(&timeInfo, 10);

    // Reject an invalid/uninitialized system clock.
    if (validTime && timeInfo.tm_year >= 124) {

        char timeBuffer[sizeof(systemState.timeText)];
        char dateBuffer[sizeof(systemState.dateText)];

        // 12-hour clock with AM/PM.
        strftime(
            timeBuffer,
            sizeof(timeBuffer),
            "%I:%M %p",
            &timeInfo
        );

        // Bangladesh local date.
        strftime(
            dateBuffer,
            sizeof(dateBuffer),
            "%d %B %Y",
            &timeInfo
        );

        // Copy into the actual character-array fields.
        snprintf(
            systemState.timeText,
            sizeof(systemState.timeText),
            "%s",
            timeBuffer
        );

        snprintf(
            systemState.dateText,
            sizeof(systemState.dateText),
            "%s",
            dateBuffer
        );

        picoTimeAvailable = true;

    } else if (!picoTimeAvailable) {

        snprintf(
            systemState.timeText,
            sizeof(systemState.timeText),
            "%s",
            "--:--"
        );

        snprintf(
            systemState.dateText,
            sizeof(systemState.dateText),
            "%s",
            "Syncing time..."
        );
    }

    // Update clock display.
    if (ui.clockLabel != nullptr) {

        lv_label_set_text(
            ui.clockLabel,
            systemState.timeText
        );
    }

    // Update date display.
    if (ui.dateLabel != nullptr) {

        lv_label_set_text(
            ui.dateLabel,
            systemState.dateText
        );
    }
}


// ------------------------------------------------------------
// 6. COMPLETE STATUS UPDATE
// ------------------------------------------------------------

void updateSystemStatus() {

    updateSystemState();

    updateClock();
}


// ============================================================
// END OF PART 3-C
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

    auto formatStorageSize = [](
        uint64_t bytes,
        char *buffer,
        size_t length
    ) {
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

    auto createStorageRow = [&](
        const char *labelText,
        const char *valueText
    ) {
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

    lv_bar_set_value(
        bar,
        (int)percentage,
        LV_ANIM_OFF
    );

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

static UIPage picoSettingsPageTargets[3];
static uint8_t picoSettingsPageTargetCount = 0;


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
// SETTINGS BUTTON CALLBACK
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


// ------------------------------------------------------------
// SETTINGS BUTTON CREATOR
// ------------------------------------------------------------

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

    if (picoSettingsPageTargetCount >= 3) {
        return;
    }

    uint8_t index = picoSettingsPageTargetCount;

    picoSettingsPageTargets[index] = targetPage;

    lv_obj_add_event_cb(
        button,
        settingsButtonEvent,
        LV_EVENT_CLICKED,
        &picoSettingsPageTargets[index]
    );

    picoSettingsPageTargetCount++;
}


// ------------------------------------------------------------
// MAIN SETTINGS PAGE
// ------------------------------------------------------------

void showSettingsPage() {
    // Reset callback slots every time Settings is opened.
    picoSettingsPageTargetCount = 0;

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

    if (value < 0) {
        value = 0;
    }

    if (value > 100) {
        value = 100;
    }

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

    // Actual backlight control requires the compatible
    // display-driver brightness implementation.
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

    if (value < 0) {
        value = 0;
    }

    if (value > 100) {
        value = 100;
    }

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

    // Actual speaker volume control requires a compatible
    // audio output driver and installed audio hardware.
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

    // statusText is a character array, not a String.
    lv_label_set_text(
        statusLabel,
        systemState.statusText
    );

    lv_obj_add_style(
        statusLabel,
        &styles.secondaryText,
        0
    );
}


// ============================================================
// END OF CORRECTED PART 5/10
// ============================================================
