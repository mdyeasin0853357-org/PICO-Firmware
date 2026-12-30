// ============================================================
// YEASIN AI POCKET - PICO
// Main UI and Application System
// PART 01 / 18
// Core Architecture, State and Data Structures
// ============================================================

#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <FS.h>
#include <lvgl.h>
#include <time.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#include "pico_ui.h"
#include "board_config.h"
#include "JC3248W535_Touch.h"
#include "wifi_manager.h"
#include "storage_manager.h"

// ============================================================
// PICO INTERNAL NAMESPACE
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// SYSTEM CONSTANTS
// ------------------------------------------------------------

static constexpr uint16_t SCREEN_WIDTH  = 320;
static constexpr uint16_t SCREEN_HEIGHT = 480;

static constexpr uint8_t MAX_WIFI_NETWORKS = 16;
static constexpr uint8_t MAX_WIFI_CLIENTS  = 10;
static constexpr uint8_t MAX_AI_MESSAGES   = 20;

static constexpr uint16_t MAX_CHAT_LENGTH  = 2048;
static constexpr uint16_t MAX_TEXT_LENGTH  = 512;
static constexpr uint16_t MAX_PATH_LENGTH  = 160;

static constexpr uint32_t UI_UPDATE_INTERVAL = 20;
static constexpr uint32_t STATUS_UPDATE_INTERVAL = 1000;

// ------------------------------------------------------------
// APPLICATION IDENTIFIERS
// ------------------------------------------------------------

enum class AppID : uint8_t {
    NONE,
    AI_ASSISTANT,
    GOOGLE_SEARCH,
    BROWSER,
    YOUTUBE,
    MY_FILES,
    GALLERY,
    VIDEO_PLAYER,
    MUSIC_PLAYER,
    GAMES,
    MODELS,
    STUDY,
    NOTES,
    CALCULATOR,
    CALENDAR,
    CLOCK,
    WEATHER,
    BLUETOOTH,
    PHONE_LINK,
    SETTINGS
};

// ------------------------------------------------------------
// AI SYSTEM
// ------------------------------------------------------------

enum class AIProvider : uint8_t {
    AUTO_SELECT,
    GEMINI,
    CODING_AI
};

enum class AITaskType : uint8_t {
    GENERAL_QUESTION,
    EDUCATION,
    CODING,
    DEBUGGING,
    PROJECT_BUILDING,
    WEB_RESEARCH,
    FILE_OPERATION,
    CREATIVE_TASK,
    COMPLEX_REASONING
};

enum class AIRequestStatus : uint8_t {
    IDLE,
    PREPARING,
    WAITING_FOR_NETWORK,
    SENDING,
    RECEIVING,
    PROCESSING,
    COMPLETED,
    FAILED,
    RATE_LIMITED
};

struct AIConfig {
    AIProvider preferredProvider = AIProvider::AUTO_SELECT;

    bool autoSelectModel = true;
    bool allowDualAI = true;
    bool preferFreeModels = true;
    bool allowPaidAPI = false;

    bool voiceResponseEnabled = true;
    bool saveConversationHistory = true;

    uint32_t requestTimeoutMs = 45000;
};

struct AIMessage {
    char role[16];
    char content[MAX_CHAT_LENGTH];
    uint32_t timestamp;
};

struct AIState {
    AIRequestStatus status = AIRequestStatus::IDLE;

    AIProvider primaryProvider = AIProvider::GEMINI;
    AIProvider secondaryProvider = AIProvider::CODING_AI;

    AITaskType currentTask = AITaskType::GENERAL_QUESTION;

    bool connected = false;
    bool primaryBusy = false;
    bool secondaryBusy = false;
    bool collaborationActive = false;

    bool responseReady = false;
    bool errorOccurred = false;

    char currentPrompt[MAX_CHAT_LENGTH] = {0};
    char currentResponse[MAX_CHAT_LENGTH] = {0};
    char errorMessage[160] = {0};

    uint8_t messageCount = 0;
};

// ------------------------------------------------------------
// VOICE SYSTEM
// ------------------------------------------------------------

enum class VoiceStatus : uint8_t {
    DISABLED,
    IDLE,
    LISTENING,
    PROCESSING,
    SPEAKING,
    ERROR
};

struct VoiceState {
    VoiceStatus status = VoiceStatus::IDLE;

    bool microphoneAvailable = false;
    bool speakerAvailable = false;

    bool voiceInputEnabled = true;
    bool voiceOutputEnabled = true;

    uint8_t volume = 70;

    char recognizedText[MAX_TEXT_LENGTH] = {0};
};

// ------------------------------------------------------------
// KEYBOARD SYSTEM
// ------------------------------------------------------------

enum class KeyboardTarget : uint8_t {
    NONE,
    AI_CHAT,
    WIFI_PASSWORD,
    WIFI_SSID,
    HOTSPOT_NAME,
    HOTSPOT_PASSWORD,
    FILE_NAME,
    FOLDER_NAME,
    SEARCH_QUERY,
    NOTE_TEXT
};

struct KeyboardState {
    bool visible = false;
    bool passwordMode = false;

    KeyboardTarget target = KeyboardTarget::NONE;

    char text[MAX_TEXT_LENGTH] = {0};
    char originalText[MAX_TEXT_LENGTH] = {0};
};

// ------------------------------------------------------------
// NETWORK SYSTEM
// ------------------------------------------------------------

enum class NetworkMode : uint8_t {
    NORMAL,
    HOTSPOT,
    INTERNET_SHARING,
    REPEATER
};

struct NetworkState {
    NetworkMode mode = NetworkMode::NORMAL;

    bool wifiEnabled = true;
    bool connected = false;
    bool hotspotActive = false;
    bool repeaterActive = false;
    bool internetSharingActive = false;

    int8_t signalStrength = 0;

    uint8_t networkCount = 0;
    uint8_t connectedClientCount = 0;

    char connectedSSID[64] = {0};
    char localIP[24] = {0};
    char hotspotIP[24] = {0};

    char hotspotSSID[64] = "PICO-Hotspot";
    char hotspotPassword[64] = "PICO12345";
};

// ------------------------------------------------------------
// FILE MANAGER SYSTEM
// ------------------------------------------------------------

enum class FileOperation : uint8_t {
    NONE,
    CREATE_FILE,
    CREATE_FOLDER,
    RENAME,
    COPY,
    MOVE,
    DELETE,
    OPEN
};

struct FileManagerState {
    bool initialized = false;
    bool loading = false;

    char currentPath[MAX_PATH_LENGTH] = "/PICO";
    char selectedPath[MAX_PATH_LENGTH] = {0};

    FileOperation currentOperation = FileOperation::NONE;

    uint16_t entryCount = 0;
    uint16_t selectedIndex = 0;

    bool operationPending = false;
    bool permissionRequired = false;
};

// ------------------------------------------------------------
// SECURITY AND PERMISSION SYSTEM
// ------------------------------------------------------------

enum class PermissionType : uint8_t {
    NONE,
    FILE_DELETE,
    FILE_RENAME,
    FILE_OVERWRITE,
    SYSTEM_CHANGE,
    NETWORK_CHANGE,
    AI_CODE_APPLY,
    AI_FILE_MODIFY,
    PRIVACY_CHANGE
};

struct SecurityState {
    bool ownerMode = true;
    bool ownerRecognized = false;

    bool permissionDialogVisible = false;

    PermissionType pendingPermission = PermissionType::NONE;

    bool requirePermissionForDelete = true;
    bool requirePermissionForOverwrite = true;
    bool requirePermissionForSystemChange = true;
    bool requirePermissionForAIChanges = true;
};

// ------------------------------------------------------------
// DEVICE SETTINGS
// ------------------------------------------------------------

struct DeviceSettings {
    uint8_t brightness = 80;
    uint8_t volume = 70;

    bool soundEnabled = true;
    bool animationsEnabled = true;
    bool darkTheme = true;

    bool autoConnectSavedWiFi = true;
    bool notificationsEnabled = true;

    bool showClock = true;
    bool showWeather = true;
};

// ------------------------------------------------------------
// STORAGE SYSTEM
// ------------------------------------------------------------

struct StorageState {
    bool available = false;

    uint64_t totalBytes = 0;
    uint64_t usedBytes = 0;
    uint64_t freeBytes = 0;

    bool historyEnabled = true;
    bool backupAvailable = false;
};

// ------------------------------------------------------------
// MAIN UI STATE
// ------------------------------------------------------------

struct UIState {
    PicoUI::Mode mode = PicoUI::Mode::OWNER;
    PicoUI::Page currentPage = PicoUI::Page::HOME;

    AppID currentApp = AppID::NONE;

    bool initialized = false;
    bool screenReady = false;

    bool coreVisible = true;
    bool navigationVisible = true;

    bool statusBarVisible = true;
    bool loadingVisible = false;

    bool dialogOpen = false;

    uint32_t lastUIUpdate = 0;
    uint32_t lastStatusUpdate = 0;

    uint32_t screenTouchTime = 0;
};

// ------------------------------------------------------------
// GLOBAL INTERNAL STATES
// ------------------------------------------------------------

static UIState uiState;

static AIConfig aiConfig;
static AIState aiState;

static VoiceState voiceState;
static KeyboardState keyboardState;

static NetworkState networkState;
static FileManagerState fileState;

static SecurityState securityState;
static DeviceSettings settings;
static StorageState storageState;

// ------------------------------------------------------------
// HARDWARE OBJECTS
// ------------------------------------------------------------

static JC3248W535_Touch touchController;

static TouchPoint currentTouch;

static bool touchAvailable = false;
static bool displayAvailable = false;

static uint32_t lastTouchRead = 0;

// ------------------------------------------------------------
// LVGL OBJECT REFERENCES
// ------------------------------------------------------------

static lv_obj_t* screenRoot = nullptr;

static lv_obj_t* backgroundObject = nullptr;
static lv_obj_t* statusBar = nullptr;

static lv_obj_t* picoCore = nullptr;
static lv_obj_t* clockLabel = nullptr;
static lv_obj_t* weatherLabel = nullptr;

static lv_obj_t* greetingLabel = nullptr;

static lv_obj_t* mainContent = nullptr;
static lv_obj_t* navigationBar = nullptr;

static lv_obj_t* popupLayer = nullptr;
static lv_obj_t* notificationLayer = nullptr;

static lv_obj_t* keyboardObject = nullptr;
static lv_obj_t* activeTextArea = nullptr;

static lv_obj_t* aiChatContainer = nullptr;
static lv_obj_t* aiInputArea = nullptr;
static lv_obj_t* aiResponseArea = nullptr;

static lv_obj_t* wifiListContainer = nullptr;
static lv_obj_t* fileListContainer = nullptr;

// ------------------------------------------------------------
// APPLICATION RUNTIME FLAGS
// ------------------------------------------------------------

static bool appRunning = false;
static bool updateRequested = false;

static bool aiRequestPending = false;
static bool voiceProcessingPending = false;

static bool wifiScanPending = false;
static bool fileRefreshPending = false;

static bool permissionRequestPending = false;

// ------------------------------------------------------------
// INTERNAL FUNCTION DECLARATIONS
// Implementations are provided in later parts.
// ------------------------------------------------------------

static void initializeApplicationState();

static void initializeDisplay();
static void initializeTouch();

static void createMainInterface();
static void updateMainInterface();

static void updateSystemStatus();
static void updateClockDisplay();

static void processTouchInput();
static void processApplicationEvents();

static void showNotification(const char* message);
static void showError(const char* message);

static void requestPermission(PermissionType permission);
static void processPermissionResult(bool approved);

static void openApplication(AppID app);
static void closeApplication();

static void saveApplicationState();
static void restoreApplicationState();

} // namespace PicoInternal

// ============================================================
// END OF PART 01 / 18
// ============================================================

// ============================================================
// PICO UI - PART 02/18
// SECTION 1/2 : THEME AND BASIC UI COMPONENTS
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// 1. COLOR PALETTE
// ------------------------------------------------------------

static constexpr lv_color_t COLOR_BACKGROUND =
    lv_color_hex(0x101419);

static constexpr lv_color_t COLOR_SURFACE =
    lv_color_hex(0x1B222A);

static constexpr lv_color_t COLOR_PANEL =
    lv_color_hex(0x202A34);

static constexpr lv_color_t COLOR_PRIMARY =
    lv_color_hex(0x78A9C8);

static constexpr lv_color_t COLOR_ACCENT =
    lv_color_hex(0xA4C8D8);

static constexpr lv_color_t COLOR_TEXT =
    lv_color_hex(0xF0F3F5);

static constexpr lv_color_t COLOR_MUTED =
    lv_color_hex(0x8997A3);

static constexpr lv_color_t COLOR_SUCCESS =
    lv_color_hex(0x65B891);

static constexpr lv_color_t COLOR_WARNING =
    lv_color_hex(0xE5B66A);

static constexpr lv_color_t COLOR_ERROR =
    lv_color_hex(0xD97878);


// ------------------------------------------------------------
// 2. LVGL STYLE OBJECTS
// ------------------------------------------------------------

static lv_style_t styleScreen;
static lv_style_t stylePanel;
static lv_style_t styleCard;
static lv_style_t styleButton;
static lv_style_t styleButtonPressed;
static lv_style_t styleLabel;
static lv_style_t styleMutedLabel;
static lv_style_t styleTitle;
static lv_style_t styleTextArea;
static lv_style_t styleNavigation;
static lv_style_t styleCore;

static bool themeInitialized = false;


// ------------------------------------------------------------
// 3. INITIALIZE PICO THEME
// ------------------------------------------------------------

static void initializeTheme() {

    if (themeInitialized) {
        return;
    }

    // Screen
    lv_style_init(&styleScreen);
    lv_style_set_bg_color(
        &styleScreen, COLOR_BACKGROUND);
    lv_style_set_bg_opa(
        &styleScreen, LV_OPA_COVER);
    lv_style_set_border_width(
        &styleScreen, 0);
    lv_style_set_pad_all(
        &styleScreen, 0);

    // Panel
    lv_style_init(&stylePanel);
    lv_style_set_bg_color(
        &stylePanel, COLOR_PANEL);
    lv_style_set_bg_opa(
        &stylePanel, LV_OPA_80);
    lv_style_set_radius(
        &stylePanel, 14);
    lv_style_set_border_width(
        &stylePanel, 1);
    lv_style_set_border_color(
        &stylePanel, lv_color_hex(0x34414C));
    lv_style_set_pad_all(
        &stylePanel, 8);

    // Card
    lv_style_init(&styleCard);
    lv_style_set_bg_color(
        &styleCard, COLOR_SURFACE);
    lv_style_set_bg_opa(
        &styleCard, LV_OPA_90);
    lv_style_set_radius(
        &styleCard, 12);
    lv_style_set_border_width(
        &styleCard, 1);
    lv_style_set_border_color(
        &styleCard, lv_color_hex(0x303B45));
    lv_style_set_pad_all(
        &styleCard, 8);

    // Button
    lv_style_init(&styleButton);
    lv_style_set_bg_color(
        &styleButton, COLOR_PANEL);
    lv_style_set_bg_opa(
        &styleButton, LV_OPA_COVER);
    lv_style_set_text_color(
        &styleButton, COLOR_TEXT);
    lv_style_set_radius(
        &styleButton, 10);
    lv_style_set_border_width(
        &styleButton, 1);
    lv_style_set_border_color(
        &styleButton, COLOR_PRIMARY);
    lv_style_set_pad_all(
        &styleButton, 8);

    // Button pressed
    lv_style_init(&styleButtonPressed);
    lv_style_set_bg_color(
        &styleButtonPressed, COLOR_PRIMARY);
    lv_style_set_bg_opa(
        &styleButtonPressed, LV_OPA_COVER);
    lv_style_set_text_color(
        &styleButtonPressed, COLOR_BACKGROUND);
    lv_style_set_radius(
        &styleButtonPressed, 10);

    // Normal label
    lv_style_init(&styleLabel);
    lv_style_set_text_color(
        &styleLabel, COLOR_TEXT);

    // Muted label
    lv_style_init(&styleMutedLabel);
    lv_style_set_text_color(
        &styleMutedLabel, COLOR_MUTED);

    // Title
    lv_style_init(&styleTitle);
    lv_style_set_text_color(
        &styleTitle, COLOR_TEXT);
    lv_style_set_text_letter_space(
        &styleTitle, 1);

    // Text area
    lv_style_init(&styleTextArea);
    lv_style_set_bg_color(
        &styleTextArea, COLOR_SURFACE);
    lv_style_set_bg_opa(
        &styleTextArea, LV_OPA_COVER);
    lv_style_set_text_color(
        &styleTextArea, COLOR_TEXT);
    lv_style_set_border_color(
        &styleTextArea, COLOR_PRIMARY);
    lv_style_set_border_width(
        &styleTextArea, 1);
    lv_style_set_radius(
        &styleTextArea, 10);
    lv_style_set_pad_all(
        &styleTextArea, 8);

    // Navigation
    lv_style_init(&styleNavigation);
    lv_style_set_bg_color(
        &styleNavigation, COLOR_SURFACE);
    lv_style_set_bg_opa(
        &styleNavigation, LV_OPA_90);
    lv_style_set_radius(
        &styleNavigation, 12);
    lv_style_set_pad_all(
        &styleNavigation, 5);

    // PICO Core
    lv_style_init(&styleCore);
    lv_style_set_bg_color(
        &styleCore, COLOR_PRIMARY);
    lv_style_set_bg_opa(
        &styleCore, LV_OPA_30);
    lv_style_set_border_color(
        &styleCore, COLOR_ACCENT);
    lv_style_set_border_width(
        &styleCore, 2);
    lv_style_set_radius(
        &styleCore, LV_RADIUS_CIRCLE);

    themeInitialized = true;
}


// ------------------------------------------------------------
// 4. CREATE PANEL
// ------------------------------------------------------------

static lv_obj_t* createPicoPanel(
    lv_obj_t* parent,
    int x,
    int y,
    int width,
    int height
) {

    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t* panel = lv_obj_create(parent);

    if (panel == nullptr) {
        return nullptr;
    }

    lv_obj_add_style(
        panel, &stylePanel, 0);

    lv_obj_set_pos(panel, x, y);
    lv_obj_set_size(panel, width, height);

    lv_obj_clear_flag(
        panel, LV_OBJ_FLAG_SCROLLABLE);

    return panel;
}


// ------------------------------------------------------------
// 5. CREATE CARD
// ------------------------------------------------------------

static lv_obj_t* createPicoCard(
    lv_obj_t* parent,
    int x,
    int y,
    int width,
    int height
) {

    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t* card = lv_obj_create(parent);

    if (card == nullptr) {
        return nullptr;
    }

    lv_obj_add_style(
        card, &styleCard, 0);

    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, width, height);

    lv_obj_clear_flag(
        card, LV_OBJ_FLAG_SCROLLABLE);

    return card;
}


// ------------------------------------------------------------
// 6. CREATE LABEL
// ------------------------------------------------------------

static lv_obj_t* createPicoLabel(
    lv_obj_t* parent,
    const char* text,
    int x,
    int y,
    int width,
    bool muted = false
) {

    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t* label = lv_label_create(parent);

    if (label == nullptr) {
        return nullptr;
    }

    lv_label_set_text(
        label,
        text != nullptr ? text : ""
    );

    lv_obj_add_style(
        label,
        muted ? &styleMutedLabel : &styleLabel,
        0
    );

    lv_obj_set_pos(label, x, y);
    lv_obj_set_width(label, width);

    lv_label_set_long_mode(
        label, LV_LABEL_LONG_WRAP);

    return label;
}


// ------------------------------------------------------------
// 7. CREATE TITLE
// ------------------------------------------------------------

static lv_obj_t* createPicoTitle(
    lv_obj_t* parent,
    const char* text,
    int x,
    int y,
    int width
) {

    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t* title = lv_label_create(parent);

    if (title == nullptr) {
        return nullptr;
    }

    lv_label_set_text(
        title,
        text != nullptr ? text : ""
    );

    lv_obj_add_style(
        title, &styleTitle, 0);

    lv_obj_set_pos(title, x, y);
    lv_obj_set_width(title, width);

    lv_label_set_long_mode(
        title, LV_LABEL_LONG_WRAP);

    return title;
}
// ============================================================
// PICO UI - PART 02/18
// SECTION 2/2 : UI COMPONENTS AND INITIALIZATION
// ============================================================


// ------------------------------------------------------------
// 8. CREATE BUTTON
// ------------------------------------------------------------

static lv_obj_t* createPicoButton(
    lv_obj_t* parent,
    const char* text,
    int x,
    int y,
    int width,
    int height
) {

    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t* button = lv_button_create(parent);

    if (button == nullptr) {
        return nullptr;
    }

    lv_obj_add_style(
        button, &styleButton, 0);

    lv_obj_add_style(
        button,
        &styleButtonPressed,
        LV_STATE_PRESSED
    );

    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, width, height);

    lv_obj_t* label = lv_label_create(button);

    if (label != nullptr) {
        lv_label_set_text(
            label,
            text != nullptr ? text : ""
        );

        lv_obj_center(label);
    }

    return button;
}


// ------------------------------------------------------------
// 9. CREATE TEXT AREA
// ------------------------------------------------------------

static lv_obj_t* createPicoTextArea(
    lv_obj_t* parent,
    const char* placeholder,
    int x,
    int y,
    int width,
    int height
) {

    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t* area = lv_textarea_create(parent);

    if (area == nullptr) {
        return nullptr;
    }

    lv_obj_add_style(
        area, &styleTextArea, 0);

    lv_obj_set_pos(area, x, y);
    lv_obj_set_size(area, width, height);

    lv_textarea_set_placeholder_text(
        area,
        placeholder != nullptr ? placeholder : ""
    );

    lv_textarea_set_one_line(area, false);

    return area;
}


// ------------------------------------------------------------
// 10. CREATE PICO CORE
// ------------------------------------------------------------

static lv_obj_t* createPicoCore(
    lv_obj_t* parent,
    int x,
    int y,
    int size
) {

    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t* core = lv_obj_create(parent);

    if (core == nullptr) {
        return nullptr;
    }

    lv_obj_add_style(
        core, &styleCore, 0);

    lv_obj_set_pos(core, x, y);
    lv_obj_set_size(core, size, size);

    lv_obj_set_style_radius(
        core,
        LV_RADIUS_CIRCLE,
        0
    );

    lv_obj_clear_flag(
        core, LV_OBJ_FLAG_SCROLLABLE);

    return core;
}


// ------------------------------------------------------------
// 11. CREATE BACKGROUND
// ------------------------------------------------------------

static void createPicoBackground() {

    if (screenRoot == nullptr) {
        return;
    }

    backgroundObject = lv_obj_create(screenRoot);

    if (backgroundObject == nullptr) {
        return;
    }

    lv_obj_remove_style_all(backgroundObject);

    lv_obj_set_size(
        backgroundObject,
        SCREEN_WIDTH,
        SCREEN_HEIGHT
    );

    lv_obj_set_pos(backgroundObject, 0, 0);

    lv_obj_set_style_bg_color(
        backgroundObject,
        COLOR_BACKGROUND,
        0
    );

    lv_obj_set_style_bg_opa(
        backgroundObject,
        LV_OPA_COVER,
        0
    );

    lv_obj_clear_flag(
        backgroundObject,
        LV_OBJ_FLAG_SCROLLABLE
    );

    lv_obj_move_background(backgroundObject);
}


// ------------------------------------------------------------
// 12. CREATE MAIN CONTENT CONTAINER
// ------------------------------------------------------------

