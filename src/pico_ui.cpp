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

    // Read local time with a short timeout.
    bool validTime = getLocalTime(&timeInfo, 10);

    // Accept only a valid and initialized system clock.
    if (validTime && timeInfo.tm_year >= 124) {

        char timeBuffer[sizeof(systemState.timeText)] = {};
        char dateBuffer[sizeof(systemState.dateText)] = {};

        size_t timeLength = strftime(
            timeBuffer,
            sizeof(timeBuffer),
            "%I:%M %p",
            &timeInfo
        );

        size_t dateLength = strftime(
            dateBuffer,
            sizeof(dateBuffer),
            "%d %B %Y",
            &timeInfo
        );

        // Update system time only when both conversions succeed.
        if (timeLength > 0 && dateLength > 0) {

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
        }
    }

    // Show fallback text until the first valid time is available.
    if (!picoTimeAvailable) {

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

    // Update clock label.
    if (ui.clockLabel != nullptr) {
        lv_label_set_text(
            ui.clockLabel,
            systemState.timeText
        );
    }

    // Update date label.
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
// ============================================================
// PART 6-A/4
// WIFI CORE & MAIN WIFI PAGE
// ============================================================

// ------------------------------------------------------------
// WIFI UI OBJECTS
// ------------------------------------------------------------

static lv_obj_t *picoWiFiStatusLabel = nullptr;
static lv_obj_t *picoWiFiSSIDInput = nullptr;
static lv_obj_t *picoWiFiPasswordInput = nullptr;
static lv_obj_t *picoWiFiScanContainer = nullptr;

static lv_obj_t *picoHotspotSSIDInput = nullptr;
static lv_obj_t *picoHotspotPasswordInput = nullptr;

static lv_obj_t *picoRepeaterSSIDInput = nullptr;
static lv_obj_t *picoRepeaterPasswordInput = nullptr;
static lv_obj_t *picoRepeaterHotspotSSIDInput = nullptr;
static lv_obj_t *picoRepeaterHotspotPasswordInput = nullptr;

static lv_obj_t *picoWiFiClientsContainer = nullptr;


// ------------------------------------------------------------
// WIFI STATUS TEXT
// ------------------------------------------------------------

static String getWiFiStatusText() {

    if (!WiFiManagerPico::isEnabled()) {
        return "Disabled";
    }

    if (WiFiManagerPico::isRepeaterEnabled()) {

        if (WiFiManagerPico::isRepeaterConnected()) {
            return "Repeater Connected";
        }

        return "Repeater Connecting...";
    }

    if (WiFiManagerPico::isConnected()) {
        return "Connected";
    }

    if (WiFiManagerPico::isConnecting()) {
        return "Connecting...";
    }

    return "Disconnected";
}


// ------------------------------------------------------------
// WIFI STATUS DISPLAY
// ------------------------------------------------------------

static void updateWiFiStatusLabel() {

    if (picoWiFiStatusLabel == nullptr) {
        return;
    }

    String statusText = getWiFiStatusText();

    if (WiFiManagerPico::isConnected()) {

        statusText += "\nSSID: ";
        statusText += WiFiManagerPico::getSSID();

        statusText += "\nIP: ";
        statusText += WiFiManagerPico::getIP();

        statusText += "\nSignal: ";
        statusText += String(
            WiFiManagerPico::getRSSI()
        );

        statusText += " dBm";
    }

    if (WiFiManagerPico::isHotspotActive()) {

        statusText += "\n\nHotspot: Active";

        statusText += "\nSSID: ";
        statusText += WiFiManagerPico::getHotspotSSID();

        statusText += "\nIP: ";
        statusText += WiFiManagerPico::getHotspotIP();

        statusText += "\nDevices: ";
        statusText += String(
            WiFiManagerPico::getHotspotClientCount()
        );
    }

    if (WiFiManagerPico::isRepeaterEnabled()) {

        statusText += "\nInternet Sharing: ";

        statusText +=
            WiFiManagerPico::isInternetSharingActive()
            ? "Active"
            : "Not Active";
    }

    lv_label_set_text(
        picoWiFiStatusLabel,
        statusText.c_str()
    );
}


// ------------------------------------------------------------
// WIFI BUTTON CREATOR
// ------------------------------------------------------------

static lv_obj_t *createWiFiButton(
    lv_obj_t *parent,
    const char *buttonText,
    lv_event_cb_t callback
) {

    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t *button = lv_button_create(parent);

    lv_obj_set_width(
        button,
        LV_PCT(100)
    );

    lv_obj_set_height(
        button,
        46
    );

    lv_obj_add_style(
        button,
        &styles.secondaryButton,
        0
    );

    lv_obj_t *label = lv_label_create(button);

    lv_label_set_text(
        label,
        buttonText
    );

    lv_obj_center(label);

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
// WIFI ENABLE / DISABLE
// ------------------------------------------------------------

static void wifiToggleEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    bool currentlyEnabled =
        WiFiManagerPico::isEnabled();

    WiFiManagerPico::setEnabled(
        !currentlyEnabled
    );

    updateWiFiStatusLabel();

    showNotification(
        "WiFi",
        currentlyEnabled
            ? "WiFi disabled"
            : "WiFi enabled",
        NOTIFICATION_INFO
    );
}


// ------------------------------------------------------------
// WIFI PAGE NAVIGATION
// ------------------------------------------------------------

static void wifiScanButtonEvent(lv_event_t *event) {

    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        navigateTo(UIPage::WIFI_SCAN);
    }
}

