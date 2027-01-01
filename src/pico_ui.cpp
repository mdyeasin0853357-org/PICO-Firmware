// PICO Owner-only glass UI integration source
// Complete single-file UI source based on the preserved 18-part application implementation.
// Owner-only interface; persistent bottom navigation bar disabled.
// Source edits are not a substitute for PlatformIO compilation or physical hardware testing.
// ============================================================
// YEASIN AI POCKET - PICO
// Main UI and Application System
// Integrated PICO UI build: light glass theme, AI Studio, Mini App registry/runtime,
// SD File Manager, HTTPS text reader, Wi-Fi connection/repeater controls.
// Mini Apps are declarative LVGL JSON only; native firmware build remains external.
// HARDWARE/ENGINE LIMITS: this source alone does not provide a JavaScript browser engine,
// general-purpose video/audio decoder, 3D renderer, BLE phone-link service or full game suite.
// Those features require separate engines/drivers and hardware integration; UI controls do not
// make unsupported codecs, peripherals or services functional.
// PART 01 / 18
// Core Architecture, State and Data Structures
// ============================================================

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <FS.h>
#include <lvgl.h>
#include <Arduino_GFX_Library.h>
#include <TJpg_Decoder.h>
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
#include "pico_theme.h"

// Optional private configuration. Never commit secrets.h to a public repository.
#if __has_include("secrets.h")
  #include "secrets.h"
#endif
#ifndef PICO_GEMINI_API_KEY
  #define PICO_GEMINI_API_KEY ""
#endif
#ifndef PICO_OPENAI_API_KEY
  #define PICO_OPENAI_API_KEY ""
#endif
#ifndef PICO_ROOT_CA_CERT
  #define PICO_ROOT_CA_CERT ""
#endif
#ifndef PICO_GEMINI_MODEL
  #define PICO_GEMINI_MODEL "gemini-2.5-flash"
#endif
#ifndef PICO_OPENAI_MODEL
  #define PICO_OPENAI_MODEL "gpt-4.1-mini"
#endif

// ============================================================
// PICO INTERNAL NAMESPACE
// ============================================================

namespace PicoInternal {

// Public page/mode enums are declared by pico_ui.h in namespace PicoUI.
using PicoUI::Mode;
using PicoUI::Page;

// Forward declarations for functions used before their definitions.
static void refreshFileList();
static void refreshGalleryList();
static void createGamesPage();
static void createStudyPage();
static void updateNavigationVisibility(bool visible);
static void hideKeyboard();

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
    FILE_MANAGER,
    CODE_STUDIO,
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
    OPENAI,
    GEMINI,
    CODING_AI,
    LOCAL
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
    COMPLEX_REASONING,
    CHAT,
    SEARCH,
    CODE,
    STUDY,
    DEVICE_CONTROL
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
    RATE_LIMITED,
    SUCCESS,
    ERROR
};

struct AIConfig {
    AIProvider preferredProvider = AIProvider::AUTO_SELECT;
    AIProvider provider = AIProvider::GEMINI;
    AIProvider secondaryProvider = AIProvider::CODING_AI;
    String modelName;
    String apiKey;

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
    // Conversation ring buffer: retained across page changes and persisted to SD.
    AIMessage conversation[MAX_AI_MESSAGES];
    uint8_t conversationCount = 0;
    bool historyLoaded = false;
    bool historyAvailable = false;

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
    VOICE_DISABLED,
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
    bool darkTheme = false;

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
    bool navigationVisible = false;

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
static int16_t filteredTouchX = 0;
static int16_t filteredTouchY = 0;
static bool touchFilterInitialized = false;

// Gesture navigation state (single-pointer touchscreen).
static bool picoGestureTouchActive = false;
static int16_t picoGestureStartX = 0;
static int16_t picoGestureStartY = 0;
static uint32_t picoGestureStartMs = 0;
static bool picoGesturePending = false;
static uint8_t picoGesturePendingType = 0; // 1=Home, 2=Recent Apps, 3=Back
static lv_obj_t* picoGestureHandle = nullptr;

// Most recently used application pages, newest first.
static PicoUI::Page picoRecentPages[8];
static uint8_t picoRecentPageCount = 0;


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
static uint32_t wifiScanStartedAt = 0;
static bool fileRefreshPending = false;

static bool permissionRequestPending = false;

// ------------------------------------------------------------
// INTERNAL FUNCTION DECLARATIONS
// Implementations are provided in later parts.
// ------------------------------------------------------------

static void initializeApplicationState();
static void attachKeyboardToTextArea(lv_obj_t *textArea);
static void createKeyboardInterface();
static void createRepeaterPage();

static void initializeDisplay();
static void initializeTouch();

static void createMainInterface();
static void updateMainInterface();

static void updateSystemStatus();
static void updateClockDisplay();

static void processTouchInput();
static void createGestureNavigationHandle();
static void showRecentAppsPage();
static void recordRecentPage(PicoUI::Page page);
static void processApplicationEvents();

static void showNotification(const char* message);
static void showError(const char* message);

static void requestPermission(PermissionType permission);
static void processPermissionResult(bool approved);

static void openApplication(AppID app);
static void closeApplication();

static void saveApplicationState();
static void restoreApplicationState();
static bool picoRequestAIText(const String &prompt, String &answer);
static void picoRecordAIMessage(const char *role, const char *content);
static bool picoSaveAIHistory();
static void picoAIStudioLoadSavedTheme();
static void createInstalledAppShortcuts();
static void createHomeAppManagerPage();
static void createDynamicHomeCards();
static void picoMiniAppBackEvent(lv_event_t *event);
static void picoOpenMiniApp(uint8_t index);
static bool picoAIStudioEnsureFolders();
static bool picoAIStudioWriteText(const String &path, const String &content);
static void picoUnregisterInstalledAppByPath(const String &path);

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

static const lv_color_t COLOR_BACKGROUND = lv_color_hex(0xEAF2FF);
static const lv_color_t COLOR_SURFACE = lv_color_hex(0xFFFFFF);
static const lv_color_t COLOR_PANEL = lv_color_hex(0xF4F8FF);
static const lv_color_t COLOR_PRIMARY = lv_color_hex(0x1678E8);
static const lv_color_t COLOR_ACCENT = lv_color_hex(0x16B8D4);
static const lv_color_t COLOR_TEXT = lv_color_hex(0x172B4D);
static const lv_color_t COLOR_MUTED = lv_color_hex(0x61738F);

static const lv_color_t COLOR_SUCCESS =
    lv_color_hex(0x65B891);

static const lv_color_t COLOR_WARNING =
    lv_color_hex(0xE5B66A);

static const lv_color_t COLOR_ERROR =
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
        &stylePanel, lv_color_hex(0xFFFFFF));
    lv_style_set_bg_opa(
        &stylePanel, LV_OPA_90);
    lv_style_set_bg_grad_color(
        &stylePanel, lv_color_hex(0xDCEBFF));
    lv_style_set_bg_grad_dir(
        &stylePanel, LV_GRAD_DIR_VER);
    lv_style_set_radius(
        &stylePanel, 14);
    lv_style_set_border_width(
        &stylePanel, 1);
    lv_style_set_border_color(
        &stylePanel, lv_color_hex(0xB9D1F2));
    lv_style_set_pad_all(
        &stylePanel, 8);

    // Card
    lv_style_init(&styleCard);
    lv_style_set_bg_color(
        &styleCard, lv_color_hex(0xFFFFFF));
    lv_style_set_bg_opa(
        &styleCard, LV_OPA_90);
    lv_style_set_bg_grad_color(
        &styleCard, lv_color_hex(0xE6F3FF));
    lv_style_set_bg_grad_dir(
        &styleCard, LV_GRAD_DIR_VER);
    lv_style_set_radius(
        &styleCard, 12);
    lv_style_set_border_width(
        &styleCard, 1);
    lv_style_set_border_color(
        &styleCard, lv_color_hex(0xC2D8F5));
    lv_style_set_pad_all(
        &styleCard, 8);

    // Button
    lv_style_init(&styleButton);
    lv_style_set_bg_color(
        &styleButton, lv_color_hex(0x1688F5));
    lv_style_set_bg_opa(
        &styleButton, LV_OPA_COVER);
    lv_style_set_bg_grad_color(
        &styleButton, lv_color_hex(0x8957E8));
    lv_style_set_bg_grad_dir(
        &styleButton, LV_GRAD_DIR_VER);
    lv_style_set_text_color(
        &styleButton, lv_color_hex(0xFFFFFF));
    lv_style_set_radius(
        &styleButton, 10);
    lv_style_set_border_width(
        &styleButton, 1);
    lv_style_set_border_color(
        &styleButton, lv_color_hex(0x5A8EF0));
    lv_style_set_pad_all(
        &styleButton, 8);

    // Button pressed
    lv_style_init(&styleButtonPressed);
    lv_style_set_bg_color(
        &styleButtonPressed, lv_color_hex(0x19B8B2));
    lv_style_set_bg_grad_color(
        &styleButtonPressed, lv_color_hex(0x3987E8));
    lv_style_set_bg_grad_dir(
        &styleButtonPressed, LV_GRAD_DIR_VER);
    lv_style_set_bg_opa(
        &styleButtonPressed, LV_OPA_COVER);
    lv_style_set_text_color(
        &styleButtonPressed, lv_color_hex(0xFFFFFF));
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
        &styleNavigation, LV_OPA_50);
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
// Shared button factory for all application pages
// ------------------------------------------------------------

static lv_obj_t* createStyledButton(lv_obj_t* parent) {
    lv_obj_t* button = lv_button_create(parent);
    if (button != nullptr) {
        lv_obj_add_style(button, &styleButton, 0);
        lv_obj_add_style(button, &styleButtonPressed, LV_STATE_PRESSED);
    }
    return button;
}

// ------------------------------------------------------------
// 8. CREATE BUTTON
// ------------------------------------------------------------