static void createMainContentContainer() {

    if (screenRoot == nullptr) {
        return;
    }

    mainContent = lv_obj_create(screenRoot);

    if (mainContent == nullptr) {
        return;
    }

    lv_obj_remove_style_all(mainContent);

    lv_obj_set_pos(mainContent, 8, 78);

    lv_obj_set_size(
        mainContent,
        SCREEN_WIDTH - 16,
        SCREEN_HEIGHT - 140
    );

    lv_obj_set_style_bg_opa(
        mainContent,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_clear_flag(
        mainContent,
        LV_OBJ_FLAG_SCROLLABLE
    );
}


// ------------------------------------------------------------
// 13. CREATE NAVIGATION CONTAINER
// ------------------------------------------------------------

static void createNavigationContainer() {

    if (screenRoot == nullptr) {
        return;
    }

    navigationBar = lv_obj_create(screenRoot);

    if (navigationBar == nullptr) {
        return;
    }

    lv_obj_add_style(
        navigationBar,
        &styleNavigation,
        0
    );

    lv_obj_set_pos(
        navigationBar,
        8,
        SCREEN_HEIGHT - 54
    );

    lv_obj_set_size(
        navigationBar,
        SCREEN_WIDTH - 16,
        46
    );

    lv_obj_clear_flag(
        navigationBar,
        LV_OBJ_FLAG_SCROLLABLE
    );
}


// ------------------------------------------------------------
// 14. CREATE STATUS BAR
// ------------------------------------------------------------

static void createStatusBar() {

    if (screenRoot == nullptr) {
        return;
    }

    statusBar = lv_obj_create(screenRoot);

    if (statusBar == nullptr) {
        return;
    }

    lv_obj_remove_style_all(statusBar);

    lv_obj_set_pos(statusBar, 8, 4);

    lv_obj_set_size(
        statusBar,
        SCREEN_WIDTH - 16,
        60
    );

    lv_obj_set_style_bg_opa(
        statusBar,
        LV_OPA_TRANSP,
        0
    );

    // Clock
    clockLabel = createPicoLabel(
        statusBar,
        "--:--",
        4,
        8,
        75,
        false
    );

    // Weather
    weatherLabel = createPicoLabel(
        statusBar,
        "Weather",
        4,
        32,
        130,
        true
    );

    // PICO Core
    picoCore = createPicoCore(
        statusBar,
        SCREEN_WIDTH - 72,
        3,
        48
    );
}


// ------------------------------------------------------------
// 15. INITIALIZE UI COMPONENTS
// ------------------------------------------------------------

static void initializeUIComponents() {

    initializeTheme();

    if (screenRoot == nullptr) {
        Serial.println(
            "[PICO UI] ERROR: Screen root unavailable."
        );
        return;
    }

    createPicoBackground();

    createStatusBar();

    createMainContentContainer();

    createNavigationContainer();

    Serial.println(
        "[PICO UI] UI components initialized."
    );
}


// ------------------------------------------------------------
// 16. COMPONENT VISIBILITY
// ------------------------------------------------------------

static void setComponentVisibility(
    lv_obj_t* object,
    bool visible
) {

    if (object == nullptr) {
        return;
    }

    if (visible) {
        lv_obj_clear_flag(
            object,
            LV_OBJ_FLAG_HIDDEN
        );
    }
    else {
        lv_obj_add_flag(
            object,
            LV_OBJ_FLAG_HIDDEN
        );
    }
}


// ------------------------------------------------------------
// 17. UPDATE PICO CORE VISUAL
// ------------------------------------------------------------

static void updatePicoCoreVisual(bool active) {

    if (picoCore == nullptr) {
        return;
    }

    if (active) {

        lv_obj_set_style_bg_color(
            picoCore,
            COLOR_ACCENT,
            0
        );

        lv_obj_set_style_border_color(
            picoCore,
            COLOR_PRIMARY,
            0
        );

    }
    else {

        lv_obj_set_style_bg_color(
            picoCore,
            COLOR_PRIMARY,
            0
        );

        lv_obj_set_style_border_color(
            picoCore,
            COLOR_ACCENT,
            0
        );
    }
}


// ------------------------------------------------------------
// 18. CLEAR MAIN CONTENT
// ------------------------------------------------------------

static void clearMainContent() {

    if (mainContent == nullptr) {
        return;
    }

    lv_obj_clean(mainContent);
}


// ------------------------------------------------------------
// 19. SET PAGE TITLE
// ------------------------------------------------------------

static void setPageTitle(const char* title) {

    if (screenRoot == nullptr) {
        return;
    }

    static lv_obj_t* pageTitleLabel = nullptr;

    if (pageTitleLabel == nullptr) {

        pageTitleLabel = createPicoTitle(
            screenRoot,
            "",
            12,
            66,
            SCREEN_WIDTH - 24
        );
    }

    if (pageTitleLabel != nullptr) {

        lv_label_set_text(
            pageTitleLabel,
            title != nullptr ? title : ""
        );
    }
}

} // namespace PicoInternal

// ============================================================
// END OF PART 02/18
// ============================================================
// ============================================================
// PICO UI - PART 03/18
// SECTION 1/2 : DISPLAY DRIVER INTERFACE
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// 1. DISPLAY DRIVER INTERFACE
// ------------------------------------------------------------

using PicoDisplayBeginFn = bool (*)();

using PicoDisplayFlushFn =
    void (*)(const lv_area_t*, const uint8_t*);

using PicoDisplayBacklightFn =
    void (*)(uint8_t);

struct PicoDisplayPort {
    PicoDisplayBeginFn begin = nullptr;
    PicoDisplayFlushFn flush = nullptr;
    PicoDisplayBacklightFn setBacklight = nullptr;
};

static PicoDisplayPort displayPort;

static lv_display_t* picoDisplay = nullptr;
static lv_indev_t* picoTouchInput = nullptr;

static uint8_t* displayBuffer1 = nullptr;
static uint8_t* displayBuffer2 = nullptr;

static bool lvglInitialized = false;


// ------------------------------------------------------------
// 2. REGISTER DISPLAY DRIVER
// ------------------------------------------------------------

static bool registerDisplayDriver(
    PicoDisplayBeginFn beginFunction,
    PicoDisplayFlushFn flushFunction,
    PicoDisplayBacklightFn backlightFunction
) {

    if (beginFunction == nullptr ||
        flushFunction == nullptr) {

        Serial.println(
            "[PICO DISPLAY] Invalid display driver."
        );

        return false;
    }

    displayPort.begin = beginFunction;
    displayPort.flush = flushFunction;
    displayPort.setBacklight = backlightFunction;

    return true;
}


// ------------------------------------------------------------
// 3. LVGL FLUSH CALLBACK
// ------------------------------------------------------------

static void picoDisplayFlushCallback(
    lv_display_t* display,
    const lv_area_t* area,
    uint8_t* pixelMap
) {

    if (displayPort.flush != nullptr &&
        area != nullptr &&
        pixelMap != nullptr) {

        displayPort.flush(area, pixelMap);
    }

    lv_display_flush_ready(display);
}


// ------------------------------------------------------------
// 4. INITIALIZE DISPLAY
// ------------------------------------------------------------

static void initializeDisplay() {

    displayAvailable = false;

    if (!lvglInitialized) {

        lv_init();

        lvglInitialized = true;

        Serial.println(
            "[PICO DISPLAY] LVGL initialized."
        );
    }

    // Do not guess the LCD controller.
    // A real board-specific driver must be registered.

    if (displayPort.begin == nullptr ||
        displayPort.flush == nullptr) {

        Serial.println(
            "[PICO DISPLAY] Hardware driver not registered."
        );

        Serial.println(
            "[PICO DISPLAY] LCD controller configuration required."
        );

        return;
    }

    if (!displayPort.begin()) {

        Serial.println(
            "[PICO DISPLAY] Hardware initialization failed."
        );

        return;
    }

    picoDisplay = lv_display_create(
        SCREEN_WIDTH,
        SCREEN_HEIGHT
    );

    if (picoDisplay == nullptr) {

        Serial.println(
            "[PICO DISPLAY] LVGL display creation failed."
        );

        return;
    }

    lv_display_set_flush_cb(
        picoDisplay,
        picoDisplayFlushCallback
    );

    const size_t bufferPixels =
        SCREEN_WIDTH * 40;

    const size_t bufferBytes =
        bufferPixels * sizeof(lv_color_t);

    displayBuffer1 = static_cast<uint8_t*>(
        heap_caps_malloc(
            bufferBytes,
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT
        )
    );

    displayBuffer2 = static_cast<uint8_t*>(
        heap_caps_malloc(
            bufferBytes,
            MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT
        )
    );

    if (displayBuffer1 == nullptr ||
        displayBuffer2 == nullptr) {

        Serial.println(
            "[PICO DISPLAY] Draw buffer allocation failed."
        );

        if (displayBuffer1 != nullptr) {
            heap_caps_free(displayBuffer1);
            displayBuffer1 = nullptr;
        }

        if (displayBuffer2 != nullptr) {
            heap_caps_free(displayBuffer2);
            displayBuffer2 = nullptr;
        }

        return;
    }

    lv_display_set_buffers(
        picoDisplay,
        displayBuffer1,
        displayBuffer2,
        bufferBytes,
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );

    screenRoot = lv_display_get_screen_active(
        picoDisplay
    );

    if (screenRoot == nullptr) {

        Serial.println(
            "[PICO DISPLAY] Screen root unavailable."
        );

        return;
    }

    displayAvailable = true;

    if (displayPort.setBacklight != nullptr) {
        displayPort.setBacklight(
            settings.brightness
        );
    }

    Serial.println(
        "[PICO DISPLAY] Display initialized."
    );
}


// ------------------------------------------------------------
// 5. DISPLAY BACKLIGHT CONTROL
// ------------------------------------------------------------

static void setDisplayBrightness(uint8_t brightness) {

    if (brightness > 100) {
        brightness = 100;
    }

    settings.brightness = brightness;

    if (displayPort.setBacklight != nullptr) {

        displayPort.setBacklight(
            brightness
        );
    }
}


// ------------------------------------------------------------
// 6. DISPLAY STATUS
// ------------------------------------------------------------

static bool isDisplayReady() {

    return displayAvailable &&
           picoDisplay != nullptr &&
           screenRoot != nullptr;
}

} // namespace PicoInternal

// ============================================================
// END OF PART 03 - SECTION 1/2
// ============================================================
// ============================================================
// PICO UI - PART 03/18
// SECTION 2/2 : TOUCH INPUT
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// 7. TOUCH INPUT READ CALLBACK
// ------------------------------------------------------------

static void picoTouchReadCallback(
    lv_indev_t* indev,
    lv_indev_data_t* data
) {

    (void)indev;

    if (!touchAvailable) {

        data->state = LV_INDEV_STATE_RELEASED;
        data->point.x = 0;
        data->point.y = 0;

        return;
    }

    TouchPoint point;

    if (touchController.read(point) &&
        point.touched) {

        data->state = LV_INDEV_STATE_PRESSED;

        data->point.x = point.x;
        data->point.y = point.y;

        currentTouch = point;

        lastTouchRead = millis();
    }
    else {

        data->state = LV_INDEV_STATE_RELEASED;

        data->point.x = currentTouch.x;
        data->point.y = currentTouch.y;

        currentTouch.touched = false;
    }
}


// ------------------------------------------------------------
// 8. INITIALIZE TOUCH CONTROLLER
// ------------------------------------------------------------

static void initializeTouch() {

    touchAvailable = false;

    Serial.println(
        "[PICO TOUCH] Initializing touch controller..."
    );

    if (!touchController.begin()) {

        Serial.println(
            "[PICO TOUCH] Touch initialization failed."
        );

        return;
    }

    touchController.setRotation(
        0,
        SCREEN_WIDTH,
        SCREEN_HEIGHT
    );

    touchAvailable = true;

    Serial.println(
        "[PICO TOUCH] Touch controller ready."
    );
}


// ------------------------------------------------------------
// 9. INITIALIZE LVGL TOUCH INPUT
// ------------------------------------------------------------

static void initializeTouchInput() {

    if (!touchAvailable) {

        Serial.println(
            "[PICO TOUCH] Hardware unavailable."
        );

        return;
    }

    if (!isDisplayReady()) {

        Serial.println(
            "[PICO TOUCH] Waiting for display initialization."
        );

        return;
    }

    picoTouchInput = lv_indev_create();

    if (picoTouchInput == nullptr) {

        Serial.println(
            "[PICO TOUCH] LVGL input creation failed."
        );

        return;
    }

    lv_indev_set_type(
        picoTouchInput,
        LV_INDEV_TYPE_POINTER
    );

    lv_indev_set_read_cb(
        picoTouchInput,
        picoTouchReadCallback
    );

    lv_indev_set_display(
        picoTouchInput,
        picoDisplay
    );

    Serial.println(
        "[PICO TOUCH] LVGL touch input ready."
    );
}


// ------------------------------------------------------------
// 10. PROCESS TOUCH INPUT
// ------------------------------------------------------------

static void processTouchInput() {

    if (!touchAvailable) {
        return;
    }

    // LVGL handles touch events through
    // picoTouchReadCallback().
    //
    // This function remains available for
    // additional application-level touch handling.

    if (!isDisplayReady()) {
        return;
    }

    if (picoTouchInput == nullptr) {
        return;
    }
}


// ------------------------------------------------------------
// 11. UPDATE TOUCH ROTATION
// ------------------------------------------------------------

static void updateTouchRotation(
    uint8_t rotation
) {

    if (rotation > 3) {
        rotation = 0;
    }

    touchController.setRotation(
        rotation,
        SCREEN_WIDTH,
        SCREEN_HEIGHT
    );

    Serial.printf(
        "[PICO TOUCH] Rotation updated: %u\n",
        rotation
    );
}


// ------------------------------------------------------------
// 12. GET TOUCH STATUS
// ------------------------------------------------------------

static bool isTouchReady() {

    return touchAvailable &&
           picoTouchInput != nullptr;
}


// ------------------------------------------------------------
// 13. DISPLAY AND TOUCH DIAGNOSTICS
// ------------------------------------------------------------

static void printDisplayDiagnostics() {

    Serial.println();
    Serial.println(
        "========== PICO DISPLAY STATUS =========="
    );

    Serial.printf(
        "LVGL initialized: %s\n",
        lvglInitialized ? "YES" : "NO"
    );

    Serial.printf(
        "Display ready: %s\n",
        isDisplayReady() ? "YES" : "NO"
    );

    Serial.printf(
        "Touch hardware: %s\n",
        touchAvailable ? "YES" : "NO"
    );

    Serial.printf(
        "Touch input ready: %s\n",
        isTouchReady() ? "YES" : "NO"
    );

    Serial.printf(
        "Screen: %u x %u\n",
        SCREEN_WIDTH,
        SCREEN_HEIGHT
    );

    Serial.println(
        "========================================="
    );

    Serial.println();
}


// ------------------------------------------------------------
// 14. RELEASE DISPLAY RESOURCES
// ------------------------------------------------------------

static void releaseDisplayResources() {

    if (picoTouchInput != nullptr) {

        lv_indev_delete(picoTouchInput);

        picoTouchInput = nullptr;
    }

    if (picoDisplay != nullptr) {

        lv_display_delete(picoDisplay);

        picoDisplay = nullptr;
    }

    if (displayBuffer1 != nullptr) {

        heap_caps_free(displayBuffer1);

        displayBuffer1 = nullptr;
    }

    if (displayBuffer2 != nullptr) {

        heap_caps_free(displayBuffer2);

        displayBuffer2 = nullptr;
    }

    screenRoot = nullptr;

    displayAvailable = false;

    Serial.println(
        "[PICO DISPLAY] Resources released."
    );
}

} // namespace PicoInternal

// ============================================================
// END OF PART 03/18
// ============================================================
// ============================================================
// PICO UI - PART 04/18
// SECTION 1/2 : DASHBOARD
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// 1. DASHBOARD CARD DIMENSIONS
// ------------------------------------------------------------

static constexpr int DASHBOARD_CARD_WIDTH = 140;
static constexpr int DASHBOARD_CARD_HEIGHT = 88;


// ------------------------------------------------------------
// 2. DASHBOARD APP BUTTON CALLBACKS
// ------------------------------------------------------------

static void dashboardAIEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::AI_ASSISTANT);
    }
}

static void dashboardBrowserEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::BROWSER);
    }
}

static void dashboardModelsEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::MODELS);
    }
}

static void dashboardGamesEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::GAMES);
    }
}

static void dashboardFilesEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::FILE_MANAGER);
    }
}

static void dashboardSettingsEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::SETTINGS);
    }
}

static void dashboardWiFiEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::NETWORK);
    }
}


// ------------------------------------------------------------
// 3. CREATE DASHBOARD APP CARD
// ------------------------------------------------------------

static lv_obj_t* createDashboardCard(
    const char* title,
    const char* description,
    int x,
    int y,
    lv_event_cb_t callback
) {

    if (mainContent == nullptr) {
        return nullptr;
    }

    lv_obj_t* card = createPicoCard(
        mainContent,
        x,
        y,
        DASHBOARD_CARD_WIDTH,
        DASHBOARD_CARD_HEIGHT
    );

    if (card == nullptr) {
        return nullptr;
    }

    lv_obj_t* titleLabel = createPicoLabel(
        card,
        title,
        8,
        9,
        DASHBOARD_CARD_WIDTH - 24,
        false
    );

    lv_obj_t* descriptionLabel = createPicoLabel(
        card,
        description,
        8,
        39,
        DASHBOARD_CARD_WIDTH - 24,
        true
    );

    (void)titleLabel;
    (void)descriptionLabel;

    lv_obj_add_flag(
        card,
        LV_OBJ_FLAG_CLICKABLE
    );

    if (callback != nullptr) {
        lv_obj_add_event_cb(
            card,
            callback,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    return card;
}


// ------------------------------------------------------------
// 4. CREATE OWNER DASHBOARD
// ------------------------------------------------------------

static void createOwnerDashboard() {

    if (mainContent == nullptr) {
        return;
    }

    clearMainContent();

    setPageTitle("Welcome to PICO");

    createDashboardCard(
        "AI Assistant",
        "Ask PICO anything",
        4,
        4,
        dashboardAIEvent
    );

    createDashboardCard(
        "Browser",
        "Internet access",
        156,
        4,
        dashboardBrowserEvent
    );

    createDashboardCard(
        "3D Models",
        "Explore models",
        4,
        102,
        dashboardModelsEvent
    );

    createDashboardCard(
        "Games",
        "Play games",
        156,
        102,
        dashboardGamesEvent
    );

    createPicoLabel(
        mainContent,
        "Personal Intelligence & Creative Operator",
        4,
        208,
        280,
        true
    );
}


// ------------------------------------------------------------
// 5. CREATE PUBLIC DASHBOARD
// ------------------------------------------------------------

static void createPublicDashboard() {

    if (mainContent == nullptr) {
        return;
    }

    clearMainContent();

    setPageTitle("Welcome");

    createDashboardCard(
        "YouTube",
        "Video platform",
        4,
        4,
        dashboardBrowserEvent
    );

    createDashboardCard(
        "Google",
        "Search the web",
        156,
        4,
        dashboardBrowserEvent
    );

    createDashboardCard(
        "My Files",
        "Browse storage",
        4,
        102,
        dashboardFilesEvent
    );

    createPicoLabel(
        mainContent,
        "PICO Public Mode",
        4,
        208,
        280,
        true
    );
}


// ------------------------------------------------------------
// 6. CREATE DASHBOARD BASED ON MODE
// ------------------------------------------------------------

static void createDashboard() {

    if (!isDisplayReady()) {
        Serial.println(
            "[PICO DASHBOARD] Display unavailable."
        );
        return;
    }

    if (uiState.mode == PicoUI::Mode::OWNER) {
        createOwnerDashboard();
    }
    else {
        createPublicDashboard();
    }

    Serial.println(
        "[PICO DASHBOARD] Dashboard created."
    );
}

} // namespace PicoInternal

// ============================================================
// END OF PART 04 - SECTION 1/2
// ============================================================

// ============================================================
// PICO UI - PART 04/18
// SECTION 2/2 : NAVIGATION SYSTEM
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// 7. NAVIGATION CALLBACKS
// ------------------------------------------------------------

static void navigationHomeEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::goHome();
    }
}

static void navigationSettingsEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::SETTINGS);
    }
}

static void navigationWiFiEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::NETWORK);
    }
}

static void navigationBackEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::goBack();
    }
}


// ------------------------------------------------------------
// 8. CREATE NAVIGATION BUTTON
// ------------------------------------------------------------