static void wifiConnectButtonEvent(lv_event_t *event) {

    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        navigateTo(UIPage::WIFI_CONNECT);
    }
}

static void wifiHotspotButtonEvent(lv_event_t *event) {

    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        navigateTo(UIPage::WIFI_HOTSPOT);
    }
}

static void wifiRepeaterButtonEvent(lv_event_t *event) {

    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        navigateTo(UIPage::WIFI_REPEATER);
    }
}

static void wifiClientsButtonEvent(lv_event_t *event) {

    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        navigateTo(UIPage::WIFI_CLIENTS);
    }
}


// ------------------------------------------------------------
// WIFI DISCONNECT
// ------------------------------------------------------------

static void wifiDisconnectButtonEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    WiFiManagerPico::disconnect();

    updateWiFiStatusLabel();

    showNotification(
        "WiFi",
        "Disconnect requested",
        NOTIFICATION_INFO
    );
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

    // Status

    picoWiFiStatusLabel =
        lv_label_create(container);

    lv_obj_set_width(
        picoWiFiStatusLabel,
        LV_PCT(100)
    );

    lv_label_set_long_mode(
        picoWiFiStatusLabel,
        LV_LABEL_LONG_WRAP
    );

    lv_obj_add_style(
        picoWiFiStatusLabel,
        &styles.body,
        0
    );

    updateWiFiStatusLabel();

    // Enable / Disable

    createWiFiButton(
        container,
        WiFiManagerPico::isEnabled()
            ? "Disable WiFi"
            : "Enable WiFi",
        wifiToggleEvent
    );

    // Scan

    createWiFiButton(
        container,
        "Scan Networks",
        wifiScanButtonEvent
    );

    // Connect

    createWiFiButton(
        container,
        "Connect to WiFi",
        wifiConnectButtonEvent
    );

    // Disconnect

    createWiFiButton(
        container,
        "Disconnect",
        wifiDisconnectButtonEvent
    );

    // Hotspot

    createWiFiButton(
        container,
        "WiFi Hotspot",
        wifiHotspotButtonEvent
    );

    // Repeater

    createWiFiButton(
        container,
        "WiFi Repeater",
        wifiRepeaterButtonEvent
    );

    // Connected Devices

    createWiFiButton(
        container,
        "Connected Devices",
        wifiClientsButtonEvent
    );
}


// ============================================================
// END OF PART 6-A/4
// ============================================================
// ============================================================
// PART 6-B/4
// WIFI SCAN & CONNECT PAGE
// ============================================================


// ------------------------------------------------------------
// WIFI KEYBOARD CONTROL
// ------------------------------------------------------------

static void hideWiFiKeyboard() {
    if (ui.keyboard != nullptr) {
        lv_obj_add_flag(
            ui.keyboard,
            LV_OBJ_FLAG_HIDDEN
        );
    }
}