static lv_obj_t* createPicoButton(
    lv_obj_t* parent,
    const char* text,
    int x,
    int y,
    int width,
    int height,
    lv_event_cb_t callback = nullptr
) {

    if (parent == nullptr) {
        return nullptr;
    }

    lv_obj_t* button = createStyledButton(parent);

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
        lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(label, width > 14 ? width - 14 : width);
        lv_obj_set_height(label, height > 8 ? height - 8 : height);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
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
        lv_color_hex(0xF7FBFF),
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
        SCREEN_HEIGHT - 90
    );

    lv_obj_set_style_bg_color(mainContent, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(mainContent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(mainContent, 1, 0);
    lv_obj_set_style_border_color(mainContent, lv_color_hex(0xDCE5F0), 0);
    lv_obj_set_style_radius(mainContent, 16, 0);
    lv_obj_set_style_pad_all(mainContent, 5, 0);

    // Content pages can exceed the 340px viewport; keep them reachable
    // without allowing objects to paint outside the display.
    lv_obj_add_flag(mainContent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(mainContent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(mainContent, LV_SCROLLBAR_MODE_AUTO);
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
    createKeyboardInterface();
    // Restore the last approved AI Studio theme after base styles exist.
    picoAIStudioLoadSavedTheme();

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
    // Every application opens on a clean white surface; the Home page
    // deliberately overrides this with its transparent wallpaper-style layer.
    lv_obj_set_style_bg_color(mainContent, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(mainContent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(mainContent, 1, 0);
    lv_obj_set_style_border_color(mainContent, lv_color_hex(0xD5E4F8), 0);
    lv_obj_set_style_radius(mainContent, 16, 0);
    lv_obj_set_style_pad_all(mainContent, 6, 0);
    lv_obj_set_scroll_dir(mainContent, LV_DIR_VER);
    lv_obj_add_flag(mainContent, LV_OBJ_FLAG_SCROLLABLE);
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
static uint32_t picoLastLvglTickMs = 0;
static uint32_t picoDisplayFlushCount = 0;
static bool picoDisplayFullBufferMode = false;

// Board-specific JC3248W535 / AXS15231B QSPI display objects.
static Arduino_DataBus* picoLcdBus = nullptr;
static Arduino_GFX* picoLcdPanel = nullptr;
static Arduino_Canvas* picoLcdCanvas = nullptr;
static bool picoBacklightPwmReady = false;

static void picoSetBoardBacklight(uint8_t brightness)
{
    if (brightness > 100) brightness = 100;
    if (!picoBacklightPwmReady) {
        picoBacklightPwmReady = ledcAttach(PicoBoard::PIN_BACKLIGHT, 5000, 8);
    }
    if (picoBacklightPwmReady) {
        const uint32_t duty = (static_cast<uint32_t>(brightness) * 255U) / 100U;
        ledcWrite(PicoBoard::PIN_BACKLIGHT, duty);
    } else {
        pinMode(PicoBoard::PIN_BACKLIGHT, OUTPUT);
        digitalWrite(PicoBoard::PIN_BACKLIGHT, brightness == 0 ? LOW : HIGH);
    }
}

static bool picoBeginBoardDisplay()
{
    if (picoLcdCanvas != nullptr) return true;

    pinMode(PicoBoard::PIN_BACKLIGHT, OUTPUT);
    digitalWrite(PicoBoard::PIN_BACKLIGHT, LOW);

    picoLcdBus = new Arduino_ESP32QSPI(
        PicoBoard::PIN_LCD_CS, PicoBoard::PIN_LCD_SCK,
        PicoBoard::PIN_LCD_D0, PicoBoard::PIN_LCD_D1,
        PicoBoard::PIN_LCD_D2, PicoBoard::PIN_LCD_D3
    );
    if (picoLcdBus == nullptr) {
        Serial.println("[PICO DISPLAY] QSPI bus allocation failed.");
        return false;
    }

    picoLcdPanel = new Arduino_AXS15231B(
        picoLcdBus, GFX_NOT_DEFINED, 0, false,
        PicoBoard::SCREEN_WIDTH, PicoBoard::SCREEN_HEIGHT,
        0, 0, 0, 0,
        axs15231b_320480_type1_init_operations,
        sizeof(axs15231b_320480_type1_init_operations)
    );
    if (picoLcdPanel == nullptr) {
        Serial.println("[PICO DISPLAY] LCD panel allocation failed.");
        return false;
    }

    picoLcdCanvas = new Arduino_Canvas(
        PicoBoard::SCREEN_WIDTH, PicoBoard::SCREEN_HEIGHT,
        picoLcdPanel, 0, 0, 0
    );
    if (picoLcdCanvas == nullptr || !picoLcdCanvas->begin()) {
        Serial.println("[PICO DISPLAY] Canvas/panel initialization failed.");
        return false;
    }

    picoLcdCanvas->fillScreen(0x0000);
    picoLcdCanvas->flush();
    picoSetBoardBacklight(settings.brightness);
    Serial.println("[PICO DISPLAY] AXS15231B QSPI display initialized.");
    return true;
}

static void picoFlushBoardDisplay(const lv_area_t* area, const uint8_t* pixelMap)
{
    if (picoLcdCanvas == nullptr || area == nullptr || pixelMap == nullptr) return;

    const int32_t x1 = area->x1, y1 = area->y1;
    const int32_t x2 = area->x2, y2 = area->y2;
    if (x1 < 0 || y1 < 0 || x2 >= PicoBoard::SCREEN_WIDTH ||
        y2 >= PicoBoard::SCREEN_HEIGHT || x1 > x2 || y1 > y2) {
        Serial.println("[PICO DISPLAY] Rejected invalid LVGL flush area.");
        return;
    }

    const int16_t width = static_cast<int16_t>(x2 - x1 + 1);
    const int16_t height = static_cast<int16_t>(y2 - y1 + 1);
    const uint16_t* rgb565 = reinterpret_cast<const uint16_t*>(pixelMap);
    picoLcdCanvas->draw16bitRGBBitmap(
        static_cast<int16_t>(x1), static_cast<int16_t>(y1),
        const_cast<uint16_t*>(rgb565), width, height
    );
    picoLcdCanvas->flush();

    ++picoDisplayFlushCount;
    if (picoDisplayFlushCount <= 5) {
        Serial.printf("[PICO DISPLAY] Flush #%lu area=(%ld,%ld)-(%ld,%ld)\n",
            static_cast<unsigned long>(picoDisplayFlushCount),
            static_cast<long>(x1), static_cast<long>(y1),
            static_cast<long>(x2), static_cast<long>(y2));
    }
}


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
        picoLastLvglTickMs = millis();
        Serial.println("[PICO DISPLAY] LVGL initialized.");
    }

    if (displayPort.begin == nullptr || displayPort.flush == nullptr) {
        if (!registerDisplayDriver(picoBeginBoardDisplay, picoFlushBoardDisplay,
                                   picoSetBoardBacklight)) {
            Serial.println("[PICO DISPLAY] Board display driver registration failed.");
            return;
        }
    }

    if (!displayPort.begin()) {
        Serial.println("[PICO DISPLAY] Board display initialization failed.");
        return;
    }

    picoDisplay = lv_display_create(SCREEN_WIDTH, SCREEN_HEIGHT);
    if (picoDisplay == nullptr) {
        Serial.println("[PICO DISPLAY] LVGL display creation failed.");
        return;
    }
    lv_display_set_flush_cb(picoDisplay, picoDisplayFlushCallback);
    lv_display_set_color_format(picoDisplay, LV_COLOR_FORMAT_RGB565);

    const size_t fullFrameBytes =
        static_cast<size_t>(SCREEN_WIDTH) * SCREEN_HEIGHT * sizeof(lv_color_t);
    displayBuffer1 = static_cast<uint8_t*>(heap_caps_malloc(
        fullFrameBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));

    if (displayBuffer1 != nullptr) {
        displayBuffer2 = nullptr;
        picoDisplayFullBufferMode = true;
        lv_display_set_buffers(picoDisplay, displayBuffer1, nullptr,
                               fullFrameBytes, LV_DISPLAY_RENDER_MODE_FULL);
        Serial.println("[PICO DISPLAY] Full-frame PSRAM buffer enabled.");
    } else {
        const size_t partialBytes =
            static_cast<size_t>(SCREEN_WIDTH) * 40U * sizeof(lv_color_t);
        displayBuffer1 = static_cast<uint8_t*>(heap_caps_malloc(
            partialBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        displayBuffer2 = static_cast<uint8_t*>(heap_caps_malloc(
            partialBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        if (displayBuffer1 == nullptr || displayBuffer2 == nullptr) {
            Serial.println("[PICO DISPLAY] Draw buffer allocation failed.");
            if (displayBuffer1) { heap_caps_free(displayBuffer1); displayBuffer1 = nullptr; }
            if (displayBuffer2) { heap_caps_free(displayBuffer2); displayBuffer2 = nullptr; }
            return;
        }
        picoDisplayFullBufferMode = false;
        lv_display_set_buffers(picoDisplay, displayBuffer1, displayBuffer2,
                               partialBytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
        Serial.println("[PICO DISPLAY] Internal-RAM partial buffers enabled.");
    }

    screenRoot = lv_display_get_screen_active(picoDisplay);
    if (screenRoot == nullptr) {
        Serial.println("[PICO DISPLAY] Screen root unavailable.");
        return;
    }

    displayAvailable = true;
    if (displayPort.setBacklight) displayPort.setBacklight(settings.brightness);
    Serial.println("[PICO DISPLAY] Display initialized.");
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

    if (touchController.read(point) && point.touched) {
        // Clamp noisy/out-of-range controller values to the actual LVGL display.
        const int16_t rawX = static_cast<int16_t>(
            constrain(static_cast<int>(point.x), 0, SCREEN_WIDTH - 1));
        const int16_t rawY = static_cast<int16_t>(
            constrain(static_cast<int>(point.y), 0, SCREEN_HEIGHT - 1));

        // A light low-pass filter suppresses single-sample jitter while keeping
        // finger movement responsive. First contact is never delayed.
        if (!touchFilterInitialized) {
            filteredTouchX = rawX;
            filteredTouchY = rawY;
            touchFilterInitialized = true;
        } else {
            filteredTouchX = static_cast<int16_t>(
                (static_cast<int32_t>(filteredTouchX) * 3 + rawX) / 4);
            filteredTouchY = static_cast<int16_t>(
                (static_cast<int32_t>(filteredTouchY) * 3 + rawY) / 4);
        }

        data->state = LV_INDEV_STATE_PRESSED;
        data->point.x = filteredTouchX;
        data->point.y = filteredTouchY;

        currentTouch = point;
        currentTouch.x = filteredTouchX;
        currentTouch.y = filteredTouchY;
        lastTouchRead = millis();

        if (!picoGestureTouchActive) {
            picoGestureTouchActive = true;
            picoGestureStartX = filteredTouchX;
            picoGestureStartY = filteredTouchY;
            picoGestureStartMs = millis();
        }
    } else {
        if (picoGestureTouchActive) {
            const int16_t dx = static_cast<int16_t>(filteredTouchX - picoGestureStartX);
            const int16_t dy = static_cast<int16_t>(filteredTouchY - picoGestureStartY);
            const uint32_t heldMs = millis() - picoGestureStartMs;

            // Edge-to-right is Back. Upward swipe is Home; upward swipe held
            // for at least 450 ms opens Recent Apps.
            if (picoGestureStartX <= 26 && dx >= 68 && abs(dy) <= 105) {
                picoGesturePendingType = 3;
                picoGesturePending = true;
            } else if (dy <= -82 && abs(dx) <= 105) {
                picoGesturePendingType = (heldMs >= 450) ? 2 : 1;
                picoGesturePending = true;
            }
            picoGestureTouchActive = false;
        }
        data->state = LV_INDEV_STATE_RELEASED;
        data->point.x = filteredTouchX;
        data->point.y = filteredTouchY;
        currentTouch.touched = false;
        touchFilterInitialized = false;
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

    createGestureNavigationHandle();

    Serial.println(
        "[PICO TOUCH] LVGL touch input ready."
    );
}


// ------------------------------------------------------------
// 10. PROCESS TOUCH INPUT
// ------------------------------------------------------------

static void processTouchInput() {

    if (!touchAvailable || !isDisplayReady() || picoTouchInput == nullptr) {
        return;
    }

    createGestureNavigationHandle();
    if (!picoGesturePending) return;

    const uint8_t gesture = picoGesturePendingType;
    picoGesturePending = false;
    picoGesturePendingType = 0;

    // Do not navigate while a modal dialog or permission prompt owns the UI.
    if (uiState.dialogOpen || permissionRequestPending) return;

    if (gesture == 3) {
        PicoUI::goBack();
    } else if (gesture == 2) {
        showRecentAppsPage();
    } else if (gesture == 1) {
        PicoUI::goHome();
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

static void dashboardCodeStudioEvent(lv_event_t* event) {
    if (lv_event_get_code(event) == LV_EVENT_CLICKED) {
        PicoUI::openPage(PicoUI::Page::APPS);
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
// Consistent built-in LVGL app icons (rendered with LVGL symbol font).
// These are real icon glyphs, not text abbreviations such as "WEB" or "FILE".
// ------------------------------------------------------------
static const char* picoAppIcon(PicoUI::Page page) {
    using PicoUI::Page;
    switch (page) {
        case Page::HOME: return LV_SYMBOL_HOME;
        case Page::AI_ASSISTANT: return LV_SYMBOL_CHARGE;
        case Page::BROWSER: return LV_SYMBOL_EYE_OPEN;
        case Page::WALLPAPER: return LV_SYMBOL_IMAGE;
        case Page::GALLERY: return LV_SYMBOL_IMAGE;
        case Page::VIDEO_PLAYER: return LV_SYMBOL_VIDEO;
        case Page::MUSIC_PLAYER: return LV_SYMBOL_AUDIO;
        case Page::GAMES: return LV_SYMBOL_PLAY;
        case Page::MODELS: return LV_SYMBOL_IMAGE;
        case Page::STUDY: return LV_SYMBOL_LIST;
        case Page::NOTES: return LV_SYMBOL_EDIT;
        case Page::CALCULATOR: return LV_SYMBOL_PLUS;
        case Page::CALENDAR: return LV_SYMBOL_LIST;
        case Page::CLOCK: return LV_SYMBOL_BELL;
        case Page::WEATHER: return LV_SYMBOL_TINT;
        case Page::NETWORK: return LV_SYMBOL_WIFI;
        case Page::BLUETOOTH: return LV_SYMBOL_BLUETOOTH;
        case Page::PHONE_LINK: return LV_SYMBOL_CALL;
        case Page::FILE_MANAGER: return LV_SYMBOL_DIRECTORY;
        case Page::STORAGE: return LV_SYMBOL_SD_CARD;
        case Page::SETTINGS: return LV_SYMBOL_SETTINGS;
        case Page::DISPLAY_SETTINGS: return LV_SYMBOL_IMAGE;
        case Page::SOUND: return LV_SYMBOL_VOLUME_MID;
        case Page::POWER: return LV_SYMBOL_POWER;
        case Page::SECURITY: return LV_SYMBOL_EYE_OPEN;
        case Page::PRIVACY: return LV_SYMBOL_EYE_CLOSE;
        case Page::ABOUT: return LV_SYMBOL_FILE;
        case Page::SYSTEM: return LV_SYMBOL_SETTINGS;
        default: return LV_SYMBOL_FILE;
    }
}

// ------------------------------------------------------------
// 4. CREATE OWNER DASHBOARD
// ------------------------------------------------------------

static void createOwnerDashboard() {
    if (mainContent == nullptr) return;
    clearMainContent();
    lv_obj_set_style_bg_color(mainContent, lv_color_hex(0x153D91), 0);
    lv_obj_set_style_bg_grad_color(mainContent, lv_color_hex(0x6650C9), 0);
    lv_obj_set_style_bg_grad_dir(mainContent, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_opa(mainContent, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(mainContent, 0, 0);
    lv_obj_set_style_pad_all(mainContent, 0, 0);
    // If a valid SD JPEG wallpaper has been selected, render it behind Home cards.
    PicoUI::applyHomeWallpaper();
    lv_obj_set_scroll_dir(mainContent, LV_DIR_VER);
    lv_obj_add_flag(mainContent, LV_OBJ_FLAG_SCROLLABLE);
    setPageTitle("PICO");

    // The shared status bar already owns the live clock, connectivity and PICO Core.
    // Keep the dashboard greeting below it to avoid duplicate/static status values.
    lv_obj_t *hello = createPicoCard(mainContent, 8, 18, 288, 62);
    if (hello) {
        lv_obj_set_style_bg_color(hello, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_grad_color(hello, lv_color_hex(0x8E7BFF), 0);
        lv_obj_set_style_bg_grad_dir(hello, LV_GRAD_DIR_HOR, 0);
        lv_obj_set_style_bg_opa(hello, LV_OPA_50, 0);
        lv_obj_set_style_border_color(hello, lv_color_hex(0xD7E7FF), 0);
        lv_obj_set_style_border_width(hello, 1, 0);
        lv_obj_set_style_radius(hello, 18, 0);
        lv_obj_set_style_shadow_width(hello, 12, 0);
        lv_obj_set_style_shadow_opa(hello, LV_OPA_30, 0);
    }
    lv_obj_t *greet = createPicoLabel(mainContent, "Hello, I'm PICO\nYour AI Companion", 18, 29, 268, false);
    if (greet) { lv_obj_set_style_text_color(greet, lv_color_white(), 0); lv_obj_set_style_text_align(greet, LV_TEXT_ALIGN_CENTER, 0); }

    struct HomeTile { const char *name; PicoUI::Page page; int x,y; uint32_t color; lv_event_cb_t cb; };
    const HomeTile tiles[] = {
        {"AI Assistant", PicoUI::Page::AI_ASSISTANT, 10, 92, 0x2B8FEF, dashboardAIEvent},
        {"Browser", PicoUI::Page::BROWSER, 160, 92, 0x198ED6, dashboardBrowserEvent},
        {"3D Models", PicoUI::Page::MODELS, 10, 184, 0x8A5BE8, dashboardModelsEvent},
        {"Games", PicoUI::Page::GAMES, 160, 184, 0x26B77B, [](lv_event_t *e){ LV_UNUSED(e); PicoUI::openPage(PicoUI::Page::GAMES); }}
    };
    for (const auto &t : tiles) {
        lv_obj_t *card = createPicoCard(mainContent, t.x, t.y, 140, 82);
        if (!card) continue;
        lv_obj_set_style_bg_color(card, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_80, 0);
        lv_obj_set_style_border_color(card, lv_color_hex(0xD9E8FF), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_radius(card, 18, 0);
        lv_obj_set_style_shadow_width(card, 8, 0);
        lv_obj_set_style_shadow_opa(card, LV_OPA_30, 0);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t *glyph = lv_image_create(card);
        if (glyph) {
            lv_image_set_src(glyph, picoAppIcon(t.page));
            lv_image_set_scale(glyph, 512);
            lv_obj_set_style_image_recolor(glyph, lv_color_hex(t.color), 0);
            lv_obj_set_style_image_recolor_opa(glyph, LV_OPA_COVER, 0);
            lv_obj_align(glyph, LV_ALIGN_TOP_MID, 0, 8);
        }
        lv_obj_t *label = createPicoLabel(card, t.name, 5, 47, 130, false);
        if (label) { lv_obj_set_style_text_color(label, lv_color_hex(0x14233D), 0); lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0); }
        lv_obj_add_event_cb(card, t.cb, LV_EVENT_CLICKED, nullptr);
    }

    lv_obj_t *dock = createPicoCard(mainContent, 7, 279, 290, 48);
    if (dock) {
        lv_obj_set_style_bg_color(dock, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(dock, LV_OPA_30, 0);
        lv_obj_set_style_border_color(dock, lv_color_hex(0xC6DFFF), 0);
        lv_obj_set_style_border_width(dock, 1, 0);
        lv_obj_set_style_radius(dock, 18, 0);
    }
    lv_obj_t *settings = createPicoButton(mainContent, "Settings", 10, 286, 88, 34, [](lv_event_t *e){ LV_UNUSED(e); PicoUI::openPage(PicoUI::Page::SETTINGS); });
    lv_obj_t *wifi = createPicoButton(mainContent, "Wi-Fi", 111, 286, 88, 34, [](lv_event_t *e){ LV_UNUSED(e); PicoUI::openPage(PicoUI::Page::NETWORK); });
    lv_obj_t *power = createPicoButton(mainContent, "Power", 212, 286, 82, 34, [](lv_event_t *e){ LV_UNUSED(e); PicoUI::openPage(PicoUI::Page::POWER); });
    if (settings) lv_obj_set_style_bg_color(settings, lv_color_hex(0x397BE0), 0);
    if (wifi) lv_obj_set_style_bg_color(wifi, lv_color_hex(0x169ED2), 0);
    if (power) lv_obj_set_style_bg_color(power, lv_color_hex(0x7655D9), 0);
    createDynamicHomeCards();
    lv_obj_scroll_to_y(mainContent, 0, LV_ANIM_OFF);
}

// ------------------------------------------------------------
// ALL APPS DRAWER - one unified Owner interface
// ------------------------------------------------------------

static void allAppsTileEvent(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const uintptr_t raw = (uintptr_t)lv_event_get_user_data(event);
    PicoUI::openPage(static_cast<PicoUI::Page>(raw));
}

static void createAllAppsPage() {
    if (!isDisplayReady() || mainContent == nullptr) return;
    clearMainContent();
    uiState.currentPage = PicoUI::Page::APPS;
    setPageTitle("All Apps");

    lv_obj_t* searchHint = createPicoCard(mainContent, 6, 4, 292, 34);
    if (searchHint) {
        lv_obj_set_style_bg_color(searchHint, lv_color_hex(0xF5F9FF), 0);
        lv_obj_set_style_bg_opa(searchHint, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(searchHint, lv_color_hex(0xC8DDF8), 0);
        createPicoLabel(searchHint, "Search apps from the app list", 10, 8, 270, true);
    }

    struct AppTile { const char* title; uint32_t color; PicoUI::Page page; };
    static const AppTile tiles[] = {
        {"AI Assistant", 0x247FE8, PicoUI::Page::AI_ASSISTANT},
        {"Browser", 0x13A9D5, PicoUI::Page::BROWSER},
        {"Google", 0x4285F4, PicoUI::Page::BROWSER},
        {"YouTube", 0xE53935, PicoUI::Page::BROWSER},
        {"File Manager", 0xE9A323, PicoUI::Page::FILE_MANAGER},
        {"Wi-Fi", 0x168FE8, PicoUI::Page::NETWORK},
        {"Calculator", 0x8062E8, PicoUI::Page::CALCULATOR},
        {"Calendar", 0xE65A85, PicoUI::Page::CALENDAR},
        {"Notes", 0xE7A52A, PicoUI::Page::NOTES},
        {"Gallery", 0xA34FE0, PicoUI::Page::GALLERY},
        {"Wallpaper", 0x4C9DE8, PicoUI::Page::WALLPAPER},
        {"Video", 0xE64E83, PicoUI::Page::VIDEO_PLAYER},
        {"Music", 0xD94E9A, PicoUI::Page::MUSIC_PLAYER},
        {"Games", 0x6856D8, PicoUI::Page::GAMES},
        {"3D Models", 0x14A6A6, PicoUI::Page::MODELS},
        {"Study", 0x2587B8, PicoUI::Page::STUDY},
        {"Clock", 0x328BCE, PicoUI::Page::CLOCK},
        {"Weather", 0xE6A52C, PicoUI::Page::WEATHER},
        {"Bluetooth", 0x3479D8, PicoUI::Page::BLUETOOTH},
        {"Phone Link", 0x258E9D, PicoUI::Page::PHONE_LINK},
        {"Settings", 0x4A78D8, PicoUI::Page::SETTINGS},
        {"Display", 0xE5A62B, PicoUI::Page::DISPLAY_SETTINGS},
        {"System", 0x687DA0, PicoUI::Page::SYSTEM},
        {"Security", 0x26A47B, PicoUI::Page::SECURITY},
        {"Privacy", 0x328F9B, PicoUI::Page::PRIVACY},
        {"Power", 0xE65A69, PicoUI::Page::POWER},
        {"Storage", 0x2D9CB8, PicoUI::Page::STORAGE},
        {"About PICO", 0x687DA0, PicoUI::Page::ABOUT}
    };

    const int tileW = 92, tileH = 62, gapX = 6, gapY = 7, startX = 5, startY = 46;
    for (size_t i = 0; i < sizeof(tiles) / sizeof(tiles[0]); ++i) {
        const int col = (int)(i % 3);
        const int row = (int)(i / 3);
        const int x = startX + col * (tileW + gapX);
        const int y = startY + row * (tileH + gapY);
        lv_obj_t* tile = createPicoCard(mainContent, x, y, tileW, tileH);
        if (!tile) continue;
        lv_obj_set_style_bg_color(tile, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(tile, lv_color_hex(tiles[i].color), 0);
        lv_obj_set_style_border_width(tile, 1, 0);
        lv_obj_set_style_radius(tile, 13, 0);
        lv_obj_set_style_shadow_width(tile, 5, 0);
        lv_obj_set_style_shadow_opa(tile, LV_OPA_20, 0);
        lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t* icon = lv_image_create(tile);
        if (icon) {
            lv_image_set_src(icon, picoAppIcon(tiles[i].page));
            lv_image_set_scale(icon, 384);
            lv_obj_set_style_image_recolor(icon, lv_color_hex(tiles[i].color), 0);
            lv_obj_set_style_image_recolor_opa(icon, LV_OPA_COVER, 0);
            lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 7);
        }
        lv_obj_t* title = createPicoLabel(tile, tiles[i].title, 3, 35, 86, false);
        if (title) {
            lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);
            lv_obj_set_style_text_font(title, LV_FONT_DEFAULT, 0);
        }
        lv_obj_add_event_cb(tile, allAppsTileEvent, LV_EVENT_CLICKED,
                            (void*)(uintptr_t)tiles[i].page);
    }

    const int actionY = 6 + startY + 9 * (tileH + gapY);
    lv_obj_t* codeStudio = createPicoButton(mainContent, "Code Studio", 6, actionY, 140, 34,
        [](lv_event_t* e) { LV_UNUSED(e); openApplication(AppID::CODE_STUDIO); });
    lv_obj_t* customize = createPicoButton(mainContent, "Customize Home", 154, actionY, 138, 34,
        [](lv_event_t* e) { LV_UNUSED(e); createHomeAppManagerPage(); });
    if (codeStudio) {
        lv_obj_set_style_bg_color(codeStudio, lv_color_hex(0x1688F5), 0);
        lv_obj_set_style_bg_grad_color(codeStudio, lv_color_hex(0x8957E8), 0);
    }
    if (customize) {
        lv_obj_set_style_bg_color(customize, lv_color_hex(0x6D5CE7), 0);
        lv_obj_set_style_bg_grad_color(customize, lv_color_hex(0x287FEA), 0);
    }
}

// ------------------------------------------------------------
// 5. CREATE PUBLIC DASHBOARD (retained for source compatibility)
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

    uiState.mode = PicoUI::Mode::OWNER;
    createOwnerDashboard();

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

// Gesture handle and Recent Apps screen
// ------------------------------------------------------------

static const char* recentPageTitle(PicoUI::Page page) {
    using PicoUI::Page;
    switch (page) {
        case Page::SETTINGS: return "Settings";
        case Page::NETWORK: return "Wi-Fi";
        case Page::FILE_MANAGER: return "File Manager";
        case Page::AI_ASSISTANT: return "AI Assistant";
        case Page::BROWSER: return "Browser";
        case Page::WALLPAPER: return "Wallpaper";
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
        case Page::BLUETOOTH: return "Bluetooth";
        case Page::PHONE_LINK: return "Phone Link";
        case Page::SOUND: return "Sound Settings";
        case Page::APPS: return "Apps";
        default: return "PICO App";
    }
}

static void recordRecentPage(PicoUI::Page page) {
    using PicoUI::Page;
    if (page == Page::HOME || page == Page::APPS) return;
    if (picoRecentPageCount > 0 && picoRecentPages[0] == page) return;

    uint8_t existing = picoRecentPageCount;
    for (uint8_t i = 0; i < picoRecentPageCount; ++i) {
        if (picoRecentPages[i] == page) { existing = i; break; }
    }
    if (existing < picoRecentPageCount) {
        for (uint8_t i = existing; i > 0; --i) picoRecentPages[i] = picoRecentPages[i - 1];
    } else {
        if (picoRecentPageCount < 8) ++picoRecentPageCount;
        for (uint8_t i = picoRecentPageCount - 1; i > 0; --i) picoRecentPages[i] = picoRecentPages[i - 1];
    }
    picoRecentPages[0] = page;
}

static void recentAppOpenEvent(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const uintptr_t encoded = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
    if (encoded == 0) return;
    PicoUI::openPage(static_cast<PicoUI::Page>(encoded - 1));
}

static void recentAppCloseEvent(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    const uintptr_t encoded = reinterpret_cast<uintptr_t>(lv_event_get_user_data(event));
    if (encoded == 0) return;
    const PicoUI::Page target = static_cast<PicoUI::Page>(encoded - 1);
    for (uint8_t i = 0; i < picoRecentPageCount; ++i) {
        if (picoRecentPages[i] == target) {
            for (uint8_t j = i; j + 1 < picoRecentPageCount; ++j)
                picoRecentPages[j] = picoRecentPages[j + 1];
            --picoRecentPageCount;
            break;
        }
    }
    showRecentAppsPage();
}

static void recentAppsClearEvent(lv_event_t* event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
    picoRecentPageCount = 0;
    showRecentAppsPage();
}

static void showRecentAppsPage() {
    if (!isDisplayReady() || mainContent == nullptr) return;
    hideKeyboard();
    uiState.currentPage = PicoUI::Page::APPS; // Reuse the existing page enum for this transient view.
    clearMainContent();
    setPageTitle("Recent Apps");

    lv_obj_t* hint = lv_label_create(mainContent);
    if (hint) {
        lv_label_set_text(hint, "Swipe up to return Home  |  Tap an app to switch");
        lv_obj_set_pos(hint, 5, 4);
        lv_obj_set_width(hint, SCREEN_WIDTH - 34);
        lv_label_set_long_mode(hint, LV_LABEL_LONG_WRAP);
    }

    if (picoRecentPageCount == 0) {
        lv_obj_t* empty = lv_label_create(mainContent);
        if (empty) {
            lv_label_set_text(empty, "No recent apps yet.");
            lv_obj_align(empty, LV_ALIGN_CENTER, 0, 12);
        }
    } else {
        for (uint8_t i = 0; i < picoRecentPageCount && i < 6; ++i) {
            const int col = i % 2;
            const int row = i / 2;
            lv_obj_t* card = createStyledButton(mainContent);
            if (!card) continue;
            lv_obj_set_size(card, 136, 48);
            lv_obj_set_pos(card, 5 + col * 143, 38 + row * 54);
            lv_obj_t* label = lv_label_create(card);
            if (label) {
                lv_label_set_text(label, recentPageTitle(picoRecentPages[i]));
                lv_obj_align(label, LV_ALIGN_LEFT_MID, 8, 0);
                lv_obj_set_width(label, 88);
                lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
            }
            const uintptr_t encoded = static_cast<uintptr_t>(picoRecentPages[i]) + 1;
            lv_obj_add_event_cb(card, recentAppOpenEvent, LV_EVENT_CLICKED,
                                reinterpret_cast<void*>(encoded));
            lv_obj_t* closeButton = createStyledButton(card);
            if (closeButton) {
                lv_obj_set_size(closeButton, 26, 26);
                lv_obj_align(closeButton, LV_ALIGN_RIGHT_MID, -4, 0);
                lv_obj_t* closeLabel = lv_label_create(closeButton);
                if (closeLabel) { lv_label_set_text(closeLabel, "x"); lv_obj_center(closeLabel); }
                lv_obj_add_event_cb(closeButton, recentAppCloseEvent, LV_EVENT_CLICKED,
                                    reinterpret_cast<void*>(encoded));
            }
        }
    }

    lv_obj_t* home = createPicoButton(mainContent, "Home", 8, 214, 88, 34,
        [](lv_event_t* e) { LV_UNUSED(e); PicoUI::goHome(); });
    lv_obj_t* clear = createPicoButton(mainContent, "Clear All", 104, 214, 100, 34,
        recentAppsClearEvent);
    LV_UNUSED(home);
    LV_UNUSED(clear);
}

static void createGestureNavigationHandle() {
    if (picoGestureHandle != nullptr && lv_obj_is_valid(picoGestureHandle)) return;
    lv_obj_t* top = lv_layer_top();
    if (top == nullptr) return;
    picoGestureHandle = lv_obj_create(top);
    if (picoGestureHandle == nullptr) return;
    lv_obj_remove_style_all(picoGestureHandle);
    lv_obj_set_size(picoGestureHandle, 42, 5);
    lv_obj_align(picoGestureHandle, LV_ALIGN_BOTTOM_MID, 0, -7);
    lv_obj_set_style_radius(picoGestureHandle, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(picoGestureHandle, lv_color_hex(0x25364A), 0);
    lv_obj_set_style_bg_opa(picoGestureHandle, LV_OPA_70, 0);
    lv_obj_set_style_border_width(picoGestureHandle, 0, 0);
    lv_obj_clear_flag(picoGestureHandle, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(picoGestureHandle, LV_OBJ_FLAG_IGNORE_LAYOUT);
}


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

    lv_obj_t* button = createStyledButton(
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
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
        lv_obj_set_width(label, 64);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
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
    uiState.mode = PicoUI::Mode::OWNER;

    createDashboard();

    uiState.navigationVisible = false;
    updateNavigationVisibility(false);
    updatePicoCoreVisual(false);
}


// ------------------------------------------------------------
// 12. UPDATE NAVIGATION VISIBILITY
// ------------------------------------------------------------

static void updateNavigationVisibility(
    bool visible
) {
    (void)visible;
    uiState.navigationVisible = false;
    setComponentVisibility(navigationBar, false);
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

    uiState.navigationVisible = false;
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

    // Owner-only build: Public Mode remains reserved for a later release.
    if (newMode != PicoUI::Mode::OWNER) {
        Serial.println("[PICO MODE] Public Mode is disabled in this build.");
        return;
    }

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

    (void)event;
    showNotification("Public Mode is disabled for now.");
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

    updateNavigationVisibility(false);
    uiState.navigationVisible = false;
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
static bool selectedWiFiSecure = true;
struct WiFiNetworkChoice { String ssid; bool secure; };
static String pendingWiFiSSID = "";
static String pendingWiFiPassword = "";
static bool pendingWiFiSave = false;
static bool wifiPageInitialized = false;

// Save credentials only after the station reports a successful connection.
static void processPendingWiFiSave()
{
    if (!pendingWiFiSave) return;

    if (WiFiManagerPico::isConnected()) {
        if (WiFiManagerPico::getSSID() == pendingWiFiSSID) {
            const bool saved = WiFiManagerPico::saveNetwork(
                pendingWiFiSSID.c_str(), pendingWiFiPassword.c_str());
            pendingWiFiSave = false;
            pendingWiFiSSID = "";
            pendingWiFiPassword = "";
            showNotification(saved
                ? "Connected. Network saved."
                : "Connected, but saved-network list is full.");
        }
    } else if (!WiFiManagerPico::isConnecting()) {
        const String error = WiFiManagerPico::getLastError();
        pendingWiFiSave = false;
        pendingWiFiSSID = "";
        pendingWiFiPassword = "";
        if (!error.isEmpty()) showError(error.c_str());
    }
}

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

static void selectWiFiNetwork(const String &ssid, bool secured)
{
    selectedWiFiSSID = ssid;
    selectedWiFiSecure = secured;

    if (wifiSelectedLabel) {
        String text = "Selected: " + selectedWiFiSSID;
        text += secured ? " (password required)" : " (open network)";
        lv_label_set_text(wifiSelectedLabel, text.c_str());
    }

    if (wifiPasswordArea) {
        lv_textarea_set_text(wifiPasswordArea, "");
        if (secured) lv_obj_clear_flag(wifiPasswordArea, LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(wifiPasswordArea, LV_OBJ_FLAG_HIDDEN);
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
        (selectedWiFiSecure && wifiPasswordArea)
        ? lv_textarea_get_text(wifiPasswordArea)
        : "";

    if (selectedWiFiSecure && (!password || strlen(password) == 0)) {
        showNotification("Enter the Wi-Fi password first.");
        return;
    }

    if (WiFiManagerPico::connect(
            selectedWiFiSSID.c_str(),
            password)) {

        pendingWiFiSSID = selectedWiFiSSID;
        pendingWiFiPassword = password ? password : "";
        pendingWiFiSave = true;
        showNotification("Wi-Fi connection started.");
    }
    else {
        const String error = WiFiManagerPico::getLastError();
        showError(error.isEmpty()
            ? "Could not start Wi-Fi connection."
            : error.c_str());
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

static void renderWiFiNetworkResults(int networkCount)
{
    if (!wifiListContainer) return;

    lv_obj_clean(wifiListContainer);

    if (wifiNetworkCountLabel) {
        String countText = "Available networks: ";
        countText += String(networkCount);
        lv_label_set_text(wifiNetworkCountLabel, countText.c_str());
    }

    if (networkCount <= 0) {
        lv_obj_t *emptyLabel = lv_label_create(wifiListContainer);
        lv_label_set_text(emptyLabel, "No networks found.");
        return;
    }

    for (int i = 0; i < networkCount; ++i) {
        const String ssid = WiFi.SSID(i);
        if (ssid.isEmpty()) continue;

        const int rssi = WiFi.RSSI(i);
        const bool secured = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;

        lv_obj_t *networkButton = createStyledButton(wifiListContainer);
        if (!networkButton) continue;

        lv_obj_set_width(networkButton, LV_PCT(100));
        lv_obj_set_height(networkButton, 38);
        lv_obj_set_style_margin_bottom(networkButton, 4, 0);

        String networkText = ssid;
        networkText += "  |  ";
        networkText += String(rssi);
        networkText += " dBm";
        networkText += secured ? "  [LOCK]" : "  [OPEN]";

        lv_obj_t *networkLabel = lv_label_create(networkButton);
        lv_label_set_text(networkLabel, networkText.c_str());
        lv_obj_set_width(networkLabel, LV_PCT(96));
        lv_label_set_long_mode(networkLabel, LV_LABEL_LONG_DOT);
        lv_obj_center(networkLabel);

        auto *choice = new WiFiNetworkChoice{ssid, secured};
        lv_obj_add_event_cb(
            networkButton,
            [](lv_event_t *event) {
                if (lv_event_get_code(event) != LV_EVENT_CLICKED) return;
                auto *stored = static_cast<WiFiNetworkChoice *>(
                    lv_event_get_user_data(event));
                if (stored) selectWiFiNetwork(stored->ssid, stored->secure);
            },
            LV_EVENT_CLICKED,
            choice
        );
        lv_obj_add_event_cb(
            networkButton,
            [](lv_event_t *event) {
                if (lv_event_get_code(event) != LV_EVENT_DELETE) return;
                delete static_cast<WiFiNetworkChoice *>(
                    lv_event_get_user_data(event));
            },
            LV_EVENT_DELETE,
            choice
        );
    }
}

static void refreshWiFiNetworkList()
{
    if (!wifiListContainer) return;

    if (!WiFiManagerPico::isEnabled()) {
        if (wifiNetworkCountLabel) {
            lv_label_set_text(wifiNetworkCountLabel, "Enable Wi-Fi before scanning.");
        }
        return;
    }

    if (wifiScanPending) {
        showNotification("Wi-Fi scan is already running.");
        return;
    }

    lv_obj_clean(wifiListContainer);
    if (wifiNetworkCountLabel) {
        lv_label_set_text(wifiNetworkCountLabel, "Scanning nearby networks...");
    }

    // Start an asynchronous scan so the LVGL event loop remains responsive.
    WiFi.scanDelete();
    const int scanResult = WiFi.scanNetworks(true, true);
    if (scanResult == WIFI_SCAN_FAILED) {
        wifiScanPending = false;
        if (wifiNetworkCountLabel) {
            lv_label_set_text(wifiNetworkCountLabel, "Could not start Wi-Fi scan.");
        }
        showError("Wi-Fi scan could not start.");
        return;
    }

    wifiScanPending = true;
    wifiScanStartedAt = millis();
    showNotification("Scanning Wi-Fi networks...");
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

    lv_obj_set_size(wifiPasswordArea, SCREEN_WIDTH - 40, 42);
    lv_textarea_set_one_line(wifiPasswordArea, true);
    lv_textarea_set_password_mode(wifiPasswordArea, true);
    lv_obj_add_flag(wifiPasswordArea, LV_OBJ_FLAG_HIDDEN);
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
    attachKeyboardToTextArea(wifiPasswordArea);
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
            createStyledButton(wifiSavedListContainer);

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
    lv_obj_set_style_bg_color(mainContent, lv_color_hex(0xF7F9FD), 0);
    lv_obj_set_style_bg_opa(mainContent, LV_OPA_COVER, 0);
    wifiPageInitialized = true;
    lv_obj_t *heading = createPicoCard(mainContent, 7, 3, 290, 42);
    if (heading) { lv_obj_set_style_bg_color(heading, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_border_color(heading, lv_color_hex(0xDCE5F2), 0); lv_obj_set_style_border_width(heading, 1, 0); lv_obj_set_style_radius(heading, 14, 0); }

    lv_obj_t *container = mainContent;

    wifiStatusLabel = createPicoLabel(
        container,
        "Wi-Fi: Disconnected",
        14, 8, 280
    );

    wifiSelectedLabel = createPicoLabel(
        container,
        "Selected: None",
        14, 30, 280,
        true
    );

    // Password input
    createWiFiPasswordInput(container);

    // Connect button
    lv_obj_t *connectButton =
        createStyledButton(container);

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
        createStyledButton(container);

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
        createStyledButton(container);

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

    // Open the repeater setup screen. ESP32-S3 uses one 2.4 GHz radio, so
    // real repeat/NAT support also depends on the companion WiFiManager implementation.
    lv_obj_t *repeaterButton = createPicoButton(
        container, "WI-FI REPEATER", 120, 204, 176, 34,
        [](lv_event_t *event) { (void)event; createRepeaterPage(); }
    );
    (void)repeaterButton;

    // Scan button
    lv_obj_t *scanButton =
        createStyledButton(container);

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

    lv_obj_t *wifiPanels[] = {wifiListContainer, wifiSavedListContainer};
    for (auto *panel : wifiPanels) if (panel) {
        lv_obj_set_style_bg_color(panel, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_border_color(panel, lv_color_hex(0xDCE5F2), 0);
        lv_obj_set_style_border_width(panel, 1, 0);
        lv_obj_set_style_radius(panel, 13, 0);
        lv_obj_set_style_pad_all(panel, 6, 0);
    }
    refreshSavedWiFiList();
    updateWiFiStatus();
}

// ============================================================
// UPDATE WI-FI PAGE
// ============================================================

static void updateWiFiPage()
{
    if (!wifiPageInitialized) return;

    if (wifiScanPending) {
        const int result = WiFi.scanComplete();
        if (result >= 0) {
            wifiScanPending = false;
            renderWiFiNetworkResults(result);
            WiFi.scanDelete();
            showNotification("Wi-Fi scan completed.");
        } else if (result == WIFI_SCAN_FAILED) {
            wifiScanPending = false;
            WiFi.scanDelete();
            if (wifiNetworkCountLabel) {
                lv_label_set_text(wifiNetworkCountLabel, "Wi-Fi scan failed.");
            }
            showError("Wi-Fi scan failed.");
        } else if (millis() - wifiScanStartedAt > 20000U) {
            wifiScanPending = false;
            WiFi.scanDelete();
            if (wifiNetworkCountLabel) {
                lv_label_set_text(wifiNetworkCountLabel, "Wi-Fi scan timed out.");
            }
            showError("Wi-Fi scan timed out.");
        }
    }

    updateWiFiStatus();
}

// ============================================================
// CLOSE WI-FI PAGE
// ============================================================

static void closeWiFiPage()
{
    wifiPageInitialized = false;
    wifiScanPending = false;

    wifiPasswordArea = nullptr;
    wifiStatusLabel = nullptr;
    wifiSelectedLabel = nullptr;
    wifiNetworkCountLabel = nullptr;
    wifiSavedListContainer = nullptr;
    wifiListContainer = nullptr;

    selectedWiFiSSID = "";
    selectedWiFiSecure = true;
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
        createStyledButton(mainContent);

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
        createStyledButton(mainContent);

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
        createStyledButton(mainContent);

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
        createStyledButton(mainContent);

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
static lv_obj_t *repeaterRangeLabel = nullptr;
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

        if (WiFiManagerPico::isInternetSharingActive()) {
            lv_label_set_text(
                repeaterStatusLabel,
                "Repeater: INTERNET SHARING ACTIVE"
            );
        } else if (WiFiManagerPico::isRepeaterConnected()) {
            const String status = String("Upstream connected; sharing unavailable. ") +
                                  WiFiManagerPico::getLastError();
            lv_label_set_text(repeaterStatusLabel, status.c_str());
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
        clients += String(WiFiManagerPico::getClientCount());
        lv_label_set_text(repeaterClientLabel, clients.c_str());
    }
    if (repeaterRangeLabel) {
        String range = "Upstream signal: ";
        if (WiFi.status() == WL_CONNECTED) {
            const int rssi = WiFi.RSSI();
            range += String(rssi) + " dBm (";
            if (rssi >= -55) range += "Excellent";
            else if (rssi >= -67) range += "Good";
            else if (rssi >= -75) range += "Fair";
            else range += "Weak";
            range += ")";
        } else {
            range += "Not connected";
        }
        range += "\nHotspot IP: ";
        range += WiFi.softAPIP().toString();
        lv_label_set_text(repeaterRangeLabel, range.c_str());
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

    lv_obj_set_size(input, SCREEN_WIDTH - 40, 38);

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

    attachKeyboardToTextArea(input);
    return input;
}

// ------------------------------------------------------------
// Create repeater page
// ------------------------------------------------------------

static void createRepeaterPage()
{
    clearMainContent();
    setPageTitle("WI-FI REPEATER");
    createPicoButton(mainContent, "BACK TO WI-FI", 8, 0, 130, 30,
        [](lv_event_t *event) { (void)event; createWiFiPage(); });

    repeaterPageInitialized = true;

    repeaterStatusLabel = createPicoLabel(
        mainContent,
        "Repeater: OFF",
        10, 38, 290
    );

    repeaterSourceLabel = createPicoLabel(
        mainContent,
        "Source: Not connected",
        10, 62, 290,
        true
    );

    repeaterClientLabel = createPicoLabel(mainContent, "Connected devices: 0", 10, 82, 290, true);
    repeaterRangeLabel = createPicoLabel(mainContent, "Upstream signal: --\nHotspot IP: --", 10, 102, 290, true);

    repeaterSSIDInput = createRepeaterInput(
        mainContent,
        "Main Wi-Fi SSID",
        126,
        false
    );

    repeaterPasswordInput = createRepeaterInput(
        mainContent,
        "Main Wi-Fi password",
        168,
        true
    );

    repeaterHotspotSSIDInput = createRepeaterInput(
        mainContent,
        "PICO hotspot name",
        210,
        false
    );

    repeaterHotspotPasswordInput = createRepeaterInput(
        mainContent,
        "PICO hotspot password (8+)",
        252,
        true
    );

    // Start button
    lv_obj_t *startButton =
        createStyledButton(mainContent);

    lv_obj_set_size(startButton, 110, 38);

    lv_obj_align(
        startButton,
        LV_ALIGN_TOP_LEFT,
        10, 304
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
        createStyledButton(mainContent);

    lv_obj_set_size(stopButton, 110, 38);

    lv_obj_align(
        stopButton,
        LV_ALIGN_TOP_LEFT,
        130, 304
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
        createStyledButton(mainContent);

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
static bool selectedFileIsDirectory = false;
static bool filePageInitialized = false;
static String selectedMediaPath = "";
static void createMediaPlayerPage();

// Rename/create dialog state. The dialog uses LVGL's on-screen keyboard.
enum class FileDialogAction : uint8_t { NONE, RENAME, CREATE_FOLDER, COPY, MOVE };
static FileDialogAction fileDialogAction = FileDialogAction::NONE;
static lv_obj_t *fileDialog = nullptr;
static lv_obj_t *fileDialogText = nullptr;
static lv_obj_t *fileDialogKeyboard = nullptr;
static uint32_t deleteConfirmAt = 0;
static String deleteConfirmPath = "";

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
    selectedFileIsDirectory = false;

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
    selectedFileIsDirectory = false;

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
    selectedFileIsDirectory = isDirectory;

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

    selectFileEntry(
        String(data->path),
        data->isDirectory,
        data->size
    );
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

    lv_obj_t *row = createStyledButton(fileListPanel);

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
// FILE NAME DIALOG (rename / create folder)
// ============================================================

static void closeFileDialog()
{
    if (fileDialog) lv_obj_delete(fileDialog);
    fileDialog = nullptr;
    fileDialogText = nullptr;
    fileDialogKeyboard = nullptr;
    fileDialogAction = FileDialogAction::NONE;
}

static bool isSafeEntryName(const char *name)
{
    if (!name || !name[0]) return false;
    if (strstr(name, "..") || strchr(name, '/') || strchr(name, '\\')) return false;
    if (strlen(name) > 48) return false;
    return true;
}

// Copy a file or directory tree on the SD card. This is bounded by depth and
// validates every path stays inside /PICO. It copies data only; it never executes it.
static bool picoCopyPathRecursive(const String &source, const String &destination, uint8_t depth = 0)
{
    if (depth > 8 || !source.startsWith("/PICO") || !destination.startsWith("/PICO")) return false;
    if (destination == source || destination.startsWith(source + "/")) return false;
    File src = SD.open(source.c_str(), FILE_READ);
    if (!src) return false;
    if (src.isDirectory()) {
        src.close();
        if (SD.exists(destination.c_str()) || !SD.mkdir(destination.c_str())) return false;
        File dir = SD.open(source.c_str(), FILE_READ);
        if (!dir) return false;
        File entry = dir.openNextFile();
        while (entry) {
            String entryName = String(entry.name());
            int slash = entryName.lastIndexOf('/');
            if (slash >= 0) entryName = entryName.substring(slash + 1);
            String childSource = source + "/" + entryName;
            String childDestination = destination + "/" + entryName;
            entry.close();
            bool ok = picoCopyPathRecursive(childSource, childDestination, depth + 1);
            if (!ok) { dir.close(); return false; }
            entry = dir.openNextFile();
        }
        dir.close();
        return true;
    }
    if (SD.exists(destination.c_str())) { src.close(); return false; }
    File dst = SD.open(destination.c_str(), FILE_WRITE);
    if (!dst) { src.close(); return false; }
    uint8_t buffer[1024];
    bool ok = true;
    while (src.available()) {
        int count = src.read(buffer, sizeof(buffer));
        if (count <= 0 || dst.write(buffer, static_cast<size_t>(count)) != static_cast<size_t>(count)) {
            ok = false;
            break;
        }
        yield();
    }
    src.close();
    dst.flush();
    dst.close();
    if (!ok) SD.remove(destination.c_str());
    return ok;
}

static String picoBasename(const String &path)
{
    int slash = path.lastIndexOf('/');
    return slash >= 0 ? path.substring(slash + 1) : path;
}

static void fileDialogApplyEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!fileDialogText) return;
    const char *raw = lv_textarea_get_text(fileDialogText);
    if (fileDialogAction == FileDialogAction::COPY || fileDialogAction == FileDialogAction::MOVE) {
        String destinationFolder = String(raw);
        destinationFolder.trim();
        if (!destinationFolder.startsWith("/PICO") || destinationFolder.indexOf("..") >= 0 ||
            destinationFolder.indexOf('\\') >= 0 || destinationFolder.length() >= MAX_PATH_LENGTH ||
            PicoStorage::getEntryCount(destinationFolder.c_str()) < 0) {
            showError("Destination must be an existing folder inside /PICO.");
            return;
        }
        if (selectedFilePath.isEmpty()) { showError("Select a file or folder first."); return; }
        String destination = destinationFolder;
        if (!destination.endsWith("/")) destination += "/";
        destination += picoBasename(selectedFilePath);
        if (destination == selectedFilePath || SD.exists(destination.c_str())) {
            showError("Destination already exists or matches the source.");
            return;
        }
        if (selectedFileIsDirectory && destination.startsWith(selectedFilePath + "/")) {
            showError("A folder cannot be copied or moved into itself.");
            return;
        }
        bool ok = false;
        if (fileDialogAction == FileDialogAction::COPY) {
            ok = picoCopyPathRecursive(selectedFilePath, destination);
        } else {
            ok = selectedFileIsDirectory
                ? PicoStorage::renameFolder(selectedFilePath.c_str(), destination.c_str())
                : PicoStorage::renameFile(selectedFilePath.c_str(), destination.c_str());
        }
        const bool wasCopy = (fileDialogAction == FileDialogAction::COPY);
        closeFileDialog();
        if (ok) {
            selectedFilePath = "";
            selectedFileIsDirectory = false;
            showNotification(wasCopy ? "Copy completed." : "Move completed.");
            refreshFileList();
            updateFilePathLabel();
            if (fileInfoLabel) lv_label_set_text(fileInfoLabel, "No item selected.");
        } else {
            showError("Copy/move failed. Check SD space and destination permissions.");
        }
        return;
    }

    if (!isSafeEntryName(raw)) {
        showError("Enter a valid name (1-48 chars, no slash).");
        return;
    }

    String newPath = currentFilePath;
    if (!newPath.endsWith("/")) newPath += "/";
    newPath += raw;

    bool ok = false;
    if (fileDialogAction == FileDialogAction::RENAME) {
        if (selectedFilePath.isEmpty()) {
            showError("Select a file or folder first.");
            return;
        }
        if (PicoStorage::fileExists(selectedFilePath.c_str())) {
            ok = PicoStorage::renameFile(selectedFilePath.c_str(), newPath.c_str());
        } else {
            ok = PicoStorage::renameFolder(selectedFilePath.c_str(), newPath.c_str());
        }
    } else if (fileDialogAction == FileDialogAction::CREATE_FOLDER) {
        ok = PicoStorage::createFolder(newPath.c_str());
    }

    closeFileDialog();
    if (ok) {
        selectedFilePath = "";
        showNotification("SD card operation completed.");
        refreshFileList();
        updateFilePathLabel();
        if (fileInfoLabel) lv_label_set_text(fileInfoLabel, "No file selected.");
    } else {
        showError("SD card operation failed. Check name and free space.");
    }
}

static void fileDialogCancelEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    closeFileDialog();
}

static void openFileNameDialog(FileDialogAction action, const char *title, const char *initial)
{
    if (fileDialog) closeFileDialog();
    fileDialogAction = action;
    fileDialog = lv_obj_create(lv_layer_top());
    lv_obj_set_size(fileDialog, 312, 452);
    lv_obj_center(fileDialog);
    lv_obj_set_style_bg_color(fileDialog, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(fileDialog, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(fileDialog, 1, 0);
    lv_obj_set_style_pad_all(fileDialog, 8, 0);

    lv_obj_t *heading = lv_label_create(fileDialog);
    lv_label_set_text(heading, title);
    lv_obj_align(heading, LV_ALIGN_TOP_LEFT, 4, 4);

    fileDialogText = lv_textarea_create(fileDialog);
    lv_obj_set_size(fileDialogText, 288, 38);
    lv_obj_align(fileDialogText, LV_ALIGN_TOP_LEFT, 4, 30);
    lv_textarea_set_one_line(fileDialogText, true);
    lv_textarea_set_text(fileDialogText, initial ? initial : "");

    lv_obj_t *apply = createStyledButton(fileDialog);
    lv_obj_set_size(apply, 135, 32);
    lv_obj_align(apply, LV_ALIGN_TOP_LEFT, 4, 74);
    lv_obj_t *applyLabel = lv_label_create(apply);
    lv_label_set_text(applyLabel, "Apply");
    lv_obj_center(applyLabel);
    lv_obj_add_event_cb(apply, fileDialogApplyEvent, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *cancel = createStyledButton(fileDialog);
    lv_obj_set_size(cancel, 135, 32);
    lv_obj_align(cancel, LV_ALIGN_TOP_LEFT, 153, 74);
    lv_obj_t *cancelLabel = lv_label_create(cancel);
    lv_label_set_text(cancelLabel, "Cancel");
    lv_obj_center(cancelLabel);
    lv_obj_add_event_cb(cancel, fileDialogCancelEvent, LV_EVENT_CLICKED, nullptr);

    fileDialogKeyboard = lv_keyboard_create(fileDialog);
    lv_obj_set_size(fileDialogKeyboard, 288, 285);
    lv_obj_align(fileDialogKeyboard, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_keyboard_set_textarea(fileDialogKeyboard, fileDialogText);
}

static void copySelectedFileEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (selectedFilePath.isEmpty()) { showNotification("Select a file or folder first."); return; }
    openFileNameDialog(FileDialogAction::COPY, "Copy to folder path", currentFilePath.c_str());
}

static void moveSelectedFileEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (selectedFilePath.isEmpty()) { showNotification("Select a file or folder first."); return; }
    openFileNameDialog(FileDialogAction::MOVE, "Move to folder path", currentFilePath.c_str());
}

static void createFolderEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!PicoStorage::isReady()) {
        showError("SD card is not ready.");
        return;
    }
    openFileNameDialog(FileDialogAction::CREATE_FOLDER, "Create folder", "NewFolder");
}

// ============================================================
// DELETE SELECTED FILE
// ============================================================

static void deleteSelectedFileEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (selectedFilePath.isEmpty()) {
        showNotification("Select a file or empty folder first.");
        return;
    }
    if (deleteConfirmPath != selectedFilePath || millis() - deleteConfirmAt > 5000) {
        deleteConfirmPath = selectedFilePath;
        deleteConfirmAt = millis();
        showNotification("Tap DELETE again within 5 seconds to confirm.");
        return;
    }

    bool ok = false;
    if (PicoStorage::fileExists(selectedFilePath.c_str())) {
        ok = PicoStorage::deleteFile(selectedFilePath.c_str());
    } else {
        // Folder deletion is intentionally restricted to empty folders.
        ok = PicoStorage::deleteEmptyFolder(selectedFilePath.c_str());
    }
    deleteConfirmPath = "";
    if (ok && selectedFilePath.startsWith("/PICO/Apps/")) {
        picoUnregisterInstalledAppByPath(selectedFilePath);
    }
    selectedFilePath = "";
    if (ok) {
        showNotification("Deleted from SD card. Installed app registry updated if applicable.");
        refreshFileList();
        if (fileInfoLabel) lv_label_set_text(fileInfoLabel, "No file selected.");
    } else {
        showError("Delete failed. Folder may not be empty or path is invalid.");
    }
}

// ============================================================
// RENAME SELECTED FILE
// ============================================================

static void renameSelectedFileEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (selectedFilePath.isEmpty()) {
        showNotification("Select a file or folder first.");
        return;
    }
    int slash = selectedFilePath.lastIndexOf('/');
    if (slash < 0) return;
    String currentName = selectedFilePath.substring(slash + 1);
    openFileNameDialog(FileDialogAction::RENAME, "Rename selected item", currentName.c_str());
}

// Open the selected item. Directories are navigated; supported media are
// handed to the media page; text files are previewed in the details area.
static void openSelectedFileEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (selectedFilePath.isEmpty()) {
        showNotification("Select an item first.");
        return;
    }
    if (selectedFileIsDirectory || !PicoStorage::fileExists(selectedFilePath.c_str())) {
        openFileDirectory(selectedFilePath);
        return;
    }

    String lower = selectedFilePath;
    lower.toLowerCase();
    if (lower.endsWith(".jpg") || lower.endsWith(".jpeg") || lower.endsWith(".png") ||
        lower.endsWith(".bmp") || lower.endsWith(".gif") || lower.endsWith(".mjpeg") ||
        lower.endsWith(".mp4") || lower.endsWith(".m4v") || lower.endsWith(".avi") ||
        lower.endsWith(".mkv") || lower.endsWith(".mov") || lower.endsWith(".mp3") ||
        lower.endsWith(".wav") || lower.endsWith(".ogg") || lower.endsWith(".aac") ||
        lower.endsWith(".m4a")) {
        selectedMediaPath = selectedFilePath;
        uiState.currentPage = Page::VIDEO_PLAYER;
        createMediaPlayerPage();
        return;
    }

    String content;
    if (PicoStorage::readTextFile(selectedFilePath.c_str(), content)) {
        if (content.length() > 700) content = content.substring(0, 700) + "\n[Preview truncated]";
        if (fileInfoLabel) lv_label_set_text(fileInfoLabel, content.c_str());
        showNotification("Text preview opened.");
    } else {
        showNotification("This file type has no registered opener.");
    }
}

// ============================================================
// PICO MINI APP REGISTRY + SAFE LVGL RUNTIME
// PICOAPP2 packages contain declarative PICOVIEW1 JSON only.
// No native code, scripts, eval, or arbitrary filesystem access is executed.
// ============================================================

static const char *PICO_APP_REGISTRY = "/PICO/Apps/registry.json";
static constexpr uint8_t PICO_MAX_INSTALLED_APPS = 12;
static constexpr uint8_t PICO_MAX_APP_COMPONENTS = 18;

struct PicoInstalledApp {
    String id;
    String title;
    String icon;
    String path;
    String version;
};

static PicoInstalledApp picoInstalledApps[PICO_MAX_INSTALLED_APPS];
static uint8_t picoInstalledAppCount = 0;
static String picoRunningMiniAppPath;
static String picoRunningMiniAppTitle;

static bool picoSafeAppId(const String &id)
{
    if (id.isEmpty() || id.length() > 28) return false;
    for (size_t i = 0; i < id.length(); ++i) {
        char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return true;
}

static bool picoLoadInstalledApps()
{
    picoInstalledAppCount = 0;
    if (!PicoStorage::isReady() || !SD.exists(PICO_APP_REGISTRY)) return true;
    File f = SD.open(PICO_APP_REGISTRY, FILE_READ);
    if (!f) return false;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err || !doc.is<JsonArray>()) return false;
    for (JsonObject item : doc.as<JsonArray>()) {
        if (picoInstalledAppCount >= PICO_MAX_INSTALLED_APPS) break;
        PicoInstalledApp app;
        app.id = item["id"] | "";
        app.title = item["title"] | "Mini App";
        app.icon = item["icon"] | "APP";
        app.path = item["path"] | "";
        app.version = item["version"] | "1.0";
        if (!picoSafeAppId(app.id) || !app.path.startsWith("/PICO/Apps/") ||
            app.path.indexOf("..") >= 0 || !SD.exists(app.path.c_str())) continue;
        picoInstalledApps[picoInstalledAppCount++] = app;
    }
    return true;
}

static bool picoSaveInstalledApps()
{
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (uint8_t i = 0; i < picoInstalledAppCount; ++i) {
        JsonObject item = arr.add<JsonObject>();
        item["id"] = picoInstalledApps[i].id;
        item["title"] = picoInstalledApps[i].title;
        item["icon"] = picoInstalledApps[i].icon;
        item["path"] = picoInstalledApps[i].path;
        item["version"] = picoInstalledApps[i].version;
    }
    String temp = String(PICO_APP_REGISTRY) + ".tmp";
    if (SD.exists(temp.c_str())) SD.remove(temp.c_str());
    File f = SD.open(temp.c_str(), FILE_WRITE);
    if (!f) return false;
    size_t n = serializeJson(doc, f);
    f.flush(); f.close();
    if (!n) { SD.remove(temp.c_str()); return false; }
    if (SD.exists(PICO_APP_REGISTRY) && !SD.remove(PICO_APP_REGISTRY)) { SD.remove(temp.c_str()); return false; }
    return SD.rename(temp.c_str(), PICO_APP_REGISTRY);
}

static int picoFindInstalledApp(const String &id)
{
    for (uint8_t i = 0; i < picoInstalledAppCount; ++i)
        if (picoInstalledApps[i].id == id) return i;
    return -1;
}

static void picoUnregisterInstalledAppByPath(const String &path)
{
    if (!picoLoadInstalledApps()) return;
    bool changed = false;
    for (uint8_t i = 0; i < picoInstalledAppCount; ) {
        if (picoInstalledApps[i].path == path) {
            String id = picoInstalledApps[i].id;
            String manifestPath = String("/PICO/Apps/") + id + ".picoapp";
            String backupPath = path + ".bak";
            if (SD.exists(manifestPath.c_str())) SD.remove(manifestPath.c_str());
            if (SD.exists(backupPath.c_str())) SD.remove(backupPath.c_str());
            for (uint8_t j = i + 1; j < picoInstalledAppCount; ++j)
                picoInstalledApps[j - 1] = picoInstalledApps[j];
            --picoInstalledAppCount;
            changed = true;
        } else ++i;
    }
    if (changed) picoSaveInstalledApps();
}

static bool picoRegisterInstalledApp(const String &id, const String &title,
                                     const String &icon, const String &path,
                                     const String &version)
{
    if (!picoSafeAppId(id) || !path.startsWith("/PICO/Apps/") ||
        path.indexOf("..") >= 0 || !SD.exists(path.c_str())) return false;
    picoLoadInstalledApps();
    int existing = picoFindInstalledApp(id);
    if (existing < 0 && picoInstalledAppCount >= PICO_MAX_INSTALLED_APPS) return false;
    uint8_t index = existing >= 0 ? (uint8_t)existing : picoInstalledAppCount++;
    picoInstalledApps[index].id = id;
    picoInstalledApps[index].title = title.substring(0, 30);
    picoInstalledApps[index].icon = icon.substring(0, 6);
    picoInstalledApps[index].path = path;
    picoInstalledApps[index].version = version.substring(0, 16);
    return picoSaveInstalledApps();
}

// --------------------------------------------------------------------------
// Persistent Home App Layout
// Four user-selectable slots. Slot IDs refer only to validated installed Mini
// Apps; an empty slot remains visibly empty. The layout is stored on SD.
// --------------------------------------------------------------------------

static const char *PICO_HOME_LAYOUT_PATH = "/PICO/Settings/home_apps.json";
static String picoHomeSlotIds[4] = {"", "", "", ""};
static uint8_t picoHomeSelectedSlot = 0;

static bool picoLoadHomeLayout()
{
    for (uint8_t i = 0; i < 4; ++i) picoHomeSlotIds[i] = "";
    if (!PicoStorage::isReady()) return true;
    if (!SD.exists(PICO_HOME_LAYOUT_PATH)) {
        // First run: place up to four installed apps in the Home slots.
        for (uint8_t i = 0; i < 4 && i < picoInstalledAppCount; ++i)
            picoHomeSlotIds[i] = picoInstalledApps[i].id;
        return true;
    }
    String json;
    if (!PicoStorage::readTextFile(PICO_HOME_LAYOUT_PATH, json) || json.length() > 2048) return false;
    JsonDocument doc;
    if (deserializeJson(doc, json)) return false;
    JsonArray slots = doc["slots"].as<JsonArray>();
    if (slots.isNull()) return false;
    for (uint8_t i = 0; i < 4 && i < slots.size(); ++i) {
        String id = slots[i] | "";
        if (id.isEmpty() || picoSafeAppId(id)) picoHomeSlotIds[i] = id;
    }
    return true;
}

static bool picoEnsureHomeLayoutDirectory()
{
    if (!PicoStorage::isReady() || SD.cardType() == CARD_NONE) return false;

    // SD.open(..., FILE_WRITE) cannot create missing parent directories.
    // Create the PICO and Settings folders before writing the layout file.
    if (!SD.exists("/PICO") && !SD.mkdir("/PICO")) return false;
    if (!SD.exists("/PICO/Settings") && !SD.mkdir("/PICO/Settings")) return false;
    return SD.exists("/PICO/Settings");
}

static bool picoSaveHomeLayout()
{
    if (!picoEnsureHomeLayoutDirectory()) return false;

    JsonDocument doc;
    JsonArray slots = doc["slots"].to<JsonArray>();
    for (uint8_t i = 0; i < 4; ++i) slots.add(picoHomeSlotIds[i]);

    String output;
    if (serializeJson(doc, output) == 0 || output.length() > 2048) return false;

    return PicoStorage::writeTextFile(PICO_HOME_LAYOUT_PATH, output.c_str());
}

static int picoFindHomeSlotApp(uint8_t slot)
{
    if (slot >= 4 || picoHomeSlotIds[slot].isEmpty()) return -1;
    return picoFindInstalledApp(picoHomeSlotIds[slot]);
}

static void picoHomeCardEvent(lv_event_t *event)
{
    uintptr_t slot = (uintptr_t)lv_event_get_user_data(event);
    if (slot >= 4) return;
    if (!picoLoadInstalledApps()) {
        showError("Cannot read installed apps.");
        return;
    }
    if (!picoLoadHomeLayout()) {
        showError("Home layout file is invalid; open Customize Home Apps to reset it.");
        return;
    }
    int index = picoFindHomeSlotApp((uint8_t)slot);
    if (index < 0) {
        showNotification("This Home slot is empty. Open Customize Home Apps.");
        return;
    }
    picoOpenMiniApp((uint8_t)index);
}

static void picoHomeSlotSelectEvent(lv_event_t *event)
{
    uintptr_t slot = (uintptr_t)lv_event_get_user_data(event);
    if (slot >= 4) return;
    picoHomeSelectedSlot = (uint8_t)slot;
    showNotification("Choose an installed app below for this Home slot.");
}

static void picoHomeAssignAppEvent(lv_event_t *event)
{
    uintptr_t index = (uintptr_t)lv_event_get_user_data(event);
    if (!picoLoadInstalledApps() || index >= picoInstalledAppCount) return;
    if (!picoLoadHomeLayout()) {
        for (uint8_t i = 0; i < 4; ++i) picoHomeSlotIds[i] = "";
    }
    const String chosen = picoInstalledApps[index].id;
    for (uint8_t i = 0; i < 4; ++i) {
        if (picoHomeSlotIds[i] == chosen) picoHomeSlotIds[i] = "";
    }
    picoHomeSlotIds[picoHomeSelectedSlot] = chosen;
    if (!picoSaveHomeLayout()) {
        showError("Could not save Home layout to SD.");
        return;
    }
    showNotification("Home app slot saved.");
    createHomeAppManagerPage();
}

static void picoHomeClearSlotEvent(lv_event_t *event)
{
    uintptr_t slot = (uintptr_t)lv_event_get_user_data(event);
    if (slot >= 4) return;
    if (!picoLoadHomeLayout()) {
        for (uint8_t i = 0; i < 4; ++i) picoHomeSlotIds[i] = "";
    }
    picoHomeSlotIds[slot] = "";
    if (!picoSaveHomeLayout()) {
        showError("Could not save Home layout.");
        return;
    }
    showNotification("Home slot cleared.");
    createHomeAppManagerPage();
}

static void picoHomeMoveSlotEvent(lv_event_t *event)
{
    uintptr_t direction = (uintptr_t)lv_event_get_user_data(event);
    if (!picoLoadHomeLayout()) return;
    uint8_t a = direction == 0 ? 0 : 2;
    uint8_t b = direction == 0 ? 1 : 3;
    String tmp = picoHomeSlotIds[a];
    picoHomeSlotIds[a] = picoHomeSlotIds[b];
    picoHomeSlotIds[b] = tmp;
    if (!picoSaveHomeLayout()) showError("Could not save Home card order.");
    else createHomeAppManagerPage();
}

static void createDynamicHomeCards()
{
    if (!mainContent) return;
    picoLoadInstalledApps();
    if (!picoLoadHomeLayout()) {
        for (uint8_t i = 0; i < 4; ++i) picoHomeSlotIds[i] = "";
    }
    const int positions[4][2] = {{4, 338}, {156, 338}, {4, 418}, {156, 418}};
    for (uint8_t slot = 0; slot < 4; ++slot) {
        const int x = positions[slot][0];
        const int y = positions[slot][1];
        lv_obj_t *card = createPicoCard(mainContent, x, y, DASHBOARD_CARD_WIDTH, DASHBOARD_CARD_HEIGHT);
        if (!card) continue;
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        int index = picoFindHomeSlotApp(slot);
        if (index >= 0) {
            String iconMark = picoInstalledApps[index].icon;
            if (iconMark.isEmpty()) iconMark = "APP";
            createPicoLabel(card, iconMark.c_str(), 8, 5, 124, true);
            createPicoLabel(card, picoInstalledApps[index].title.c_str(), 8, 22, 124, true);
            createPicoLabel(card, "Installed Mini App", 8, 56, 124, true);
        } else {
            createPicoLabel(card, "EMPTY SLOT", 8, 12, 124, true);
            createPicoLabel(card, "Choose in Customize", 8, 42, 124, true);
        }
        lv_obj_add_event_cb(card, picoHomeCardEvent, LV_EVENT_CLICKED, (void *)(uintptr_t)slot);
    }
}

static void createHomeAppManagerPage()
{
    if (!mainContent) return;
    picoLoadInstalledApps();
    if (!picoLoadHomeLayout()) {
        for (uint8_t i = 0; i < 4; ++i) picoHomeSlotIds[i] = "";
    }
    clearMainContent();
    uiState.currentPage = Page::APPS;
    setPageTitle("Customize Home Apps");
    createPicoButton(mainContent, "HOME", 6, 4, 66, 30, picoMiniAppBackEvent);
    createPicoLabel(mainContent, "Select a slot, then choose an installed Mini App.", 6, 40, 292, true);
    for (uint8_t slot = 0; slot < 4; ++slot) {
        int y = 72 + slot * 43;
        String label = String("SLOT ") + String(slot + 1) + ": ";
        int index = picoFindHomeSlotApp(slot);
        label += index >= 0 ? picoInstalledApps[index].title : String("Empty");
        lv_obj_t *button = createPicoButton(mainContent, label.c_str(), 6, y, 218, 36, nullptr);
        if (button) lv_obj_add_event_cb(button, picoHomeSlotSelectEvent, LV_EVENT_CLICKED,
                                        (void *)(uintptr_t)slot);
        lv_obj_t *clearButton = createPicoButton(mainContent, "CLEAR", 230, y, 76, 36, nullptr);
        if (clearButton) lv_obj_add_event_cb(clearButton, picoHomeClearSlotEvent, LV_EVENT_CLICKED,
                                             (void *)(uintptr_t)slot);
    }
    lv_obj_t *top = createPicoButton(mainContent, "SWAP TOP ROW", 6, 250, 140, 34, nullptr);
    if (top) lv_obj_add_event_cb(top, picoHomeMoveSlotEvent, LV_EVENT_CLICKED, (void *)(uintptr_t)0);
    lv_obj_t *bottom = createPicoButton(mainContent, "SWAP BOTTOM ROW", 154, 250, 152, 34, nullptr);
    if (bottom) lv_obj_add_event_cb(bottom, picoHomeMoveSlotEvent, LV_EVENT_CLICKED, (void *)(uintptr_t)1);
    createPicoLabel(mainContent, "INSTALLED MINI APPS", 6, 292, 290, true);
    if (!picoInstalledAppCount) {
        createPicoLabel(mainContent, "No Mini Apps installed yet. Install a PICOAPP package from Apps.", 6, 320, 290, true);
        return;
    }
    lv_obj_t *list = lv_obj_create(mainContent);
    lv_obj_set_pos(list, 6, 318);
    lv_obj_set_size(list, 300, 96);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    for (uint8_t i = 0; i < picoInstalledAppCount; ++i) {
        lv_obj_t *button = createStyledButton(list);
        lv_obj_set_width(button, 270);
        lv_obj_set_height(button, 34);
        lv_obj_t *label = lv_label_create(button);
        lv_label_set_text(label, picoInstalledApps[i].title.c_str());
        lv_obj_center(label);
        lv_obj_add_event_cb(button, picoHomeAssignAppEvent, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
}

static void picoMiniAppBackEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    showHomePage();
}

static void picoMiniAppActionEvent(lv_event_t *event)
{
    lv_obj_t *obj = static_cast<lv_obj_t *>(lv_event_get_target(event));
    const char *action = (const char *)lv_event_get_user_data(event);
    if (!action) return;
    if (strcmp(action, "home") == 0 || strcmp(action, "back") == 0) {
        showHomePage();
    } else if (strcmp(action, "browser") == 0) {
        openApplication(AppID::BROWSER);
    } else if (strcmp(action, "notify") == 0) {
        showNotification("Mini App action completed.");
    } else {
        (void)obj;
        showNotification("This Mini App action is not supported by the safe runtime.");
    }
}

static void picoOpenMiniApp(uint8_t index)
{
    if (index >= picoInstalledAppCount) return;
    const PicoInstalledApp app = picoInstalledApps[index];
    String source;
    if (!PicoStorage::readTextFile(app.path.c_str(), source) || source.length() > 10000) {
        showError("Mini App file is missing or too large."); return;
    }
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, source);
    if (err || String((const char *)(doc["format"] | "")) != "PICOVIEW1" || !doc["components"].is<JsonArray>()) {
        showError("Mini App format is invalid."); return;
    }
    clearMainContent();
    uiState.currentPage = Page::APPS;
    picoRunningMiniAppPath = app.path;
    picoRunningMiniAppTitle = app.title;
    setPageTitle(app.title.c_str());
    createPicoButton(mainContent, "HOME", 8, 4, 72, 30, picoMiniAppBackEvent);
    lv_obj_t *body = lv_obj_create(mainContent);
    lv_obj_set_pos(body, 8, 42);
    lv_obj_set_size(body, 296, 280);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_add_flag(body, LV_OBJ_FLAG_SCROLLABLE);
    uint8_t count = 0;
    for (JsonObject component : doc["components"].as<JsonArray>()) {
        if (count++ >= PICO_MAX_APP_COMPONENTS) break;
        String type = component["type"] | "label";
        String text = component["text"] | "";
        if (text.length() > 100) text = text.substring(0, 100);
        if (type == "label" || type == "heading" || type == "text") {
            createPicoLabel(body, text.c_str(), 6, 4, 270, true);
        } else if (type == "button") {
            String action = component["action"] | "notify";
            const char *safeAction = "notify";
            if (action == "home") safeAction = "home";
            else if (action == "back") safeAction = "back";
            else if (action == "browser") safeAction = "browser";
            lv_obj_t *button = createStyledButton(body);
            lv_obj_set_width(button, 270);
            lv_obj_set_height(button, 38);
            lv_obj_t *label = lv_label_create(button);
            lv_label_set_text(label, text.c_str());
            lv_obj_center(label);
            lv_obj_add_event_cb(button, picoMiniAppActionEvent, LV_EVENT_CLICKED, (void *)safeAction);
        } else if (type == "input") {
            lv_obj_t *input = lv_textarea_create(body);
            lv_obj_set_width(input, 270);
            lv_obj_set_height(input, 38);
            lv_textarea_set_one_line(input, true);
            lv_textarea_set_placeholder_text(input, text.c_str());
            lv_obj_add_style(input, &styleTextArea, 0);
        } else if (type == "list" && component["items"].is<JsonArray>()) {
            for (JsonVariant item : component["items"].as<JsonArray>()) {
                if (count++ >= PICO_MAX_APP_COMPONENTS) break;
                String row = item.as<String>();
                if (row.length() > 80) row = row.substring(0, 80);
                createPicoLabel(body, row.c_str(), 8, 4, 260, true);
            }
        } else if (type == "card") {
            lv_obj_t *card = createPicoCard(body, 0, 0, 270, LV_SIZE_CONTENT);
            createPicoLabel(card, text.c_str(), 8, 8, 250, true);
        } else {
            createPicoLabel(body, "Unsupported component", 6, 4, 270, true);
        }
    }
    createPicoLabel(mainContent, "Safe Mini App Runtime | no native code execution", 8, 326, 296, true);
}

static void picoInstalledAppEvent(lv_event_t *event)
{
    uintptr_t index = (uintptr_t)lv_event_get_user_data(event);
    picoLoadInstalledApps();
    picoOpenMiniApp((uint8_t)index);
}

static void createInstalledAppShortcuts()
{
    if (!mainContent || uiState.mode != PicoUI::Mode::OWNER) return;
    picoLoadInstalledApps();
    if (!picoInstalledAppCount) return;
    createPicoLabel(mainContent, "INSTALLED MINI APPS", 4, 324, 280, true);
    uint8_t shown = picoInstalledAppCount > 4 ? 4 : picoInstalledAppCount;
    for (uint8_t i = 0; i < shown; ++i) {
        int col = i % 2;
        int row = i / 2;
        int x = col ? 156 : 4;
        int y = 348 + row * 54;
        lv_obj_t *card = createPicoCard(mainContent, x, y, 140, 46);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t *label = createPicoLabel(card, picoInstalledApps[i].title.c_str(), 6, 10, 124, true);
        (void)label;
        lv_obj_add_event_cb(card, picoInstalledAppEvent, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
}

// Install validated PICOAPP data packages under /PICO/Apps.
// PICOAPP2 is declarative JSON for the restricted Mini App Runtime.
// Native C/C++ payloads are stored as source only and never executed.
static void installSelectedFileEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (selectedFilePath.isEmpty() || !PicoStorage::fileExists(selectedFilePath.c_str())) {
        showNotification("Select a package file first."); return;
    }
    String lower = selectedFilePath; lower.toLowerCase();
    if (!lower.endsWith(".picoapp")) { showError("Only .picoapp bundles are supported."); return; }
    if (!picoAIStudioEnsureFolders()) { showError("SD card is not ready."); return; }

    String manifestText;
    if (!PicoStorage::readTextFile(selectedFilePath.c_str(), manifestText) || manifestText.length() > 4096) {
        showError("Could not read package manifest or manifest is too large."); return;
    }
    JsonDocument manifest;
    DeserializationError parseError = deserializeJson(manifest, manifestText);
    if (parseError) { showError("Package manifest JSON is invalid."); return; }
    String format = manifest["format"] | "";
    String entryName = manifest["entry"] | "";
    String payloadPath = manifest["payload_path"] | "";
    String appId = manifest["app_id"] | "";
    String title = manifest["name"] | "Mini App";
    String icon = manifest["icon"] | "APP";
    String version = manifest["version"] | "1.0";

    if (format == "PICOAPP2") {
        if (String((const char *)(manifest["kind"] | "")) != "miniapp_json" ||
            !picoSafeAppId(appId) || entryName.isEmpty() || entryName.length() > 48 ||
            entryName.indexOf('/') >= 0 || entryName.indexOf('\\') >= 0 || entryName.indexOf("..") >= 0 ||
            !payloadPath.startsWith("/PICO/AIStudio/") || payloadPath.indexOf("..") >= 0) {
            showError("Mini App rejected: invalid ID, type or unsafe path."); return;
        }
        String payload;
        if (!PicoStorage::readTextFile(payloadPath.c_str(), payload) || payload.length() > 10000) {
            showError("Mini App payload is missing or too large."); return;
        }
        JsonDocument appDoc;
        if (deserializeJson(appDoc, payload) || String((const char *)(appDoc["format"] | "")) != "PICOVIEW1" ||
            !appDoc["components"].is<JsonArray>() || appDoc["components"].as<JsonArray>().size() > PICO_MAX_APP_COMPONENTS) {
            showError("Mini App payload failed validation."); return;
        }
        String installedPath = String("/PICO/Apps/") + appId + ".json";
        String backupPath = installedPath + ".bak";
        bool replacing = SD.exists(installedPath.c_str());
        if (replacing) {
            if (SD.exists(backupPath.c_str())) SD.remove(backupPath.c_str());
            if (!PicoStorage::copyFile(installedPath.c_str(), backupPath.c_str())) {
                showError("Could not back up the existing app before update."); return;
            }
            if (!SD.remove(installedPath.c_str())) { showError("Could not prepare app update."); return; }
        }
        if (!PicoStorage::copyFile(payloadPath.c_str(), installedPath.c_str())) {
            if (replacing && SD.exists(backupPath.c_str())) SD.rename(backupPath.c_str(), installedPath.c_str());
            showError("Could not install Mini App payload; previous version was restored if available."); return;
        }
        if (!picoRegisterInstalledApp(appId, title, icon, installedPath, version)) {
            SD.remove(installedPath.c_str());
            if (replacing && SD.exists(backupPath.c_str())) SD.rename(backupPath.c_str(), installedPath.c_str());
            showError("Could not register app; previous version was restored if available."); return;
        }
        String installedManifest = String("/PICO/Apps/") + appId + ".picoapp";
        if (!picoAIStudioWriteText(installedManifest, manifestText)) {
            showNotification("App installed, but package manifest copy failed.");
        } else {
            showNotification("Mini App installed. Home Screen shortcut is ready.");
        }
        refreshFileList();
        return;
    }

    // PICOAPP1 remains supported as a source/data archive, not a launchable app.
    if (format == "PICOAPP1") {
        if (!payloadPath.startsWith("/PICO/AIStudio/") || payloadPath.indexOf("..") >= 0 ||
            entryName.isEmpty() || entryName.indexOf('/') >= 0 || entryName.indexOf('\\') >= 0 ||
            !PicoStorage::fileExists(payloadPath.c_str())) {
            showError("Package rejected: unsafe or missing payload."); return;
        }
        String destination = String("/PICO/Apps/") + entryName;
        if (PicoStorage::fileExists(destination.c_str())) { showError("Package payload already exists."); return; }
        if (!PicoStorage::copyFile(payloadPath.c_str(), destination.c_str())) { showError("Payload install failed."); return; }
        String manifestDestination = String("/PICO/Apps/") + picoBasename(selectedFilePath);
        if (!PicoStorage::copyFile(selectedFilePath.c_str(), manifestDestination.c_str())) {
            SD.remove(destination.c_str()); showError("Package manifest copy failed; install rolled back."); return;
        }
        showNotification("Source/data package installed. It is not a launchable Mini App.");
        refreshFileList();
        return;
    }
    showError("Unsupported PICO app package format.");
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
    lv_obj_set_style_bg_color(mainContent, lv_color_hex(0xF7F9FD), 0);
    lv_obj_set_style_bg_opa(mainContent, LV_OPA_COVER, 0);
    lv_obj_set_scroll_dir(mainContent, LV_DIR_VER);
    lv_obj_add_flag(mainContent, LV_OBJ_FLAG_SCROLLABLE);
    filePageInitialized = true;

    lv_obj_t *top = createPicoCard(mainContent, 7, 3, 290, 42);
    if (top) { lv_obj_set_style_bg_color(top, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_border_color(top, lv_color_hex(0xDCE5F2), 0); lv_obj_set_style_border_width(top, 1, 0); lv_obj_set_style_radius(top, 14, 0); }
    fileStatusLabel = createPicoLabel(mainContent, "SD Storage", 14, 7, 130, false);
    filePathLabel = createPicoLabel(mainContent, "/PICO", 14, 26, 260, true);

    lv_obj_t *backButton = createPicoButton(mainContent, "Back", 8, 52, 62, 32, fileBackFolderEvent);
    lv_obj_t *refreshButton = createPicoButton(mainContent, "Refresh", 76, 52, 72, 32, fileRefreshEvent);
    lv_obj_t *folderButton = createPicoButton(mainContent, "+ Folder", 154, 52, 78, 32, createFolderEvent);
    lv_obj_t *searchButton = createPicoButton(mainContent, "Search", 238, 52, 74, 32, [](lv_event_t *e){ LV_UNUSED(e); showNotification("Use the file list and current folder controls."); });
    lv_obj_t *buttons[] = {backButton,refreshButton,folderButton,searchButton};
    for (auto *b:buttons) if (b) { lv_obj_set_style_bg_color(b, lv_color_hex(0xF5F8FE), 0); lv_obj_set_style_text_color(b, lv_color_hex(0x23334F), 0); lv_obj_set_style_border_color(b, lv_color_hex(0xD7E2F2), 0); lv_obj_set_style_border_width(b, 1, 0); lv_obj_set_style_radius(b, 12, 0); }

    fileListPanel = lv_obj_create(mainContent);
    lv_obj_set_pos(fileListPanel, 8, 92);
    lv_obj_set_size(fileListPanel, 304, 220);
    lv_obj_set_style_bg_color(fileListPanel, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(fileListPanel, lv_color_hex(0xDCE5F2), 0);
    lv_obj_set_style_border_width(fileListPanel, 1, 0);
    lv_obj_set_style_radius(fileListPanel, 14, 0);
    lv_obj_set_style_pad_all(fileListPanel, 6, 0);
    lv_obj_set_flex_flow(fileListPanel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(fileListPanel, 5, 0);
    lv_obj_set_scroll_dir(fileListPanel, LV_DIR_VER);
    fileInfoLabel = createPicoLabel(mainContent, "Select a file or folder", 10, 318, 292, true);

    const struct { const char *label; int x,w; lv_event_cb_t cb; } actions[] = {
        {"Open",8,68,openSelectedFileEvent},{"Rename",82,72,renameSelectedFileEvent},{"Copy",160,68,copySelectedFileEvent},{"Move",234,78,moveSelectedFileEvent},
        {"Delete",8,90,deleteSelectedFileEvent},{"SD Info",104,90,fileStorageInfoEvent},{"Install",200,112,installSelectedFileEvent}
    };
    for (int i=0;i<7;i++) {
        int y = i<4 ? 350 : 390;
        lv_obj_t *b=createPicoButton(mainContent, actions[i].label, actions[i].x, y, actions[i].w, 34, actions[i].cb);
        if (b) { lv_obj_set_style_bg_color(b, i==4?lv_color_hex(0xFCEBEC):lv_color_hex(0xEAF2FF),0); lv_obj_set_style_text_color(b, i==4?lv_color_hex(0xC33A4B):lv_color_hex(0x23528D),0); lv_obj_set_style_border_color(b,lv_color_hex(0xD4E1F4),0); lv_obj_set_style_border_width(b,1,0); lv_obj_set_style_radius(b,12,0); }
    }
    updateFileStatus(); updateFilePathLabel(); refreshFileList();
}

// ============================================================
// PICO AI STUDIO — AI code/file generation, safe app packages,
// UI theme changes and one-step theme rollback.
// Arbitrary native C++ is never executed on-device. UI changes use
// a validated JSON theme profile; firmware code requires external build.
// ============================================================
static lv_obj_t *codeStudioEditor = nullptr;
static lv_obj_t *codeStudioStatus = nullptr;
static lv_obj_t *aiStudioPrompt = nullptr;
static lv_obj_t *aiStudioFilename = nullptr;
static lv_obj_t *aiStudioOutput = nullptr;
static String codeStudioSourcePath = "";
static String aiStudioLastOutput = "";
static bool aiStudioLastOutputIsTheme = false;
static constexpr size_t PICO_CODE_EDITOR_LIMIT = 8192;
static const char *PICO_AI_STUDIO_DIR = "/PICO/AIStudio";
static const char *PICO_UI_ACTIVE_THEME = "/PICO/UI/active_theme.json";
static const char *PICO_UI_BACKUP_THEME = "/PICO/UI/previous_theme.json";

static const char *PICO_DEFAULT_THEME_JSON =
    "{\"background\":\"F7FBFF\",\"surface\":\"FFFFFF\",\"panel\":\"F4F9FF\","
    "\"primary\":\"55B8F5\",\"accent\":\"8067E8\",\"text\":\"24313B\",\"muted\":\"687985\"}";

static bool picoIsCodeFile(const String &path)
{
    String lower = path; lower.toLowerCase();
    return lower.endsWith(".cpp") || lower.endsWith(".h") || lower.endsWith(".ino") ||
           lower.endsWith(".c") || lower.endsWith(".hpp") || lower.endsWith(".json") ||
           lower.endsWith(".html") || lower.endsWith(".css") || lower.endsWith(".js") ||
           lower.endsWith(".txt") || lower.endsWith(".md");
}

static void updateCodeStudioStatus(const char *message)
{
    if (codeStudioStatus) lv_label_set_text(codeStudioStatus, message ? message : "Ready.");
}

static String picoAIStudioCleanFence(String value)
{
    value.trim();
    if (value.startsWith("```")) {
        int firstNewline = value.indexOf('\n');
        if (firstNewline >= 0) value = value.substring(firstNewline + 1);
        int lastFence = value.lastIndexOf("```");
        if (lastFence >= 0) value = value.substring(0, lastFence);
    }
    value.trim();
    return value;
}

static String picoAIStudioSafeFilename(String value)
{
    value.trim();
    String out;
    out.reserve(value.length());
    for (size_t i = 0; i < value.length() && out.length() < 48; ++i) {
        char c = value[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.') out += c;
    }
    while (out.startsWith(".")) out.remove(0, 1);
    if (out.isEmpty()) out = "PicoGenerated.txt";
    if (out.indexOf('.') < 0) out += ".txt";
    return out;
}

static bool picoAIStudioEnsureFolders()
{
    if (!PicoStorage::isReady() || SD.cardType() == CARD_NONE) return false;
    if (!SD.exists("/PICO")) SD.mkdir("/PICO");
    if (!SD.exists(PICO_AI_STUDIO_DIR)) SD.mkdir(PICO_AI_STUDIO_DIR);
    if (!SD.exists("/PICO/UI")) SD.mkdir("/PICO/UI");
    if (!SD.exists("/PICO/Apps")) SD.mkdir("/PICO/Apps");
    return SD.exists(PICO_AI_STUDIO_DIR) && SD.exists("/PICO/UI");
}

static bool picoAIStudioWriteText(const String &path, const String &content)
{
    // Write to a temporary file first so a failed save does not truncate the old file.
    String temporary = path + ".tmp";
    if (SD.exists(temporary.c_str())) SD.remove(temporary.c_str());
    File f = SD.open(temporary.c_str(), FILE_WRITE);
    if (!f) return false;
    size_t written = f.print(content);
    f.flush();
    f.close();
    if (written != content.length()) { SD.remove(temporary.c_str()); return false; }
    if (SD.exists(path.c_str()) && !SD.remove(path.c_str())) { SD.remove(temporary.c_str()); return false; }
    if (!SD.rename(temporary.c_str(), path.c_str())) { SD.remove(temporary.c_str()); return false; }
    return true;
}

static bool picoAIStudioReadText(const String &path, String &content)
{
    File f = SD.open(path.c_str(), FILE_READ);
    if (!f) return false;
    content = f.readString();
    f.close();
    return true;
}

static bool picoAIStudioApplyThemeJson(const String &jsonText, bool makeBackup)
{
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, jsonText);
    if (err || !doc.is<JsonObject>()) {
        updateCodeStudioStatus("Theme rejected: invalid JSON object.");
        return false;
    }
    const char *required[] = {"background", "surface", "panel", "primary", "accent", "text", "muted"};
    for (const char *key : required) {
        const char *v = doc[key] | "";
        if (strlen(v) != 6) {
            updateCodeStudioStatus("Theme rejected: every color must be 6 hex digits.");
            return false;
        }
        for (int i = 0; i < 6; ++i) {
            char c = v[i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) {
                updateCodeStudioStatus("Theme rejected: invalid color value.");
                return false;
            }
        }
    }
    if (!picoAIStudioEnsureFolders()) {
        updateCodeStudioStatus("SD card unavailable; theme not applied.");
        return false;
    }
    String previous;
    if (makeBackup) {
        if (SD.exists(PICO_UI_ACTIVE_THEME)) {
            if (!picoAIStudioReadText(PICO_UI_ACTIVE_THEME, previous) ||
                !picoAIStudioWriteText(PICO_UI_BACKUP_THEME, previous)) {
                updateCodeStudioStatus("Could not create UI rollback backup.");
                return false;
            }
        } else {
            previous = PICO_DEFAULT_THEME_JSON;
            if (!picoAIStudioWriteText(PICO_UI_BACKUP_THEME, previous)) return false;
        }
    }

    auto color = [&](const char *key) -> lv_color_t {
        const char *v = doc[key] | "000000";
        uint32_t rgb = (uint32_t)strtoul(v, nullptr, 16);
        return lv_color_hex(rgb);
    };
    lv_color_t bg = color("background");
    lv_color_t surface = color("surface");
    lv_color_t panel = color("panel");
    lv_color_t primary = color("primary");
    lv_color_t accent = color("accent");
    lv_color_t text = color("text");
    lv_color_t muted = color("muted");

    // Apply the selected palette without flattening the glass/gradient styles.
    // Keep readable dark text on light surfaces and white text on gradient buttons.
    lv_style_set_bg_color(&styleScreen, bg);
    lv_style_set_bg_color(&stylePanel, panel);
    lv_style_set_bg_grad_color(&stylePanel, surface);
    lv_style_set_bg_grad_dir(&stylePanel, LV_GRAD_DIR_VER);
    lv_style_set_bg_opa(&stylePanel, LV_OPA_50);
    lv_style_set_border_color(&stylePanel, accent);
    lv_style_set_bg_color(&styleCard, surface);
    lv_style_set_bg_grad_color(&styleCard, panel);
    lv_style_set_bg_grad_dir(&styleCard, LV_GRAD_DIR_VER);
    lv_style_set_bg_opa(&styleCard, LV_OPA_40);
    lv_style_set_border_color(&styleCard, accent);
    lv_style_set_bg_color(&styleButton, primary);
    lv_style_set_bg_grad_color(&styleButton, accent);
    lv_style_set_bg_grad_dir(&styleButton, LV_GRAD_DIR_VER);
    lv_style_set_bg_opa(&styleButton, LV_OPA_COVER);
    lv_style_set_text_color(&styleButton, lv_color_hex(0xFFFFFF));
    lv_style_set_bg_color(&styleButtonPressed, lv_color_hex(0x19B8B2));
    lv_style_set_bg_grad_color(&styleButtonPressed, primary);
    lv_style_set_bg_grad_dir(&styleButtonPressed, LV_GRAD_DIR_VER);
    lv_style_set_bg_opa(&styleButtonPressed, LV_OPA_COVER);
    lv_style_set_text_color(&styleButtonPressed, lv_color_hex(0xFFFFFF));
    lv_style_set_text_color(&styleLabel, text);
    lv_style_set_text_color(&styleMutedLabel, muted);
    lv_style_set_text_color(&styleTitle, text);
    lv_style_set_bg_color(&styleTextArea, surface);
    lv_style_set_text_color(&styleTextArea, text);
    lv_style_set_border_color(&styleTextArea, primary);
    lv_style_set_bg_color(&styleNavigation, surface);
    lv_style_set_bg_color(&styleCore, primary);
    lv_style_set_border_color(&styleCore, accent);
    if (backgroundObject) lv_obj_set_style_bg_color(backgroundObject, bg, 0);
    if (screenRoot) lv_obj_set_style_bg_color(screenRoot, bg, 0);

    if (!picoAIStudioWriteText(PICO_UI_ACTIVE_THEME, jsonText)) {
        updateCodeStudioStatus("Theme applied in RAM, but saving profile failed.");
        return false;
    }
    updateCodeStudioStatus("Theme applied. Previous version is available for Restore.");
    return true;
}

static void picoAIStudioLoadSavedTheme()
{
    if (!PicoStorage::isReady() || SD.cardType() == CARD_NONE || !SD.exists(PICO_UI_ACTIVE_THEME)) return;
    String saved;
    if (picoAIStudioReadText(PICO_UI_ACTIVE_THEME, saved)) {
        // Invalid/corrupt profiles are ignored; built-in theme remains intact.
        picoAIStudioApplyThemeJson(saved, false);
    }
}

static void codeStudioLoadEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!codeStudioEditor || selectedFilePath.isEmpty() || selectedFileIsDirectory || !picoIsCodeFile(selectedFilePath)) {
        showError("Select a supported source/text file in File Manager first.");
        return;
    }
    String source;
    if (!PicoStorage::readTextFile(selectedFilePath.c_str(), source)) {
        showError("Could not read selected source file.");
        return;
    }
    if (source.length() > PICO_CODE_EDITOR_LIMIT) {
        showError("Source exceeds the 8 KB editor limit.");
        return;
    }
    codeStudioSourcePath = selectedFilePath;
    lv_textarea_set_text(codeStudioEditor, source.c_str());
    updateCodeStudioStatus("Source loaded. Save creates a backup first.");
}

static void codeStudioSaveEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!codeStudioEditor || !picoAIStudioEnsureFolders()) return;
    const char *raw = lv_textarea_get_text(codeStudioEditor);
    if (!raw || strlen(raw) > PICO_CODE_EDITOR_LIMIT) {
        showError("Code is empty or exceeds the 8 KB editor limit.");
        return;
    }
    String name = codeStudioSourcePath.isEmpty() ? "NewProject.cpp" : picoBasename(codeStudioSourcePath);
    String destination = String(PICO_AI_STUDIO_DIR) + "/" + name;
    if (SD.exists(destination.c_str())) {
        String backup = destination + ".bak";
        if (SD.exists(backup.c_str())) SD.remove(backup.c_str());
        if (!PicoStorage::copyFile(destination.c_str(), backup.c_str())) {
            showError("Could not create backup before saving."); return;
        }
    }
    if (!picoAIStudioWriteText(destination, String(raw))) {
        showError("Could not save source file."); return;
    }
    codeStudioSourcePath = destination;
    updateCodeStudioStatus("Saved in /PICO/AIStudio. Native code is not run on-device.");
}

static void aiStudioGenerateCodeEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!aiStudioPrompt || !aiStudioOutput) return;
    String request = lv_textarea_get_text(aiStudioPrompt);
    request.trim();
    if (request.isEmpty()) { showNotification("Describe the code or file you want PICO to create."); return; }
    String prompt = "You are PICO AI Studio for an ESP32-S3 device. Generate complete file contents only. Preserve existing APIs and never invent unknown hardware APIs. IMPORTANT: when the user asks for a launchable PICO Mini App, return valid JSON only with format=PICOVIEW1, title, optional icon, and components array. Allowed component types: heading, label, text, button, input, list, card. Button actions are limited to home, back, browser, notify. Example: {\"format\":\"PICOVIEW1\",\"title\":\"Notes\",\"components\":[{\"type\":\"heading\",\"text\":\"My Notes\"},{\"type\":\"input\",\"text\":\"Write here\"},{\"type\":\"button\",\"text\":\"Home\",\"action\":\"home\"}]}. Never include JavaScript, HTML scripts, native executable code or arbitrary commands in Mini Apps. For ordinary code/file requests, return the requested file contents without markdown fences. If unsafe or impossible, return a short plain-text explanation prefixed ERROR:. User request: ";
    prompt += request;
    picoRecordAIMessage("YOU", prompt.c_str());
    String answer;
    if (!picoRequestAIText(prompt, answer)) { showError(aiState.errorMessage); return; }
    aiStudioLastOutput = picoAIStudioCleanFence(answer);
    aiStudioLastOutputIsTheme = false;
    lv_textarea_set_text(aiStudioOutput, aiStudioLastOutput.c_str());
    picoRecordAIMessage("PICO", answer.c_str());
    picoSaveAIHistory();
    updateCodeStudioStatus("AI generated content. Review it before saving or using it.");
}

static void aiStudioSaveGeneratedEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!aiStudioOutput || !picoAIStudioEnsureFolders()) { showError("SD card unavailable."); return; }
    String content = lv_textarea_get_text(aiStudioOutput);
    if (content.isEmpty() || content.length() > PICO_CODE_EDITOR_LIMIT) { showError("Generated content is empty or exceeds 8 KB."); return; }
    String name = aiStudioFilename ? String(lv_textarea_get_text(aiStudioFilename)) : "PicoGenerated.txt";
    name = picoAIStudioSafeFilename(name);
    String path = String(PICO_AI_STUDIO_DIR) + "/" + name;
    if (SD.exists(path.c_str())) {
        String backup = path + ".bak";
        if (SD.exists(backup.c_str())) SD.remove(backup.c_str());
        if (!PicoStorage::copyFile(path.c_str(), backup.c_str())) { showError("Could not back up existing file."); return; }
    }
    if (!picoAIStudioWriteText(path, content)) { showError("Could not create generated file."); return; }
    codeStudioSourcePath = path;
    updateCodeStudioStatus((String("Created ") + path).c_str());
    showNotification("AI-generated file saved on SD.");
}

static void aiStudioGenerateThemeEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!aiStudioPrompt || !aiStudioOutput) return;
    String request = lv_textarea_get_text(aiStudioPrompt);
    request.trim();
    if (request.isEmpty()) request = "Create a calm, minimal glass-style PICO theme.";
    String prompt = "Return ONLY valid JSON, no markdown, with exactly these seven string keys: background,surface,panel,primary,accent,text,muted. Each value must be a six-digit hexadecimal RGB color without #. Create an accessible low-glare theme for a 320x480 ESP32-S3 touchscreen. User style request: ";
    prompt += request;
    picoRecordAIMessage("YOU", prompt.c_str());
    String answer;
    if (!picoRequestAIText(prompt, answer)) { showError(aiState.errorMessage); return; }
    aiStudioLastOutput = picoAIStudioCleanFence(answer);
    aiStudioLastOutputIsTheme = true;
    lv_textarea_set_text(aiStudioOutput, aiStudioLastOutput.c_str());
    picoRecordAIMessage("PICO", answer.c_str());
    picoSaveAIHistory();
    updateCodeStudioStatus("Theme JSON generated. Tap Apply Theme to preview; Restore Theme rolls back.");
}

static void aiStudioApplyThemeEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!aiStudioOutput) return;
    String json = lv_textarea_get_text(aiStudioOutput);
    if (json.isEmpty()) json = aiStudioLastOutput;
    if (!picoAIStudioApplyThemeJson(json, true)) showError("Theme could not be applied. Previous UI remains active.");
    else showNotification("PICO UI theme updated. Rollback backup saved.");
}

static void aiStudioRestoreThemeEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!SD.exists(PICO_UI_BACKUP_THEME)) { showError("No previous UI theme backup found."); return; }
    String previous;
    if (!picoAIStudioReadText(PICO_UI_BACKUP_THEME, previous) || !picoAIStudioApplyThemeJson(previous, false)) {
        showError("Could not restore previous UI theme."); return;
    }
    showNotification("Previous UI theme restored.");
}

static void aiStudioBuildPackageEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (!picoAIStudioEnsureFolders()) { showError("SD card unavailable."); return; }
    String content = aiStudioOutput ? String(lv_textarea_get_text(aiStudioOutput)) : aiStudioLastOutput;
    if (content.isEmpty()) { showError("Generate or write content first."); return; }
    String sourceName = aiStudioFilename ? String(lv_textarea_get_text(aiStudioFilename)) : "PicoGenerated.txt";
    sourceName = picoAIStudioSafeFilename(sourceName);
    String sourcePath = String(PICO_AI_STUDIO_DIR) + "/" + sourceName;
    if (!picoAIStudioWriteText(sourcePath, content)) { showError("Could not save package payload."); return; }
    JsonDocument manifest;
    JsonDocument appDefinition;
    DeserializationError appParse = deserializeJson(appDefinition, content);
    bool miniApp = !appParse && String((const char *)(appDefinition["format"] | "")) == "PICOVIEW1" &&
                   appDefinition["components"].is<JsonArray>() &&
                   appDefinition["components"].as<JsonArray>().size() <= PICO_MAX_APP_COMPONENTS;
    if (miniApp) {
        String appId = sourceName;
        int dot = appId.lastIndexOf('.'); if (dot > 0) appId = appId.substring(0, dot);
        appId.toLowerCase();
        String safeId;
        for (size_t i = 0; i < appId.length() && safeId.length() < 28; ++i) {
            char c = appId[i];
            if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-') safeId += c;
        }
        if (safeId.isEmpty()) safeId = "pico_app";
        manifest["format"] = "PICOAPP2";
        manifest["kind"] = "miniapp_json";
        manifest["app_id"] = safeId;
        manifest["name"] = appDefinition["title"] | safeId;
        manifest["icon"] = appDefinition["icon"] | "APP";
        manifest["version"] = "1.0.0";
        manifest["entry"] = sourceName;
        manifest["payload_path"] = sourcePath;
        manifest["runtime"] = "pico_safe_lvgl_miniapp_v1";
        manifest["note"] = "Declarative JSON Mini App. No native code or scripts are executed.";
    } else {
        manifest["format"] = "PICOAPP1";
        manifest["name"] = sourceName;
        manifest["version"] = "1.0.0";
        manifest["kind"] = "source_data_bundle";
        manifest["entry"] = sourceName;
        manifest["payload_path"] = sourcePath;
        manifest["runtime"] = "external-build-required";
        manifest["note"] = "Source/data package only. Native C++ is not executed on the ESP32-S3 at runtime.";
    }
    String package;
    serializeJson(manifest, package);
    String packagePath = String(PICO_AI_STUDIO_DIR) + "/" + sourceName + ".picoapp";
    if (!picoAIStudioWriteText(packagePath, package)) { showError("Could not create .picoapp package."); return; }
    updateCodeStudioStatus((String("Package created: ") + packagePath +
        (miniApp ? " (launchable Mini App)" : " (source/data bundle)")).c_str());
    showNotification(miniApp
        ? "PICO Mini App package created. Install from File Manager to add it to Home."
        : "PICO source/data package created. Native code is not executable on-device.");
}

static void codeStudioStagePackageEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (selectedFilePath.isEmpty() || selectedFileIsDirectory || !PicoStorage::fileExists(selectedFilePath.c_str())) {
        showError("Select a .picoapp package or source file in File Manager."); return;
    }
    String lower = selectedFilePath; lower.toLowerCase();
    if (!lower.endsWith(".picoapp") && !picoIsCodeFile(lower)) { showError("Unsupported file type."); return; }
    if (!picoAIStudioEnsureFolders()) return;
    String destination = String(PICO_AI_STUDIO_DIR) + "/" + picoBasename(selectedFilePath);
    if (!PicoStorage::copyFile(selectedFilePath.c_str(), destination.c_str())) { showError("Could not stage selected file."); return; }
    updateCodeStudioStatus("Selected file copied into AI Studio workspace.");
}

static void createCodeStudioPage()
{
    clearMainContent();
    lv_obj_set_scroll_dir(mainContent, LV_DIR_VER);
    lv_obj_add_flag(mainContent, LV_OBJ_FLAG_SCROLLABLE);
    setPageTitle("PICO AI STUDIO");
    codeStudioStatus = createPicoLabel(mainContent,
        "AI writes files; theme edits are reversible. Native firmware needs external build.", 8, 3, 304, true);
    aiStudioPrompt = lv_textarea_create(mainContent);
    lv_obj_set_size(aiStudioPrompt, 304, 66);
    lv_obj_set_pos(aiStudioPrompt, 8, 27);
    lv_textarea_set_one_line(aiStudioPrompt, false);
    lv_textarea_set_max_length(aiStudioPrompt, 700);
    lv_textarea_set_placeholder_text(aiStudioPrompt, "Describe code, file, app data or UI theme...");
    lv_obj_add_style(aiStudioPrompt, &styleTextArea, 0);

    aiStudioFilename = lv_textarea_create(mainContent);
    lv_obj_set_size(aiStudioFilename, 190, 30);
    lv_obj_set_pos(aiStudioFilename, 8, 98);
    lv_textarea_set_one_line(aiStudioFilename, true);
    lv_textarea_set_max_length(aiStudioFilename, 48);
    lv_textarea_set_text(aiStudioFilename, "PicoGenerated.cpp");
    lv_obj_add_style(aiStudioFilename, &styleTextArea, 0);

    createPicoButton(mainContent, "Generate Code", 204, 98, 108, 30, aiStudioGenerateCodeEvent);
    aiStudioOutput = lv_textarea_create(mainContent);
    lv_obj_set_size(aiStudioOutput, 304, 190);
    lv_obj_set_pos(aiStudioOutput, 8, 134);
    lv_textarea_set_one_line(aiStudioOutput, false);
    lv_textarea_set_max_length(aiStudioOutput, PICO_CODE_EDITOR_LIMIT);
    lv_textarea_set_placeholder_text(aiStudioOutput, "AI-generated code or theme JSON appears here. Review before saving.");
    lv_obj_add_style(aiStudioOutput, &styleTextArea, 0);

    createPicoButton(mainContent, "Save File", 8, 330, 92, 30, aiStudioSaveGeneratedEvent);
    createPicoButton(mainContent, "Make App", 106, 330, 92, 30, aiStudioBuildPackageEvent);
    createPicoButton(mainContent, "UI Theme AI", 204, 330, 108, 30, aiStudioGenerateThemeEvent);
    createPicoButton(mainContent, "Apply Theme", 8, 366, 145, 30, aiStudioApplyThemeEvent);
    createPicoButton(mainContent, "Restore UI", 159, 366, 153, 30, aiStudioRestoreThemeEvent);
    createPicoButton(mainContent, "Load Selected", 8, 402, 145, 30, codeStudioLoadEvent);
    createPicoButton(mainContent, "Save Editor", 159, 402, 153, 30, codeStudioSaveEvent);
    createPicoButton(mainContent, "Stage Selected", 8, 438, 304, 28, codeStudioStagePackageEvent);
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

    String status = keyboardSymbolsEnabled
        ? "Keyboard: Symbols"
        : "Keyboard: English";
    if (keyboardShiftEnabled) status += "  |  SHIFT";
    lv_label_set_text(keyboardStatusLabel, status.c_str());
}

// ------------------------------------------------------------
// Insert character
// ------------------------------------------------------------

static void keyboardInsertText(const char *text)
{
    if (!keyboardTarget || !text || !lv_obj_is_valid(keyboardTarget)) return;

    lv_textarea_add_text(keyboardTarget, text);
    keyboardInputBuffer = lv_textarea_get_text(keyboardTarget);
}

// ------------------------------------------------------------
// Backspace
// ------------------------------------------------------------

static void keyboardBackspace()
{
    if (!keyboardTarget || !lv_obj_is_valid(keyboardTarget)) return;

    lv_textarea_delete_char(keyboardTarget);
    keyboardInputBuffer = lv_textarea_get_text(keyboardTarget);
}

// ------------------------------------------------------------
// Clear input
// ------------------------------------------------------------

static void keyboardClear()
{
    if (!keyboardTarget || !lv_obj_is_valid(keyboardTarget)) return;

    lv_textarea_set_text(keyboardTarget, "");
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
    keyboardTarget = nullptr;
}

// ------------------------------------------------------------
// Show keyboard
// ------------------------------------------------------------

static void showKeyboard(lv_obj_t *target)
{
    if (!keyboardPanel) return;

    setKeyboardTarget(target);

    lv_obj_clear_flag(keyboardPanel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(keyboardPanel);

    // Keep the focused input visible above the keyboard where possible.
    if (lv_obj_is_valid(target)) {
        lv_obj_scroll_to_view_recursive(target, LV_ANIM_OFF);
    }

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
    strlcpy(output, data->text, sizeof(output));

    if (strlen(output) == 1) {
        const char ch = output[0];
        if (keyboardSymbolsEnabled) {
            // QWERTY-position symbol layer; keeps the same compact key layout.
            static const char *letters = "qwertyuiopasdfghjklzxcvbnm";
            static const char *symbols = "1234567890@#$%&*-+!()_?/:;";
            const char *position = strchr(letters, ch);
            if (position) {
                const size_t index = static_cast<size_t>(position - letters);
                if (index < strlen(symbols)) output[0] = symbols[index];
            }
        } else if (keyboardShiftEnabled &&
                   output[0] >= 'a' && output[0] <= 'z') {
            output[0] = static_cast<char>(output[0] - 'a' + 'A');
        }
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
    lv_obj_t *button = createStyledButton(parent);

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
        SCREEN_WIDTH, 210
    );

    lv_obj_align(
        keyboardPanel,
        LV_ALIGN_BOTTOM_MID,
        0, 0
    );

    lv_obj_set_style_bg_color(
        keyboardPanel,
        lv_color_hex(0xFFFFFF),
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
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_FOCUSED && code != LV_EVENT_CLICKED) {
        return;
    }

    lv_obj_t *target =
        static_cast<lv_obj_t *>(lv_event_get_target(event));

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
    lv_obj_add_event_cb(
        textArea,
        keyboardTextAreaEvent,
        LV_EVENT_CLICKED,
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
} // namespace PicoInternal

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

} // namespace PicoInternal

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

// AI history helpers are implemented in section 2 below.
static void picoLoadAIHistory();
static void picoRecordAIMessage(const char *role, const char *content);
static bool picoSaveAIHistory();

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
        8,
        390,
        90,
        34,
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
        status = aiState.historyAvailable
            ? "PICO AI ready | SD chat history loaded."
            : "PICO AI ready | Chat history is session-only until SD is mounted.";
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
        340,
        230,
        42
    );

    aiSendButton = createPicoButton(
        parent,
        "SEND",
        242,
        340,
        65,
        42,
        aiChatInputEvent
    );
}

// ============================================================
// END OF PART 13 — SECTION 1/2
// ============================================================
} // namespace PicoInternal

// ============================================================
// PART 13/18 — VOICE ASSISTANT & AI CHAT
// SECTION 2/2
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// AI conversation memory (SD card; SD must already be mounted by main.cpp)
// ------------------------------------------------------------
static const char *PICO_AI_HISTORY_PATH = "/pico/ai_history.json";

static void picoRecordAIMessage(const char *role, const char *content)
{
    if (!role || !content || !content[0]) return;
    if (aiState.conversationCount >= MAX_AI_MESSAGES) {
        for (uint8_t i = 1; i < MAX_AI_MESSAGES; ++i)
            aiState.conversation[i - 1] = aiState.conversation[i];
        aiState.conversationCount = MAX_AI_MESSAGES - 1;
    }
    AIMessage &m = aiState.conversation[aiState.conversationCount++];
    strlcpy(m.role, role, sizeof(m.role));
    strlcpy(m.content, content, sizeof(m.content));
    m.timestamp = static_cast<uint32_t>(time(nullptr));
    aiState.messageCount = aiState.conversationCount;
}

static bool picoSaveAIHistory()
{
    if (!aiConfig.saveConversationHistory) return true;
    if (SD.cardType() == CARD_NONE) {
        aiState.historyAvailable = false;
        return false;
    }
    if (!SD.exists("/pico")) SD.mkdir("/pico");
    JsonDocument doc;
    JsonArray arr = doc.to<JsonArray>();
    for (uint8_t i = 0; i < aiState.conversationCount; ++i) {
        JsonObject item = arr.add<JsonObject>();
        item["role"] = aiState.conversation[i].role;
        item["content"] = aiState.conversation[i].content;
        item["timestamp"] = aiState.conversation[i].timestamp;
    }
    if (SD.exists(PICO_AI_HISTORY_PATH)) SD.remove(PICO_AI_HISTORY_PATH);
    File file = SD.open(PICO_AI_HISTORY_PATH, FILE_WRITE);
    if (!file) return false;
    serializeJson(doc, file);
    file.flush();
    file.close();
    aiState.historyAvailable = true;
    return true;
}

static void picoLoadAIHistory()
{
    if (aiState.historyLoaded) return;
    aiState.historyLoaded = true;
    if (SD.cardType() == CARD_NONE || !SD.exists(PICO_AI_HISTORY_PATH)) return;
    File file = SD.open(PICO_AI_HISTORY_PATH, FILE_READ);
    if (!file) return;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, file);
    file.close();
    if (err || !doc.is<JsonArray>()) return;
    JsonArrayConst arr = doc.as<JsonArrayConst>();
    for (JsonObjectConst item : arr) {
        const char *role = item["role"] | "";
        const char *content = item["content"] | "";
        if (role[0] && content[0]) picoRecordAIMessage(role, content);
    }
    aiState.historyAvailable = true;
}

static String picoBuildSystemPrompt()
{
    return String("You are PICO (Personal Intelligence & Creative Operator), a practical bilingual Bengali/English pocket assistant. ") +
           "Reply in the user's language. Explain clearly and honestly. Never claim to have performed a device action, opened a file, browsed a live website, or changed settings unless the firmware confirms it. " +
           "If live web access or a hardware feature is unavailable, say so. Ask for explicit confirmation before destructive or important actions. Do not invent facts.";
}

static void picoBuildOpenAIHistory(JsonArray messages)
{
    JsonObject systemMessage = messages.add<JsonObject>();
    systemMessage["role"] = "system";
    systemMessage["content"] = picoBuildSystemPrompt();
    uint8_t start = aiState.conversationCount > 12 ? aiState.conversationCount - 12 : 0;
    for (uint8_t i = start; i < aiState.conversationCount; ++i) {
        JsonObject msg = messages.add<JsonObject>();
        msg["role"] = (strcmp(aiState.conversation[i].role, "PICO") == 0) ? "assistant" : "user";
        msg["content"] = aiState.conversation[i].content;
    }
}

static void picoBuildGeminiHistory(JsonArray contents)
{
    uint8_t start = aiState.conversationCount > 12 ? aiState.conversationCount - 12 : 0;
    for (uint8_t i = start; i < aiState.conversationCount; ++i) {
        JsonObject content = contents.add<JsonObject>();
        content["role"] = (strcmp(aiState.conversation[i].role, "PICO") == 0) ? "model" : "user";
        JsonArray parts = content["parts"].to<JsonArray>();
        parts.add<JsonObject>()["text"] = aiState.conversation[i].content;
    }
}

// ------------------------------------------------------------
// PICO cloud transport helpers (TLS certificate validation required)
// ------------------------------------------------------------
static bool picoConfigureTLS(WiFiClientSecure &client)
{
    if (strlen(PICO_ROOT_CA_CERT) < 100) {
        strlcpy(aiState.errorMessage,
                "TLS root CA is not configured in secrets.h.",
                sizeof(aiState.errorMessage));
        return false;
    }
    client.setCACert(PICO_ROOT_CA_CERT);
    return true;
}

static String picoJsonString(const JsonVariantConst value)
{
    if (value.is<const char *>()) return String(value.as<const char *>());
    return String();
}

static bool picoSendGemini(const String &prompt, String &answer)
{
    const char *key = PICO_GEMINI_API_KEY;
    if (!key || !key[0]) {
        strlcpy(aiState.errorMessage, "Gemini API key missing in secrets.h.", sizeof(aiState.errorMessage));
        return false;
    }
    String model = aiConfig.modelName;
    if (model.isEmpty() || model.startsWith("gpt-")) model = PICO_GEMINI_MODEL;
    String url = "https://generativelanguage.googleapis.com/v1beta/models/" + model + ":generateContent";

    JsonDocument request;
    request["systemInstruction"]["parts"][0]["text"] = picoBuildSystemPrompt();
    JsonArray contents = request["contents"].to<JsonArray>();
    if (aiState.conversationCount > 0) picoBuildGeminiHistory(contents);
    else {
        JsonObject content = contents.add<JsonObject>();
        content["role"] = "user";
        content["parts"][0]["text"] = prompt;
    }
    request["generationConfig"]["temperature"] = 0.65;
    request["generationConfig"]["maxOutputTokens"] = 900;
    String body;
    serializeJson(request, body);

    WiFiClientSecure client;
    if (!picoConfigureTLS(client)) return false;
    HTTPClient http;
    http.setTimeout(25000);
    if (!http.begin(client, url)) {
        strlcpy(aiState.errorMessage, "Could not start Gemini HTTPS request.", sizeof(aiState.errorMessage));
        return false;
    }
    http.addHeader("Content-Type", "application/json");
    http.addHeader("x-goog-api-key", key);
    int code = http.POST(body);
    String payload = code > 0 ? http.getString() : String();
    http.end();
    if (code < 200 || code >= 300) {
        snprintf(aiState.errorMessage, sizeof(aiState.errorMessage), "Gemini HTTP error: %d", code);
        return false;
    }
    JsonDocument response;
    DeserializationError err = deserializeJson(response, payload);
    if (err) {
        strlcpy(aiState.errorMessage, "Gemini response JSON could not be parsed.", sizeof(aiState.errorMessage));
        return false;
    }
    JsonArray responseParts = response["candidates"][0]["content"]["parts"].as<JsonArray>();
    for (JsonVariant part : responseParts) {
        const char *txt = part["text"] | "";
        if (txt && txt[0]) { if (!answer.isEmpty()) answer += "\n"; answer += txt; }
    }
    if (answer.isEmpty()) {
        strlcpy(aiState.errorMessage, "Gemini returned no text response.", sizeof(aiState.errorMessage));
        return false;
    }
    return true;
}

static bool picoSendOpenAI(const String &prompt, String &answer)
{
    const char *key = PICO_OPENAI_API_KEY;
    if (!key || !key[0]) {
        strlcpy(aiState.errorMessage, "OpenAI API key missing in secrets.h.", sizeof(aiState.errorMessage));
        return false;
    }
    String model = aiConfig.modelName;
    if (model.isEmpty() || model.startsWith("gemini")) model = PICO_OPENAI_MODEL;
    JsonDocument request;
    request["model"] = model;
    JsonArray messages = request["messages"].to<JsonArray>();
    if (aiState.conversationCount > 0) picoBuildOpenAIHistory(messages);
    else {
        JsonObject systemMessage = messages.add<JsonObject>();
        systemMessage["role"] = "system";
        systemMessage["content"] = picoBuildSystemPrompt();
        JsonObject userMessage = messages.add<JsonObject>();
        userMessage["role"] = "user";
        userMessage["content"] = prompt;
    }
    request["max_completion_tokens"] = 900;
    String body;
    serializeJson(request, body);

    WiFiClientSecure client;
    if (!picoConfigureTLS(client)) return false;
    HTTPClient http;
    http.setTimeout(25000);
    if (!http.begin(client, "https://api.openai.com/v1/chat/completions")) {
        strlcpy(aiState.errorMessage, "Could not start OpenAI HTTPS request.", sizeof(aiState.errorMessage));
        return false;
    }
    http.addHeader("Content-Type", "application/json");
    http.addHeader("Authorization", String("Bearer ") + key);
    int code = http.POST(body);
    String payload = code > 0 ? http.getString() : String();
    http.end();
    if (code < 200 || code >= 300) {
        snprintf(aiState.errorMessage, sizeof(aiState.errorMessage), "OpenAI HTTP error: %d", code);
        return false;
    }
    JsonDocument response;
    DeserializationError err = deserializeJson(response, payload);
    if (err) {
        strlcpy(aiState.errorMessage, "OpenAI response JSON could not be parsed.", sizeof(aiState.errorMessage));
        return false;
    }
    answer = response["choices"][0]["message"]["content"] | "";
    if (answer.isEmpty()) {
        strlcpy(aiState.errorMessage, "OpenAI returned no text response.", sizeof(aiState.errorMessage));
        return false;
    }
    return true;
}

static bool picoRequestAIText(const String &prompt, String &answer)
{
    if (!WiFiManagerPico::isConnected()) {
        strlcpy(aiState.errorMessage, "Connect PICO to Wi-Fi first.", sizeof(aiState.errorMessage));
        return false;
    }
    aiState.status = AIRequestStatus::PROCESSING;
    aiRequestPending = true;
    aiRequestStartedAt = millis();
    updateAIStatus();
    updateAIChatStatus();
    updatePicoCoreVisual(true);
    bool ok = false;
    if (aiConfig.provider == AIProvider::OPENAI) {
        ok = picoSendOpenAI(prompt, answer);
        if (!ok && aiConfig.allowDualAI && PICO_GEMINI_API_KEY[0]) {
            String primaryError = aiState.errorMessage;
            answer = "";
            ok = picoSendGemini(prompt, answer);
            if (!ok) {
                String both = "OpenAI: "; both += primaryError;
                both += " | Gemini: "; both += aiState.errorMessage;
                strlcpy(aiState.errorMessage, both.c_str(), sizeof(aiState.errorMessage));
            }
        }
    } else if (aiConfig.provider == AIProvider::GEMINI || aiConfig.provider == AIProvider::AUTO_SELECT) {
        ok = picoSendGemini(prompt, answer);
        if (!ok && aiConfig.allowDualAI && PICO_OPENAI_API_KEY[0]) {
            String primaryError = aiState.errorMessage;
            answer = "";
            ok = picoSendOpenAI(prompt, answer);
            if (!ok) {
                String both = "Gemini: "; both += primaryError;
                both += " | OpenAI: "; both += aiState.errorMessage;
                strlcpy(aiState.errorMessage, both.c_str(), sizeof(aiState.errorMessage));
            }
        }
    } else {
        strlcpy(aiState.errorMessage, "Selected provider is not supported by this firmware build.", sizeof(aiState.errorMessage));
    }
    aiRequestPending = false;
    aiState.status = ok ? AIRequestStatus::SUCCESS : AIRequestStatus::ERROR;
    aiState.errorOccurred = !ok;
    if (ok) strlcpy(aiState.currentResponse, answer.c_str(), sizeof(aiState.currentResponse));
    updateAIStatus();
    updateAIChatStatus();
    updatePicoCoreVisual(false);
    return ok;
}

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
    picoRecordAIMessage("YOU", userMessage.c_str());
    picoSaveAIHistory();

    lv_textarea_set_text(
        aiChatInput,
        ""
    );

    String answer;
    if (picoRequestAIText(userMessage, answer)) {
        addAIChatMessage("PICO", answer.c_str());
        picoRecordAIMessage("PICO", answer.c_str());
        picoSaveAIHistory();
    } else {
        String error = "AI request failed: ";
        error += aiState.errorMessage;
        addAIChatMessage("PICO", error.c_str());
        // Do not store transient transport errors as conversation turns.
        showError(aiState.errorMessage);
    }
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

    picoLoadAIHistory();
    for (uint8_t i = 0; i < aiState.conversationCount; ++i) {
        addAIChatMessage(aiState.conversation[i].role,
                         aiState.conversation[i].content);
    }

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
        112,
        395,
        190,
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
} // namespace PicoInternal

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
static String browserPreviousURL;
static lv_obj_t *browserContentLabel = nullptr;
static String browserPageText;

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

// Lightweight web reader: downloads HTML and extracts readable text.
// It is not a JavaScript-capable full browser engine.
static String picoHtmlToText(const String &html)
{
    String out;
    out.reserve(5000);
    bool inTag = false;
    bool inScript = false;
    bool inStyle = false;
    String tag;
    for (size_t i = 0; i < html.length() && out.length() < 4800; ++i) {
        char c = html[i];
        if (c == '<') {
            inTag = true; tag = "";
            continue;
        }
        if (inTag) {
            if (c == '>') {
                inTag = false;
                String t = tag; t.toLowerCase(); t.trim();
                if (t.startsWith("script")) inScript = true;
                if (t.startsWith("/script")) inScript = false;
                if (t.startsWith("style")) inStyle = true;
                if (t.startsWith("/style")) inStyle = false;
                if (t.startsWith("br") || t.startsWith("/p") || t.startsWith("/div") || t.startsWith("/h")) out += '\n';
            } else if (tag.length() < 24) tag += c;
            continue;
        }
        if (inScript || inStyle) continue;
        if (c == '&') {
            if (html.substring(i, i + 4) == "&lt;") { out += '<'; i += 3; }
            else if (html.substring(i, i + 4) == "&gt;") { out += '>'; i += 3; }
            else if (html.substring(i, i + 5) == "&amp;") { out += '&'; i += 4; }
            else if (html.substring(i, i + 6) == "&nbsp;") { out += ' '; i += 5; }
            else out += ' ';
        } else out += c;
    }
    out.trim();
    return out;
}

static bool picoFetchWebPage(const String &url, String &pageText, int &statusCode)
{
    if (!WiFiManagerPico::isConnected() || !url.startsWith("https://")) return false;
    WiFiClientSecure client;
    if (strlen(PICO_ROOT_CA_CERT) < 100) return false;
    client.setCACert(PICO_ROOT_CA_CERT);
    HTTPClient http;
    http.setTimeout(15000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (!http.begin(client, url)) return false;
    http.addHeader("User-Agent", "PICO-ESP32S3-WebReader/1.0");
    statusCode = http.GET();
    if (statusCode >= 200 && statusCode < 300) {
        String html;
        html.reserve(12000);
        auto *stream = http.getStreamPtr();
        const uint32_t started = millis();
        while ((http.connected() || stream->available()) &&
               html.length() < 24000 &&
               millis() - started < 15000) {
            while (stream->available() && html.length() < 24000) {
                html += static_cast<char>(stream->read());
            }
            delay(1);
        }
        pageText = picoHtmlToText(html);
    }
    http.end();
    return statusCode >= 200 && statusCode < 300 && !pageText.isEmpty();
}

// ------------------------------------------------------------
// Persistent browser history, bookmarks and offline reader cache
// ------------------------------------------------------------
static const char *PICO_BROWSER_HISTORY = "/PICO/Browser/history.json";
static const char *PICO_BROWSER_BOOKMARKS = "/PICO/Browser/bookmarks.json";
static const char *PICO_DOWNLOADS_DIR = "/PICO/Downloads";
static const char *PICO_BOOKS_DIR = "/PICO/Downloads/Books";
static const char *PICO_WALLPAPER_SETTING = "/PICO/Settings/wallpaper.txt";
static constexpr uint32_t PICO_MAX_DOWNLOAD_BYTES = 1536UL * 1024UL; // 1.5 MiB safety cap

static void picoEnsureDownloadFolders()
{
    if (!SD.exists("/PICO")) SD.mkdir("/PICO");
    if (!SD.exists("/PICO/Downloads")) SD.mkdir("/PICO/Downloads");
    if (!SD.exists("/PICO/Downloads/Books")) SD.mkdir("/PICO/Downloads/Books");
    if (!SD.exists("/PICO/Wallpapers")) SD.mkdir("/PICO/Wallpapers");
}

static String picoSafeFilename(String name, const char *fallback)
{
    name.replace("\\", "/");
    int slash = name.lastIndexOf('/');
    if (slash >= 0) name = name.substring(slash + 1);
    int query = name.indexOf('?'); if (query >= 0) name = name.substring(0, query);
    int hash = name.indexOf('#'); if (hash >= 0) name = name.substring(0, hash);
    name.trim();
    String safe;
    for (size_t i = 0; i < name.length(); ++i) {
        char c = name[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-') safe += c;
        else safe += '_';
    }
    if (safe.isEmpty() || safe == "." || safe == "..") safe = fallback;
    if (safe.length() > 64) safe = safe.substring(safe.length() - 64);
    return safe;
}

static String picoFilenameFromURL(const String &url)
{
    int start = url.lastIndexOf('/') + 1;
    String name = url.substring(start);
    int q = name.indexOf('?'); if (q >= 0) name = name.substring(0, q);
    int h = name.indexOf('#'); if (h >= 0) name = name.substring(0, h);
    if (name.isEmpty()) name = "download.bin";
    return picoSafeFilename(name, "download.bin");
}

static bool picoDownloadURLToSD(const String &url, String &savedPath, String &reason)
{
    savedPath = ""; reason = "";
    if (!isValidBrowserURL(url) || !url.startsWith("https://")) { reason = "Only HTTPS file links are supported."; return false; }
    if (!WiFiManagerPico::isConnected()) { reason = "Connect to Wi-Fi first."; return false; }
    if (strlen(PICO_ROOT_CA_CERT) < 100) { reason = "TLS root CA missing in secrets.h."; return false; }
    picoEnsureDownloadFolders();
    WiFiClientSecure client; client.setCACert(PICO_ROOT_CA_CERT);
    HTTPClient http; http.setTimeout(15000); http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    if (!http.begin(client, url)) { reason = "Could not start HTTPS download."; return false; }
    const char *wantedHeaders[] = {"Content-Disposition", "Content-Type"};
    http.collectHeaders(wantedHeaders, 2);
    http.addHeader("User-Agent", "PICO-ESP32S3-Downloader/1.1");
    int code = http.GET();
    if (code < 200 || code >= 300) { reason = String("Download HTTP error: ") + code; http.end(); return false; }
    int expected = http.getSize();
    if (expected > (int)PICO_MAX_DOWNLOAD_BYTES) { reason = "File is larger than the 1.5 MiB download limit."; http.end(); return false; }
    String name = picoFilenameFromURL(url);
    // Prefer a safe server-supplied filename when present.
    String disposition = http.header("Content-Disposition");
    int fn = disposition.indexOf("filename=");
    if (fn >= 0) {
        String serverName = disposition.substring(fn + 9);
        serverName.trim();
        if (serverName.startsWith("\"")) {
            int endQuote = serverName.indexOf('\"', 1);
            if (endQuote > 1) serverName = serverName.substring(1, endQuote);
        } else {
            int semi = serverName.indexOf(';');
            if (semi >= 0) serverName = serverName.substring(0, semi);
        }
        serverName = picoSafeFilename(serverName, "download.bin");
        if (!serverName.isEmpty()) name = serverName;
    }
    String path = String(PICO_DOWNLOADS_DIR) + "/" + name;
    if (SD.exists(path.c_str())) {
        int dot = name.lastIndexOf('.'); String base = dot > 0 ? name.substring(0, dot) : name;
        String ext = dot > 0 ? name.substring(dot) : "";
        bool found = false;
        for (int i = 1; i <= 99; ++i) { String candidate = String(PICO_DOWNLOADS_DIR) + "/" + base + "_" + i + ext; if (!SD.exists(candidate.c_str())) { path = candidate; found = true; break; } }
        if (!found) { reason = "Too many files with this name."; http.end(); return false; }
    }
    File out = SD.open(path.c_str(), FILE_WRITE);
    if (!out) { reason = "Cannot create file on SD card."; http.end(); return false; }
    WiFiClient *stream = http.getStreamPtr();
    uint8_t buffer[512]; uint32_t total = 0; uint32_t lastData = millis();
    while ((http.connected() || stream->available()) && total < PICO_MAX_DOWNLOAD_BYTES) {
        int available = stream->available();
        if (available > 0) {
            size_t want = (size_t)available; if (want > sizeof(buffer)) want = sizeof(buffer);
            int got = stream->readBytes(buffer, want);
            if (got > 0) { size_t written = out.write(buffer, (size_t)got); total += written; lastData = millis(); if (written != (size_t)got) { reason = "SD write failed."; break; } }
        } else {
            if (millis() - lastData > 12000) { reason = "Download timed out."; break; }
            delay(2);
        }
        if (expected > 0 && total >= (uint32_t)expected) break;
    }
    if (total >= PICO_MAX_DOWNLOAD_BYTES && (stream->available() || http.connected())) {
        reason = "File exceeded the 1.5 MiB download limit.";
    }
    out.flush(); out.close(); http.end();
    if (!reason.isEmpty() || total == 0 || (expected > 0 && total != (uint32_t)expected)) {
        SD.remove(path.c_str()); if (reason.isEmpty()) reason = "Download was incomplete."; return false;
    }
    savedPath = path; return true;
}

static void browserDownloadEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    String target;
    if (browserAddressBar) {
        target = lv_textarea_get_text(browserAddressBar);
        target.trim();
    }
    // A search phrase is not a file URL. Require an explicit direct HTTPS link.
    if (!target.startsWith("https://")) {
        if (browserCurrentURL.startsWith("https://") && browserAddressBar &&
            String(lv_textarea_get_text(browserAddressBar)) == browserCurrentURL) target = browserCurrentURL;
        else { showNotification("Paste a direct HTTPS file URL in the address bar, then tap Download File."); return; }
    }
    if (!isValidBrowserURL(target)) { showError("Invalid HTTPS download URL."); return; }
    String path, reason;
    updateBrowserStatus("Downloading to microSD...");
    if (!picoDownloadURLToSD(target, path, reason)) { updateBrowserStatus(reason.c_str()); showError(reason.c_str()); return; }
    String savedMessage = String("Saved: ") + path;
    updateBrowserStatus(savedMessage.c_str());
    showNotification("Download complete. It is now in Downloads and File Manager.");
}

static void browserSaveBookEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (browserPageText.isEmpty()) { showNotification("Load a readable page first."); return; }
    picoEnsureDownloadFolders();
    String name = picoSafeFilename(browserCurrentURL, "webpage");
    int dot = name.lastIndexOf('.'); if (dot > 0) name = name.substring(0, dot);
    if (name.length() > 32) name = name.substring(name.length() - 32);
    String path = String(PICO_BOOKS_DIR) + "/" + name + ".txt";
    if (!picoAIStudioWriteText(path, browserPageText)) { showError("Could not save book text to SD."); return; }
    showNotification("Readable page saved in Downloads/Books.");
}

static void createBrowserPage();
static void browserDownloadsEvent(lv_event_t *event);

static void picoBrowserEnsureFolder()
{
    if (!SD.exists("/PICO")) SD.mkdir("/PICO");
    if (!SD.exists("/PICO/Browser")) SD.mkdir("/PICO/Browser");
}

static void picoBrowserAppendJson(const char *path, const String &url, const String &title)
{
    picoBrowserEnsureFolder();
    JsonDocument doc;
    if (SD.exists(path)) {
        File old = SD.open(path, FILE_READ);
        if (old) { deserializeJson(doc, old); old.close(); }
    }
    JsonArray arr;
    if (doc.is<JsonArray>()) arr = doc.as<JsonArray>();
    else { doc.clear(); arr = doc.to<JsonArray>(); }
    JsonObject item = arr.add<JsonObject>();
    item["url"] = url;
    item["title"] = title;
    item["time"] = (uint32_t)time(nullptr);
    while (arr.size() > 20) arr.remove(0);
    String temp = String(path) + ".tmp";
    if (SD.exists(temp.c_str())) SD.remove(temp.c_str());
    File out = SD.open(temp.c_str(), FILE_WRITE);
    if (!out) return;
    serializeJson(doc, out); out.flush(); out.close();
    if (SD.exists(path)) SD.remove(path);
    SD.rename(temp.c_str(), path);
}

static void browserBookmarkEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (browserCurrentURL.isEmpty() || browserPageText.isEmpty()) { showNotification("Open a page first."); return; }
    picoBrowserAppendJson(PICO_BROWSER_BOOKMARKS, browserCurrentURL, browserCurrentURL);
    showNotification("Bookmark saved on SD card.");
}

static void browserHistoryEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    String history;
    File f = SD.open(PICO_BROWSER_HISTORY, FILE_READ);
    if (!f) { showNotification("No browser history saved yet."); return; }
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, f);
    f.close();
    if (err || !doc.is<JsonArray>()) { showError("Browser history file is invalid."); return; }
    JsonArray arr = doc.as<JsonArray>();
    for (JsonObject item : arr) {
        String url = item["url"] | "";
        if (!url.isEmpty()) { history += url; history += "\n\n"; }
    }
    if (history.isEmpty()) history = "No history entries.";
    if (browserContentLabel) lv_label_set_text(browserContentLabel, history.c_str());
    updateBrowserStatus("Recent browsing history (last 20 entries).");
}

static void browserAISummaryEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (browserPageText.isEmpty()) { showNotification("Load a webpage first."); return; }
    String excerpt = browserPageText.substring(0, 1600);
    String prompt = "Summarize this webpage in simple, concise language. If the source is English, explain key points in Bengali. Do not invent facts.\n\n";
    prompt += excerpt;
    updateBrowserStatus("PICO AI is summarizing the page...");
    String summary;
    if (!picoRequestAIText(prompt, summary)) { updateBrowserStatus("AI summary failed. Check Wi-Fi and API settings."); return; }
    if (browserContentLabel) lv_label_set_text(browserContentLabel, summary.c_str());
    updateBrowserStatus("AI page summary ready.");
}

static void browserSaveOfflineEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    if (browserCurrentURL.isEmpty() || browserPageText.isEmpty()) { showNotification("Load a page first."); return; }
    picoBrowserEnsureFolder();
    String safe = browserCurrentURL;
    for (size_t i = 0; i < safe.length(); ++i) {
        char c = safe[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_')) safe.setCharAt(i, '_');
    }
    if (safe.length() > 40) safe = safe.substring(safe.length() - 40);
    String path = String("/PICO/Browser/") + safe + ".txt";
    if (!picoAIStudioWriteText(path, browserPageText)) { showError("Could not save offline page."); return; }
    showNotification("Readable page saved for offline use.");
}

// ------------------------------------------------------------
// Open browser URL
// ------------------------------------------------------------

static void openBrowserURL(const String &url)
{
    if (!isValidBrowserURL(url)) { showError("Invalid web address."); return; }
    if (!WiFiManagerPico::isConnected()) { showError("Connect to Wi-Fi first."); return; }
    if (!browserCurrentURL.isEmpty() && browserCurrentURL != url) browserPreviousURL = browserCurrentURL;
    browserCurrentURL = url;
    setBrowserLoading(true);
    if (browserContentLabel) lv_label_set_text(browserContentLabel, "Loading webpage...");
    String pageText;
    int code = 0;
    bool ok = picoFetchWebPage(url, pageText, code);
    browserPageLoading = false;
    if (ok) {
        browserPageText = pageText;
        if (browserAddressBar) lv_textarea_set_text(browserAddressBar, browserCurrentURL.c_str());
        if (browserContentLabel) lv_label_set_text(browserContentLabel, browserPageText.c_str());
        picoBrowserAppendJson(PICO_BROWSER_HISTORY, browserCurrentURL, browserCurrentURL);
        updateBrowserStatus("Page downloaded. Text reader mode (no JavaScript).");
    } else {
        String msg = "Page load failed. HTTP/TLS status: ";
        msg += String(code);
        if (url.startsWith("https://") && strlen(PICO_ROOT_CA_CERT) < 100) msg = "TLS root CA missing in secrets.h.";
        if (browserContentLabel) lv_label_set_text(browserContentLabel, msg.c_str());
        updateBrowserStatus(msg.c_str());
    }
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
        4,
        230,
        38
    );

    browserSearchButton = createPicoButton(
        parent,
        "GO",
        246,
        4,
        65,
        38,
        browserSearchEvent
    );
    lv_textarea_set_one_line(browserAddressBar, true);
    attachKeyboardToTextArea(browserAddressBar);
}

// ============================================================
// END OF PART 14 — SECTION 1/2
// ============================================================
} // namespace PicoInternal

// ============================================================
// PART 14/18 — GOOGLE SEARCH & BROWSER
// SECTION 2/2
// ============================================================

namespace PicoInternal {

// ------------------------------------------------------------
// Browser navigation events
// ------------------------------------------------------------

static void browserNCTBEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    // NCTB portal shortcut. The current ESP32 reader displays extracted text;
    // PDF files must be downloaded using their direct HTTPS file URL.
    openBrowserURL("https://nctb.gov.bd/");
}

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

    if (browserPreviousURL.isEmpty()) { showNotification("No previous page."); return; }
    String previous = browserPreviousURL;
    browserPreviousURL = "";
    openBrowserURL(previous);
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

static void browserDownloadsEvent(lv_event_t *event)
{
    LV_UNUSED(event);
    clearMainContent();
    lv_obj_set_style_bg_color(mainContent, lv_color_hex(0xF7F9FD), 0);
    lv_obj_set_style_bg_opa(mainContent, LV_OPA_COVER, 0);
    setPageTitle("Downloads");
    lv_obj_t *back = createPicoButton(mainContent, "Back to Browser", 8, 4, 130, 34,
        [](lv_event_t *e){ LV_UNUSED(e); createBrowserPage(); });
    LV_UNUSED(back);
    lv_obj_t *list = lv_obj_create(mainContent);
    lv_obj_set_pos(list, 8, 44); lv_obj_set_size(list, 296, 330);
    lv_obj_set_style_bg_color(list, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(list, lv_color_hex(0xD8E3F3), 0);
    lv_obj_set_style_border_width(list, 1, 0); lv_obj_set_style_radius(list, 12, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN); lv_obj_set_style_pad_all(list, 6, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    picoEnsureDownloadFolders();
    int count = 0;
    const char *folders[] = {PICO_DOWNLOADS_DIR, PICO_BOOKS_DIR};
    for (const char *folder : folders) {
        File dir = SD.open(folder);
        if (!dir || !dir.isDirectory()) { if (dir) dir.close(); continue; }
        File f = dir.openNextFile();
        while (f && count < 45) {
            if (!f.isDirectory()) {
                String fileName = String(f.name());
                String label = fileName.substring(fileName.lastIndexOf('/') + 1);
                String rowText = label + "  (" + String((unsigned long)f.size()) + " B)";
                lv_obj_t *row = lv_btn_create(list); lv_obj_set_width(row, 270); lv_obj_set_height(row, 34);
                lv_obj_set_style_bg_color(row, lv_color_hex(0xF2F6FD), 0);
                lv_obj_set_style_border_color(row, lv_color_hex(0xD7E2F2), 0);
                lv_obj_set_style_border_width(row, 1, 0); lv_obj_set_style_radius(row, 9, 0);
                lv_obj_t *txt = lv_label_create(row); lv_label_set_text(txt, rowText.c_str()); lv_obj_align(txt, LV_ALIGN_LEFT_MID, 5, 0);
                count++;
            }
            f.close(); f = dir.openNextFile();
        }
        if (f) f.close(); dir.close();
    }
    if (!count) { lv_obj_t *empty = lv_label_create(list); lv_label_set_text(empty, "No downloads yet. Enter a direct HTTPS file URL in Browser."); }
    createPicoLabel(mainContent, "Files are stored on the microSD card.", 10, 382, 290, true);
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
        48
    );

    lv_obj_set_size(
        browserPageContainer,
        SCREEN_WIDTH - 16,
        168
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
    lv_obj_add_flag(browserPageContainer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(browserPageContainer, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(browserPageContainer, LV_SCROLLBAR_MODE_AUTO);

    browserPageTitle = createPicoLabel(
        browserPageContainer,
        "PICO Browser",
        8,
        5,
        280,
        false
    );

    browserContentLabel = createPicoLabel(
        browserPageContainer,
        "PICO Web Reader\nSearch or enter an HTTPS URL. Readable page text, saved books and direct file downloads are supported. JavaScript-heavy sites are not supported.",
        8, 30, 280, true
    );
    if (browserContentLabel) {
        lv_label_set_long_mode(browserContentLabel, LV_LABEL_LONG_WRAP);
        lv_obj_set_height(browserContentLabel, LV_SIZE_CONTENT);
    }
}

// ------------------------------------------------------------
// Browser navigation bar
// ------------------------------------------------------------

static void createBrowserNavigation(lv_obj_t *parent)
{
    lv_obj_t *back = createPicoButton(parent, "Back", 8, 410, 92, 32, browserBackEvent);
    lv_obj_t *home = createPicoButton(parent, "Home", 112, 410, 92, 32, browserHomeEvent);
    lv_obj_t *refresh = createPicoButton(parent, "Refresh", 216, 410, 96, 32, browserRefreshEvent);
    lv_obj_t *items[] = {back, home, refresh};
    for (auto *b : items) if (b) {
        lv_obj_set_style_bg_color(b, lv_color_hex(0xEAF2FF), 0);
        lv_obj_set_style_text_color(b, lv_color_hex(0x244B82), 0);
        lv_obj_set_style_border_color(b, lv_color_hex(0xD4E1F3), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_radius(b, 14, 0);
    }
}

// ------------------------------------------------------------
// Create browser page
// ------------------------------------------------------------

static void createBrowserPage()
{
    clearMainContent();
    lv_obj_set_style_bg_color(mainContent, lv_color_hex(0xF7F9FD), 0);
    lv_obj_set_style_bg_opa(mainContent, LV_OPA_COVER, 0);
    setPageTitle("Browser");
    lv_obj_t *searchCard = createPicoCard(mainContent, 7, 4, 290, 44);
    if (searchCard) {
        lv_obj_set_style_bg_color(searchCard, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_bg_opa(searchCard, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(searchCard, lv_color_hex(0xD7E3F5), 0);
        lv_obj_set_style_border_width(searchCard, 1, 0);
        lv_obj_set_style_radius(searchCard, 18, 0);
    }
    createBrowserAddressBar(mainContent);
    if (browserAddressBar) {
        lv_obj_set_pos(browserAddressBar, 14, 8);
        lv_obj_set_size(browserAddressBar, 222, 34);
        lv_obj_set_style_radius(browserAddressBar, 16, 0);
    }
    if (browserSearchButton) {
        lv_obj_set_pos(browserSearchButton, 242, 8);
        lv_obj_set_size(browserSearchButton, 48, 34);
        lv_obj_set_style_radius(browserSearchButton, 16, 0);
    }
    lv_obj_t *google = createPicoLabel(mainContent, "Google", 8, 58, 288, false);
    if (google) { lv_obj_set_style_text_color(google, lv_color_hex(0x2879D8), 0); lv_obj_set_style_text_align(google, LV_TEXT_ALIGN_CENTER, 0); }
    lv_obj_t *search = createPicoButton(mainContent, "Search", 12, 92, 296, 38, browserHomeEvent);
    if (search) { lv_obj_set_style_bg_color(search, lv_color_hex(0xF6F9FF), 0); lv_obj_set_style_text_color(search, lv_color_hex(0x25324A), 0); lv_obj_set_style_border_color(search, lv_color_hex(0xD5E1F3), 0); lv_obj_set_style_border_width(search, 1, 0); }
    const char *quickNames[] = {"YouTube", "Wikipedia", "Facebook"};
    for (int i=0;i<3;i++) {
        lv_obj_t *b = createPicoButton(mainContent, quickNames[i], 10+i*101, 140, 96, 42, nullptr);
        if (b) { lv_obj_set_style_bg_color(b, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_text_color(b, lv_color_hex(0x24314A), 0); lv_obj_set_style_border_color(b, lv_color_hex(0xD8E3F4), 0); lv_obj_set_style_border_width(b, 1, 0); lv_obj_set_style_radius(b, 14, 0); }
        if (b) lv_obj_add_event_cb(b, [](lv_event_t *e){ int idx=(int)(intptr_t)lv_event_get_user_data(e); const char *urls[]={"https://m.youtube.com","https://en.wikipedia.org","https://m.facebook.com"}; openBrowserURL(urls[idx]); }, LV_EVENT_CLICKED, (void*)(intptr_t)i);
    }
    createBrowserPageContainer(mainContent);
    if (browserPageContainer) { lv_obj_set_pos(browserPageContainer, 8, 192); lv_obj_set_size(browserPageContainer, 304, 136); lv_obj_set_style_bg_color(browserPageContainer, lv_color_hex(0xFFFFFF), 0); lv_obj_set_style_border_color(browserPageContainer, lv_color_hex(0xDCE5F2), 0); lv_obj_set_style_border_width(browserPageContainer, 1, 0); lv_obj_set_style_radius(browserPageContainer, 14, 0); }
    createBrowserNavigation(mainContent);
    browserStatusLabel = createPicoLabel(mainContent, "HTTPS text reader ready", 8, 446, 300, true);
    createPicoButton(mainContent, "History", 6, 338, 66, 30, browserHistoryEvent);
    createPicoButton(mainContent, "Bookmarks", 76, 338, 78, 30, browserBookmarkEvent);
    createPicoButton(mainContent, "Save Book", 158, 338, 76, 30, browserSaveBookEvent);
    createPicoButton(mainContent, "AI", 238, 338, 34, 30, browserAISummaryEvent);
    createPicoButton(mainContent, "Downloads", 8, 374, 88, 30, browserDownloadsEvent);
    createPicoButton(mainContent, "NCTB", 100, 374, 62, 30, browserNCTBEvent);
    createPicoButton(mainContent, "Download URL to SD", 166, 374, 146, 30, browserDownloadEvent);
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
    browserContentLabel = nullptr;
}

// ------------------------------------------------------------
// Initialize browser system
// ------------------------------------------------------------

static void initializeBrowserSystem()
{
    browserInitialized = false;

    browserPageLoading = false;

    browserCurrentURL = "";
    browserPreviousURL = "";
    browserSearchQuery = "";
    browserPageText = "";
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
} // namespace PicoInternal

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


static bool galleryInitialized = false;
static bool mediaPlayerInitialized = false;

// Forward declaration: media selection opens the dedicated player page.
static void createMediaPlayerPage();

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

    // Open the media workspace immediately. Actual decoding is delegated
    // to a separately configured LVGL image/audio/video backend; this UI
    // never claims playback has started when no decoder is registered.
    uiState.currentPage = Page::VIDEO_PLAYER;
    createMediaPlayerPage();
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
} // namespace PicoInternal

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

    String playerMessageText;
    if (selectedMediaPath.isEmpty()) {
        playerMessageText = "Choose an image, video or audio file from Gallery.";
    }
    else if (isImageFile(selectedMediaPath)) {
        playerMessageText = "IMAGE VIEWER\nSelected from SD card. Enable an LVGL image decoder (JPEG/PNG) and SD filesystem driver to render this file.";
    }
    else if (isVideoFile(selectedMediaPath)) {
        playerMessageText = "VIDEO PLAYER\nSelected from SD card. Video playback requires a compatible hardware/software decoder and audio output; ESP32-S3 cannot decode every format.";
    }
    else {
        playerMessageText = "AUDIO PLAYER\nSelected from SD card. Configure an audio decoder and I2S speaker driver to start playback.";
    }

    lv_obj_t *playerMessage = createPicoLabel(
        playerArea,
        playerMessageText.c_str(),
        10,
        22,
        280,
        true
    );

    if (playerMessage) {
        lv_label_set_long_mode(
            playerMessage,
            LV_LABEL_LONG_WRAP
        );
    }

    String mediaInfo = "Player ready - decoder status: not configured";
    if (!selectedMediaPath.isEmpty()) {
        const uint64_t bytes = PicoStorage::getFileSize(selectedMediaPath.c_str());
        char sizeText[32];
        snprintf(sizeText, sizeof(sizeText), "%llu",
                 static_cast<unsigned long long>(bytes));
        mediaInfo = "SD file: ";
        mediaInfo += sizeText;
        mediaInfo += " bytes";
    }
    mediaPlayerStatus = createPicoLabel(
        mainContent,
        mediaInfo.c_str(),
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
} // namespace PicoInternal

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
        nullptr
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
} // namespace PicoInternal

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

} // namespace PicoInternal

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

} // namespace PicoInternal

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

} // namespace PicoInternal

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

    // Load provider defaults; credentials remain in private secrets.h.
    if (aiConfig.modelName.isEmpty()) aiConfig.modelName = PICO_GEMINI_MODEL;
    if (aiConfig.provider == AIProvider::GEMINI && PICO_GEMINI_API_KEY[0] == '\0' && PICO_OPENAI_API_KEY[0] != '\0') {
        aiConfig.provider = AIProvider::OPENAI;
        aiConfig.modelName = PICO_OPENAI_MODEL;
    }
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

    // Public Mode is intentionally disabled during the Owner-only phase.
    // Ignore any stale MODE=PUBLIC value saved on the SD card.
    uiState.mode = Mode::OWNER;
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

        case AppID::GOOGLE_SEARCH:
        case AppID::YOUTUBE:
        case AppID::BROWSER:
            openBrowserApplication();
            break;

        case AppID::MY_FILES:
        case AppID::FILE_MANAGER:
            uiState.currentPage = Page::FILE_MANAGER;
            createFileManagerPage();
            break;
        case AppID::CODE_STUDIO:
            uiState.currentPage = Page::APPS;
            createCodeStudioPage();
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

        case AppID::VIDEO_PLAYER:
        case AppID::MUSIC_PLAYER:
            openMediaPlayerApplication();
            break;

        case AppID::CALENDAR:
            PicoUI::openPage(Page::CALENDAR);
            break;
        case AppID::CLOCK:
            PicoUI::openPage(Page::CLOCK);
            break;
        case AppID::WEATHER:
            PicoUI::openPage(Page::WEATHER);
            break;
        case AppID::BLUETOOTH:
            PicoUI::openPage(Page::BLUETOOTH);
            break;
        case AppID::PHONE_LINK:
            PicoUI::openPage(Page::PHONE_LINK);
            break;
        case AppID::SETTINGS:
            PicoUI::openPage(Page::SETTINGS);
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
    codeStudioEditor = nullptr;
    codeStudioStatus = nullptr;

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

    updateKeyboard();

    processPendingWiFiSave();
    processTouchInput();
}

// ------------------------------------------------------------
// Update the dashboard clock
// ------------------------------------------------------------

static void updateClockDisplay()
{
    if (!clockLabel || !lv_obj_is_valid(clockLabel)) {
        return;
    }

    char clockText[32] = {0};
    const time_t now = time(nullptr);

    // Use synchronized local time when available. Until NTP/RTC time is
    // configured, show elapsed device uptime rather than a fabricated time.
    if (now > 1700000000) {
        struct tm localTimeInfo;
        if (localtime_r(&now, &localTimeInfo) != nullptr &&
            strftime(clockText, sizeof(clockText), "%I:%M %p",
                     &localTimeInfo) > 0) {
            lv_label_set_text(clockLabel, clockText);
            return;
        }
    }

    const uint32_t elapsedSeconds = millis() / 1000U;
    const uint32_t hours = (elapsedSeconds / 3600U) % 24U;
    const uint32_t minutes = (elapsedSeconds / 60U) % 60U;
    snprintf(clockText, sizeof(clockText), "UP %02lu:%02lu",
             static_cast<unsigned long>(hours),
             static_cast<unsigned long>(minutes));
    lv_label_set_text(clockLabel, clockText);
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

    updateStatusBarVisibility(uiState.statusBarVisible);

    updateNavigationVisibility(uiState.navigationVisible);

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

    if (displayAvailable && lvglInitialized) {
        const uint32_t elapsed = now - picoLastLvglTickMs;
        if (elapsed > 0) {
            lv_tick_inc(elapsed);
            picoLastLvglTickMs = now;
        }
    }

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

} // namespace PicoInternal

namespace PicoUI {

using namespace PicoInternal;

// ------------------------------------------------------------
// Initialize PICO UI
// ------------------------------------------------------------

void begin()
{
    Serial.println("[PICO UI] Starting...");

    initializeApplicationState();
    uiState.mode = Mode::OWNER;

    initializeDisplay();

    if (displayAvailable) {

        initializeUIComponents();

        // Start the physical touch controller before registering its LVGL input.
        initializeTouch();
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
    (void)mode;
    uiState.mode = Mode::OWNER;
    uiState.navigationVisible = false;
    applyOwnerModeConfiguration();
    updateNavigationVisibility(false);
    saveApplicationState();
    if (uiState.currentPage == Page::HOME) showHomePage();
}

// ------------------------------------------------------------
// Get operating mode
// ------------------------------------------------------------

Mode getMode()
{
    return uiState.mode;
}

// ------------------------------------------------------------
// Wallpaper renderer and picker. JPEG decoding is reduced to fit the ESP32-S3 memory budget.
static uint16_t *picoWallpaperPixels = nullptr;
static uint16_t picoWallpaperWidth = 0;
static uint16_t picoWallpaperHeight = 0;
static uint16_t picoWallpaperDecodeWidth = 0;
static uint16_t picoWallpaperDecodeHeight = 0;
static lv_image_dsc_t picoWallpaperImage = {};
static lv_obj_t *picoWallpaperPreviewObject = nullptr;

static bool picoWallpaperJpegBlock(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap)
{
    if (!picoWallpaperPixels || !bitmap) return false;
    for (uint16_t row = 0; row < h; ++row) {
        int32_t dy = (int32_t)y + row;
        if (dy < 0 || dy >= picoWallpaperDecodeHeight) continue;
        for (uint16_t col = 0; col < w; ++col) {
            int32_t dx = (int32_t)x + col;
            if (dx < 0 || dx >= picoWallpaperDecodeWidth) continue;
            picoWallpaperPixels[(size_t)dy * picoWallpaperDecodeWidth + dx] = bitmap[(size_t)row * w + col];
        }
    }
    return true;
}

static void picoFreeWallpaperPixels()
{
    if (picoWallpaperPixels) free(picoWallpaperPixels);
    picoWallpaperPixels = nullptr;
    picoWallpaperWidth = picoWallpaperHeight = 0;
    picoWallpaperDecodeWidth = picoWallpaperDecodeHeight = 0;
    memset(&picoWallpaperImage, 0, sizeof(picoWallpaperImage));
}

static bool picoDecodeWallpaperJpeg(const String &path)
{
    picoFreeWallpaperPixels();
    if (!SD.exists(path.c_str())) return false;
    uint16_t sourceW = 0, sourceH = 0;
    if (TJpgDec.getFsJpgSize(&sourceW, &sourceH, path.c_str(), SD) != JDR_OK || !sourceW || !sourceH) return false;
    uint8_t scale = 1;
    while (scale < 8) {
        uint32_t dw = (sourceW + scale - 1) / scale;
        uint32_t dh = (sourceH + scale - 1) / scale;
        if (dw <= 304 && dh <= 390 && dw * dh <= 45000UL) break;
        scale *= 2;
    }
    picoWallpaperDecodeWidth = (sourceW + scale - 1) / scale;
    picoWallpaperDecodeHeight = (sourceH + scale - 1) / scale;
    if (!picoWallpaperDecodeWidth || !picoWallpaperDecodeHeight ||
        picoWallpaperDecodeWidth > 304 || picoWallpaperDecodeHeight > 390 ||
        (uint32_t)picoWallpaperDecodeWidth * picoWallpaperDecodeHeight > 45000UL) return false;
    const size_t bytes = (size_t)picoWallpaperDecodeWidth * picoWallpaperDecodeHeight * sizeof(uint16_t);
    picoWallpaperPixels = (uint16_t*)malloc(bytes);
    if (!picoWallpaperPixels) return false;
    memset(picoWallpaperPixels, 0, bytes);
    TJpgDec.setJpgScale(scale);
    TJpgDec.setSwapBytes(false);
    TJpgDec.setCallback(picoWallpaperJpegBlock);
    if (TJpgDec.drawFsJpg(0, 0, path.c_str(), SD) != JDR_OK) { picoFreeWallpaperPixels(); return false; }
    picoWallpaperWidth = picoWallpaperDecodeWidth;
    picoWallpaperHeight = picoWallpaperDecodeHeight;
    picoWallpaperImage.header.magic = LV_IMAGE_HEADER_MAGIC;
    picoWallpaperImage.header.cf = LV_COLOR_FORMAT_RGB565;
    picoWallpaperImage.header.w = picoWallpaperWidth;
    picoWallpaperImage.header.h = picoWallpaperHeight;
    picoWallpaperImage.header.stride = picoWallpaperWidth * sizeof(uint16_t);
    picoWallpaperImage.data_size = bytes;
    picoWallpaperImage.data = (const uint8_t*)picoWallpaperPixels;
    return true;
}

static lv_obj_t *picoCreateWallpaperImage(lv_obj_t *parent, const String &path, int x, int y, int boxW, int boxH)
{
    if (!picoDecodeWallpaperJpeg(path)) return nullptr;
    lv_obj_t *img = lv_image_create(parent);
    if (!img) return nullptr;
    lv_image_set_src(img, &picoWallpaperImage);
    uint32_t sx = ((uint32_t)boxW * 256U) / picoWallpaperWidth;
    uint32_t sy = ((uint32_t)boxH * 256U) / picoWallpaperHeight;
    uint32_t scale = sx < sy ? sx : sy;
    if (scale > 512) scale = 512;
    lv_image_set_scale(img, (uint16_t)scale);
    lv_obj_set_pos(img, x + (boxW - (int)(picoWallpaperWidth * scale / 256U)) / 2,
                        y + (boxH - (int)(picoWallpaperHeight * scale / 256U)) / 2);
    return img;
}

static String picoReadSelectedWallpaper()
{
    File f = SD.open(PICO_WALLPAPER_SETTING, FILE_READ);
    if (!f) return String();
    String path = f.readStringUntil('\n');
    f.close(); path.trim();
    return path;
}

void applyHomeWallpaper()
{
    if (!mainContent || !SD.exists(PICO_WALLPAPER_SETTING)) return;
    String path = picoReadSelectedWallpaper();
    if (path.isEmpty()) return;
    lv_obj_t *img = picoCreateWallpaperImage(mainContent, path, 0, 0, 304, 390);
    if (!img) {
        showNotification("Wallpaper could not be decoded. Choose a JPG/JPEG image.");
        return;
    }
    lv_obj_move_background(img);
    lv_obj_set_style_bg_opa(mainContent, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(mainContent, 0, 0);
}

static void wallpaperFileEvent(lv_event_t *event)
{
    const char *raw = static_cast<const char *>(lv_event_get_user_data(event));
    if (!raw || !*raw) return;
    String path(raw);
    uint16_t w = 0, h = 0;
    if (TJpgDec.getFsJpgSize(&w, &h, path.c_str(), SD) != JDR_OK || !w || !h) {
        showError("This image is not a supported JPEG file.");
        return;
    }
    if (!SD.exists("/PICO")) SD.mkdir("/PICO");
    if (!SD.exists("/PICO/Settings")) SD.mkdir("/PICO/Settings");
    if (SD.exists(PICO_WALLPAPER_SETTING)) SD.remove(PICO_WALLPAPER_SETTING);
    File out = SD.open(PICO_WALLPAPER_SETTING, FILE_WRITE);
    if (!out) { showError("Could not save wallpaper choice."); return; }
    out.println(path); out.flush(); out.close();
    showNotification("Wallpaper selected. Open Home to apply it.");
    createWallpaperPage();
}

void createWallpaperPage()
{
    clearMainContent();
    lv_obj_set_style_bg_color(mainContent, lv_color_hex(0xF7F9FD), 0);
    lv_obj_set_style_bg_opa(mainContent, LV_OPA_COVER, 0);
    setPageTitle("Wallpaper");
    createPicoButton(mainContent, "Back", 8, 4, 70, 34,
        [](lv_event_t *e){ LV_UNUSED(e); PicoUI::goBack(); });
    createPicoLabel(mainContent, "Choose a downloaded JPEG wallpaper", 84, 12, 220, true);
    lv_obj_t *preview = createPicoCard(mainContent, 10, 46, 300, 128);
    if (preview) {
        lv_obj_set_style_bg_color(preview, lv_color_hex(0xEAF2FF), 0);
        lv_obj_set_style_border_color(preview, lv_color_hex(0xC9D9EF), 0);
        lv_obj_set_style_border_width(preview, 1, 0);
        lv_obj_set_style_radius(preview, 12, 0);
    }
    String selected = picoReadSelectedWallpaper();
    if (!selected.isEmpty()) {
        picoWallpaperPreviewObject = picoCreateWallpaperImage(preview, selected, 4, 4, 292, 120);
        if (!picoWallpaperPreviewObject) createPicoLabel(preview, "Selected wallpaper is unavailable", 8, 42, 276, true);
    } else {
        createPicoLabel(preview, "No wallpaper selected yet", 8, 44, 276, true);
    }
    lv_obj_t *list = lv_obj_create(mainContent);
    lv_obj_set_pos(list, 10, 184); lv_obj_set_size(list, 300, 190);
    lv_obj_set_style_bg_color(list, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(list, lv_color_hex(0xDCE5F2), 0);
    lv_obj_set_style_border_width(list, 1, 0); lv_obj_set_style_radius(list, 12, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN); lv_obj_set_style_pad_all(list, 6, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    picoEnsureDownloadFolders();
    const char *folders[] = {PICO_DOWNLOADS_DIR, "/PICO/Wallpapers", "/Pictures", "/Wallpapers"};
    int found = 0;
    for (const char *folder : folders) {
        File dir = SD.open(folder);
        if (!dir || !dir.isDirectory()) { if (dir) dir.close(); continue; }
        File f = dir.openNextFile();
        while (f && found < 50) {
            if (!f.isDirectory()) {
                String full = String(f.name()); String low = full; low.toLowerCase();
                if (low.endsWith(".jpg") || low.endsWith(".jpeg")) {
                    String label = full.substring(full.lastIndexOf('/') + 1);
                    lv_obj_t *b = lv_btn_create(list); lv_obj_set_width(b, 276); lv_obj_set_height(b, 36);
                    lv_obj_set_style_bg_color(b, lv_color_hex(0xF2F6FD), 0);
                    lv_obj_set_style_border_color(b, lv_color_hex(0xD6E2F3), 0);
                    lv_obj_set_style_border_width(b, 1, 0); lv_obj_set_style_radius(b, 9, 0);
                    lv_obj_t *l = lv_label_create(b); lv_label_set_text(l, label.c_str()); lv_obj_center(l);
                    char *copy = (char*)malloc(full.length()+1);
                    if (copy) { strcpy(copy, full.c_str()); lv_obj_add_event_cb(b, wallpaperFileEvent, LV_EVENT_CLICKED, copy); lv_obj_add_event_cb(b, [](lv_event_t *e){ if (lv_event_get_code(e)==LV_EVENT_DELETE) free(lv_event_get_user_data(e)); }, LV_EVENT_DELETE, copy); }
                    found++;
                }
            }
            f.close(); f = dir.openNextFile();
        }
        if (f) f.close(); dir.close();
    }
    if (!found) { lv_obj_t *empty = lv_label_create(list); lv_label_set_text(empty, "No JPEG images. Download a .jpg/.jpeg file in Browser."); }
    createPicoLabel(mainContent, "Only JPEG is rendered on Home. Save downloads to /PICO/Downloads.", 10, 382, 300, true);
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

    if (page != Page::HOME && page != Page::APPS) {
        recordRecentPage(page);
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

        case Page::WALLPAPER:
            createWallpaperPage();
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

        case Page::CLOCK:
            createClockPage();
            break;

        // Existing screens reused for related settings/storage entry points.
        case Page::DISPLAY_SETTINGS:
            createSettingsPage();
            break;

        case Page::STORAGE:
            createFileManagerPage();
            break;

        case Page::SOUND:
            createSoundPage();
            break;

        case Page::APPS:
            createAllAppsPage();
            break;

        // These pages currently have an information/status screen only;
        // they are not represented as fully integrated hardware services.
        case Page::CALENDAR:
        case Page::WEATHER:
        case Page::BLUETOOTH:
        case Page::PHONE_LINK:
        case Page::SECURITY:
        case Page::PRIVACY:
        case Page::POWER:
        case Page::SYSTEM:
        case Page::ABOUT:
            createSystemInformationPage();
            break;

        default:
            showNotification(
                "This page has no dedicated application screen yet."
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