static lv_obj_t* createNavigationButton(
    const char* title,
    int x,
    lv_event_cb_t callback
) {

    if (navigationBar == nullptr) {
        return nullptr;
    }

    lv_obj_t* button = lv_button_create(
        navigationBar
    );

    if (button == nullptr) {
        return nullptr;
    }

    lv_obj_set_size(button, 70, 34);

    lv_obj_set_pos(button, x, 6);

    lv_obj_add_style(
        button,
        &styleButton,
        0
    );

    lv_obj_add_style(
        button,
        &styleButtonPressed,
        LV_STATE_PRESSED
    );

    lv_obj_t* label = lv_label_create(button);

    if (label != nullptr) {
        lv_label_set_text(
            label,
            title != nullptr ? title : ""
        );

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
// 9. BUILD NAVIGATION BAR
// ------------------------------------------------------------

static void buildNavigationBar() {

    if (navigationBar == nullptr) {
        return;
    }

    lv_obj_clean(navigationBar);

    createNavigationButton(
        "Home",
        4,
        navigationHomeEvent
    );

    createNavigationButton(
        "Back",
        78,
        navigationBackEvent
    );

    createNavigationButton(
        "Wi-Fi",
        152,
        navigationWiFiEvent
    );

    createNavigationButton(
        "Settings",
        226,
        navigationSettingsEvent
    );
}


// ------------------------------------------------------------
// 10. UPDATE DASHBOARD
// ------------------------------------------------------------

static void refreshDashboard() {

    if (!isDisplayReady()) {
        return;
    }

    if (uiState.currentPage != PicoUI::Page::HOME) {
        return;
    }

    createDashboard();
}


// ------------------------------------------------------------
// 11. SHOW HOME PAGE
// ------------------------------------------------------------

static void showHomePage() {

    if (!isDisplayReady()) {
        return;
    }

    uiState.currentPage = PicoUI::Page::HOME;

    createDashboard();

    buildNavigationBar();

    updatePicoCoreVisual(false);
}


// ------------------------------------------------------------
// 12. UPDATE NAVIGATION VISIBILITY
// ------------------------------------------------------------

static void updateNavigationVisibility(
    bool visible
) {

    setComponentVisibility(
        navigationBar,
        visible
    );
}


// ------------------------------------------------------------
// 13. UPDATE STATUS BAR VISIBILITY
// ------------------------------------------------------------

static void updateStatusBarVisibility(
    bool visible
) {

    setComponentVisibility(
        statusBar,
        visible
    );
}


// ------------------------------------------------------------
// 14. DASHBOARD INITIALIZATION
// ------------------------------------------------------------

static void initializeDashboard() {

    if (!isDisplayReady()) {

        Serial.println(
            "[PICO DASHBOARD] Display not ready."
        );

        return;
    }

    buildNavigationBar();

    showHomePage();

    Serial.println(
        "[PICO DASHBOARD] Initialization complete."
    );
}

} // namespace PicoInternal

// ============================================================
// END OF PART 04/18
// ============================================================

// ============================================================
// PICO UI - PART 05/18
// SECTION 1/2 : OWNER AND PUBLIC MODE
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// 1. MODE CONFIGURATION
// ------------------------------------------------------------

static bool ownerModeUnlocked = true;
static bool modeChangePending = false;

static PicoUI::Mode previousMode =
    PicoUI::Mode::OWNER;


// ------------------------------------------------------------
// 2. MODE PERMISSIONS
// ------------------------------------------------------------

static bool isOwnerMode() {
    return uiState.mode == PicoUI::Mode::OWNER;
}

static bool isPublicMode() {
    return uiState.mode == PicoUI::Mode::PUBLIC;
}

static bool canAccessOwnerFeatures() {
    return isOwnerMode() && ownerModeUnlocked;
}

static bool canAccessSettings() {
    return isOwnerMode();
}

static bool canAccessFileManagement() {
    return isOwnerMode();
}

static bool canAccessNetworkManagement() {
    return isOwnerMode();
}


// ------------------------------------------------------------
// 3. MODE CHANGE VALIDATION
// ------------------------------------------------------------

static bool validateModeChange(
    PicoUI::Mode newMode
) {

    if (newMode == uiState.mode) {
        return true;
    }

    if (newMode == PicoUI::Mode::OWNER &&
        !ownerModeUnlocked) {

        Serial.println(
            "[PICO MODE] Owner mode is locked."
        );

        return false;
    }

    return true;
}


// ------------------------------------------------------------
// 4. APPLY MODE
// ------------------------------------------------------------

static void applyMode(
    PicoUI::Mode newMode
) {

    if (!validateModeChange(newMode)) {
        return;
    }

    previousMode = uiState.mode;

    uiState.mode = newMode;

    modeChangePending = false;

    Serial.printf(
        "[PICO MODE] Changed to %s\n",
        newMode == PicoUI::Mode::OWNER
            ? "OWNER"
            : "PUBLIC"
    );

    if (isDisplayReady()) {
        showHomePage();
    }
}


// ------------------------------------------------------------
// 5. OWNER MODE BUTTON CALLBACK
// ------------------------------------------------------------

static void ownerModeEvent(lv_event_t* event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    if (!ownerModeUnlocked) {
        showNotification(
            "Owner mode is locked."
        );

        return;
    }

    applyMode(PicoUI::Mode::OWNER);
}


// ------------------------------------------------------------
// 6. PUBLIC MODE BUTTON CALLBACK
// ------------------------------------------------------------

static void publicModeEvent(lv_event_t* event) {

    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    applyMode(PicoUI::Mode::PUBLIC);
}


// ------------------------------------------------------------
// 7. MODE SWITCH PANEL
// ------------------------------------------------------------

static void createModeSwitchPanel() {

    if (mainContent == nullptr) {
        return;
    }

    clearMainContent();

    setPageTitle("PICO Mode");

    lv_obj_t* panel = createPicoPanel(
        mainContent,
        8,
        12,
        288,
        190
    );

    if (panel == nullptr) {
        return;
    }

    createPicoLabel(
        panel,
        "Choose operating mode",
        12,
        12,
        250
    );

    lv_obj_t* ownerButton = createPicoButton(
        panel,
        "Owner Mode",
        12,
        52,
        250,
        42
    );

    if (ownerButton != nullptr) {
        lv_obj_add_event_cb(
            ownerButton,
            ownerModeEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    lv_obj_t* publicButton = createPicoButton(
        panel,
        "Public Mode",
        12,
        105,
        250,
        42
    );

    if (publicButton != nullptr) {
        lv_obj_add_event_cb(
            publicButton,
            publicModeEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }
}


// ------------------------------------------------------------
// 8. MODE STATUS
// ------------------------------------------------------------

static const char* getModeName() {

    return isOwnerMode()
        ? "OWNER MODE"
        : "PUBLIC MODE";
}

static void updateModeStatus() {

    Serial.printf(
        "[PICO MODE] Current mode: %s\n",
        getModeName()
    );
}

} // namespace PicoInternal

// ============================================================
// END OF PART 05 - SECTION 1/2
// ============================================================

// ============================================================
// PICO UI - PART 05/18
// SECTION 2/2 : MODE SECURITY AND ACCESS CONTROL
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// 9. PUBLIC MODE ACCESS CONTROL
// ------------------------------------------------------------

static bool isPageAllowedInPublicMode(
    PicoUI::Page page
) {

    switch (page) {

        case PicoUI::Page::HOME:
        case PicoUI::Page::FILE_MANAGER:
        case PicoUI::Page::BROWSER:
            return true;

        default:
            return false;
    }
}


// ------------------------------------------------------------
// 10. CHECK PAGE ACCESS
// ------------------------------------------------------------

static bool canOpenPage(
    PicoUI::Page page
) {

    if (isOwnerMode()) {
        return ownerModeUnlocked;
    }

    return isPageAllowedInPublicMode(page);
}


// ------------------------------------------------------------
// 11. SHOW ACCESS DENIED
// ------------------------------------------------------------

static void showAccessDenied() {

    Serial.println(
        "[PICO SECURITY] Access denied."
    );

    if (isDisplayReady()) {
        showNotification(
            "This feature is unavailable in Public Mode."
        );
    }
}


// ------------------------------------------------------------
// 12. OWNER MODE LOCK
// ------------------------------------------------------------

static void lockOwnerMode() {

    ownerModeUnlocked = false;

    if (isOwnerMode()) {
        applyMode(PicoUI::Mode::PUBLIC);
    }

    Serial.println(
        "[PICO SECURITY] Owner mode locked."
    );
}


// ------------------------------------------------------------
// 13. OWNER MODE UNLOCK
// ------------------------------------------------------------

static bool unlockOwnerMode() {

    // This is only a software state change.
    // Real owner verification must be implemented
    // using a separate authentication system.

    ownerModeUnlocked = true;

    Serial.println(
        "[PICO SECURITY] Owner mode unlocked."
    );

    return true;
}


// ------------------------------------------------------------
// 14. PUBLIC MODE RESTRICTIONS
// ------------------------------------------------------------

static void applyPublicModeRestrictions() {

    if (!isPublicMode()) {
        return;
    }

    // Hide owner-only navigation controls.
    updateNavigationVisibility(true);

    // Keep the public interface available.
    updateStatusBarVisibility(true);

    Serial.println(
        "[PICO MODE] Public restrictions applied."
    );
}


// ------------------------------------------------------------
// 15. OWNER MODE CONFIGURATION
// ------------------------------------------------------------

static void applyOwnerModeConfiguration() {

    if (!isOwnerMode()) {
        return;
    }

    updateNavigationVisibility(true);
    updateStatusBarVisibility(true);

    Serial.println(
        "[PICO MODE] Owner configuration applied."
    );
}


// ------------------------------------------------------------
// 16. MODE TRANSITION HANDLER
// ------------------------------------------------------------

static void processModeTransition() {

    if (!modeChangePending) {
        return;
    }

    if (!validateModeChange(uiState.mode)) {
        modeChangePending = false;
        return;
    }

    if (isOwnerMode()) {
        applyOwnerModeConfiguration();
    }
    else {
        applyPublicModeRestrictions();
    }

    modeChangePending = false;
}


// ------------------------------------------------------------
// 17. MODE INITIALIZATION
// ------------------------------------------------------------

static void initializeModeSystem() {

    previousMode = uiState.mode;

    modeChangePending = false;

    if (isOwnerMode()) {
        applyOwnerModeConfiguration();
    }
    else {
        applyPublicModeRestrictions();
    }

    updateModeStatus();

    Serial.println(
        "[PICO MODE] Mode system initialized."
    );
}


// ------------------------------------------------------------
// 18. MODE RESET
// ------------------------------------------------------------

static void resetModeSystem() {

    ownerModeUnlocked = true;

    previousMode = PicoUI::Mode::OWNER;

    modeChangePending = false;

    uiState.mode = PicoUI::Mode::OWNER;

    Serial.println(
        "[PICO MODE] Mode system reset."
    );
}

} // namespace PicoInternal

// ============================================================
// END OF PART 05/18
// ============================================================

// ============================================================
// PICO UI - PART 06/18
// SECTION 1/2 : SETTINGS INTERFACE
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// 1. SETTINGS PAGE STATE
// ------------------------------------------------------------

static lv_obj_t* settingsPanel = nullptr;
static lv_obj_t* brightnessSlider = nullptr;
static lv_obj_t* brightnessValueLabel = nullptr;

static bool settingsChanged = false;


// ------------------------------------------------------------
// 2. BRIGHTNESS VALUE LABEL
// ------------------------------------------------------------

static void updateBrightnessLabel(uint8_t value) {

    if (brightnessValueLabel == nullptr) {
        return;
    }

    char buffer[24];

    snprintf(
        buffer,
        sizeof(buffer),
        "Brightness: %u%%",
        value
    );

    lv_label_set_text(
        brightnessValueLabel,
        buffer
    );
}


// ------------------------------------------------------------
// 3. BRIGHTNESS SLIDER CALLBACK
// ------------------------------------------------------------

static void brightnessSliderEvent(
    lv_event_t* event
) {

    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) {
        return;
    }

    lv_obj_t* slider =
        static_cast<lv_obj_t*>(
            lv_event_get_target(event)
        );

    if (slider == nullptr) {
        return;
    }

    int value = lv_slider_get_value(slider);

    if (value < 0) {
        value = 0;
    }

    if (value > 100) {
        value = 100;
    }

    setDisplayBrightness(
        static_cast<uint8_t>(value)
    );

    updateBrightnessLabel(
        static_cast<uint8_t>(value)
    );

    settingsChanged = true;
}


// ------------------------------------------------------------
// 4. CREATE BRIGHTNESS CONTROL
// ------------------------------------------------------------

static void createBrightnessControl(
    lv_obj_t* parent
) {

    if (parent == nullptr) {
        return;
    }

    createPicoLabel(
        parent,
        "Display Brightness",
        12,
        55,
        250
    );

    brightnessValueLabel = createPicoLabel(
        parent,
        "Brightness: 100%",
        12,
        82,
        250,
        true
    );

    brightnessSlider = lv_slider_create(parent);

    if (brightnessSlider == nullptr) {
        return;
    }

    lv_obj_set_pos(
        brightnessSlider,
        12,
        112
    );

    lv_obj_set_size(
        brightnessSlider,
        250,
        12
    );

    lv_slider_set_range(
        brightnessSlider,
        0,
        100
    );

    lv_slider_set_value(
        brightnessSlider,
        settings.brightness,
        LV_ANIM_OFF
    );

    lv_obj_add_event_cb(
        brightnessSlider,
        brightnessSliderEvent,
        LV_EVENT_VALUE_CHANGED,
        nullptr
    );

    updateBrightnessLabel(
        settings.brightness
    );
}


// ------------------------------------------------------------
// 5. SETTINGS BACK BUTTON
// ------------------------------------------------------------

static void settingsBackEvent(
    lv_event_t* event
) {

    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::goBack();
    }
}


// ------------------------------------------------------------
// 6. SETTINGS NETWORK BUTTON
// ------------------------------------------------------------

static void settingsNetworkEvent(
    lv_event_t* event
) {

    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::NETWORK);
    }
}


// ------------------------------------------------------------
// 7. SETTINGS STORAGE BUTTON
// ------------------------------------------------------------

static void settingsStorageEvent(
    lv_event_t* event
) {

    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::STORAGE);
    }
}


// ------------------------------------------------------------
// 8. CREATE SETTINGS PAGE
// ------------------------------------------------------------