static void wifiInputFocusEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_FOCUSED) {
        return;
    }

    lv_obj_t *textarea =
        static_cast<lv_obj_t *>(
            lv_event_get_target(event)
        );

    if (ui.keyboard == nullptr) {
        return;
    }

    lv_keyboard_set_textarea(
        ui.keyboard,
        textarea
    );

    lv_obj_clear_flag(
        ui.keyboard,
        LV_OBJ_FLAG_HIDDEN
    );
}


// ------------------------------------------------------------
// WIFI SCAN
// ------------------------------------------------------------

static void scanWiFiNetworks() {

    if (!WiFiManagerPico::isEnabled()) {
        showNotification(
            "WiFi",
            "Enable WiFi first",
            NOTIFICATION_WARNING
        );

        return;
    }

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

    int networkCount =
        WiFiManagerPico::scan();

    lv_obj_clean(picoWiFiScanContainer);

    if (networkCount < 0) {
        lv_obj_t *errorLabel =
            lv_label_create(picoWiFiScanContainer);

        lv_label_set_text(
            errorLabel,
            "WiFi scan failed"
        );

        return;
    }

    if (networkCount == 0) {
        lv_obj_t *emptyLabel =
            lv_label_create(picoWiFiScanContainer);

        lv_label_set_text(
            emptyLabel,
            "No networks found"
        );

        return;
    }

    int displayCount = networkCount;

    if (displayCount > 12) {
        displayCount = 12;
    }

    for (int i = 0; i < displayCount; i++) {

        String ssid =
            WiFiManagerPico::getNetworkSSID(i);

        int rssi =
            WiFiManagerPico::getNetworkRSSI(i);

        bool secure =
            WiFiManagerPico::isNetworkSecure(i);

        lv_obj_t *networkLabel =
            lv_label_create(picoWiFiScanContainer);

        String networkText =
            ssid +
            "\nSignal: " +
            String(rssi) +
            " dBm | " +
            (secure ? "Secured" : "Open");

        lv_label_set_text(
            networkLabel,
            networkText.c_str()
        );

        lv_label_set_long_mode(
            networkLabel,
            LV_LABEL_LONG_WRAP
        );

        lv_obj_set_width(
            networkLabel,
            LV_PCT(100)
        );

        lv_obj_add_style(
            networkLabel,
            &styles.body,
            0
        );
    }
}


// ------------------------------------------------------------
// WIFI SCAN REFRESH CALLBACK
// ------------------------------------------------------------

static void wifiScanRefreshEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    scanWiFiNetworks();
}


// ------------------------------------------------------------
// WIFI SCAN PAGE
// ------------------------------------------------------------

void showWiFiScanPage() {

    lv_obj_t *container =
        createSettingsContainer("Available Networks");

    if (container == nullptr) {
        return;
    }

    // Previous page keyboard was deleted by clearContent().
    ui.keyboard = nullptr;

    lv_obj_t *refreshButton =
        lv_button_create(container);

    lv_obj_set_width(
        refreshButton,
        LV_PCT(100)
    );

    lv_obj_set_height(
        refreshButton,
        42
    );

    lv_obj_add_style(
        refreshButton,
        &styles.primaryButton,
        0
    );

    lv_obj_t *refreshLabel =
        lv_label_create(refreshButton);

    lv_label_set_text(
        refreshLabel,
        "Scan Again"
    );

    lv_obj_center(refreshLabel);

    lv_obj_add_event_cb(
        refreshButton,
        wifiScanRefreshEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    picoWiFiScanContainer =
        lv_obj_create(container);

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
        8,
        0
    );

    lv_obj_set_style_pad_gap(
        picoWiFiScanContainer,
        10,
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
        lv_textarea_get_text(
            picoWiFiSSIDInput
        );

    const char *password =
        lv_textarea_get_text(
            picoWiFiPasswordInput
        );

    if (ssid == nullptr || strlen(ssid) == 0) {

        showNotification(
            "WiFi",
            "Enter network name",
            NOTIFICATION_WARNING
        );

        return;
    }

    if (!WiFiManagerPico::isEnabled()) {

        showNotification(
            "WiFi",
            "Enable WiFi first",
            NOTIFICATION_WARNING
        );

        return;
    }

    hideWiFiKeyboard();

    bool requestAccepted =
        WiFiManagerPico::connect(
            ssid,
            password
        );

    if (!requestAccepted) {

        showNotification(
            "WiFi",
            "Connection request failed",
            NOTIFICATION_WARNING
        );

        return;
    }

    // Save the network for future connection attempts.
    WiFiManagerPico::saveNetwork(
        ssid,
        password
    );

    if (picoWiFiStatusLabel != nullptr) {
        lv_label_set_text(
            picoWiFiStatusLabel,
            "Connecting to WiFi..."
        );
    }

    showNotification(
        "WiFi",
        "Connection requested",
        NOTIFICATION_INFO
    );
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

    // clearContent() deleted the previous keyboard.
    ui.keyboard = nullptr;


    // SSID LABEL

    lv_obj_t *ssidLabel =
        lv_label_create(container);

    lv_label_set_text(
        ssidLabel,
        "Network Name (SSID)"
    );

    lv_obj_add_style(
        ssidLabel,
        &styles.body,
        0
    );


    // SSID INPUT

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

    lv_textarea_set_max_length(
        picoWiFiSSIDInput,
        32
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


    // PASSWORD LABEL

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


    // PASSWORD INPUT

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

    lv_textarea_set_max_length(
        picoWiFiPasswordInput,
        63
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


    // CONNECT BUTTON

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


    // ON-SCREEN KEYBOARD

    ui.keyboard =
        lv_keyboard_create(container);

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
// END OF PART 6-B/4
// ============================================================
// ============================================================
// PART 6-C/4
// HOTSPOT, REPEATER & CLIENT MANAGEMENT
// ============================================================


// ------------------------------------------------------------
// INPUT OBJECTS
// ------------------------------------------------------------

static lv_obj_t *picoHotspotSSIDInput = nullptr;
static lv_obj_t *picoHotspotPasswordInput = nullptr;

static lv_obj_t *picoRepeaterSSIDInput = nullptr;
static lv_obj_t *picoRepeaterPasswordInput = nullptr;
static lv_obj_t *picoRepeaterHotspotSSIDInput = nullptr;
static lv_obj_t *picoRepeaterHotspotPasswordInput = nullptr;

static lv_obj_t *picoWiFiClientsContainer = nullptr;


// ------------------------------------------------------------
// CLIENT ACTION DATA
// ------------------------------------------------------------

struct WiFiClientActionData {
    uint8_t mac[6];
};

static WiFiClientActionData picoClientActionData[8];


// ------------------------------------------------------------
// COMMON INPUT CREATOR
// ------------------------------------------------------------

static lv_obj_t *createWiFiTextInput(
    lv_obj_t *parent,
    const char *placeholder,
    uint32_t maxLength,
    bool passwordMode
) {
    lv_obj_t *input = lv_textarea_create(parent);

    lv_obj_set_width(input, LV_PCT(100));

    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, maxLength);
    lv_textarea_set_placeholder_text(input, placeholder);
    lv_textarea_set_password_mode(input, passwordMode);

    lv_obj_add_event_cb(
        input,
        wifiInputFocusEvent,
        LV_EVENT_FOCUSED,
        nullptr
    );

    return input;
}


// ------------------------------------------------------------
// COMMON KEYBOARD CREATOR
// ------------------------------------------------------------

static void createWiFiKeyboard(lv_obj_t *parent) {

    ui.keyboard = lv_keyboard_create(parent);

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
// HOTSPOT
// ============================================================

static void wifiHotspotStartEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (!picoHotspotSSIDInput ||
        !picoHotspotPasswordInput) {
        return;
    }

    const char *ssid =
        lv_textarea_get_text(picoHotspotSSIDInput);

    const char *password =
        lv_textarea_get_text(picoHotspotPasswordInput);

    if (!ssid || strlen(ssid) == 0) {
        showNotification(
            "Hotspot",
            "Enter hotspot name",
            NOTIFICATION_WARNING
        );
        return;
    }

    if (password &&
        strlen(password) > 0 &&
        strlen(password) < 8) {

        showNotification(
            "Hotspot",
            "Password needs 8 characters",
            NOTIFICATION_WARNING
        );
        return;
    }

    hideWiFiKeyboard();

    if (!WiFiManagerPico::startHotspot(ssid, password)) {
        showNotification(
            "Hotspot",
            "Could not start hotspot",
            NOTIFICATION_WARNING
        );
        return;
    }

    showNotification(
        "Hotspot",
        "Hotspot started",
        NOTIFICATION_INFO
    );

    showWiFiHotspotPage();
}


static void wifiHotspotStopEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    WiFiManagerPico::stopHotspot();

    showNotification(
        "Hotspot",
        "Hotspot stopped",
        NOTIFICATION_INFO
    );

    showWiFiHotspotPage();
}


void showWiFiHotspotPage() {

    lv_obj_t *container =
        createSettingsContainer("PICO Hotspot");

    if (!container) return;

    ui.keyboard = nullptr;

    if (WiFiManagerPico::isHotspotActive()) {

        String statusText =
            "Status: Active\nSSID: " +
            WiFiManagerPico::getHotspotSSID() +
            "\nIP Address: " +
            WiFiManagerPico::getHotspotIP() +
            "\nConnected Devices: " +
            String(WiFiManagerPico::getHotspotClientCount());

        lv_obj_t *statusLabel =
            lv_label_create(container);

        lv_label_set_text(
            statusLabel,
            statusText.c_str()
        );

        lv_obj_set_width(statusLabel, LV_PCT(100));

        lv_label_set_long_mode(
            statusLabel,
            LV_LABEL_LONG_WRAP
        );

        lv_obj_add_style(
            statusLabel,
            &styles.body,
            0
        );

        lv_obj_t *stopButton =
            lv_button_create(container);

        lv_obj_set_width(stopButton, LV_PCT(100));
        lv_obj_set_height(stopButton, 44);

        lv_obj_add_style(
            stopButton,
            &styles.secondaryButton,
            0
        );

        lv_obj_t *label =
            lv_label_create(stopButton);

        lv_label_set_text(label, "Stop Hotspot");
        lv_obj_center(label);

        lv_obj_add_event_cb(
            stopButton,
            wifiHotspotStopEvent,
            LV_EVENT_CLICKED,
            nullptr
        );

        return;
    }

    lv_obj_t *ssidLabel =
        lv_label_create(container);

    lv_label_set_text(ssidLabel, "Hotspot Name");

    picoHotspotSSIDInput =
        createWiFiTextInput(
            container,
            "Enter hotspot name",
            32,
            false
        );

    lv_obj_t *passwordLabel =
        lv_label_create(container);

    lv_label_set_text(
        passwordLabel,
        "Hotspot Password (optional)"
    );

    picoHotspotPasswordInput =
        createWiFiTextInput(
            container,
            "Leave blank for open hotspot",
            63,
            true
        );

    lv_obj_t *startButton =
        lv_button_create(container);

    lv_obj_set_width(startButton, LV_PCT(100));
    lv_obj_set_height(startButton, 44);

    lv_obj_add_style(
        startButton,
        &styles.primaryButton,
        0
    );

    lv_obj_t *label =
        lv_label_create(startButton);

    lv_label_set_text(label, "Start Hotspot");
    lv_obj_center(label);

    lv_obj_add_event_cb(
        startButton,
        wifiHotspotStartEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    createWiFiKeyboard(container);
}


// ============================================================
// WIFI REPEATER
// ============================================================

static void wifiRepeaterStartEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (!picoRepeaterSSIDInput ||
        !picoRepeaterPasswordInput ||
        !picoRepeaterHotspotSSIDInput ||
        !picoRepeaterHotspotPasswordInput) {
        return;
    }

    const char *upstreamSSID =
        lv_textarea_get_text(picoRepeaterSSIDInput);

    const char *upstreamPassword =
        lv_textarea_get_text(picoRepeaterPasswordInput);

    const char *hotspotSSID =
        lv_textarea_get_text(picoRepeaterHotspotSSIDInput);

    const char *hotspotPassword =
        lv_textarea_get_text(picoRepeaterHotspotPasswordInput);

    if (!upstreamSSID || strlen(upstreamSSID) == 0 ||
        !hotspotSSID || strlen(hotspotSSID) == 0) {

        showNotification(
            "Repeater",
            "Enter both network names",
            NOTIFICATION_WARNING
        );
        return;
    }

    if (!hotspotPassword ||
        strlen(hotspotPassword) < 8) {

        showNotification(
            "Repeater",
            "New password needs 8 characters",
            NOTIFICATION_WARNING
        );
        return;
    }

    hideWiFiKeyboard();

    if (!WiFiManagerPico::startRepeater(
            upstreamSSID,
            upstreamPassword,
            hotspotSSID,
            hotspotPassword
        )) {

        showNotification(
            "Repeater",
            "Could not start repeater",
            NOTIFICATION_WARNING
        );
        return;
    }

    showNotification(
        "Repeater",
        "Repeater connection started",
        NOTIFICATION_INFO
    );

    showWiFiRepeaterPage();
}


static void wifiRepeaterStopEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    WiFiManagerPico::stopRepeater();

    showNotification(
        "Repeater",
        "Repeater stopped",
        NOTIFICATION_INFO
    );

    showWiFiRepeaterPage();
}


void showWiFiRepeaterPage() {

    lv_obj_t *container =
        createSettingsContainer("WiFi Repeater");

    if (!container) return;

    ui.keyboard = nullptr;

    if (WiFiManagerPico::isRepeaterEnabled()) {

        String statusText =
            WiFiManagerPico::isRepeaterConnected()
            ? "Upstream WiFi: Connected"
            : "Upstream WiFi: Connecting...";

        statusText += "\nInternet Sharing: ";

        statusText +=
            WiFiManagerPico::isInternetSharingActive()
            ? "Active"
            : "Waiting";

        lv_obj_t *statusLabel =
            lv_label_create(container);

        lv_label_set_text(
            statusLabel,
            statusText.c_str()
        );

        lv_obj_set_width(statusLabel, LV_PCT(100));

        lv_label_set_long_mode(
            statusLabel,
            LV_LABEL_LONG_WRAP
        );

        lv_obj_add_style(
            statusLabel,
            &styles.body,
            0
        );

        lv_obj_t *stopButton =
            lv_button_create(container);

        lv_obj_set_width(stopButton, LV_PCT(100));
        lv_obj_set_height(stopButton, 44);

        lv_obj_add_style(
            stopButton,
            &styles.secondaryButton,
            0
        );

        lv_obj_t *label =
            lv_label_create(stopButton);

        lv_label_set_text(label, "Stop Repeater");
        lv_obj_center(label);

        lv_obj_add_event_cb(
            stopButton,
            wifiRepeaterStopEvent,
            LV_EVENT_CLICKED,
            nullptr
        );

        return;
    }

    lv_obj_t *label1 =
        lv_label_create(container);

    lv_label_set_text(label1, "Existing WiFi Name");

    picoRepeaterSSIDInput =
        createWiFiTextInput(
            container,
            "Existing WiFi SSID",
            32,
            false
        );

    lv_obj_t *label2 =
        lv_label_create(container);

    lv_label_set_text(label2, "Existing WiFi Password");

    picoRepeaterPasswordInput =
        createWiFiTextInput(
            container,
            "Existing WiFi password",
            63,
            true
        );

    lv_obj_t *label3 =
        lv_label_create(container);

    lv_label_set_text(
        label3,
        "PICO Repeater WiFi Name"
    );

    picoRepeaterHotspotSSIDInput =
        createWiFiTextInput(
            container,
            "New WiFi name",
            32,
            false
        );

    lv_obj_t *label4 =
        lv_label_create(container);

    lv_label_set_text(
        label4,
        "PICO Repeater Password"
    );

    picoRepeaterHotspotPasswordInput =
        createWiFiTextInput(
            container,
            "New password (minimum 8)",
            63,
            true
        );

    lv_obj_t *startButton =
        lv_button_create(container);

    lv_obj_set_width(startButton, LV_PCT(100));
    lv_obj_set_height(startButton, 44);

    lv_obj_add_style(
        startButton,
        &styles.primaryButton,
        0
    );

    lv_obj_t *label =
        lv_label_create(startButton);

    lv_label_set_text(label, "Start Repeater");
    lv_obj_center(label);

    lv_obj_add_event_cb(
        startButton,
        wifiRepeaterStartEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    createWiFiKeyboard(container);
}


// ============================================================
// CONNECTED DEVICE ACTIONS
// ============================================================


// Disconnect one connected device.
static void wifiClientDisconnectEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    WiFiClientActionData *data =
        static_cast<WiFiClientActionData *>(
            lv_event_get_user_data(event)
        );

    if (!data) return;

    if (!WiFiManagerPico::disconnectClient(data->mac)) {

        showNotification(
            "Device",
            "Disconnect failed",
            NOTIFICATION_WARNING
        );

        return;
    }

    showNotification(
        "Device",
        "Device disconnected",
        NOTIFICATION_INFO
    );

    showWiFiClientsPage();
}


// Block one device.
static void wifiClientBlockEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    WiFiClientActionData *data =
        static_cast<WiFiClientActionData *>(
            lv_event_get_user_data(event)
        );

    if (!data) return;

    if (!WiFiManagerPico::blockClient(data->mac)) {

        showNotification(
            "Device",
            "Could not block device",
            NOTIFICATION_WARNING
        );

        return;
    }

    showNotification(
        "Device",
        "Device blocked",
        NOTIFICATION_INFO
    );

    showWiFiClientsPage();
}