static void createSettingsPage() {

    if (!isDisplayReady() || mainContent == nullptr) {
        return;
    }

    clearMainContent();

    setPageTitle("Settings");

    settingsPanel = createPicoPanel(
        mainContent,
        4,
        4,
        288,
        300
    );

    if (settingsPanel == nullptr) {
        return;
    }

    createPicoLabel(
        settingsPanel,
        "Display",
        12,
        12,
        250
    );

    createBrightnessControl(settingsPanel);

    lv_obj_t* networkButton = createPicoButton(
        settingsPanel,
        "Wi-Fi Settings",
        12,
        150,
        250,
        38
    );

    if (networkButton != nullptr) {
        lv_obj_add_event_cb(
            networkButton,
            settingsNetworkEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    lv_obj_t* storageButton = createPicoButton(
        settingsPanel,
        "Storage Settings",
        12,
        200,
        250,
        38
    );

    if (storageButton != nullptr) {
        lv_obj_add_event_cb(
            storageButton,
            settingsStorageEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    lv_obj_t* backButton = createPicoButton(
        settingsPanel,
        "Back",
        12,
        250,
        250,
        38
    );

    if (backButton != nullptr) {
        lv_obj_add_event_cb(
            backButton,
            settingsBackEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    Serial.println(
        "[PICO SETTINGS] Settings page created."
    );
}

} // namespace PicoInternal

// ============================================================
// END OF PART 06 - SECTION 1/2
// ============================================================

// ============================================================
// PICO UI - PART 06/18
// SECTION 2/2 : SOUND AND SYSTEM CONTROL
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// 9. SOUND SETTINGS STATE
// ------------------------------------------------------------

static uint8_t soundVolume = 70;
static bool soundMuted = false;

static lv_obj_t* volumeSlider = nullptr;
static lv_obj_t* volumeValueLabel = nullptr;


// ------------------------------------------------------------
// 10. UPDATE VOLUME LABEL
// ------------------------------------------------------------

static void updateVolumeLabel(uint8_t value) {

    if (volumeValueLabel == nullptr) {
        return;
    }

    char buffer[32];

    snprintf(
        buffer,
        sizeof(buffer),
        "Volume: %u%%",
        value
    );

    lv_label_set_text(
        volumeValueLabel,
        buffer
    );
}


// ------------------------------------------------------------
// 11. VOLUME SLIDER CALLBACK
// ------------------------------------------------------------

static void volumeSliderEvent(lv_event_t* event) {

    if (lv_event_get_code(event) != LV_EVENT_VALUE_CHANGED) {
        return;
    }

    lv_obj_t* slider =
        static_cast<lv_obj_t*>(
            lv_event_get_target(event)
        );

    if (slider == nullptr) {
        return;
    }

    int value = lv_slider_get_value(slider);

    value = constrain(value, 0, 100);

    soundVolume = static_cast<uint8_t>(value);

    soundMuted = (soundVolume == 0);

    updateVolumeLabel(soundVolume);

    Serial.printf(
        "[PICO SOUND] Volume setting: %u%%\n",
        soundVolume
    );
}


// ------------------------------------------------------------
// 12. CREATE SOUND SETTINGS
// ------------------------------------------------------------

static void createSoundSettings(lv_obj_t* parent) {

    if (parent == nullptr) {
        return;
    }

    createPicoLabel(
        parent,
        "Sound Volume",
        12,
        12,
        250
    );

    volumeValueLabel = createPicoLabel(
        parent,
        "Volume: 70%",
        12,
        42,
        250,
        true
    );

    volumeSlider = lv_slider_create(parent);

    if (volumeSlider == nullptr) {
        return;
    }

    lv_obj_set_pos(
        volumeSlider,
        12,
        76
    );

    lv_obj_set_size(
        volumeSlider,
        250,
        12
    );

    lv_slider_set_range(
        volumeSlider,
        0,
        100
    );

    lv_slider_set_value(
        volumeSlider,
        soundVolume,
        LV_ANIM_OFF
    );

    lv_obj_add_event_cb(
        volumeSlider,
        volumeSliderEvent,
        LV_EVENT_VALUE_CHANGED,
        nullptr
    );

    updateVolumeLabel(soundVolume);
}


// ------------------------------------------------------------
// 13. OPEN SOUND PAGE
// ------------------------------------------------------------

static void createSoundPage() {

    if (!isDisplayReady() || mainContent == nullptr) {
        return;
    }

    clearMainContent();

    setPageTitle("Sound Settings");

    lv_obj_t* panel = createPicoPanel(
        mainContent,
        4,
        4,
        288,
        170
    );

    if (panel == nullptr) {
        return;
    }

    createSoundSettings(panel);

    lv_obj_t* backButton = createPicoButton(
        mainContent,
        "Back",
        8,
        190,
        120,
        38
    );

    if (backButton != nullptr) {
        lv_obj_add_event_cb(
            backButton,
            settingsBackEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }
}


// ------------------------------------------------------------
// 14. SYSTEM INFORMATION PAGE
// ------------------------------------------------------------

static void createSystemInformationPage() {

    if (!isDisplayReady() || mainContent == nullptr) {
        return;
    }

    clearMainContent();

    setPageTitle("System Information");

    lv_obj_t* panel = createPicoPanel(
        mainContent,
        4,
        4,
        288,
        260
    );

    if (panel == nullptr) {
        return;
    }

    char info[100];

    snprintf(
        info,
        sizeof(info),
        "Screen: %u x %u",
        SCREEN_WIDTH,
        SCREEN_HEIGHT
    );

    createPicoLabel(
        panel,
        info,
        12,
        12,
        250
    );

    snprintf(
        info,
        sizeof(info),
        "PSRAM: %u KB",
        static_cast<unsigned>(
            ESP.getPsramSize() / 1024
        )
    );

    createPicoLabel(
        panel,
        info,
        12,
        45,
        250
    );

    snprintf(
        info,
        sizeof(info),
        "Free Heap: %u KB",
        static_cast<unsigned>(
            ESP.getFreeHeap() / 1024
        )
    );

    createPicoLabel(
        panel,
        info,
        12,
        78,
        250
    );

    snprintf(
        info,
        sizeof(info),
        "Flash: %u MB",
        static_cast<unsigned>(
            ESP.getFlashChipSize() /
            (1024 * 1024)
        )
    );

    createPicoLabel(
        panel,
        info,
        12,
        111,
        250
    );

    createPicoLabel(
        panel,
        "Platform: ESP32-S3",
        12,
        144,
        250
    );

    createPicoLabel(
        panel,
        "Firmware: PICO",
        12,
        177,
        250
    );
}


// ------------------------------------------------------------
// 15. SETTINGS SAVE STATUS
// ------------------------------------------------------------

static void saveSettingsStatus() {

    settingsChanged = false;

    Serial.println(
        "[PICO SETTINGS] Current settings applied."
    );
}


// ------------------------------------------------------------
// 16. SETTINGS PAGE ROUTER
// ------------------------------------------------------------

static void openSettingsSubPage(
    PicoUI::Page page
) {

    switch (page) {

        case PicoUI::Page::SOUND:
            createSoundPage();
            break;

        case PicoUI::Page::SYSTEM:
            createSystemInformationPage();
            break;

        case PicoUI::Page::SETTINGS:
            createSettingsPage();
            break;

        default:
            Serial.println(
                "[PICO SETTINGS] Unsupported settings page."
            );
            break;
    }
}


// ------------------------------------------------------------
// 17. INITIALIZE SETTINGS SYSTEM
// ------------------------------------------------------------

static void initializeSettingsSystem() {

    soundVolume = constrain(
        soundVolume,
        0,
        100
    );

    settingsChanged = false;

    Serial.println(
        "[PICO SETTINGS] Settings system initialized."
    );
}


// ------------------------------------------------------------
// 18. SETTINGS UPDATE
// ------------------------------------------------------------

static void updateSettingsSystem() {

    if (!settingsChanged) {
        return;
    }

    // The volume value is currently stored in RAM.
    // Actual audio output requires compatible hardware
    // and an audio driver.

    saveSettingsStatus();
}

} // namespace PicoInternal

// ============================================================
// END OF PART 06/18
// ============================================================
// ============================================================
// PART 07/18 — WI-FI CONNECTION
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *wifiPasswordArea = nullptr;
static lv_obj_t *wifiStatusLabel = nullptr;
static lv_obj_t *wifiSelectedLabel = nullptr;
static lv_obj_t *wifiNetworkCountLabel = nullptr;
static lv_obj_t *wifiSavedListContainer = nullptr;

static String selectedWiFiSSID = "";
static bool wifiPageInitialized = false;

// ------------------------------------------------------------
// Update Wi-Fi status text
// ------------------------------------------------------------

static void updateWiFiStatus()
{
    if (!wifiStatusLabel) return;

    if (!WiFiManagerPico::isEnabled()) {
        lv_label_set_text(wifiStatusLabel, "Wi-Fi: Disabled");
    }
    else if (WiFiManagerPico::isConnected()) {
        String status = "Connected: ";
        status += WiFiManagerPico::getSSID();
        status += "\nIP: ";
        status += WiFiManagerPico::getIP();

        lv_label_set_text(wifiStatusLabel, status.c_str());
    }
    else if (WiFiManagerPico::isConnecting()) {
        lv_label_set_text(wifiStatusLabel, "Connecting...");
    }
    else {
        lv_label_set_text(wifiStatusLabel, "Wi-Fi: Disconnected");
    }
}

// ------------------------------------------------------------
// Select a Wi-Fi network
// ------------------------------------------------------------

static void selectWiFiNetwork(const String &ssid)
{
    selectedWiFiSSID = ssid;

    if (wifiSelectedLabel) {
        String text = "Selected: " + selectedWiFiSSID;
        lv_label_set_text(wifiSelectedLabel, text.c_str());
    }

    if (wifiPasswordArea) {
        lv_textarea_set_text(wifiPasswordArea, "");
    }
}

// ------------------------------------------------------------
// Connect to selected Wi-Fi
// ------------------------------------------------------------

static void wifiConnectEvent(lv_event_t *event)
{
    (void)event;

    if (selectedWiFiSSID.isEmpty()) {
        showNotification("Select a Wi-Fi network first.");
        return;
    }

    const char *password =
        wifiPasswordArea
        ? lv_textarea_get_text(wifiPasswordArea)
        : "";

    if (WiFiManagerPico::connect(
            selectedWiFiSSID.c_str(),
            password)) {

        WiFiManagerPico::saveNetwork(
            selectedWiFiSSID.c_str(),
            password
        );

        showNotification("Wi-Fi connection started.");
    }
    else {
        showError("Could not start Wi-Fi connection.");
    }

    updateWiFiStatus();
}

// ------------------------------------------------------------
// Disconnect current Wi-Fi
// ------------------------------------------------------------

static void wifiDisconnectEvent(lv_event_t *event)
{
    (void)event;

    WiFiManagerPico::disconnect();

    updateWiFiStatus();
    showNotification("Wi-Fi disconnected.");
}

// ------------------------------------------------------------
// Enable / disable Wi-Fi
// ------------------------------------------------------------

static void wifiToggleEvent(lv_event_t *event)
{
    (void)event;

    const bool enabled = WiFiManagerPico::isEnabled();

    WiFiManagerPico::setEnabled(!enabled);

    updateWiFiStatus();

    showNotification(
        enabled ? "Wi-Fi disabled." : "Wi-Fi enabled."
    );
}

// ------------------------------------------------------------
// Refresh Wi-Fi network list
// ------------------------------------------------------------

static void refreshWiFiNetworkList()
{
    if (!wifiListContainer) return;

    lv_obj_clean(wifiListContainer);

    const int networkCount = WiFiManagerPico::scan();

    if (wifiNetworkCountLabel) {
        String countText = "Available networks: ";
        countText += String(networkCount);
        lv_label_set_text(
            wifiNetworkCountLabel,
            countText.c_str()
        );
    }

    if (networkCount <= 0) {
        lv_obj_t *emptyLabel =
            lv_label_create(wifiListContainer);

        lv_label_set_text(
            emptyLabel,
            "No networks found."
        );

        return;
    }

    for (int i = 0; i < networkCount; i++) {

        const String ssid =
            WiFiManagerPico::getNetworkSSID(i);

        const int rssi =
            WiFiManagerPico::getNetworkRSSI(i);

        const bool secured =
            WiFiManagerPico::isNetworkSecure(i);

        lv_obj_t *networkButton =
            lv_button_create(wifiListContainer);

        lv_obj_set_width(networkButton, LV_PCT(100));
        lv_obj_set_height(networkButton, 38);
        lv_obj_set_style_margin_bottom(
            networkButton, 4, 0
        );

        String networkText = ssid;
        networkText += "  |  ";
        networkText += String(rssi);
        networkText += " dBm";
        networkText += secured ? "  [LOCK]" : "  [OPEN]";

        lv_obj_t *networkLabel =
            lv_label_create(networkButton);

        lv_label_set_text(
            networkLabel,
            networkText.c_str()
        );

        lv_obj_center(networkLabel);

        // Store the selected SSID in the button's user data.
        // The event callback reads it when the button is pressed.
        lv_obj_set_user_data(
            networkButton,
            new String(ssid)
        );

        lv_obj_add_event_cb(
            networkButton,
            [](lv_event_t *e) {
                lv_obj_t *target =
                    static_cast<lv_obj_t *>(
                        lv_event_get_target(e)
                    );

                String *ssidPtr =
                    static_cast<String *>(
                        lv_obj_get_user_data(target)
                    );

                if (ssidPtr) {
                    selectWiFiNetwork(*ssidPtr);
                }
            },
            LV_EVENT_CLICKED,
            nullptr
        );
    }
}

// ------------------------------------------------------------
// Scan button event
// ------------------------------------------------------------

static void wifiScanEvent(lv_event_t *event)
{
    (void)event;

    showNotification("Scanning Wi-Fi networks...");
    refreshWiFiNetworkList();
}

// ------------------------------------------------------------
// Create Wi-Fi password input
// ------------------------------------------------------------

static void createWiFiPasswordInput(lv_obj_t *parent)
{
    wifiPasswordArea = lv_textarea_create(parent);

    lv_obj_set_size(wifiPasswordArea, 280, 38);
    lv_textarea_set_one_line(wifiPasswordArea, true);
    lv_textarea_set_password_mode(wifiPasswordArea, true);
    lv_textarea_set_placeholder_text(
        wifiPasswordArea,
        "Enter Wi-Fi password"
    );

    lv_obj_align(
        wifiPasswordArea,
        LV_ALIGN_TOP_LEFT,
        10,
        116
    );
}

// ============================================================
// END OF PART 07 — SECTION 1/2
// Continue with SECTION 2/2
// ============================================================
// ============================================================
// SAVED NETWORKS
// ============================================================

static void refreshSavedWiFiList()
{
    if (!wifiSavedListContainer) return;

    lv_obj_clean(wifiSavedListContainer);

    const int count =
        WiFiManagerPico::getSavedNetworkCount();

    if (count <= 0) {
        lv_obj_t *emptyLabel =
            lv_label_create(wifiSavedListContainer);

        lv_label_set_text(
            emptyLabel,
            "No saved networks."
        );

        return;
    }

    for (int i = 0; i < count; i++) {

        String ssid =
            WiFiManagerPico::getSavedNetworkSSID(i);

        lv_obj_t *networkButton =
            lv_button_create(wifiSavedListContainer);

        lv_obj_set_width(networkButton, LV_PCT(100));
        lv_obj_set_height(networkButton, 34);

        lv_obj_t *label =
            lv_label_create(networkButton);

        lv_label_set_text(label, ssid.c_str());
        lv_obj_center(label);

        lv_obj_add_event_cb(
            networkButton,
            [](lv_event_t *event) {
                int index =
                    (int)(intptr_t)lv_event_get_user_data(event);

                if (WiFiManagerPico::connectSavedNetwork(index)) {
                    showNotification(
                        "Saved network connection started."
                    );
                } else {
                    showError(
                        "Could not connect to saved network."
                    );
                }

                updateWiFiStatus();
            },
            LV_EVENT_CLICKED,
            (void *)(intptr_t)i
        );
    }
}

// ============================================================
// REMOVE SELECTED SAVED NETWORK
// ============================================================

static void wifiRemoveSavedEvent(lv_event_t *event)
{
    (void)event;

    if (selectedWiFiSSID.isEmpty()) {
        showNotification(
            "Select a network first."
        );
        return;
    }

    if (WiFiManagerPico::removeSavedNetwork(
            selectedWiFiSSID.c_str())) {

        showNotification(
            "Saved network removed."
        );

        refreshSavedWiFiList();
    }
    else {
        showError(
            "Could not remove saved network."
        );
    }
}

// ============================================================
// CLEAR ALL SAVED NETWORKS
// ============================================================

static void wifiClearSavedEvent(lv_event_t *event)
{
    (void)event;

    WiFiManagerPico::clearSavedNetworks();

    refreshSavedWiFiList();

    showNotification(
        "Saved network list cleared."
    );
}

// ============================================================
// CREATE WI-FI PAGE
// ============================================================

static void createWiFiPage()
{
    clearMainContent();

    wifiPageInitialized = true;

    lv_obj_t *container = mainContent;

    wifiStatusLabel = createPicoLabel(
        container,
        "Wi-Fi: Disconnected",
        10, 4, 290
    );

    wifiSelectedLabel = createPicoLabel(
        container,
        "Selected: None",
        10, 34, 290,
        true
    );

    // Password input
    createWiFiPasswordInput(container);

    // Connect button
    lv_obj_t *connectButton =
        lv_button_create(container);

    lv_obj_set_size(connectButton, 88, 36);
    lv_obj_align(
        connectButton,
        LV_ALIGN_TOP_LEFT,
        10, 160
    );

    lv_obj_t *connectLabel =
        lv_label_create(connectButton);

    lv_label_set_text(connectLabel, "Connect");
    lv_obj_center(connectLabel);

    lv_obj_add_event_cb(
        connectButton,
        wifiConnectEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Disconnect button
    lv_obj_t *disconnectButton =
        lv_button_create(container);

    lv_obj_set_size(disconnectButton, 88, 36);
    lv_obj_align(
        disconnectButton,
        LV_ALIGN_TOP_LEFT,
        108, 160
    );

    lv_obj_t *disconnectLabel =
        lv_label_create(disconnectButton);

    lv_label_set_text(disconnectLabel, "Disconnect");
    lv_obj_center(disconnectLabel);

    lv_obj_add_event_cb(
        disconnectButton,
        wifiDisconnectEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Enable / disable button
    lv_obj_t *toggleButton =
        lv_button_create(container);

    lv_obj_set_size(toggleButton, 88, 36);
    lv_obj_align(
        toggleButton,
        LV_ALIGN_TOP_LEFT,
        206, 160
    );

    lv_obj_t *toggleLabel =
        lv_label_create(toggleButton);

    lv_label_set_text(toggleLabel, "Wi-Fi ON/OFF");
    lv_obj_center(toggleLabel);

    lv_obj_add_event_cb(
        toggleButton,
        wifiToggleEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Scan button
    lv_obj_t *scanButton =
        lv_button_create(container);

    lv_obj_set_size(scanButton, 100, 34);
    lv_obj_align(
        scanButton,
        LV_ALIGN_TOP_LEFT,
        10, 204
    );

    lv_obj_t *scanLabel =
        lv_label_create(scanButton);

    lv_label_set_text(scanLabel, "Scan Networks");
    lv_obj_center(scanLabel);

    lv_obj_add_event_cb(
        scanButton,
        wifiScanEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    wifiNetworkCountLabel = createPicoLabel(
        container,
        "Available networks: 0",
        10, 242, 290,
        true
    );

    // Available network list
    wifiListContainer =
        lv_obj_create(container);

    lv_obj_set_size(
        wifiListContainer,
        290, 110
    );

    lv_obj_align(
        wifiListContainer,
        LV_ALIGN_TOP_LEFT,
        10, 266
    );

    lv_obj_set_flex_flow(
        wifiListContainer,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_scroll_dir(
        wifiListContainer,
        LV_DIR_VER
    );

    // Saved network list
    wifiSavedListContainer =
        lv_obj_create(container);

    lv_obj_set_size(
        wifiSavedListContainer,
        290, 70
    );

    lv_obj_align(
        wifiSavedListContainer,
        LV_ALIGN_TOP_LEFT,
        10, 382
    );

    lv_obj_set_flex_flow(
        wifiSavedListContainer,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_scroll_dir(
        wifiSavedListContainer,
        LV_DIR_VER
    );

    refreshSavedWiFiList();
    updateWiFiStatus();
}

// ============================================================
// UPDATE WI-FI PAGE
// ============================================================

static void updateWiFiPage()
{
    if (!wifiPageInitialized) return;

    updateWiFiStatus();
}

// ============================================================
// CLOSE WI-FI PAGE
// ============================================================

static void closeWiFiPage()
{
    wifiPageInitialized = false;

    wifiPasswordArea = nullptr;
    wifiStatusLabel = nullptr;
    wifiSelectedLabel = nullptr;
    wifiNetworkCountLabel = nullptr;
    wifiSavedListContainer = nullptr;
    wifiListContainer = nullptr;

    selectedWiFiSSID = "";
}

// ============================================================
// END OF PART 07/18
// ============================================================

} // namespace PicoInternal
// ============================================================
// PART 08/18 — HOTSPOT & INTERNET SHARING
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *hotspotStatusLabel = nullptr;
static lv_obj_t *hotspotSSIDLabel = nullptr;
static lv_obj_t *hotspotIPLabel = nullptr;
static lv_obj_t *hotspotClientLabel = nullptr;
static lv_obj_t *hotspotSSIDInput = nullptr;
static lv_obj_t *hotspotPasswordInput = nullptr;

static bool hotspotPageInitialized = false;

// ------------------------------------------------------------
// Update hotspot status
// ------------------------------------------------------------

static void updateHotspotStatus()
{
    if (!hotspotStatusLabel) return;

    if (WiFiManagerPico::isHotspotActive()) {
        lv_label_set_text(
            hotspotStatusLabel,
            "Hotspot: ACTIVE"
        );
    } else {
        lv_label_set_text(
            hotspotStatusLabel,
            "Hotspot: OFF"
        );
    }

    if (hotspotSSIDLabel) {
        String ssid =
            "SSID: " + WiFiManagerPico::getHotspotSSID();

        lv_label_set_text(
            hotspotSSIDLabel,
            ssid.c_str()
        );
    }

    if (hotspotIPLabel) {
        String ip =
            "IP: " + WiFiManagerPico::getHotspotIP();

        lv_label_set_text(
            hotspotIPLabel,
            ip.c_str()
        );
    }

    if (hotspotClientLabel) {
        String clients = "Connected devices: ";
        clients += String(
            WiFiManagerPico::getHotspotClientCount()
        );

        lv_label_set_text(
            hotspotClientLabel,
            clients.c_str()
        );
    }
}

// ------------------------------------------------------------
// Start hotspot
// ------------------------------------------------------------

static void hotspotStartEvent(lv_event_t *event)
{
    (void)event;

    if (!hotspotSSIDInput || !hotspotPasswordInput) {
        showError("Hotspot input unavailable.");
        return;
    }

    const char *ssid =
        lv_textarea_get_text(hotspotSSIDInput);

    const char *password =
        lv_textarea_get_text(hotspotPasswordInput);

    if (!ssid || strlen(ssid) < 1) {
        showError("Enter a hotspot name.");
        return;
    }

    if (!password || strlen(password) < 8) {
        showError("Password must be at least 8 characters.");
        return;
    }

    if (WiFiManagerPico::startHotspot(ssid, password)) {
        showNotification("Hotspot start requested.");
    } else {
        showError("Could not start hotspot.");
    }

    updateHotspotStatus();
}

// ------------------------------------------------------------
// Stop hotspot
// ------------------------------------------------------------

static void hotspotStopEvent(lv_event_t *event)
{
    (void)event;

    WiFiManagerPico::stopHotspot();

    updateHotspotStatus();

    showNotification("Hotspot stop requested.");
}

// ------------------------------------------------------------
// Apply hotspot configuration
// ------------------------------------------------------------

static void hotspotConfigEvent(lv_event_t *event)
{
    (void)event;

    if (!hotspotSSIDInput || !hotspotPasswordInput) {
        return;
    }

    const char *ssid =
        lv_textarea_get_text(hotspotSSIDInput);

    const char *password =
        lv_textarea_get_text(hotspotPasswordInput);

    if (!ssid || strlen(ssid) < 1 ||
        !password || strlen(password) < 8) {

        showError("Check hotspot name and password.");
        return;
    }

    if (WiFiManagerPico::setHotspotConfig(
            ssid, password)) {

        showNotification("Hotspot configuration saved.");
    } else {
        showError("Could not save hotspot configuration.");
    }

    updateHotspotStatus();
}

// ------------------------------------------------------------
// Create hotspot text input
// ------------------------------------------------------------

static lv_obj_t *createHotspotInput(
    lv_obj_t *parent,
    const char *placeholder,
    int y,
    bool passwordMode)
{
    lv_obj_t *input = lv_textarea_create(parent);

    lv_obj_set_size(input, 280, 38);

    lv_textarea_set_one_line(input, true);
    lv_textarea_set_password_mode(
        input,
        passwordMode
    );

    lv_textarea_set_placeholder_text(
        input,
        placeholder
    );

    lv_obj_align(
        input,
        LV_ALIGN_TOP_LEFT,
        10,
        y
    );

    return input;
}

// ------------------------------------------------------------
// Create hotspot page
// ------------------------------------------------------------

static void createHotspotPage()
{
    clearMainContent();

    hotspotPageInitialized = true;

    hotspotStatusLabel = createPicoLabel(
        mainContent,
        "Hotspot: OFF",
        10, 5, 290
    );

    hotspotSSIDLabel = createPicoLabel(
        mainContent,
        "SSID: PICO-Hotspot",
        10, 32, 290,
        true
    );

    hotspotIPLabel = createPicoLabel(
        mainContent,
        "IP: 192.168.4.1",
        10, 55, 290,
        true
    );

    hotspotClientLabel = createPicoLabel(
        mainContent,
        "Connected devices: 0",
        10, 78, 290,
        true
    );

    hotspotSSIDInput = createHotspotInput(
        mainContent,
        "Hotspot name",
        108,
        false
    );

    hotspotPasswordInput = createHotspotInput(
        mainContent,
        "Hotspot password (8+ characters)",
        153,
        true
    );

    // Start button
    lv_obj_t *startButton =
        lv_button_create(mainContent);

    lv_obj_set_size(startButton, 88, 36);

    lv_obj_align(
        startButton,
        LV_ALIGN_TOP_LEFT,
        10, 205
    );

    lv_obj_t *startLabel =
        lv_label_create(startButton);

    lv_label_set_text(startLabel, "Start");
    lv_obj_center(startLabel);

    lv_obj_add_event_cb(
        startButton,
        hotspotStartEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Stop button
    lv_obj_t *stopButton =
        lv_button_create(mainContent);

    lv_obj_set_size(stopButton, 88, 36);

    lv_obj_align(
        stopButton,
        LV_ALIGN_TOP_LEFT,
        108, 205
    );

    lv_obj_t *stopLabel =
        lv_label_create(stopButton);

    lv_label_set_text(stopLabel, "Stop");
    lv_obj_center(stopLabel);

    lv_obj_add_event_cb(
        stopButton,
        hotspotStopEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Apply configuration button
    lv_obj_t *configButton =
        lv_button_create(mainContent);

    lv_obj_set_size(configButton, 88, 36);

    lv_obj_align(
        configButton,
        LV_ALIGN_TOP_LEFT,
        206, 205
    );

    lv_obj_t *configLabel =
        lv_label_create(configButton);

    lv_label_set_text(configLabel, "Save");
    lv_obj_center(configLabel);

    lv_obj_add_event_cb(
        configButton,
        hotspotConfigEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    updateHotspotStatus();
}

// ============================================================
// END OF PART 08 — SECTION 1/2
// ============================================================
// ============================================================
// HOTSPOT PAGE UPDATE
// ============================================================

static void updateHotspotPage()
{
    if (!hotspotPageInitialized) return;

    updateHotspotStatus();
}

// ============================================================
// CLOSE HOTSPOT PAGE
// ============================================================

static void closeHotspotPage()
{
    hotspotPageInitialized = false;

    hotspotStatusLabel = nullptr;
    hotspotSSIDLabel = nullptr;
    hotspotIPLabel = nullptr;
    hotspotClientLabel = nullptr;
    hotspotSSIDInput = nullptr;
    hotspotPasswordInput = nullptr;
}

// ============================================================
// INTERNET SHARING STATUS
// ============================================================

static lv_obj_t *internetSharingStatusLabel = nullptr;

static void updateInternetSharingStatus()
{
    if (!internetSharingStatusLabel) return;

    if (WiFiManagerPico::isInternetSharingActive()) {
        lv_label_set_text(
            internetSharingStatusLabel,
            "Internet sharing: ACTIVE"
        );
    } else {
        lv_label_set_text(
            internetSharingStatusLabel,
            "Internet sharing: INACTIVE"
        );
    }
}

// ============================================================
// INTERNET SHARING PAGE
// ============================================================

static void createInternetSharingPage()
{
    clearMainContent();

    internetSharingStatusLabel = createPicoLabel(
        mainContent,
        "Internet sharing: INACTIVE",
        10, 10, 290
    );

    lv_obj_t *info = createPicoLabel(
        mainContent,
        "Share the connected Wi-Fi internet\n"
        "with devices connected to PICO hotspot.",
        10, 48, 290,
        true
    );

    (void)info;

    lv_obj_t *hotspotButton =
        lv_button_create(mainContent);

    lv_obj_set_size(hotspotButton, 180, 40);

    lv_obj_align(
        hotspotButton,
        LV_ALIGN_TOP_LEFT,
        10, 112
    );

    lv_obj_t *hotspotLabel =
        lv_label_create(hotspotButton);

    lv_label_set_text(
        hotspotLabel,
        "Open Hotspot Settings"
    );

    lv_obj_center(hotspotLabel);

    lv_obj_add_event_cb(
        hotspotButton,
        [](lv_event_t *event) {
            (void)event;
            createHotspotPage();
        },
        LV_EVENT_CLICKED,
        nullptr
    );

    updateInternetSharingStatus();
}

// ============================================================
// UPDATE INTERNET SHARING PAGE
// ============================================================

static void updateInternetSharingPage()
{
    updateInternetSharingStatus();
}

// ============================================================
// END OF PART 08/18
// ============================================================

} // namespace PicoInternal
// ============================================================
// PART 09/18 — WI-FI REPEATER & DEVICE MANAGEMENT
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *repeaterStatusLabel = nullptr;
static lv_obj_t *repeaterSourceLabel = nullptr;
static lv_obj_t *repeaterClientLabel = nullptr;
static lv_obj_t *repeaterSSIDInput = nullptr;
static lv_obj_t *repeaterPasswordInput = nullptr;
static lv_obj_t *repeaterHotspotSSIDInput = nullptr;
static lv_obj_t *repeaterHotspotPasswordInput = nullptr;

static lv_obj_t *deviceListContainer = nullptr;
static lv_obj_t *deviceCountLabel = nullptr;

static bool repeaterPageInitialized = false;
static bool devicePageInitialized = false;

// ------------------------------------------------------------
// Update repeater status
// ------------------------------------------------------------

static void updateRepeaterStatus()
{
    if (!repeaterStatusLabel) return;

    if (WiFiManagerPico::isRepeaterEnabled()) {

        if (WiFiManagerPico::isRepeaterConnected()) {
            lv_label_set_text(
                repeaterStatusLabel,
                "Repeater: CONNECTED"
            );
        } else {
            lv_label_set_text(
                repeaterStatusLabel,
                "Repeater: CONNECTING..."
            );
        }

    } else {
        lv_label_set_text(
            repeaterStatusLabel,
            "Repeater: OFF"
        );
    }

    if (repeaterSourceLabel) {
        String source = "Source: ";
        source += WiFiManagerPico::getSSID();

        lv_label_set_text(
            repeaterSourceLabel,
            source.c_str()
        );
    }

    if (repeaterClientLabel) {
        String clients = "Connected devices: ";
        clients += String(
            WiFiManagerPico::getClientCount()
        );

        lv_label_set_text(
            repeaterClientLabel,
            clients.c_str()
        );
    }
}

// ------------------------------------------------------------
// Start repeater
// ------------------------------------------------------------

static void repeaterStartEvent(lv_event_t *event)
{
    (void)event;

    if (!repeaterSSIDInput ||
        !repeaterPasswordInput ||
        !repeaterHotspotSSIDInput ||
        !repeaterHotspotPasswordInput) {

        showError("Repeater inputs unavailable.");
        return;
    }

    const char *sourceSSID =
        lv_textarea_get_text(repeaterSSIDInput);

    const char *sourcePassword =
        lv_textarea_get_text(repeaterPasswordInput);

    const char *hotspotSSID =
        lv_textarea_get_text(repeaterHotspotSSIDInput);

    const char *hotspotPassword =
        lv_textarea_get_text(repeaterHotspotPasswordInput);

    if (!sourceSSID || strlen(sourceSSID) == 0 ||
        !sourcePassword ||
        !hotspotSSID || strlen(hotspotSSID) == 0 ||
        !hotspotPassword || strlen(hotspotPassword) < 8) {

        showError("Please check all repeater settings.");
        return;
    }

    if (WiFiManagerPico::startRepeater(
            sourceSSID,
            sourcePassword,
            hotspotSSID,
            hotspotPassword)) {

        showNotification("Repeater start requested.");

    } else {
        showError("Could not start repeater.");
    }

    updateRepeaterStatus();
}

// ------------------------------------------------------------
// Stop repeater
// ------------------------------------------------------------

static void repeaterStopEvent(lv_event_t *event)
{
    (void)event;

    WiFiManagerPico::stopRepeater();

    updateRepeaterStatus();

    showNotification("Repeater stop requested.");
}

// ------------------------------------------------------------
// Create repeater input
// ------------------------------------------------------------

static lv_obj_t *createRepeaterInput(
    lv_obj_t *parent,
    const char *placeholder,
    int y,
    bool passwordMode)
{
    lv_obj_t *input = lv_textarea_create(parent);

    lv_obj_set_size(input, 280, 36);

    lv_textarea_set_one_line(input, true);

    lv_textarea_set_password_mode(
        input,
        passwordMode
    );

    lv_textarea_set_placeholder_text(
        input,
        placeholder
    );

    lv_obj_align(
        input,
        LV_ALIGN_TOP_LEFT,
        10,
        y
    );

    return input;
}

// ------------------------------------------------------------
// Create repeater page
// ------------------------------------------------------------

static void createRepeaterPage()
{
    clearMainContent();

    repeaterPageInitialized = true;

    repeaterStatusLabel = createPicoLabel(
        mainContent,
        "Repeater: OFF",
        10, 4, 290
    );

    repeaterSourceLabel = createPicoLabel(
        mainContent,
        "Source: Not connected",
        10, 28, 290,
        true
    );

    repeaterSSIDInput = createRepeaterInput(
        mainContent,
        "Main Wi-Fi SSID",
        58,
        false
    );

    repeaterPasswordInput = createRepeaterInput(
        mainContent,
        "Main Wi-Fi password",
        100,
        true
    );

    repeaterHotspotSSIDInput = createRepeaterInput(
        mainContent,
        "PICO hotspot name",
        142,
        false
    );

    repeaterHotspotPasswordInput = createRepeaterInput(
        mainContent,
        "PICO hotspot password (8+)",
        184,
        true
    );

    // Start button
    lv_obj_t *startButton =
        lv_button_create(mainContent);

    lv_obj_set_size(startButton, 110, 38);

    lv_obj_align(
        startButton,
        LV_ALIGN_TOP_LEFT,
        10, 230
    );

    lv_obj_t *startLabel =
        lv_label_create(startButton);

    lv_label_set_text(startLabel, "Start Repeater");
    lv_obj_center(startLabel);

    lv_obj_add_event_cb(
        startButton,
        repeaterStartEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Stop button
    lv_obj_t *stopButton =
        lv_button_create(mainContent);

    lv_obj_set_size(stopButton, 110, 38);

    lv_obj_align(
        stopButton,
        LV_ALIGN_TOP_LEFT,
        130, 230
    );

    lv_obj_t *stopLabel =
        lv_label_create(stopButton);

    lv_label_set_text(stopLabel, "Stop");
    lv_obj_center(stopLabel);

    lv_obj_add_event_cb(
        stopButton,
        repeaterStopEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    updateRepeaterStatus();
}

// ============================================================
// END OF PART 09 — SECTION 1/2
// ============================================================

// ============================================================
// DEVICE MANAGEMENT
// ============================================================

// ------------------------------------------------------------
// Refresh connected device list
// ------------------------------------------------------------

static void refreshDeviceList()
{
    if (!deviceListContainer) return;

    lv_obj_clean(deviceListContainer);

    const int count =
        WiFiManagerPico::getClientCount();

    if (deviceCountLabel) {
        String text = "Connected devices: ";
        text += String(count);

        lv_label_set_text(
            deviceCountLabel,
            text.c_str()
        );
    }

    if (count <= 0) {
        lv_obj_t *emptyLabel =
            lv_label_create(deviceListContainer);

        lv_label_set_text(
            emptyLabel,
            "No connected devices."
        );

        return;
    }

    for (int i = 0; i < count; i++) {

        WiFiManagerPico::ClientInfo client{};

        if (!WiFiManagerPico::getClientInfo(
                i, client)) {
            continue;
        }

        char macText[24];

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

        String deviceText = "Device ";
        deviceText += String(i + 1);
        deviceText += ": ";
        deviceText += macText;
        deviceText += " | RSSI: ";
        deviceText += String(client.rssi);
        deviceText += " dBm";

        lv_obj_t *deviceLabel =
            lv_label_create(deviceListContainer);

        lv_label_set_text(
            deviceLabel,
            deviceText.c_str()
        );

        lv_obj_set_width(
            deviceLabel,
            LV_PCT(100)
        );
    }
}

// ------------------------------------------------------------
// Manual refresh event
// ------------------------------------------------------------

static void deviceRefreshEvent(lv_event_t *event)
{
    (void)event;

    refreshDeviceList();

    showNotification(
        "Device list refreshed."
    );
}

// ------------------------------------------------------------
// Create device management page
// ------------------------------------------------------------

static void createDeviceManagementPage()
{
    clearMainContent();

    devicePageInitialized = true;

    lv_obj_t *title = createPicoTitle(
        mainContent,
        "Connected Devices",
        10, 4, 290
    );

    (void)title;

    deviceCountLabel = createPicoLabel(
        mainContent,
        "Connected devices: 0",
        10, 42, 290
    );

    lv_obj_t *refreshButton =
        lv_button_create(mainContent);

    lv_obj_set_size(
        refreshButton,
        120, 36
    );

    lv_obj_align(
        refreshButton,
        LV_ALIGN_TOP_LEFT,
        10, 72
    );

    lv_obj_t *refreshLabel =
        lv_label_create(refreshButton);

    lv_label_set_text(
        refreshLabel,
        "Refresh List"
    );

    lv_obj_center(refreshLabel);

    lv_obj_add_event_cb(
        refreshButton,
        deviceRefreshEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    deviceListContainer =
        lv_obj_create(mainContent);

    lv_obj_set_size(
        deviceListContainer,
        290, 250
    );

    lv_obj_align(
        deviceListContainer,
        LV_ALIGN_TOP_LEFT,
        10, 116
    );

    lv_obj_set_flex_flow(
        deviceListContainer,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_scroll_dir(
        deviceListContainer,
        LV_DIR_VER
    );

    refreshDeviceList();
}

// ------------------------------------------------------------
// Update repeater and device pages
// ------------------------------------------------------------

static void updateRepeaterPage()
{
    if (repeaterPageInitialized) {
        updateRepeaterStatus();
    }

    if (devicePageInitialized) {
        refreshDeviceList();
    }
}

// ------------------------------------------------------------
// Close repeater page
// ------------------------------------------------------------

static void closeRepeaterPage()
{
    repeaterPageInitialized = false;

    repeaterStatusLabel = nullptr;
    repeaterSourceLabel = nullptr;
    repeaterClientLabel = nullptr;

    repeaterSSIDInput = nullptr;
    repeaterPasswordInput = nullptr;
    repeaterHotspotSSIDInput = nullptr;
    repeaterHotspotPasswordInput = nullptr;
}

// ------------------------------------------------------------
// Close device page
// ------------------------------------------------------------

static void closeDeviceManagementPage()
{
    devicePageInitialized = false;

    deviceListContainer = nullptr;
    deviceCountLabel = nullptr;
}

// ============================================================
// END OF PART 09/18
// ============================================================

} // namespace PicoInternal
// ============================================================
// PART 10/18 — FILE MANAGER
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *filePathLabel = nullptr;
static lv_obj_t *fileStatusLabel = nullptr;
static lv_obj_t *fileListPanel = nullptr;
static lv_obj_t *fileInfoLabel = nullptr;

static String currentFilePath = "/PICO";
static String selectedFilePath = "";
static bool filePageInitialized = false;

static constexpr uint16_t FILE_LIST_ROW_HEIGHT = 38;

// ------------------------------------------------------------
// Update file manager status
// ------------------------------------------------------------

static void updateFileStatus()
{
    if (!fileStatusLabel) return;

    if (PicoStorage::isReady()) {
        lv_label_set_text(
            fileStatusLabel,
            "Storage: Ready"
        );
    } else {
        lv_label_set_text(
            fileStatusLabel,
            "Storage: Not available"
        );
    }
}

// ------------------------------------------------------------
// Update current path
// ------------------------------------------------------------

static void updateFilePathLabel()
{
    if (!filePathLabel) return;

    lv_label_set_text(
        filePathLabel,
        currentFilePath.c_str()
    );
}

// ------------------------------------------------------------
// Format file size
// ------------------------------------------------------------

static String formatFileSize(uint64_t bytes)
{
    if (bytes < 1024ULL) {
        return String(bytes) + " B";
    }

    if (bytes < 1024ULL * 1024ULL) {
        return String(bytes / 1024.0, 1) + " KB";
    }

    if (bytes < 1024ULL * 1024ULL * 1024ULL) {
        return String(
            bytes / (1024.0 * 1024.0),
            1
        ) + " MB";
    }

    return String(
        bytes / (1024.0 * 1024.0 * 1024.0),
        2
    ) + " GB";
}

// ------------------------------------------------------------
// Join folder and entry name safely
// ------------------------------------------------------------

static String joinFilePath(
    const String &folder,
    const char *name)
{
    if (!name || !name[0]) return "";

    String result = folder;

    if (!result.endsWith("/")) {
        result += "/";
    }

    result += name;

    if (result.length() >= MAX_PATH_LENGTH) {
        return "";
    }

    return result;
}

// ------------------------------------------------------------
// Open selected directory
// ------------------------------------------------------------

static void openFileDirectory(const String &path)
{
    if (!PicoStorage::isReady()) {
        showError("Storage is not ready.");
        return;
    }

    if (!path.startsWith("/PICO")) {
        showError("Access outside PICO storage denied.");
        return;
    }

    currentFilePath = path;
    selectedFilePath = "";

    refreshFileList();
    updateFilePathLabel();
}

// ------------------------------------------------------------
// Navigate to parent directory
// ------------------------------------------------------------

static void fileBackFolderEvent(lv_event_t *event)
{
    (void)event;

    if (currentFilePath == "/PICO") {
        showNotification("Already at PICO root.");
        return;
    }

    int slash = currentFilePath.lastIndexOf('/');

    if (slash <= 0) {
        currentFilePath = "/PICO";
    } else {
        currentFilePath =
            currentFilePath.substring(0, slash);

        if (!currentFilePath.startsWith("/PICO")) {
            currentFilePath = "/PICO";
        }
    }

    selectedFilePath = "";

    refreshFileList();
    updateFilePathLabel();
}

// ------------------------------------------------------------
// Select a file or directory
// ------------------------------------------------------------

static void selectFileEntry(
    const String &path,
    bool isDirectory,
    uint64_t size)
{
    selectedFilePath = path;

    if (fileInfoLabel) {

        String info;

        if (isDirectory) {
            info = "Selected folder:\n";
        } else {
            info = "Selected file:\n";
        }

        info += path;

        if (!isDirectory) {
            info += "\nSize: ";
            info += formatFileSize(size);
        }

        lv_label_set_text(
            fileInfoLabel,
            info.c_str()
        );
    }
}

// ------------------------------------------------------------
// File row event data
// ------------------------------------------------------------

struct FileRowEventData {
    char path[MAX_PATH_LENGTH];
    bool isDirectory;
    uint64_t size;
};

// ------------------------------------------------------------
// File row click callback
// ------------------------------------------------------------

static void fileRowEvent(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    auto *data =
        static_cast<FileRowEventData *>(
            lv_event_get_user_data(event)
        );

    if (!data) return;

    if (data->isDirectory) {
        openFileDirectory(String(data->path));
    } else {
        selectFileEntry(
            String(data->path),
            false,
            data->size
        );
    }
}

// ------------------------------------------------------------
// Create one file row
// ------------------------------------------------------------

static void createFileRow(
    const PicoStorage::FileInfo &entry)
{
    if (!fileListPanel) return;

    String fullPath = joinFilePath(
        currentFilePath,
        entry.name
    );

    if (fullPath.isEmpty()) return;

    lv_obj_t *row = lv_button_create(fileListPanel);

    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, FILE_LIST_ROW_HEIGHT);

    lv_obj_t *label = lv_label_create(row);

    String rowText;

    if (entry.isDirectory) {
        rowText = "[DIR] ";
    } else {
        rowText = "[FILE] ";
    }

    rowText += entry.name;

    if (!entry.isDirectory) {
        rowText += "  ";
        rowText += formatFileSize(entry.size);
    }

    lv_label_set_text(label, rowText.c_str());
    lv_obj_align(
        label,
        LV_ALIGN_LEFT_MID,
        8, 0
    );

    auto *data = new FileRowEventData{};

    strlcpy(
        data->path,
        fullPath.c_str(),
        sizeof(data->path)
    );

    data->isDirectory = entry.isDirectory;
    data->size = entry.size;

    lv_obj_add_event_cb(
        row,
        fileRowEvent,
        LV_EVENT_CLICKED,
        data
    );

    lv_obj_add_event_cb(
        row,
        [](lv_event_t *event) {
            if (lv_event_get_code(event) == LV_EVENT_DELETE) {
                auto *rowData =
                    static_cast<FileRowEventData *>(
                        lv_event_get_user_data(event)
                    );

                delete rowData;
            }
        },
        LV_EVENT_DELETE,
        data
    );
}

// ============================================================
// END OF PART 10 — SECTION 1/2
// ============================================================

// ============================================================
// REFRESH FILE LIST
// ============================================================

static void refreshFileList()
{
    if (!fileListPanel) return;

    lv_obj_clean(fileListPanel);

    if (!PicoStorage::isReady()) {
        showError("SD card is not ready.");
        return;
    }

    const int count =
        PicoStorage::getEntryCount(
            currentFilePath.c_str()
        );

    if (count <= 0) {
        lv_obj_t *emptyLabel =
            lv_label_create(fileListPanel);

        lv_label_set_text(
            emptyLabel,
            "This folder is empty."
        );

        return;
    }

    for (int i = 0; i < count; i++) {

        PicoStorage::FileInfo entry{};

        if (!PicoStorage::getEntry(
                currentFilePath.c_str(),
                (uint16_t)i,
                entry)) {
            continue;
        }

        createFileRow(entry);
    }
}

// ============================================================
// CREATE FOLDER
// ============================================================

static void createFolderEvent(lv_event_t *event)
{
    (void)event;

    if (!PicoStorage::isReady()) {
        showError("SD card is not ready.");
        return;
    }

    String folderName =
        "NewFolder_" + String(millis());

    String folderPath =
        joinFilePath(
            currentFilePath,
            folderName.c_str()
        );

    if (folderPath.isEmpty()) {
        showError("Folder path is too long.");
        return;
    }

    if (PicoStorage::createFolder(
            folderPath.c_str())) {

        showNotification("Folder created.");
        refreshFileList();

    } else {
        showError("Could not create folder.");
    }
}

// ============================================================
// DELETE SELECTED FILE
// ============================================================

static void deleteSelectedFileEvent(lv_event_t *event)
{
    (void)event;

    if (selectedFilePath.isEmpty()) {
        showNotification("Select a file first.");
        return;
    }

    if (!PicoStorage::fileExists(
            selectedFilePath.c_str())) {

        showError("Selected file not found.");
        return;
    }

    // Deletion is limited to files in this operation.
    // Folder deletion is handled separately.
    if (PicoStorage::deleteFile(
            selectedFilePath.c_str())) {

        selectedFilePath = "";

        showNotification("File deleted.");
        refreshFileList();

        if (fileInfoLabel) {
            lv_label_set_text(
                fileInfoLabel,
                "No file selected."
            );
        }

    } else {
        showError("Could not delete file.");
    }
}

// ============================================================
// RENAME SELECTED FILE
// ============================================================

static void renameSelectedFileEvent(lv_event_t *event)
{
    (void)event;

    if (selectedFilePath.isEmpty()) {
        showNotification("Select a file first.");
        return;
    }

    int slash = selectedFilePath.lastIndexOf('/');

    if (slash < 0) return;

    String folder =
        selectedFilePath.substring(0, slash + 1);

    String newName =
        "Renamed_" + String(millis());

    String newPath = folder + newName;

    if (PicoStorage::renameFile(
            selectedFilePath.c_str(),
            newPath.c_str())) {

        selectedFilePath = newPath;

        showNotification("File renamed.");
        refreshFileList();

    } else {
        showError("Could not rename file.");
    }
}

// ============================================================
// FILE STORAGE INFORMATION
// ============================================================

static void updateFileStorageInformation()
{
    if (!fileInfoLabel) return;

    PicoStorage::StorageInfo info{};

    if (!PicoStorage::getStorageInfo(info)) {
        lv_label_set_text(
            fileInfoLabel,
            "Storage information unavailable."
        );

        return;
    }

    String text = "SD Storage\n";

    text += "Total: ";
    text += formatFileSize(info.totalBytes);

    text += "\nUsed: ";
    text += formatFileSize(info.usedBytes);

    text += "\nFree: ";
    text += formatFileSize(info.freeBytes);

    lv_label_set_text(
        fileInfoLabel,
        text.c_str()
    );
}

// ============================================================
// FILE MANAGER BUTTON CALLBACKS
// ============================================================

static void fileRefreshEvent(lv_event_t *event)
{
    (void)event;

    refreshFileList();
    updateFilePathLabel();

    showNotification("File list refreshed.");
}

static void fileStorageInfoEvent(lv_event_t *event)
{
    (void)event;

    updateFileStorageInformation();
}

// ============================================================
// CREATE FILE MANAGER PAGE
// ============================================================

static void createFileManagerPage()
{
    clearMainContent();

    filePageInitialized = true;

    fileStatusLabel = createPicoLabel(
        mainContent,
        "Storage: Checking...",
        10, 2, 290,
        true
    );

    filePathLabel = createPicoLabel(
        mainContent,
        "/PICO",
        10, 26, 290
    );

    // Back folder
    lv_obj_t *backButton =
        lv_button_create(mainContent);

    lv_obj_set_size(backButton, 65, 32);

    lv_obj_align(
        backButton,
        LV_ALIGN_TOP_LEFT,
        8, 52
    );

    lv_obj_t *backLabel =
        lv_label_create(backButton);

    lv_label_set_text(backLabel, "Up");
    lv_obj_center(backLabel);

    lv_obj_add_event_cb(
        backButton,
        fileBackFolderEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Refresh
    lv_obj_t *refreshButton =
        lv_button_create(mainContent);

    lv_obj_set_size(refreshButton, 75, 32);

    lv_obj_align(
        refreshButton,
        LV_ALIGN_TOP_LEFT,
        80, 52
    );

    lv_obj_t *refreshLabel =
        lv_label_create(refreshButton);

    lv_label_set_text(refreshLabel, "Refresh");
    lv_obj_center(refreshLabel);

    lv_obj_add_event_cb(
        refreshButton,
        fileRefreshEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Create folder
    lv_obj_t *folderButton =
        lv_button_create(mainContent);

    lv_obj_set_size(folderButton, 95, 32);

    lv_obj_align(
        folderButton,
        LV_ALIGN_TOP_LEFT,
        162, 52
    );

    lv_obj_t *folderLabel =
        lv_label_create(folderButton);

    lv_label_set_text(folderLabel, "New Folder");
    lv_obj_center(folderLabel);

    lv_obj_add_event_cb(
        folderButton,
        createFolderEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // File list
    fileListPanel = lv_obj_create(mainContent);

    lv_obj_set_size(
        fileListPanel,
        290, 190
    );

    lv_obj_align(
        fileListPanel,
        LV_ALIGN_TOP_LEFT,
        10, 92
    );

    lv_obj_set_flex_flow(
        fileListPanel,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_scroll_dir(
        fileListPanel,
        LV_DIR_VER
    );

    // Selected file / storage info
    fileInfoLabel = createPicoLabel(
        mainContent,
        "No file selected.",
        10, 290, 290,
        true
    );

    // Delete
    lv_obj_t *deleteButton =
        lv_button_create(mainContent);

    lv_obj_set_size(deleteButton, 85, 34);

    lv_obj_align(
        deleteButton,
        LV_ALIGN_TOP_LEFT,
        10, 370
    );

    lv_obj_t *deleteLabel =
        lv_label_create(deleteButton);

    lv_label_set_text(deleteLabel, "Delete");
    lv_obj_center(deleteLabel);

    lv_obj_add_event_cb(
        deleteButton,
        deleteSelectedFileEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Rename
    lv_obj_t *renameButton =
        lv_button_create(mainContent);

    lv_obj_set_size(renameButton, 85, 34);

    lv_obj_align(
        renameButton,
        LV_ALIGN_TOP_LEFT,
        102, 370
    );

    lv_obj_t *renameLabel =
        lv_label_create(renameButton);

    lv_label_set_text(renameLabel, "Rename");
    lv_obj_center(renameLabel);

    lv_obj_add_event_cb(
        renameButton,
        renameSelectedFileEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    // Storage information
    lv_obj_t *infoButton =
        lv_button_create(mainContent);

    lv_obj_set_size(infoButton, 95, 34);

    lv_obj_align(
        infoButton,
        LV_ALIGN_TOP_LEFT,
        194, 370
    );

    lv_obj_t *infoLabel =
        lv_label_create(infoButton);

    lv_label_set_text(infoLabel, "SD Info");
    lv_obj_center(infoLabel);

    lv_obj_add_event_cb(
        infoButton,
        fileStorageInfoEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    updateFileStatus();
    updateFilePathLabel();
    refreshFileList();
}

// ============================================================
// UPDATE FILE MANAGER
// ============================================================

static void updateFileManager()
{
    if (!filePageInitialized) return;

    updateFileStatus();
}

// ============================================================
// CLOSE FILE MANAGER
// ============================================================

static void closeFileManagerPage()
{
    filePageInitialized = false;

    filePathLabel = nullptr;
    fileStatusLabel = nullptr;
    fileListPanel = nullptr;
    fileInfoLabel = nullptr;

    selectedFilePath = "";
}

// ============================================================
// END OF PART 10/18
// ============================================================

} // namespace PicoInternal
// ============================================================
// PART 11/18 — ON-SCREEN KEYBOARD
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *keyboardPanel = nullptr;
static lv_obj_t *keyboardTarget = nullptr;
static lv_obj_t *keyboardStatusLabel = nullptr;

static bool keyboardVisible = false;
static bool keyboardShiftEnabled = false;
static bool keyboardSymbolsEnabled = false;

static String keyboardInputBuffer = "";

// ------------------------------------------------------------
// Keyboard target management
// ------------------------------------------------------------

static void setKeyboardTarget(lv_obj_t *target)
{
    keyboardTarget = target;

    if (target) {
        const char *text = lv_textarea_get_text(target);
        keyboardInputBuffer = text ? text : "";
    } else {
        keyboardInputBuffer = "";
    }
}

// ------------------------------------------------------------
// Update keyboard status
// ------------------------------------------------------------

static void updateKeyboardStatus()
{
    if (!keyboardStatusLabel) return;

    lv_label_set_text(
        keyboardStatusLabel,
        keyboardSymbolsEnabled
            ? "Keyboard: Symbols"
            : "Keyboard: English"
    );
}

// ------------------------------------------------------------
// Insert character
// ------------------------------------------------------------

static void keyboardInsertText(const char *text)
{
    if (!keyboardTarget || !text) return;

    lv_textarea_add_text(
        keyboardTarget,
        text
    );

    keyboardInputBuffer =
        lv_textarea_get_text(keyboardTarget);
}

// ------------------------------------------------------------
// Backspace
// ------------------------------------------------------------

static void keyboardBackspace()
{
    if (!keyboardTarget) return;

    lv_textarea_delete_char(keyboardTarget);

    keyboardInputBuffer =
        lv_textarea_get_text(keyboardTarget);
}

// ------------------------------------------------------------
// Clear input
// ------------------------------------------------------------

static void keyboardClear()
{
    if (!keyboardTarget) return;

    lv_textarea_set_text(
        keyboardTarget,
        ""
    );

    keyboardInputBuffer = "";
}

// ------------------------------------------------------------
// Hide keyboard
// ------------------------------------------------------------

static void hideKeyboard()
{
    if (keyboardPanel) {
        lv_obj_add_flag(
            keyboardPanel,
            LV_OBJ_FLAG_HIDDEN
        );
    }

    keyboardVisible = false;
}

// ------------------------------------------------------------
// Show keyboard
// ------------------------------------------------------------

static void showKeyboard(lv_obj_t *target)
{
    if (!keyboardPanel) return;

    setKeyboardTarget(target);

    lv_obj_clear_flag(
        keyboardPanel,
        LV_OBJ_FLAG_HIDDEN
    );

    keyboardVisible = true;

    updateKeyboardStatus();
}

// ------------------------------------------------------------
// Keyboard key event data
// ------------------------------------------------------------

struct KeyboardKeyData {
    char text[8];
    bool special;
};

// ------------------------------------------------------------
// Keyboard key event
// ------------------------------------------------------------

static void keyboardKeyEvent(lv_event_t *event)
{
    auto *data =
        static_cast<KeyboardKeyData *>(
            lv_event_get_user_data(event)
        );

    if (!data) return;

    if (strcmp(data->text, "BACK") == 0) {
        keyboardBackspace();
        return;
    }

    if (strcmp(data->text, "SPACE") == 0) {
        keyboardInsertText(" ");
        return;
    }

    if (strcmp(data->text, "ENTER") == 0) {
        keyboardInsertText("\n");
        return;
    }

    if (strcmp(data->text, "CLEAR") == 0) {
        keyboardClear();
        return;
    }

    if (strcmp(data->text, "SHIFT") == 0) {
        keyboardShiftEnabled = !keyboardShiftEnabled;
        updateKeyboardStatus();
        return;
    }

    if (strcmp(data->text, "SYMBOL") == 0) {
        keyboardSymbolsEnabled = !keyboardSymbolsEnabled;
        updateKeyboardStatus();
        return;
    }

    if (strcmp(data->text, "DONE") == 0) {
        hideKeyboard();
        return;
    }

    char output[8] = {0};

    strlcpy(
        output,
        data->text,
        sizeof(output)
    );

    if (keyboardShiftEnabled &&
        output[0] >= 'a' &&
        output[0] <= 'z') {

        output[0] =
            (char)(output[0] - 'a' + 'A');
    }

    keyboardInsertText(output);
}

// ------------------------------------------------------------
// Create keyboard key
// ------------------------------------------------------------

static lv_obj_t *createKeyboardKey(
    lv_obj_t *parent,
    const char *text,
    int width,
    int height)
{
    lv_obj_t *button = lv_button_create(parent);

    lv_obj_set_size(
        button,
        width,
        height
    );

    lv_obj_t *label = lv_label_create(button);

    lv_label_set_text(label, text);
    lv_obj_center(label);

    auto *data = new KeyboardKeyData{};

    strlcpy(
        data->text,
        text,
        sizeof(data->text)
    );

    lv_obj_add_event_cb(
        button,
        keyboardKeyEvent,
        LV_EVENT_CLICKED,
        data
    );

    lv_obj_add_event_cb(
        button,
        [](lv_event_t *event) {
            if (lv_event_get_code(event) == LV_EVENT_DELETE) {
                auto *keyData =
                    static_cast<KeyboardKeyData *>(
                        lv_event_get_user_data(event)
                    );

                delete keyData;
            }
        },
        LV_EVENT_DELETE,
        data
    );

    return button;
}

// ============================================================
// END OF PART 11 — SECTION 1/2
// ============================================================
// ============================================================
// CREATE KEYBOARD ROW
// ============================================================

static void createKeyboardRow(
    lv_obj_t *parent,
    const char **keys,
    uint8_t count,
    int keyWidth,
    int keyHeight)
{
    lv_obj_t *row = lv_obj_create(parent);

    lv_obj_set_size(
        row,
        LV_PCT(100),
        keyHeight + 4
    );

    lv_obj_set_flex_flow(
        row,
        LV_FLEX_FLOW_ROW
    );

    lv_obj_set_style_pad_all(
        row, 0, 0
    );

    lv_obj_set_style_pad_column(
        row, 3, 0
    );

    for (uint8_t i = 0; i < count; i++) {
        createKeyboardKey(
            row,
            keys[i],
            keyWidth,
            keyHeight
        );
    }
}

// ============================================================
// CREATE FULL KEYBOARD
// ============================================================

static void createKeyboardInterface()
{
    if (keyboardPanel) return;

    keyboardPanel = lv_obj_create(screenRoot);

    lv_obj_set_size(
        keyboardPanel,
        320, 210
    );

    lv_obj_align(
        keyboardPanel,
        LV_ALIGN_BOTTOM_MID,
        0, 0
    );

    lv_obj_set_style_bg_color(
        keyboardPanel,
        lv_color_hex(0x18202B),
        0
    );

    lv_obj_set_style_bg_opa(
        keyboardPanel,
        LV_OPA_COVER,
        0
    );

    lv_obj_set_style_radius(
        keyboardPanel,
        10,
        0
    );

    lv_obj_set_style_pad_all(
        keyboardPanel,
        5,
        0
    );

    keyboardStatusLabel = lv_label_create(
        keyboardPanel
    );

    lv_label_set_text(
        keyboardStatusLabel,
        "Keyboard: English"
    );

    lv_obj_align(
        keyboardStatusLabel,
        LV_ALIGN_TOP_LEFT,
        4, 2
    );

    lv_obj_t *keyArea = lv_obj_create(
        keyboardPanel
    );

    lv_obj_set_size(
        keyArea,
        LV_PCT(100),
        165
    );

    lv_obj_align(
        keyArea,
        LV_ALIGN_TOP_LEFT,
        0, 25
    );

    lv_obj_set_flex_flow(
        keyArea,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_all(
        keyArea,
        0,
        0
    );

    lv_obj_set_style_pad_row(
        keyArea,
        2,
        0
    );

    static const char *row1[] = {
        "q","w","e","r","t","y","u","i","o","p"
    };

    static const char *row2[] = {
        "a","s","d","f","g","h","j","k","l"
    };

    static const char *row3[] = {
        "SHIFT","z","x","c","v","b","n","m","BACK"
    };

    static const char *row4[] = {
        "SYMBOL","SPACE","ENTER","CLEAR","DONE"
    };

    createKeyboardRow(
        keyArea, row1, 10, 27, 32
    );

    createKeyboardRow(
        keyArea, row2, 9, 29, 32
    );

    createKeyboardRow(
        keyArea, row3, 9, 31, 32
    );

    createKeyboardRow(
        keyArea, row4, 5, 57, 32
    );

    lv_obj_add_flag(
        keyboardPanel,
        LV_OBJ_FLAG_HIDDEN
    );

    keyboardVisible = false;
}

// ============================================================
// KEYBOARD TARGET FOCUS EVENT
// ============================================================

static void keyboardTextAreaEvent(lv_event_t *event)
{
    if (lv_event_get_code(event) != LV_EVENT_FOCUSED) {
        return;
    }

    lv_obj_t *target =
        lv_event_get_target(event);

    showKeyboard(target);
}

// ============================================================
// ATTACH KEYBOARD TO TEXT AREA
// ============================================================

static void attachKeyboardToTextArea(
    lv_obj_t *textArea)
{
    if (!textArea) return;

    lv_obj_add_event_cb(
        textArea,
        keyboardTextAreaEvent,
        LV_EVENT_FOCUSED,
        nullptr
    );
}

// ============================================================
// UPDATE KEYBOARD
// ============================================================

static void updateKeyboard()
{
    if (!keyboardVisible || !keyboardPanel) {
        return;
    }

    if (!keyboardTarget) {
        hideKeyboard();
        return;
    }

    if (!lv_obj_is_valid(keyboardTarget)) {
        keyboardTarget = nullptr;
        hideKeyboard();
    }
}

// ============================================================
// DESTROY KEYBOARD
// ============================================================

static void destroyKeyboardInterface()
{
    if (keyboardPanel) {
        lv_obj_delete(keyboardPanel);
        keyboardPanel = nullptr;
    }

    keyboardTarget = nullptr;
    keyboardStatusLabel = nullptr;

    keyboardVisible = false;
    keyboardShiftEnabled = false;
    keyboardSymbolsEnabled = false;

    keyboardInputBuffer = "";
}

// ============================================================
// END OF PART 11/18
// ============================================================

} // namespace PicoInternal
// ============================================================
// PART 12/18 — DUAL AI AGENT
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *aiProviderLabel = nullptr;
static lv_obj_t *aiModelLabel = nullptr;
static lv_obj_t *aiStatusLabel = nullptr;
static lv_obj_t *aiTaskLabel = nullptr;

static bool aiSystemInitialized = false;
static bool aiPrimaryAvailable = false;
static bool aiSecondaryAvailable = false;

static uint32_t aiRequestStartedAt = 0;
static uint32_t aiRequestTimeoutMs = 30000;

// ------------------------------------------------------------
// AI provider names
// ------------------------------------------------------------

static const char *getAIProviderName(AIProvider provider)
{
    switch (provider) {
        case AIProvider::OPENAI:
            return "OpenAI";

        case AIProvider::GEMINI:
            return "Google Gemini";

        case AIProvider::LOCAL:
            return "Local AI";

        default:
            return "Not configured";
    }
}

// ------------------------------------------------------------
// AI task names
// ------------------------------------------------------------

static const char *getAITaskName(AITaskType task)
{
    switch (task) {
        case AITaskType::CHAT:
            return "Chat";

        case AITaskType::SEARCH:
            return "Search";

        case AITaskType::CODE:
            return "Code";

        case AITaskType::STUDY:
            return "Study";

        case AITaskType::DEVICE_CONTROL:
            return "Device Control";

        default:
            return "General";
    }
}

// ------------------------------------------------------------
// Update AI status
// ------------------------------------------------------------

static void updateAIStatus()
{
    if (!aiStatusLabel) return;

    if (aiState.status == AIRequestStatus::IDLE) {
        lv_label_set_text(
            aiStatusLabel,
            "AI: Ready"
        );
    }
    else if (aiState.status == AIRequestStatus::PROCESSING) {
        lv_label_set_text(
            aiStatusLabel,
            "AI: Processing..."
        );
    }
    else if (aiState.status == AIRequestStatus::SUCCESS) {
        lv_label_set_text(
            aiStatusLabel,
            "AI: Response received"
        );
    }
    else if (aiState.status == AIRequestStatus::ERROR) {
        lv_label_set_text(
            aiStatusLabel,
            "AI: Error"
        );
    }
}

// ------------------------------------------------------------
// Update provider information
// ------------------------------------------------------------

static void updateAIProviderInformation()
{
    if (aiProviderLabel) {
        String text = "Provider: ";

        text += getAIProviderName(
            aiConfig.provider
        );

        lv_label_set_text(
            aiProviderLabel,
            text.c_str()
        );
    }

    if (aiModelLabel) {
        String text = "Model: ";

        text += aiConfig.modelName;

        lv_label_set_text(
            aiModelLabel,
            text.c_str()
        );
    }
}

// ------------------------------------------------------------
// Check AI network availability
// ------------------------------------------------------------

static bool isAIInternetAvailable()
{
    return WiFiManagerPico::isConnected();
}

// ------------------------------------------------------------
// Validate AI configuration
// ------------------------------------------------------------

static bool validateAIConfiguration()
{
    if (!isAIInternetAvailable()) {
        showError("Connect Wi-Fi before using cloud AI.");
        return false;
    }

    if (aiConfig.provider == AIProvider::LOCAL) {
        showNotification(
            "Local AI requires a supported external runtime."
        );
        return false;
    }

    if (aiConfig.modelName.isEmpty()) {
        showError("AI model is not configured.");
        return false;
    }

    if (aiConfig.apiKey.isEmpty()) {
        showError("AI API key is not configured.");
        return false;
    }

    return true;
}

// ------------------------------------------------------------
// Select primary AI provider
// ------------------------------------------------------------

static void selectPrimaryAI(AIProvider provider)
{
    aiConfig.provider = provider;

    updateAIProviderInformation();

    showNotification(
        "Primary AI provider selected."
    );
}

// ------------------------------------------------------------
// Select secondary AI provider
// ------------------------------------------------------------

static void selectSecondaryAI(AIProvider provider)
{
    aiConfig.secondaryProvider = provider;

    showNotification(
        "Secondary AI provider selected."
    );
}

// ------------------------------------------------------------
// Set AI task
// ------------------------------------------------------------

static void setAITask(AITaskType task)
{
    aiState.currentTask = task;

    if (aiTaskLabel) {
        String text = "Task: ";
        text += getAITaskName(task);

        lv_label_set_text(
            aiTaskLabel,
            text.c_str()
        );
    }
}

// ------------------------------------------------------------
// Start AI request state
// ------------------------------------------------------------

static bool beginAIRequest(AITaskType task)
{
    if (aiRequestPending) {
        showNotification(
            "An AI request is already running."
        );
        return false;
    }

    if (!validateAIConfiguration()) {
        return false;
    }

    aiRequestPending = true;

    aiState.status = AIRequestStatus::PROCESSING;

    aiRequestStartedAt = millis();

    setAITask(task);

    updateAIStatus();

    updatePicoCoreVisual(true);

    return true;
}

// ============================================================
// END OF PART 12 — SECTION 1/2
// ============================================================
// ============================================================
// PART 12/18 — DUAL AI AGENT
// SECTION 2/2
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// Dual agent runtime state
// ------------------------------------------------------------

static bool aiUsingSecondary = false;
static bool aiPrimaryFailed = false;
static bool aiSecondaryFailed = false;

static AIProvider activeAIProvider;
static uint8_t aiRetryCount = 0;

static constexpr uint8_t AI_MAX_RETRIES = 1;

// ------------------------------------------------------------
// Check provider availability
// ------------------------------------------------------------

static bool isAIProviderAvailable(AIProvider provider)
{
    if (!WiFiManagerPico::isConnected()) {
        return false;
    }

    if (provider == AIProvider::LOCAL) {
        return false;
    }

    return true;
}

// ------------------------------------------------------------
// Prepare primary agent
// ------------------------------------------------------------

static bool preparePrimaryAgent()
{
    if (!isAIProviderAvailable(aiConfig.provider)) {
        aiPrimaryAvailable = false;
        return false;
    }

    activeAIProvider = aiConfig.provider;

    aiUsingSecondary = false;
    aiPrimaryFailed = false;

    aiPrimaryAvailable = true;

    return true;
}

// ------------------------------------------------------------
// Prepare secondary agent
// ------------------------------------------------------------

static bool prepareSecondaryAgent()
{
    if (!isAIProviderAvailable(aiConfig.secondaryProvider)) {
        aiSecondaryAvailable = false;
        return false;
    }

    if (aiConfig.secondaryProvider == aiConfig.provider) {
        aiSecondaryAvailable = false;
        return false;
    }

    aiSecondaryAvailable = true;

    return true;
}

// ------------------------------------------------------------
// Switch to secondary agent
// ------------------------------------------------------------

static bool switchToSecondaryAgent()
{
    if (!aiSecondaryAvailable || aiSecondaryFailed) {
        return false;
    }

    activeAIProvider = aiConfig.secondaryProvider;

    aiUsingSecondary = true;

    aiRetryCount++;

    showNotification(
        "Switching to secondary AI."
    );

    return true;
}

// ------------------------------------------------------------
// Reset dual agent state
// ------------------------------------------------------------

static void resetDualAgentState()
{
    aiUsingSecondary = false;

    aiPrimaryFailed = false;
    aiSecondaryFailed = false;

    aiPrimaryAvailable = false;
    aiSecondaryAvailable = false;

    aiRetryCount = 0;
}

// ------------------------------------------------------------
// Prepare dual AI request
// ------------------------------------------------------------

static bool prepareDualAIRequest(AITaskType task)
{
    resetDualAgentState();

    if (!beginAIRequest(task)) {
        return false;
    }

    if (!preparePrimaryAgent()) {
        aiPrimaryFailed = true;

        if (!prepareSecondaryAgent() ||
            !switchToSecondaryAgent()) {

            aiState.status = AIRequestStatus::ERROR;
            aiRequestPending = false;

            updateAIStatus();
            updatePicoCoreVisual(false);

            showError(
                "No available AI provider."
            );

            return false;
        }
    }
    else {
        prepareSecondaryAgent();
    }

    return true;
}

// ------------------------------------------------------------
// Handle primary agent failure
// ------------------------------------------------------------

static bool handlePrimaryAgentFailure()
{
    aiPrimaryFailed = true;

    if (!prepareSecondaryAgent()) {
        return false;
    }

    return switchToSecondaryAgent();
}

// ------------------------------------------------------------
// Handle secondary agent failure
// ------------------------------------------------------------

static void handleSecondaryAgentFailure()
{
    aiSecondaryFailed = true;

    aiState.status = AIRequestStatus::ERROR;

    aiRequestPending = false;

    updateAIStatus();

    updatePicoCoreVisual(false);

    showError(
        "Both AI agents are unavailable."
    );
}

// ------------------------------------------------------------
// Complete AI request
// ------------------------------------------------------------

static void completeDualAIRequest(bool success)
{
    if (!aiRequestPending) {
        return;
    }

    if (success) {
        aiState.status = AIRequestStatus::SUCCESS;

        showNotification(
            aiUsingSecondary
                ? "Secondary AI completed the request."
                : "Primary AI completed the request."
        );
    }
    else {
        aiState.status = AIRequestStatus::ERROR;

        showError(
            "AI request failed."
        );
    }

    aiRequestPending = false;

    updateAIStatus();

    updatePicoCoreVisual(false);
}

// ------------------------------------------------------------
// AI request timeout handler
// ------------------------------------------------------------

static void processAIRequestTimeout()
{
    if (!aiRequestPending) {
        return;
    }

    if (millis() - aiRequestStartedAt <
        aiRequestTimeoutMs) {
        return;
    }

    if (!aiUsingSecondary &&
        aiRetryCount < AI_MAX_RETRIES &&
        handlePrimaryAgentFailure()) {

        aiRequestStartedAt = millis();

        updateAIStatus();

        return;
    }

    if (aiUsingSecondary) {
        handleSecondaryAgentFailure();
    }
    else {
        completeDualAIRequest(false);
    }
}

// ------------------------------------------------------------
// Initialize dual AI system
// ------------------------------------------------------------

static void initializeDualAISystem()
{
    resetDualAgentState();

    aiSystemInitialized = true;

    aiState.status = AIRequestStatus::IDLE;

    aiRequestPending = false;

    updateAIStatus();

    updateAIProviderInformation();
}

// ------------------------------------------------------------
// Update dual AI system
// ------------------------------------------------------------

static void updateDualAISystem()
{
    if (!aiSystemInitialized) {
        return;
    }

    processAIRequestTimeout();
}

// ============================================================
// END OF PART 12/18
// ============================================================

// ============================================================
// PART 13/18 — VOICE ASSISTANT & AI CHAT
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *voiceStatusLabel = nullptr;
static lv_obj_t *voiceButton = nullptr;
static lv_obj_t *aiChatHistory = nullptr;
static lv_obj_t *aiChatInput = nullptr;
static lv_obj_t *aiSendButton = nullptr;
static lv_obj_t *aiAgentStatus = nullptr;

static bool voiceSystemInitialized = false;
static bool voiceHardwareAvailable = false;
static bool voiceListeningEnabled = false;

static uint32_t lastVoiceActivity = 0;

// ------------------------------------------------------------
// Voice status display
// ------------------------------------------------------------

static void updateVoiceStatus()
{
    if (!voiceStatusLabel) return;

    switch (voiceState.status) {

        case VoiceStatus::IDLE:
            lv_label_set_text(
                voiceStatusLabel,
                "Voice: Ready"
            );
            break;

        case VoiceStatus::LISTENING:
            lv_label_set_text(
                voiceStatusLabel,
                "Voice: Listening..."
            );
            break;

        case VoiceStatus::PROCESSING:
            lv_label_set_text(
                voiceStatusLabel,
                "Voice: Processing..."
            );
            break;

        case VoiceStatus::SPEAKING:
            lv_label_set_text(
                voiceStatusLabel,
                "Voice: Speaking..."
            );
            break;

        default:
            lv_label_set_text(
                voiceStatusLabel,
                "Voice: Unavailable"
            );
            break;
    }
}

// ------------------------------------------------------------
// Voice hardware availability
// ------------------------------------------------------------

static bool checkVoiceHardware()
{
    // Actual microphone and speaker drivers
    // must be registered separately.

    voiceHardwareAvailable = false;

    return voiceHardwareAvailable;
}

// ------------------------------------------------------------
// Enable voice listening
// ------------------------------------------------------------

static void enableVoiceListening()
{
    if (!checkVoiceHardware()) {

        voiceState.status = VoiceStatus::IDLE;

        updateVoiceStatus();

        showNotification(
            "Microphone hardware is not configured."
        );

        return;
    }

    voiceListeningEnabled = true;

    voiceState.status = VoiceStatus::LISTENING;

    lastVoiceActivity = millis();

    updateVoiceStatus();

    updatePicoCoreVisual(true);
}

// ------------------------------------------------------------
// Disable voice listening
// ------------------------------------------------------------

static void disableVoiceListening()
{
    voiceListeningEnabled = false;

    voiceState.status = VoiceStatus::IDLE;

    updateVoiceStatus();

    updatePicoCoreVisual(false);
}

// ------------------------------------------------------------
// Voice button event
// ------------------------------------------------------------

static void voiceButtonEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    if (voiceListeningEnabled) {
        disableVoiceListening();
    }
    else {
        enableVoiceListening();
    }
}

// ------------------------------------------------------------
// Create voice control button
// ------------------------------------------------------------

static void createVoiceButton(lv_obj_t *parent)
{
    voiceButton = createPicoButton(
        parent,
        "VOICE",
        10,
        10,
        90,
        38,
        voiceButtonEvent
    );
}

// ------------------------------------------------------------
// AI chat status
// ------------------------------------------------------------

static void updateAIChatStatus()
{
    if (!aiAgentStatus) return;

    String status;

    if (aiRequestPending) {
        status = "AI is processing...";
    }
    else if (aiState.status == AIRequestStatus::SUCCESS) {
        status = "AI response completed.";
    }
    else if (aiState.status == AIRequestStatus::ERROR) {
        status = "AI request failed.";
    }
    else {
        status = "PICO AI is ready.";
    }

    lv_label_set_text(
        aiAgentStatus,
        status.c_str()
    );
}

// ------------------------------------------------------------
// Add message to chat history
// ------------------------------------------------------------

static void addAIChatMessage(
    const char *sender,
    const char *message
) {
    if (!aiChatHistory) return;

    lv_obj_t *messageCard = createPicoCard(
        aiChatHistory,
        0,
        0,
        286,
        LV_SIZE_CONTENT
    );

    lv_obj_t *senderLabel = createPicoLabel(
        messageCard,
        sender,
        8,
        6,
        260,
        true
    );

    lv_obj_t *messageLabel = createPicoLabel(
        messageCard,
        message,
        8,
        28,
        260,
        false
    );

    if (senderLabel) {
        lv_label_set_long_mode(
            senderLabel,
            LV_LABEL_LONG_WRAP
        );
    }

    if (messageLabel) {
        lv_label_set_long_mode(
            messageLabel,
            LV_LABEL_LONG_WRAP
        );
    }

    lv_obj_scroll_to_view(
        messageCard,
        LV_ANIM_ON
    );
}

// ------------------------------------------------------------
// AI chat input event
// ------------------------------------------------------------

static void aiChatInputEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    if (!aiChatInput) return;

    const char *text =
        lv_textarea_get_text(aiChatInput);

    if (!text || !text[0]) {
        return;
    }

    if (strlen(text) >= MAX_CHAT_LENGTH) {
        showError("Message is too long.");
        return;
    }

    addAIChatMessage(
        "YOU",
        text
    );

    showNotification(
        "Message prepared for AI processing."
    );
}

// ------------------------------------------------------------
// Create AI chat input
// ------------------------------------------------------------

static void createAIChatInput(lv_obj_t *parent)
{
    aiChatInput = createPicoTextArea(
        parent,
        "Type your message...",
        8,
        0,
        230,
        42
    );

    aiSendButton = createPicoButton(
        parent,
        "SEND",
        242,
        0,
        65,
        42,
        aiChatInputEvent
    );
}

// ============================================================
// END OF PART 13 — SECTION 1/2
// ============================================================
// ============================================================
// PART 13/18 — VOICE ASSISTANT & AI CHAT
// SECTION 2/2
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// AI chat send event
// ------------------------------------------------------------

static void aiSendMessageEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    if (!aiChatInput) return;

    const char *message =
        lv_textarea_get_text(aiChatInput);

    if (!message || !message[0]) {
        showNotification("Enter a message first.");
        return;
    }

    String userMessage = message;

    if (userMessage.length() >= MAX_CHAT_LENGTH) {
        showError("Message is too long.");
        return;
    }

    addAIChatMessage(
        "YOU",
        userMessage.c_str()
    );

    lv_textarea_set_text(
        aiChatInput,
        ""
    );

    showNotification(
        "AI connection is not yet implemented."
    );
}

// ------------------------------------------------------------
// Create AI chat page
// ------------------------------------------------------------

static void createAIChatPage()
{
    clearMainContent();

    setPageTitle("PICO AI ASSISTANT");

    aiAgentStatus = createPicoLabel(
        mainContent,
        "PICO AI is ready.",
        8,
        4,
        300,
        true
    );

    aiChatHistory = lv_obj_create(mainContent);

    lv_obj_set_pos(
        aiChatHistory,
        8,
        32
    );

    lv_obj_set_size(
        aiChatHistory,
        304,
        300
    );

    lv_obj_set_scroll_dir(
        aiChatHistory,
        LV_DIR_VER
    );

    lv_obj_set_style_bg_color(
        aiChatHistory,
        COLOR_PANEL,
        0
    );

    lv_obj_set_style_border_width(
        aiChatHistory,
        0,
        0
    );

    lv_obj_set_style_pad_all(
        aiChatHistory,
        6,
        0
    );

    lv_obj_set_flex_flow(
        aiChatHistory,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_row(
        aiChatHistory,
        8,
        0
    );

    createAIChatInput(
        mainContent
    );

    if (aiSendButton) {
        lv_obj_remove_event_cb(
            aiSendButton,
            aiChatInputEvent
        );

        lv_obj_add_event_cb(
            aiSendButton,
            aiSendMessageEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    voiceStatusLabel = createPicoLabel(
        mainContent,
        "Voice: Ready",
        8,
        390,
        200,
        true
    );

    createVoiceButton(
        mainContent
    );

    updateAIChatStatus();
    updateVoiceStatus();
}

// ------------------------------------------------------------
// Voice assistant initialization
// ------------------------------------------------------------

static void initializeVoiceAssistant()
{
    voiceSystemInitialized = true;

    voiceListeningEnabled = false;

    voiceHardwareAvailable = checkVoiceHardware();

    voiceState.status = VoiceStatus::IDLE;

    lastVoiceActivity = millis();

    updateVoiceStatus();
}

// ------------------------------------------------------------
// Voice assistant update
// ------------------------------------------------------------

static void updateVoiceAssistant()
{
    if (!voiceSystemInitialized) {
        return;
    }

    if (!voiceListeningEnabled) {
        return;
    }

    if (!voiceHardwareAvailable) {
        disableVoiceListening();
        return;
    }

    // Microphone capture and speech recognition
    // will be connected through a real audio driver.
}

// ------------------------------------------------------------
// AI chat page update
// ------------------------------------------------------------

static void updateAIChatPage()
{
    if (uiState.currentPage != Page::AI_ASSISTANT) {
        return;
    }

    updateAIChatStatus();

    updateVoiceStatus();
}

// ------------------------------------------------------------
// AI assistant page entry
// ------------------------------------------------------------

static void openAIAssistantPage()
{
    if (!canOpenPage(Page::AI_ASSISTANT)) {
        showAccessDenied();
        return;
    }

    uiState.currentPage = Page::AI_ASSISTANT;

    createAIChatPage();
}

// ------------------------------------------------------------
// Voice and chat system update
// ------------------------------------------------------------

static void updateVoiceAndChatSystem()
{
    updateVoiceAssistant();

    updateAIChatPage();
}

// ------------------------------------------------------------
// Shutdown voice assistant
// ------------------------------------------------------------

static void shutdownVoiceAssistant()
{
    disableVoiceListening();

    voiceSystemInitialized = false;

    voiceHardwareAvailable = false;
}

// ============================================================
// END OF PART 13/18
// ============================================================
// ============================================================
// PART 14/18 — GOOGLE SEARCH & BROWSER
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *browserAddressBar = nullptr;
static lv_obj_t *browserSearchButton = nullptr;
static lv_obj_t *browserPageContainer = nullptr;
static lv_obj_t *browserStatusLabel = nullptr;
static lv_obj_t *browserPageTitle = nullptr;

static String browserCurrentURL;
static String browserSearchQuery;

static bool browserInitialized = false;
static bool browserPageLoading = false;

static uint32_t browserRequestStartedAt = 0;

static constexpr uint32_t BROWSER_TIMEOUT_MS = 20000;

// ------------------------------------------------------------
// Validate URL
// ------------------------------------------------------------

static bool isValidBrowserURL(const String &url)
{
    if (url.isEmpty()) {
        return false;
    }

    if (url.length() > 512) {
        return false;
    }

    if (url.startsWith("https://")) {
        return true;
    }

    if (url.startsWith("http://")) {
        return true;
    }

    return false;
}

// ------------------------------------------------------------
// Normalize search input
// ------------------------------------------------------------

static String normalizeBrowserInput(const String &input)
{
    String value = input;
    value.trim();

    if (value.isEmpty()) {
        return "";
    }

    if (value.startsWith("https://") ||
        value.startsWith("http://")) {
        return value;
    }

    if (value.indexOf(' ') == -1 &&
        value.indexOf('.') > 0) {

        return "https://" + value;
    }

    return value;
}

// ------------------------------------------------------------
// Update browser status
// ------------------------------------------------------------

static void updateBrowserStatus(const char *message)
{
    if (!browserStatusLabel) {
        return;
    }

    lv_label_set_text(
        browserStatusLabel,
        message
    );
}

// ------------------------------------------------------------
// Browser loading state
// ------------------------------------------------------------

static void setBrowserLoading(bool loading)
{
    browserPageLoading = loading;

    if (loading) {
        browserRequestStartedAt = millis();

        updateBrowserStatus(
            "Preparing web request..."
        );
    }
    else {
        updateBrowserStatus(
            "Browser ready"
        );
    }
}

// ------------------------------------------------------------
// Prepare Google search URL
// ------------------------------------------------------------

static String createGoogleSearchURL(
    const String &query
) {
    String encoded = "";

    const char *hex = "0123456789ABCDEF";

    for (size_t i = 0; i < query.length(); i++) {

        uint8_t c = (uint8_t)query[i];

        if ((c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') ||
            c == '-' || c == '_' ||
            c == '.' || c == '~') {

            encoded += (char)c;
        }
        else if (c == ' ') {
            encoded += '+';
        }
        else {
            encoded += '%';
            encoded += hex[c >> 4];
            encoded += hex[c & 0x0F];
        }
    }

    return "https://www.google.com/search?q=" + encoded;
}

// ------------------------------------------------------------
// Open browser URL
// ------------------------------------------------------------

static void openBrowserURL(const String &url)
{
    if (!isValidBrowserURL(url)) {
        showError("Invalid web address.");
        return;
    }

    if (!WiFiManagerPico::isConnected()) {
        showError("Connect to Wi-Fi first.");
        return;
    }

    browserCurrentURL = url;

    setBrowserLoading(true);

    // Actual web rendering requires an external
    // browser engine or a supported remote viewer.

    updateBrowserStatus(
        "URL prepared. Web renderer not installed."
    );

    setBrowserLoading(false);
}

// ------------------------------------------------------------
// Google search
// ------------------------------------------------------------

static void performGoogleSearch(const String &query)
{
    String cleanQuery = query;
    cleanQuery.trim();

    if (cleanQuery.isEmpty()) {
        showNotification("Enter a search query.");
        return;
    }

    browserSearchQuery = cleanQuery;

    String searchURL =
        createGoogleSearchURL(cleanQuery);

    openBrowserURL(searchURL);
}

// ------------------------------------------------------------
// Browser search button event
// ------------------------------------------------------------

static void browserSearchEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    if (!browserAddressBar) {
        return;
    }

    String input =
        lv_textarea_get_text(browserAddressBar);

    input.trim();

    if (input.isEmpty()) {
        showNotification("Enter a URL or search term.");
        return;
    }

    String normalized =
        normalizeBrowserInput(input);

    if (normalized.startsWith("https://") ||
        normalized.startsWith("http://")) {

        openBrowserURL(normalized);
    }
    else {
        performGoogleSearch(normalized);
    }
}

// ------------------------------------------------------------
// Create browser address bar
// ------------------------------------------------------------

static void createBrowserAddressBar(lv_obj_t *parent)
{
    browserAddressBar = createPicoTextArea(
        parent,
        "Search Google or enter URL",
        8,
        8,
        230,
        42
    );

    browserSearchButton = createPicoButton(
        parent,
        "GO",
        246,
        8,
        65,
        42,
        browserSearchEvent
    );
}

// ============================================================
// END OF PART 14 — SECTION 1/2
// ============================================================
// ============================================================
// PART 14/18 — GOOGLE SEARCH & BROWSER
// SECTION 2/2
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// Browser navigation events
// ------------------------------------------------------------

static void browserHomeEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    openBrowserURL(
        "https://www.google.com"
    );
}

static void browserBackEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    showNotification(
        "Browser history is not available yet."
    );
}

static void browserRefreshEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    if (browserCurrentURL.isEmpty()) {
        showNotification("No page to refresh.");
        return;
    }

    openBrowserURL(browserCurrentURL);
}

// ------------------------------------------------------------
// Browser page container
// ------------------------------------------------------------

static void createBrowserPageContainer(lv_obj_t *parent)
{
    browserPageContainer = lv_obj_create(parent);

    lv_obj_set_pos(
        browserPageContainer,
        8,
        62
    );

    lv_obj_set_size(
        browserPageContainer,
        304,
        290
    );

    lv_obj_set_style_bg_color(
        browserPageContainer,
        COLOR_SURFACE,
        0
    );

    lv_obj_set_style_border_width(
        browserPageContainer,
        0,
        0
    );

    lv_obj_set_style_radius(
        browserPageContainer,
        10,
        0
    );

    browserPageTitle = createPicoLabel(
        browserPageContainer,
        "PICO Browser",
        8,
        8,
        280,
        false
    );

    lv_obj_t *description = createPicoLabel(
        browserPageContainer,
        "Enter a web address or search Google. A web rendering engine is required to display full pages.",
        8,
        42,
        280,
        true
    );

    if (description) {
        lv_label_set_long_mode(
            description,
            LV_LABEL_LONG_WRAP
        );
    }
}

// ------------------------------------------------------------
// Browser navigation bar
// ------------------------------------------------------------

static void createBrowserNavigation(lv_obj_t *parent)
{
    createPicoButton(
        parent,
        "BACK",
        8,
        362,
        88,
        36,
        browserBackEvent
    );

    createPicoButton(
        parent,
        "HOME",
        108,
        362,
        88,
        36,
        browserHomeEvent
    );

    createPicoButton(
        parent,
        "REFRESH",
        208,
        362,
        104,
        36,
        browserRefreshEvent
    );
}

// ------------------------------------------------------------
// Create browser page
// ------------------------------------------------------------

static void createBrowserPage()
{
    clearMainContent();

    setPageTitle("GOOGLE / BROWSER");

    createBrowserAddressBar(
        mainContent
    );

    createBrowserPageContainer(
        mainContent
    );

    createBrowserNavigation(
        mainContent
    );

    browserStatusLabel = createPicoLabel(
        mainContent,
        "Browser ready",
        8,
        405,
        300,
        true
    );

    browserInitialized = true;
}

// ------------------------------------------------------------
// Update browser page
// ------------------------------------------------------------

static void updateBrowserPage()
{
    if (!browserInitialized) {
        return;
    }

    if (uiState.currentPage != Page::BROWSER) {
        return;
    }

    if (browserPageLoading &&
        millis() - browserRequestStartedAt >
        BROWSER_TIMEOUT_MS) {

        browserPageLoading = false;

        updateBrowserStatus(
            "Browser request timed out."
        );
    }

    if (browserPageTitle &&
        !browserCurrentURL.isEmpty()) {

        lv_label_set_text(
            browserPageTitle,
            browserCurrentURL.c_str()
        );
    }
}

// ------------------------------------------------------------
// Open browser application
// ------------------------------------------------------------

static void openBrowserApplication()
{
    if (!canOpenPage(Page::BROWSER)) {
        showAccessDenied();
        return;
    }

    uiState.currentPage = Page::BROWSER;

    createBrowserPage();
}

// ------------------------------------------------------------
// Close browser application
// ------------------------------------------------------------

static void closeBrowserApplication()
{
    browserInitialized = false;

    browserPageLoading = false;

    browserAddressBar = nullptr;
    browserSearchButton = nullptr;
    browserPageContainer = nullptr;
    browserStatusLabel = nullptr;
    browserPageTitle = nullptr;
}

// ------------------------------------------------------------
// Initialize browser system
// ------------------------------------------------------------

static void initializeBrowserSystem()
{
    browserInitialized = false;

    browserPageLoading = false;

    browserCurrentURL = "";
    browserSearchQuery = "";
}

// ------------------------------------------------------------
// Browser system update
// ------------------------------------------------------------

static void updateBrowserSystem()
{
    updateBrowserPage();
}

// ============================================================
// END OF PART 14/18
// ============================================================
// ============================================================
// PART 15/18 — GALLERY & MEDIA APPS
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *galleryListContainer = nullptr;
static lv_obj_t *galleryStatusLabel = nullptr;
static lv_obj_t *galleryPathLabel = nullptr;

static lv_obj_t *mediaPlayerTitle = nullptr;
static lv_obj_t *mediaPlayerStatus = nullptr;

static String galleryCurrentPath = "/PICO";
static String selectedMediaPath = "";

static bool galleryInitialized = false;
static bool mediaPlayerInitialized = false;

// ------------------------------------------------------------
// File extension helper
// ------------------------------------------------------------

static String getFileExtension(const String &path)
{
    int dot = path.lastIndexOf('.');

    if (dot < 0) {
        return "";
    }

    String extension = path.substring(dot + 1);

    extension.toLowerCase();

    return extension;
}

// ------------------------------------------------------------
// Check image file
// ------------------------------------------------------------

static bool isImageFile(const String &path)
{
    String ext = getFileExtension(path);

    return ext == "jpg" ||
           ext == "jpeg" ||
           ext == "png" ||
           ext == "bmp" ||
           ext == "gif";
}

// ------------------------------------------------------------
// Check video file
// ------------------------------------------------------------

static bool isVideoFile(const String &path)
{
    String ext = getFileExtension(path);

    return ext == "mp4" ||
           ext == "m4v" ||
           ext == "avi" ||
           ext == "mkv" ||
           ext == "mov";
}

// ------------------------------------------------------------
// Check audio file
// ------------------------------------------------------------

static bool isAudioFile(const String &path)
{
    String ext = getFileExtension(path);

    return ext == "mp3" ||
           ext == "wav" ||
           ext == "ogg" ||
           ext == "aac" ||
           ext == "m4a";
}

// ------------------------------------------------------------
// Update gallery status
// ------------------------------------------------------------

static void updateGalleryStatus(const char *message)
{
    if (!galleryStatusLabel) {
        return;
    }

    lv_label_set_text(
        galleryStatusLabel,
        message
    );
}

// ------------------------------------------------------------
// Update gallery path
// ------------------------------------------------------------

static void updateGalleryPath()
{
    if (!galleryPathLabel) {
        return;
    }

    lv_label_set_text(
        galleryPathLabel,
        galleryCurrentPath.c_str()
    );
}

// ------------------------------------------------------------
// Open gallery folder
// ------------------------------------------------------------

static void openGalleryFolder(const String &path)
{
    if (!path.startsWith("/PICO")) {
        showError("Folder is outside PICO storage.");
        return;
    }

    galleryCurrentPath = path;

    refreshGalleryList();
}

// ------------------------------------------------------------
// Select media file
// ------------------------------------------------------------

static void selectGalleryMedia(const String &path)
{
    if (!isImageFile(path) &&
        !isVideoFile(path) &&
        !isAudioFile(path)) {

        showNotification("Unsupported media file.");
        return;
    }

    selectedMediaPath = path;

    if (isImageFile(path)) {
        showNotification(
            "Image selected. Image decoder is required."
        );
    }
    else if (isVideoFile(path)) {
        showNotification(
            "Video selected. Video decoder is required."
        );
    }
    else {
        showNotification(
            "Audio selected. Audio decoder is required."
        );
    }
}

// ------------------------------------------------------------
// Gallery row event data
// ------------------------------------------------------------

struct GalleryRowEventData {
    String path;
    bool directory;
};

// ------------------------------------------------------------
// Gallery row event
// ------------------------------------------------------------

static void galleryRowEvent(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);

    GalleryRowEventData *data =
        static_cast<GalleryRowEventData *>(
            lv_event_get_user_data(event)
        );

    if (!data) {
        return;
    }

    if (code == LV_EVENT_CLICKED) {

        if (data->directory) {
            openGalleryFolder(data->path);
        }
        else {
            selectGalleryMedia(data->path);
        }
    }

    if (code == LV_EVENT_DELETE) {
        delete data;
    }
}

// ------------------------------------------------------------
// Create gallery row
// ------------------------------------------------------------

static void createGalleryRow(
    const char *name,
    const String &path,
    bool directory
) {
    if (!galleryListContainer) {
        return;
    }

    lv_obj_t *row = createPicoButton(
        galleryListContainer,
        name,
        0,
        0,
        280,
        38,
        nullptr
    );

    if (!row) {
        return;
    }

    GalleryRowEventData *data =
        new GalleryRowEventData{
            path,
            directory
        };

    lv_obj_add_event_cb(
        row,
        galleryRowEvent,
        LV_EVENT_CLICKED,
        data
    );

    lv_obj_add_event_cb(
        row,
        galleryRowEvent,
        LV_EVENT_DELETE,
        data
    );
}

// ============================================================
// END OF PART 15 — SECTION 1/2
// ============================================================
// ============================================================
// PART 15/18 — GALLERY & MEDIA APPS
// SECTION 2/2
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// Refresh gallery file list
// ------------------------------------------------------------

static void refreshGalleryList()
{
    if (!galleryListContainer) {
        return;
    }

    lv_obj_clean(galleryListContainer);

    updateGalleryPath();

    int count =
        PicoStorage::getEntryCount(
            galleryCurrentPath.c_str()
        );

    if (count < 0) {
        updateGalleryStatus(
            "Unable to read storage."
        );
        return;
    }

    int displayed = 0;

    for (int i = 0; i < count; i++) {

        PicoStorage::FileInfo info{};

        if (!PicoStorage::getEntry(
                galleryCurrentPath.c_str(),
                i,
                info)) {
            continue;
        }

        if (info.isDirectory) {

            createGalleryRow(
                info.name,
                String(info.path),
                true
            );

            displayed++;
            continue;
        }

        if (isImageFile(info.name) ||
            isVideoFile(info.name) ||
            isAudioFile(info.name)) {

            createGalleryRow(
                info.name,
                String(info.path),
                false
            );

            displayed++;
        }
    }

    String status =
        "Media items: " + String(displayed);

    updateGalleryStatus(
        status.c_str()
    );
}

// ------------------------------------------------------------
// Gallery back event
// ------------------------------------------------------------

static void galleryBackEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    if (galleryCurrentPath == "/PICO") {
        showNotification("Already at storage root.");
        return;
    }

    int slash =
        galleryCurrentPath.lastIndexOf('/');

    if (slash <= 0) {
        galleryCurrentPath = "/PICO";
    }
    else {
        galleryCurrentPath =
            galleryCurrentPath.substring(0, slash);
    }

    if (!galleryCurrentPath.startsWith("/PICO")) {
        galleryCurrentPath = "/PICO";
    }

    refreshGalleryList();
}

// ------------------------------------------------------------
// Gallery refresh event
// ------------------------------------------------------------

static void galleryRefreshEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    refreshGalleryList();
}

// ------------------------------------------------------------
// Create gallery page
// ------------------------------------------------------------

static void createGalleryPage()
{
    clearMainContent();

    setPageTitle("PICO GALLERY");

    galleryPathLabel = createPicoLabel(
        mainContent,
        galleryCurrentPath.c_str(),
        8,
        4,
        300,
        true
    );

    galleryListContainer = lv_obj_create(
        mainContent
    );

    lv_obj_set_pos(
        galleryListContainer,
        8,
        30
    );

    lv_obj_set_size(
        galleryListContainer,
        304,
        330
    );

    lv_obj_set_scroll_dir(
        galleryListContainer,
        LV_DIR_VER
    );

    lv_obj_set_flex_flow(
        galleryListContainer,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_all(
        galleryListContainer,
        5,
        0
    );

    lv_obj_set_style_pad_row(
        galleryListContainer,
        5,
        0
    );

    galleryStatusLabel = createPicoLabel(
        mainContent,
        "Gallery ready",
        8,
        365,
        300,
        true
    );

    createPicoButton(
        mainContent,
        "BACK",
        8,
        395,
        140,
        36,
        galleryBackEvent
    );

    createPicoButton(
        mainContent,
        "REFRESH",
        164,
        395,
        148,
        36,
        galleryRefreshEvent
    );

    galleryInitialized = true;

    refreshGalleryList();
}

// ------------------------------------------------------------
// Media player status
// ------------------------------------------------------------

static void updateMediaPlayerStatus(
    const char *message
) {
    if (!mediaPlayerStatus) {
        return;
    }

    lv_label_set_text(
        mediaPlayerStatus,
        message
    );
}

// ------------------------------------------------------------
// Media player page
// ------------------------------------------------------------

static void createMediaPlayerPage()
{
    clearMainContent();

    setPageTitle("PICO MEDIA PLAYER");

    mediaPlayerTitle = createPicoLabel(
        mainContent,
        selectedMediaPath.isEmpty()
            ? "No media selected"
            : selectedMediaPath.c_str(),
        8,
        12,
        300,
        false
    );

    if (mediaPlayerTitle) {
        lv_label_set_long_mode(
            mediaPlayerTitle,
            LV_LABEL_LONG_WRAP
        );
    }

    lv_obj_t *playerArea = createPicoPanel(
        mainContent,
        8,
        70,
        304,
        220
    );

    lv_obj_t *playerMessage = createPicoLabel(
        playerArea,
        "Media decoder is not installed.",
        10,
        90,
        280,
        true
    );

    if (playerMessage) {
        lv_label_set_long_mode(
            playerMessage,
            LV_LABEL_LONG_WRAP
        );
    }

    mediaPlayerStatus = createPicoLabel(
        mainContent,
        "Player standby",
        8,
        305,
        300,
        true
    );

    createPicoButton(
        mainContent,
        "OPEN GALLERY",
        8,
        350,
        145,
        38,
        [](lv_event_t *event) {
            LV_UNUSED(event);

            uiState.currentPage = Page::GALLERY;

            createGalleryPage();
        }
    );

    createPicoButton(
        mainContent,
        "STOP",
        165,
        350,
        147,
        38,
        [](lv_event_t *event) {
            LV_UNUSED(event);

            updateMediaPlayerStatus(
                "Playback is not active."
            );
        }
    );

    mediaPlayerInitialized = true;
}

// ------------------------------------------------------------
// Open gallery application
// ------------------------------------------------------------

static void openGalleryApplication()
{
    if (!canOpenPage(Page::GALLERY)) {
        showAccessDenied();
        return;
    }

    galleryCurrentPath = "/PICO";

    uiState.currentPage = Page::GALLERY;

    createGalleryPage();
}

// ------------------------------------------------------------
// Open media player
// ------------------------------------------------------------

static void openMediaPlayerApplication()
{
    if (!canOpenPage(Page::VIDEO_PLAYER)) {
        showAccessDenied();
        return;
    }

    uiState.currentPage = Page::VIDEO_PLAYER;

    createMediaPlayerPage();
}

// ------------------------------------------------------------
// Gallery and media update
// ------------------------------------------------------------

static void updateGalleryAndMedia()
{
    if (uiState.currentPage == Page::GALLERY &&
        galleryInitialized) {

        updateGalleryPath();
    }
}

// ------------------------------------------------------------
// Close gallery and media
// ------------------------------------------------------------

static void closeGalleryAndMedia()
{
    galleryInitialized = false;
    mediaPlayerInitialized = false;

    galleryListContainer = nullptr;
    galleryStatusLabel = nullptr;
    galleryPathLabel = nullptr;

    mediaPlayerTitle = nullptr;
    mediaPlayerStatus = nullptr;
}

// ============================================================
// END OF PART 15/18
// ============================================================
// ============================================================
// PART 16/18 — GAMES & 3D MODELS
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *gamesListContainer = nullptr;
static lv_obj_t *gamesStatusLabel = nullptr;
static lv_obj_t *modelsListContainer = nullptr;
static lv_obj_t *modelsStatusLabel = nullptr;

static String selectedGameName;
static String selectedModelPath;

static bool gamesInitialized = false;
static bool modelsInitialized = false;

// ------------------------------------------------------------
// Game information
// ------------------------------------------------------------

struct PicoGameInfo {
    const char *name;
    const char *description;
    bool available;
};

// ------------------------------------------------------------
// Built-in lightweight game list
// ------------------------------------------------------------

static const PicoGameInfo picoGames[] = {
    {
        "PICO Runner",
        "Simple 2D running game",
        true
    },
    {
        "PICO Puzzle",
        "Basic logic puzzle",
        false
    },
    {
        "PICO Blocks",
        "Simple block game",
        false
    }
};

static constexpr uint8_t PICO_GAME_COUNT =
    sizeof(picoGames) / sizeof(picoGames[0]);

// ------------------------------------------------------------
// Update games status
// ------------------------------------------------------------

static void updateGamesStatus(const char *message)
{
    if (!gamesStatusLabel) return;

    lv_label_set_text(
        gamesStatusLabel,
        message
    );
}

// ------------------------------------------------------------
// Game selection event
// ------------------------------------------------------------

static void gameSelectionEvent(lv_event_t *event)
{
    uint32_t index =
        (uint32_t)(uintptr_t)
        lv_event_get_user_data(event);

    if (index >= PICO_GAME_COUNT) {
        return;
    }

    selectedGameName =
        picoGames[index].name;

    if (!picoGames[index].available) {
        showNotification(
            "This game is not implemented yet."
        );
        return;
    }

    showNotification(
        "PICO Runner selected."
    );
}

// ------------------------------------------------------------
// Create game row
// ------------------------------------------------------------

static void createGameRow(uint8_t index)
{
    if (!gamesListContainer ||
        index >= PICO_GAME_COUNT) {
        return;
    }

    const PicoGameInfo &game =
        picoGames[index];

    lv_obj_t *row = createPicoButton(
        gamesListContainer,
        game.name,
        0,
        0,
        280,
        42,
        gameSelectionEvent
    );

    if (!row) return;

    lv_obj_add_event_cb(
        row,
        gameSelectionEvent,
        LV_EVENT_CLICKED,
        (void *)(uintptr_t)index
    );
}

// ------------------------------------------------------------
// Refresh games list
// ------------------------------------------------------------

static void refreshGamesList()
{
    if (!gamesListContainer) return;

    lv_obj_clean(gamesListContainer);

    for (uint8_t i = 0; i < PICO_GAME_COUNT; i++) {
        createGameRow(i);
    }

    updateGamesStatus(
        "Game library loaded."
    );
}

// ------------------------------------------------------------
// Model file extension check
// ------------------------------------------------------------

static bool isSupportedModelFile(const String &path)
{
    String extension =
        getFileExtension(path);

    return extension == "obj" ||
           extension == "stl" ||
           extension == "gltf" ||
           extension == "glb";
}

// ------------------------------------------------------------
// Model selection
// ------------------------------------------------------------

static void select3DModel(const String &path)
{
    if (!isSupportedModelFile(path)) {
        showNotification(
            "Unsupported 3D model format."
        );
        return;
    }

    selectedModelPath = path;

    showNotification(
        "3D model selected. Renderer required."
    );
}

// ------------------------------------------------------------
// Model row event data
// ------------------------------------------------------------

struct ModelRowEventData {
    String path;
};

// ------------------------------------------------------------
// Model row event
// ------------------------------------------------------------

static void modelRowEvent(lv_event_t *event)
{
    lv_event_code_t code =
        lv_event_get_code(event);

    ModelRowEventData *data =
        static_cast<ModelRowEventData *>(
            lv_event_get_user_data(event)
        );

    if (!data) return;

    if (code == LV_EVENT_CLICKED) {
        select3DModel(data->path);
    }

    if (code == LV_EVENT_DELETE) {
        delete data;
    }
}

// ------------------------------------------------------------
// Create model row
// ------------------------------------------------------------

static void createModelRow(
    const char *name,
    const String &path
) {
    if (!modelsListContainer) return;

    lv_obj_t *row = createPicoButton(
        modelsListContainer,
        name,
        0,
        0,
        280,
        40,
        nullptr
    );

    if (!row) return;

    ModelRowEventData *data =
        new ModelRowEventData{path};

    lv_obj_add_event_cb(
        row,
        modelRowEvent,
        LV_EVENT_CLICKED,
        data
    );

    lv_obj_add_event_cb(
        row,
        modelRowEvent,
        LV_EVENT_DELETE,
        data
    );
}

// ============================================================
// END OF PART 16 — SECTION 1/2
// ============================================================
// ============================================================
// PART 16/18 — GAMES & 3D MODELS
// SECTION 2/2
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// PICO Runner game state
// ------------------------------------------------------------

static lv_obj_t *gameCanvas = nullptr;
static lv_obj_t *gameScoreLabel = nullptr;
static lv_obj_t *gamePlayer = nullptr;

static bool runnerGameActive = false;

static uint32_t runnerGameStartedAt = 0;
static uint32_t runnerLastUpdate = 0;

static uint32_t runnerScore = 0;

// ------------------------------------------------------------
// Runner game update
// ------------------------------------------------------------

static void updateRunnerGame()
{
    if (!runnerGameActive || !gameScoreLabel) {
        return;
    }

    uint32_t now = millis();

    if (now - runnerLastUpdate < 100) {
        return;
    }

    runnerLastUpdate = now;

    runnerScore =
        (now - runnerGameStartedAt) / 1000;

    String scoreText =
        "Score: " + String(runnerScore);

    lv_label_set_text(
        gameScoreLabel,
        scoreText.c_str()
    );
}

// ------------------------------------------------------------
// Start PICO Runner
// ------------------------------------------------------------

static void startRunnerGame()
{
    clearMainContent();

    setPageTitle("PICO RUNNER");

    runnerScore = 0;

    runnerGameStartedAt = millis();
    runnerLastUpdate = 0;

    runnerGameActive = true;

    gameScoreLabel = createPicoLabel(
        mainContent,
        "Score: 0",
        10,
        8,
        280,
        false
    );

    gameCanvas = createPicoPanel(
        mainContent,
        8,
        42,
        304,
        300
    );

    gamePlayer = createPicoButton(
        gameCanvas,
        "P",
        20,
        220,
        36,
        36,
        nullptr
    );

    createPicoButton(
        mainContent,
        "STOP GAME",
        8,
        360,
        304,
        40,
        [](lv_event_t *event) {
            LV_UNUSED(event);

            runnerGameActive = false;

            uiState.currentPage = Page::GAMES;

            createGamesPage();
        }
    );
}

// ------------------------------------------------------------
// Game selection handler
// ------------------------------------------------------------

static void openSelectedGame()
{
    if (selectedGameName == "PICO Runner") {
        startRunnerGame();
    }
    else {
        showNotification(
            "Selected game is not available."
        );
    }
}

// ------------------------------------------------------------
// Games page
// ------------------------------------------------------------

static void createGamesPage()
{
    clearMainContent();

    setPageTitle("PICO GAMES");

    gamesListContainer = lv_obj_create(
        mainContent
    );

    lv_obj_set_pos(
        gamesListContainer,
        8,
        12
    );

    lv_obj_set_size(
        gamesListContainer,
        304,
        300
    );

    lv_obj_set_scroll_dir(
        gamesListContainer,
        LV_DIR_VER
    );

    lv_obj_set_flex_flow(
        gamesListContainer,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_all(
        gamesListContainer,
        6,
        0
    );

    lv_obj_set_style_pad_row(
        gamesListContainer,
        6,
        0
    );

    gamesStatusLabel = createPicoLabel(
        mainContent,
        "Game library",
        8,
        325,
        300,
        true
    );

    createPicoButton(
        mainContent,
        "PLAY SELECTED",
        8,
        365,
        304,
        38,
        [](lv_event_t *event) {
            LV_UNUSED(event);
            openSelectedGame();
        }
    );

    gamesInitialized = true;

    refreshGamesList();
}

// ------------------------------------------------------------
// Refresh 3D model list
// ------------------------------------------------------------

static void refresh3DModelList()
{
    if (!modelsListContainer) return;

    lv_obj_clean(modelsListContainer);

    int count =
        PicoStorage::getEntryCount("/PICO");

    if (count < 0) {
        if (modelsStatusLabel) {
            lv_label_set_text(
                modelsStatusLabel,
                "Storage unavailable."
            );
        }
        return;
    }

    int displayed = 0;

    for (int i = 0; i < count; i++) {

        PicoStorage::FileInfo info{};

        if (!PicoStorage::getEntry(
                "/PICO",
                i,
                info)) {
            continue;
        }

        if (info.isDirectory) {
            continue;
        }

        if (!isSupportedModelFile(info.name)) {
            continue;
        }

        createModelRow(
            info.name,
            String(info.path)
        );

        displayed++;
    }

    String status =
        "3D models found: " + String(displayed);

    if (modelsStatusLabel) {
        lv_label_set_text(
            modelsStatusLabel,
            status.c_str()
        );
    }
}

// ------------------------------------------------------------
// Create 3D models page
// ------------------------------------------------------------

static void createModelsPage()
{
    clearMainContent();

    setPageTitle("3D MODEL LIBRARY");

    modelsListContainer = lv_obj_create(
        mainContent
    );

    lv_obj_set_pos(
        modelsListContainer,
        8,
        12
    );

    lv_obj_set_size(
        modelsListContainer,
        304,
        330
    );

    lv_obj_set_scroll_dir(
        modelsListContainer,
        LV_DIR_VER
    );

    lv_obj_set_flex_flow(
        modelsListContainer,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_all(
        modelsListContainer,
        6,
        0
    );

    modelsStatusLabel = createPicoLabel(
        mainContent,
        "Loading models...",
        8,
        350,
        300,
        true
    );

    createPicoButton(
        mainContent,
        "REFRESH",
        8,
        390,
        304,
        38,
        [](lv_event_t *event) {
            LV_UNUSED(event);
            refresh3DModelList();
        }
    );

    modelsInitialized = true;

    refresh3DModelList();
}

// ------------------------------------------------------------
// Open Games application
// ------------------------------------------------------------

static void openGamesApplication()
{
    if (!canOpenPage(Page::GAMES)) {
        showAccessDenied();
        return;
    }

    uiState.currentPage = Page::GAMES;

    createGamesPage();
}

// ------------------------------------------------------------
// Open Models application
// ------------------------------------------------------------

static void openModelsApplication()
{
    if (!canOpenPage(Page::MODELS)) {
        showAccessDenied();
        return;
    }

    uiState.currentPage = Page::MODELS;

    createModelsPage();
}

// ------------------------------------------------------------
// Games and models update
// ------------------------------------------------------------

static void updateGamesAndModels()
{
    if (runnerGameActive) {
        updateRunnerGame();
    }
}

// ------------------------------------------------------------
// Close Games and Models
// ------------------------------------------------------------

static void closeGamesAndModels()
{
    runnerGameActive = false;

    gamesInitialized = false;
    modelsInitialized = false;

    gamesListContainer = nullptr;
    gamesStatusLabel = nullptr;

    modelsListContainer = nullptr;
    modelsStatusLabel = nullptr;

    gameCanvas = nullptr;
    gameScoreLabel = nullptr;
    gamePlayer = nullptr;
}

// ============================================================
// END OF PART 16/18
// ============================================================
// ============================================================
// PART 17/18 — STUDY & UTILITY APPS
// SECTION 1/2
// ============================================================

namespace PicoInternal {

static lv_obj_t *studyListContainer = nullptr;
static lv_obj_t *studyStatusLabel = nullptr;
static lv_obj_t *notesTextArea = nullptr;
static lv_obj_t *calculatorDisplay = nullptr;

static String selectedStudyPath;
static String currentNotePath = "/PICO/notes.txt";

static bool studyInitialized = false;
static bool notesInitialized = false;
static bool calculatorInitialized = false;

// ------------------------------------------------------------
// Study file extension check
// ------------------------------------------------------------

static bool isStudyFile(const String &path)
{
    String ext = getFileExtension(path);

    return ext == "txt" ||
           ext == "md" ||
           ext == "csv";
}

// ------------------------------------------------------------
// Update study status
// ------------------------------------------------------------

static void updateStudyStatus(const char *message)
{
    if (!studyStatusLabel) return;

    lv_label_set_text(
        studyStatusLabel,
        message
    );
}

// ------------------------------------------------------------
// Study row event data
// ------------------------------------------------------------

struct StudyRowEventData {
    String path;
};

// ------------------------------------------------------------
// Select study material
// ------------------------------------------------------------

static void selectStudyMaterial(const String &path)
{
    if (!isStudyFile(path)) {
        showNotification(
            "Unsupported study file."
        );
        return;
    }

    selectedStudyPath = path;

    String content;

    if (!PicoStorage::readTextFile(
            path.c_str(),
            content)) {

        showError(
            "Unable to read study material."
        );
        return;
    }

    if (content.length() > 1800) {
        content.remove(1800);
    }

    clearMainContent();

    setPageTitle("STUDY MATERIAL");

    lv_obj_t *viewer = lv_textarea_create(
        mainContent
    );

    lv_obj_set_pos(
        viewer,
        8,
        10
    );

    lv_obj_set_size(
        viewer,
        304,
        350
    );

    lv_textarea_set_text(
        viewer,
        content.c_str()
    );

    lv_textarea_set_one_line(
        viewer,
        false
    );

    lv_obj_add_state(
        viewer,
        LV_STATE_DISABLED
    );

    createPicoButton(
        mainContent,
        "BACK TO STUDY",
        8,
        380,
        304,
        38,
        [](lv_event_t *event) {
            LV_UNUSED(event);

            uiState.currentPage = Page::STUDY;

            createStudyPage();
        }
    );
}

// ------------------------------------------------------------
// Study row event
// ------------------------------------------------------------

static void studyRowEvent(lv_event_t *event)
{
    lv_event_code_t code =
        lv_event_get_code(event);

    StudyRowEventData *data =
        static_cast<StudyRowEventData *>(
            lv_event_get_user_data(event)
        );

    if (!data) return;

    if (code == LV_EVENT_CLICKED) {
        selectStudyMaterial(data->path);
    }

    if (code == LV_EVENT_DELETE) {
        delete data;
    }
}

// ------------------------------------------------------------
// Create study row
// ------------------------------------------------------------

static void createStudyRow(
    const char *name,
    const String &path
) {
    if (!studyListContainer) return;

    lv_obj_t *row = createPicoButton(
        studyListContainer,
        name,
        0,
        0,
        280,
        40,
        nullptr
    );

    if (!row) return;

    StudyRowEventData *data =
        new StudyRowEventData{path};

    lv_obj_add_event_cb(
        row,
        studyRowEvent,
        LV_EVENT_CLICKED,
        data
    );

    lv_obj_add_event_cb(
        row,
        studyRowEvent,
        LV_EVENT_DELETE,
        data
    );
}

// ------------------------------------------------------------
// Refresh study materials
// ------------------------------------------------------------

static void refreshStudyMaterials()
{
    if (!studyListContainer) return;

    lv_obj_clean(studyListContainer);

    int count =
        PicoStorage::getEntryCount("/PICO");

    if (count < 0) {
        updateStudyStatus(
            "Storage unavailable."
        );
        return;
    }

    int displayed = 0;

    for (int i = 0; i < count; i++) {

        PicoStorage::FileInfo info{};

        if (!PicoStorage::getEntry(
                "/PICO",
                i,
                info)) {
            continue;
        }

        if (info.isDirectory ||
            !isStudyFile(info.name)) {
            continue;
        }

        createStudyRow(
            info.name,
            String(info.path)
        );

        displayed++;
    }

    String status =
        "Study files: " + String(displayed);

    updateStudyStatus(
        status.c_str()
    );
}

// ------------------------------------------------------------
// Create study page
// ------------------------------------------------------------

static void createStudyPage()
{
    clearMainContent();

    setPageTitle("PICO STUDY HUB");

    studyListContainer = lv_obj_create(
        mainContent
    );

    lv_obj_set_pos(
        studyListContainer,
        8,
        10
    );

    lv_obj_set_size(
        studyListContainer,
        304,
        330
    );

    lv_obj_set_scroll_dir(
        studyListContainer,
        LV_DIR_VER
    );

    lv_obj_set_flex_flow(
        studyListContainer,
        LV_FLEX_FLOW_COLUMN
    );

    studyStatusLabel = createPicoLabel(
        mainContent,
        "Loading study files...",
        8,
        350,
        300,
        true
    );

    createPicoButton(
        mainContent,
        "REFRESH",
        8,
        390,
        304,
        38,
        [](lv_event_t *event) {
            LV_UNUSED(event);
            refreshStudyMaterials();
        }
    );

    studyInitialized = true;

    refreshStudyMaterials();
}

// ============================================================
// END OF PART 17 — SECTION 1/2
// ============================================================
// ============================================================
// PART 17/18 — STUDY & UTILITY APPS
// SECTION 2/2
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// Save notes
// ------------------------------------------------------------

static void saveNoteEvent(lv_event_t *event)
{
    LV_UNUSED(event);

    if (!notesTextArea) return;

    const char *content =
        lv_textarea_get_text(notesTextArea);

    if (!content) return;

    if (!PicoStorage::writeTextFile(
            currentNotePath.c_str(),
            content)) {

        showError("Unable to save note.");
        return;
    }

    showNotification("Note saved to SD card.");
}

// ------------------------------------------------------------
// Load notes
// ------------------------------------------------------------

static void loadNotes()
{
    if (!notesTextArea) return;

    String content;

    if (PicoStorage::readTextFile(
            currentNotePath.c_str(),
            content)) {

        lv_textarea_set_text(
            notesTextArea,
            content.c_str()
        );
    }
    else {
        lv_textarea_set_text(
            notesTextArea,
            ""
        );
    }
}

// ------------------------------------------------------------
// Create notes page
// ------------------------------------------------------------

static void createNotesPage()
{
    clearMainContent();

    setPageTitle("PICO NOTES");

    notesTextArea = lv_textarea_create(
        mainContent
    );

    lv_obj_set_pos(
        notesTextArea,
        8,
        8
    );

    lv_obj_set_size(
        notesTextArea,
        304,
        330
    );

    lv_textarea_set_placeholder_text(
        notesTextArea,
        "Write your notes..."
    );

    lv_textarea_set_text(
        notesTextArea,
        ""
    );

    createPicoButton(
        mainContent,
        "SAVE NOTE",
        8,
        355,
        145,
        40,
        saveNoteEvent
    );

    createPicoButton(
        mainContent,
        "LOAD NOTE",
        165,
        355,
        147,
        40,
        [](lv_event_t *event) {
            LV_UNUSED(event);
            loadNotes();
        }
    );

    notesInitialized = true;

    loadNotes();
}

// ------------------------------------------------------------
// Calculator state
// ------------------------------------------------------------

static String calculatorExpression;

// ------------------------------------------------------------
// Basic calculator parser
// Supports +, -, *, / and parentheses.
// ------------------------------------------------------------

class PicoCalculatorParser {
public:
    explicit PicoCalculatorParser(const String &input)
        : expression(input), position(0) {}

    bool evaluate(double &result)
    {
        position = 0;

        if (!parseExpression(result)) {
            return false;
        }

        skipSpaces();

        return position == expression.length();
    }

private:
    const String &expression;
    size_t position;

    void skipSpaces()
    {
        while (position < expression.length() &&
               expression[position] == ' ') {
            position++;
        }
    }

    bool parseExpression(double &value)
    {
        if (!parseTerm(value)) return false;

        while (true) {
            skipSpaces();

            if (position >= expression.length()) {
                return true;
            }

            char op = expression[position];

            if (op != '+' && op != '-') {
                return true;
            }

            position++;

            double rhs;

            if (!parseTerm(rhs)) return false;

            if (op == '+') value += rhs;
            else value -= rhs;
        }
    }

    bool parseTerm(double &value)
    {
        if (!parseFactor(value)) return false;

        while (true) {
            skipSpaces();

            if (position >= expression.length()) {
                return true;
            }

            char op = expression[position];

            if (op != '*' && op != '/') {
                return true;
            }

            position++;

            double rhs;

            if (!parseFactor(rhs)) return false;

            if (op == '/') {
                if (rhs == 0.0) return false;
                value /= rhs;
            }
            else {
                value *= rhs;
            }
        }
    }

    bool parseFactor(double &value)
    {
        skipSpaces();

        if (position >= expression.length()) {
            return false;
        }

        if (expression[position] == '(') {
            position++;

            if (!parseExpression(value)) {
                return false;
            }

            skipSpaces();

            if (position >= expression.length() ||
                expression[position] != ')') {
                return false;
            }

            position++;

            return true;
        }

        bool negative = false;

        if (expression[position] == '-') {
            negative = true;
            position++;
        }
        else if (expression[position] == '+') {
            position++;
        }

        skipSpaces();

        bool hasDigit = false;
        double number = 0.0;
        double fraction = 0.1;

        while (position < expression.length()) {
            char c = expression[position];

            if (c >= '0' && c <= '9') {
                number = number * 10.0 + (c - '0');
                hasDigit = true;
                position++;
            }
            else {
                break;
            }
        }

        if (position < expression.length() &&
            expression[position] == '.') {

            position++;

            while (position < expression.length()) {
                char c = expression[position];

                if (c >= '0' && c <= '9') {
                    number += (c - '0') * fraction;
                    fraction *= 0.1;
                    hasDigit = true;
                    position++;
                }
                else {
                    break;
                }
            }
        }

        if (!hasDigit) return false;

        value = negative ? -number : number;

        return true;
    }
};

// ------------------------------------------------------------
// Calculator display update
// ------------------------------------------------------------

static void updateCalculatorDisplay()
{
    if (!calculatorDisplay) return;

    lv_label_set_text(
        calculatorDisplay,
        calculatorExpression.c_str()
    );
}

// ------------------------------------------------------------
// Calculator key event
// ------------------------------------------------------------

struct CalculatorKeyData {
    char key;
};

static void calculatorKeyEvent(lv_event_t *event)
{
    lv_event_code_t code =
        lv_event_get_code(event);

    CalculatorKeyData *data =
        static_cast<CalculatorKeyData *>(
            lv_event_get_user_data(event)
        );

    if (!data) return;

    if (code == LV_EVENT_CLICKED) {

        char key = data->key;

        if (key == 'C') {
            calculatorExpression = "";
        }
        else if (key == '=') {

            PicoCalculatorParser parser(
                calculatorExpression
            );

            double result = 0.0;

            if (parser.evaluate(result)) {
                calculatorExpression =
                    String(result, 6);
            }
            else {
                calculatorExpression = "Error";
            }
        }
        else {

            if (calculatorExpression == "Error") {
                calculatorExpression = "";
            }

            if (calculatorExpression.length() < 40) {
                calculatorExpression += key;
            }
        }

        updateCalculatorDisplay();
    }

    if (code == LV_EVENT_DELETE) {
        delete data;
    }
}

// ------------------------------------------------------------
// Create calculator key
// ------------------------------------------------------------

static void createCalculatorKey(
    lv_obj_t *parent,
    const char *label,
    char key,
    int x,
    int y
) {
    lv_obj_t *button = createPicoButton(
        parent,
        label,
        x,
        y,
        68,
        48,
        nullptr
    );

    if (!button) return;

    CalculatorKeyData *data =
        new CalculatorKeyData{key};

    lv_obj_add_event_cb(
        button,
        calculatorKeyEvent,
        LV_EVENT_CLICKED,
        data
    );

    lv_obj_add_event_cb(
        button,
        calculatorKeyEvent,
        LV_EVENT_DELETE,
        data
    );
}

// ------------------------------------------------------------
// Create calculator page
// ------------------------------------------------------------

static void createCalculatorPage()
{
    clearMainContent();

    setPageTitle("PICO CALCULATOR");

    calculatorExpression = "";

    calculatorDisplay = createPicoLabel(
        mainContent,
        "0",
        12,
        10,
        296,
        false
    );

    const char *keys[4][4] = {
        {"7", "8", "9", "/"},
        {"4", "5", "6", "*"},
        {"1", "2", "3", "-"},
        {"C", "0", "=", "+"}
    };

    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 4; col++) {

            char key = keys[row][col][0];

            createCalculatorKey(
                mainContent,
                keys[row][col],
                key,
                12 + col * 75,
                55 + row * 58
            );
        }
    }

    calculatorInitialized = true;
}

// ------------------------------------------------------------
// Clock page
// ------------------------------------------------------------

static void createClockPage()
{
    clearMainContent();

    setPageTitle("PICO CLOCK");

    lv_obj_t *clockInfo = createPicoLabel(
        mainContent,
        "System uptime:",
        12,
        30,
        280,
        false
    );

    (void)clockInfo;

    uint32_t seconds = millis() / 1000;

    String uptime =
        String(seconds / 3600) + " hours " +
        String((seconds / 60) % 60) + " minutes";

    createPicoLabel(
        mainContent,
        uptime.c_str(),
        12,
        75,
        290,
        true
    );
}

// ------------------------------------------------------------
// Open utility application
// ------------------------------------------------------------

static void openStudyApplication()
{
    if (!canOpenPage(Page::STUDY)) {
        showAccessDenied();
        return;
    }

    uiState.currentPage = Page::STUDY;

    createStudyPage();
}

static void openNotesApplication()
{
    if (!canOpenPage(Page::NOTES)) {
        showAccessDenied();
        return;
    }

    uiState.currentPage = Page::NOTES;

    createNotesPage();
}

static void openCalculatorApplication()
{
    if (!canOpenPage(Page::CALCULATOR)) {
        showAccessDenied();
        return;
    }

    uiState.currentPage = Page::CALCULATOR;

    createCalculatorPage();
}

// ------------------------------------------------------------
// Utility system update
// ------------------------------------------------------------

static void updateStudyAndUtilityApps()
{
    // Clock currently displays uptime.
    // Real-time clock requires an RTC or network time source.
}

// ============================================================
// END OF PART 17/18
// ============================================================
// ============================================================
// PART 18/18 — INTEGRATION & FINAL UPDATE
// SECTION 1/2
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// Integration state
// ------------------------------------------------------------

static bool integrationInitialized = false;
static uint32_t lastSystemUpdate = 0;
static uint32_t lastStatusUpdate = 0;

static lv_obj_t *notificationLabel = nullptr;
static lv_obj_t *errorLabel = nullptr;

// ------------------------------------------------------------
// Initialize application state
// ------------------------------------------------------------

static void initializeApplicationState()
{
    uiState.currentPage = Page::HOME;
    uiState.mode = Mode::OWNER;

    appRunning = true;

    updateRequested = true;

    aiRequestPending = false;
    voiceProcessingPending = false;
    wifiScanPending = false;
    fileRefreshPending = false;
    permissionRequestPending = false;

    initializeDualAISystem();
    initializeVoiceAssistant();
    initializeBrowserSystem();
    initializeSettingsSystem();
    initializeModeSystem();

    integrationInitialized = true;
}

// ------------------------------------------------------------
// Notification system
// ------------------------------------------------------------

static void showNotification(const char *message)
{
    if (!message) return;

    Serial.print("[PICO] ");
    Serial.println(message);

    if (!displayAvailable || !popupLayer) {
        return;
    }

    if (notificationLabel &&
        lv_obj_is_valid(notificationLabel)) {

        lv_obj_delete(notificationLabel);
        notificationLabel = nullptr;
    }

    notificationLabel = lv_label_create(popupLayer);

    lv_label_set_text(
        notificationLabel,
        message
    );

    lv_obj_set_width(
        notificationLabel,
        280
    );

    lv_label_set_long_mode(
        notificationLabel,
        LV_LABEL_LONG_WRAP
    );

    lv_obj_align(
        notificationLabel,
        LV_ALIGN_BOTTOM_MID,
        0,
        -12
    );
}

// ------------------------------------------------------------
// Error notification
// ------------------------------------------------------------

static void showError(const char *message)
{
    if (!message) return;

    Serial.print("[PICO ERROR] ");
    Serial.println(message);

    if (!displayAvailable || !popupLayer) {
        return;
    }

    if (errorLabel &&
        lv_obj_is_valid(errorLabel)) {

        lv_obj_delete(errorLabel);
        errorLabel = nullptr;
    }

    errorLabel = lv_label_create(popupLayer);

    lv_label_set_text(
        errorLabel,
        message
    );

    lv_obj_set_width(
        errorLabel,
        280
    );

    lv_label_set_long_mode(
        errorLabel,
        LV_LABEL_LONG_WRAP
    );

    lv_obj_align(
        errorLabel,
        LV_ALIGN_TOP_MID,
        0,
        8
    );
}

// ------------------------------------------------------------
// Permission request
// ------------------------------------------------------------

static void requestPermission(
    PermissionType permission
) {
    (void)permission;

    permissionRequestPending = true;

    showNotification(
        "Permission confirmation is required."
    );
}

// ------------------------------------------------------------
// Permission result
// ------------------------------------------------------------

static void processPermissionResult(bool granted)
{
    permissionRequestPending = false;

    if (granted) {
        showNotification("Permission granted.");
    }
    else {
        showNotification("Permission denied.");
    }
}

// ------------------------------------------------------------
// Save application state
// ------------------------------------------------------------

static void saveApplicationState()
{
    if (!PicoStorage::isReady()) {
        return;
    }

    String state;

    state.reserve(128);

    state += "PICO_STATE_V1\n";
    state += "MODE=";
    state +=
        uiState.mode == Mode::OWNER
            ? "OWNER\n"
            : "PUBLIC\n";

    state += "BRIGHTNESS=";
    state += String(settings.brightness);
    state += "\n";

    PicoStorage::writeTextFile(
        "/PICO/system_state.txt",
        state.c_str()
    );
}

// ------------------------------------------------------------
// Restore application state
// ------------------------------------------------------------

static void restoreApplicationState()
{
    if (!PicoStorage::isReady()) {
        return;
    }

    String state;

    if (!PicoStorage::readTextFile(
            "/PICO/system_state.txt",
            state)) {
        return;
    }

    if (state.indexOf("MODE=PUBLIC") >= 0) {
        uiState.mode = Mode::PUBLIC;
    }
    else {
        uiState.mode = Mode::OWNER;
    }
}

// ------------------------------------------------------------
// Open application router
// ------------------------------------------------------------

static void openApplication(AppID app)
{
    switch (app) {

        case AppID::AI_ASSISTANT:
            openAIAssistantPage();
            break;

        case AppID::BROWSER:
            openBrowserApplication();
            break;

        case AppID::FILE_MANAGER:
            uiState.currentPage = Page::FILE_MANAGER;
            createFileManagerPage();
            break;

        case AppID::GAMES:
            openGamesApplication();
            break;

        case AppID::MODELS:
            openModelsApplication();
            break;

        case AppID::GALLERY:
            openGalleryApplication();
            break;

        case AppID::STUDY:
            openStudyApplication();
            break;

        case AppID::NOTES:
            openNotesApplication();
            break;

        case AppID::CALCULATOR:
            openCalculatorApplication();
            break;

        default:
            showNotification(
                "Application is not available."
            );
            break;
    }
}

// ------------------------------------------------------------
// Close current application
// ------------------------------------------------------------

static void closeApplication()
{
    runnerGameActive = false;

    disableVoiceListening();

    closeBrowserApplication();
    closeGalleryAndMedia();
    closeGamesAndModels();
    closeFileManagerPage();
    closeWiFiPage();
    closeHotspotPage();
    closeRepeaterPage();

    hideKeyboard();

    uiState.currentPage = Page::HOME;

    refreshDashboard();
}

// ------------------------------------------------------------
// Process application events
// ------------------------------------------------------------

static void processApplicationEvents()
{
    updateDualAISystem();

    updateVoiceAndChatSystem();

    updateBrowserSystem();

    updateSettingsSystem();

    updateWiFiPage();

    updateHotspotPage();

    updateRepeaterPage();

    updateGamesAndModels();

    updateGalleryAndMedia();

    updateStudyAndUtilityApps();

    updateFileManagerPage();

    updateKeyboard();

    processTouchInput();
}

// ------------------------------------------------------------
// Update system status
// ------------------------------------------------------------

static void updateSystemStatus()
{
    if (!displayAvailable) {
        return;
    }

    updateClockDisplay();

    updateStatusBarVisibility();

    updateNavigationVisibility();

    updatePicoCoreVisual(
        aiRequestPending ||
        voiceListeningEnabled
    );
}

// ------------------------------------------------------------
// Main integration update
// ------------------------------------------------------------

static void updateIntegratedSystem()
{
    if (!integrationInitialized) {
        return;
    }

    uint32_t now = millis();

    if (now - lastSystemUpdate >= UI_UPDATE_INTERVAL) {

        lastSystemUpdate = now;

        processApplicationEvents();

        if (displayAvailable) {
            lv_timer_handler();
        }
    }

    if (now - lastStatusUpdate >= STATUS_UPDATE_INTERVAL) {

        lastStatusUpdate = now;

        updateSystemStatus();
    }
}

// ============================================================
// END OF PART 18 — SECTION 1/2
// ============================================================
// ============================================================
// PART 18/18 — INTEGRATION & FINAL UPDATE
// SECTION 2/2
// ============================================================

namespace PicoUI {

using namespace PicoInternal;

// ------------------------------------------------------------
// Initialize PICO UI
// ------------------------------------------------------------

void begin()
{
    Serial.println("[PICO UI] Starting...");

    initializeApplicationState();

    initializeDisplay();

    if (displayAvailable) {

        initializeUIComponents();

        initializeTouchInput();

        initializeDashboard();

        showHomePage();

        Serial.println(
            "[PICO UI] Display interface initialized."
        );
    }
    else {
        Serial.println(
            "[PICO UI] Display driver unavailable."
        );
    }

    restoreApplicationState();

    updateRequested = true;

    Serial.println("[PICO UI] Ready.");
}

// ------------------------------------------------------------
// Main UI update
// ------------------------------------------------------------

void update()
{
    if (!appRunning) {
        return;
    }

    updateIntegratedSystem();
}

// ------------------------------------------------------------
// Set operating mode
// ------------------------------------------------------------

void setMode(Mode mode)
{
    if (mode == Mode::OWNER) {
        applyOwnerModeConfiguration();
    }
    else {
        applyPublicModeRestrictions();
    }

    applyMode(mode);

    saveApplicationState();
}

// ------------------------------------------------------------
// Get operating mode
// ------------------------------------------------------------

Mode getMode()
{
    return uiState.mode;
}

// ------------------------------------------------------------
// Open requested page
// ------------------------------------------------------------

void openPage(Page page)
{
    if (!canOpenPage(page)) {
        showAccessDenied();
        return;
    }

    uiState.currentPage = page;

    switch (page) {

        case Page::HOME:
            showHomePage();
            break;

        case Page::SETTINGS:
            createSettingsPage();
            break;

        case Page::NETWORK:
            createWiFiPage();
            break;

        case Page::FILE_MANAGER:
            createFileManagerPage();
            break;

        case Page::AI_ASSISTANT:
            openAIAssistantPage();
            break;

        case Page::BROWSER:
            openBrowserApplication();
            break;

        case Page::GALLERY:
            openGalleryApplication();
            break;

        case Page::VIDEO_PLAYER:
        case Page::MUSIC_PLAYER:
            openMediaPlayerApplication();
            break;

        case Page::GAMES:
            openGamesApplication();
            break;

        case Page::MODELS:
            openModelsApplication();
            break;

        case Page::STUDY:
            openStudyApplication();
            break;

        case Page::NOTES:
            openNotesApplication();
            break;

        case Page::CALCULATOR:
            openCalculatorApplication();
            break;

        case Page::SOUND:
            createSoundPage();
            break;

        case Page::SYSTEM:
        case Page::ABOUT:
            createSystemInformationPage();
            break;

        default:
            showNotification(
                "This page is not implemented yet."
            );
            break;
    }
}

// ------------------------------------------------------------
// Get current page
// ------------------------------------------------------------

Page getCurrentPage()
{
    return uiState.currentPage;
}

// ------------------------------------------------------------
// Return to home
// ------------------------------------------------------------

void goHome()
{
    hideKeyboard();

    uiState.currentPage = Page::HOME;

    showHomePage();
}

// ------------------------------------------------------------
// Go back
// ------------------------------------------------------------

void goBack()
{
    hideKeyboard();

    if (uiState.currentPage == Page::HOME) {
        return;
    }

    uiState.currentPage = Page::HOME;

    showHomePage();
}

// ============================================================
// END OF PART 18/18
// ============================================================

} // namespace PicoUI