// Unblock one device.
static void wifiClientUnblockEvent(lv_event_t *event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    WiFiClientActionData *data =
        static_cast<WiFiClientActionData *>(
            lv_event_get_user_data(event)
        );

    if (!data) return;

    if (!WiFiManagerPico::unblockClient(data->mac)) {

        showNotification(
            "Device",
            "Could not unblock device",
            NOTIFICATION_WARNING
        );

        return;
    }

    showNotification(
        "Device",
        "Device unblocked",
        NOTIFICATION_INFO
    );

    showWiFiClientsPage();
}


// ------------------------------------------------------------
// CLIENT ACTION BUTTON CREATOR
// ------------------------------------------------------------

static lv_obj_t *createWiFiClientActionButton(
    lv_obj_t *parent,
    const char *buttonText,
    lv_event_cb_t callback,
    WiFiClientActionData *data,
    bool primary
) {
    lv_obj_t *button =
        lv_button_create(parent);

    lv_obj_set_height(button, 38);

    lv_obj_add_style(
        button,
        primary
            ? &styles.primaryButton
            : &styles.secondaryButton,
        0
    );

    lv_obj_t *label =
        lv_label_create(button);

    lv_label_set_text(
        label,
        buttonText
    );

    lv_obj_center(label);

    lv_obj_add_event_cb(
        button,
        callback,
        LV_EVENT_CLICKED,
        data
    );

    return button;
}


// ------------------------------------------------------------
// CONNECTED DEVICES PAGE
// ------------------------------------------------------------

void showWiFiClientsPage() {

    lv_obj_t *container =
        createSettingsContainer("Connected Devices");

    if (!container) return;

    ui.keyboard = nullptr;

    picoWiFiClientsContainer =
        lv_obj_create(container);

    lv_obj_set_width(
        picoWiFiClientsContainer,
        LV_PCT(100)
    );

    lv_obj_set_height(
        picoWiFiClientsContainer,
        LV_SIZE_CONTENT
    );

    lv_obj_set_flex_flow(
        picoWiFiClientsContainer,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_all(
        picoWiFiClientsContainer,
        8,
        0
    );

    lv_obj_set_style_pad_gap(
        picoWiFiClientsContainer,
        10,
        0
    );

    lv_obj_set_style_bg_opa(
        picoWiFiClientsContainer,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_set_style_border_width(
        picoWiFiClientsContainer,
        0,
        0
    );

    int clientCount =
        WiFiManagerPico::getClientCount();

    if (clientCount <= 0) {

        lv_obj_t *emptyLabel =
            lv_label_create(
                picoWiFiClientsContainer
            );

        lv_label_set_text(
            emptyLabel,
            "No connected devices"
        );

        lv_obj_add_style(
            emptyLabel,
            &styles.body,
            0
        );

        return;
    }

    if (clientCount > 8) {
        clientCount = 8;
    }

    for (int i = 0; i < clientCount; i++) {

        WiFiManagerPico::ClientInfo client;

        if (!WiFiManagerPico::getClientInfo(
                i,
                client
            )) {
            continue;
        }

        memcpy(
            picoClientActionData[i].mac,
            client.mac,
            6
        );

        char macText[18];

        snprintf(
            macText,
            sizeof(macText),
            "%02X:%02X:%02X:%02X:%02X:%02X",
            client.mac[0],
            client.mac[1],
            client.mac[2],
            client.mac[3],
            client.mac[4],
            client.mac[5]
        );

        char deviceText[64];

        snprintf(
            deviceText,
            sizeof(deviceText),
            "Device %d\nMAC: %s\nSignal: %d dBm",
            i + 1,
            macText,
            client.rssi
        );

        lv_obj_t *deviceBox =
            lv_obj_create(
                picoWiFiClientsContainer
            );

        lv_obj_set_width(
            deviceBox,
            LV_PCT(100)
        );

        lv_obj_set_height(
            deviceBox,
            LV_SIZE_CONTENT
        );

        lv_obj_set_flex_flow(
            deviceBox,
            LV_FLEX_FLOW_COLUMN
        );

        lv_obj_set_style_pad_all(
            deviceBox,
            8,
            0
        );

        lv_obj_set_style_pad_gap(
            deviceBox,
            6,
            0
        );

        lv_obj_t *deviceLabel =
            lv_label_create(deviceBox);

        lv_label_set_text(
            deviceLabel,
            deviceText
        );

        lv_obj_set_width(
            deviceLabel,
            LV_PCT(100)
        );

        lv_label_set_long_mode(
            deviceLabel,
            LV_LABEL_LONG_WRAP
        );

        lv_obj_add_style(
            deviceLabel,
            &styles.body,
            0
        );


        // DISCONNECT BUTTON

        createWiFiClientActionButton(
            deviceBox,
            "Disconnect",
            wifiClientDisconnectEvent,
            &picoClientActionData[i],
            false
        );


        // BLOCK BUTTON

        createWiFiClientActionButton(
            deviceBox,
            "Block Device",
            wifiClientBlockEvent,
            &picoClientActionData[i],
            true
        );
    }
}


// ============================================================
// END OF PART 6-C/4
// ============================================================
// ============================================================
// PART 6-D/4
// PAGE ROUTER - WIFI INTEGRATION
// ============================================================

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

        // ----------------------------------------------------
        // WIFI PAGES
        // ----------------------------------------------------

        case UIPage::WIFI:
            showWiFiPage();
            break;

        case UIPage::WIFI_SCAN:
            showWiFiScanPage();
            break;

        case UIPage::WIFI_CONNECT:
            showWiFiConnectPage();
            break;

        case UIPage::WIFI_HOTSPOT:
            showWiFiHotspotPage();
            break;

        case UIPage::WIFI_REPEATER:
            showWiFiRepeaterPage();
            break;

        case UIPage::WIFI_CLIENTS:
            showWiFiClientsPage();
            break;

        // ----------------------------------------------------
        // FILE MANAGER
        // ----------------------------------------------------

        case UIPage::FILE_MANAGER:
            showFileManagerPage();
            break;

        case UIPage::STORAGE_INFO:
            showStoragePage();
            break;

        // ----------------------------------------------------
        // INTERNET & MEDIA
        // ----------------------------------------------------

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

        // ----------------------------------------------------
        // OWNER APPLICATIONS
        // ----------------------------------------------------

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

        // ----------------------------------------------------
        // AI
        // ----------------------------------------------------

        case UIPage::AI_ASSISTANT:
            showAIAssistantPage();
            break;

        case UIPage::VOICE_CONTROL:
            showVoiceControlPage();
            break;

        // ----------------------------------------------------
        // DEFAULT
        // ----------------------------------------------------

        default:
            systemState.currentPage = UIPage::HOME;
            createHomeScreen();
            break;
    }

    updatePageHeader();
}


// ============================================================
// NAVIGATION INTEGRATION
// ============================================================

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
