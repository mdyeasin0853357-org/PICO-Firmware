
#include <Arduino.h>
#include <WiFi.h>
#include <Arduino_GFX_Library.h>

#include "pico_ui.h"
#include "JC3248W535_Touch.h"
#include "wifi_manager.h"

#define PICO_BL 1

// Display configuration
static Arduino_DataBus *picoBus = new Arduino_ESP32QSPI(
    45, 47, 21, 48, 40, 39
);

static Arduino_GFX *picoPanel = new Arduino_AXS15231B(
    picoBus,
    GFX_NOT_DEFINED,
    0,
    false,
    320,
    480
);

static JC3248W535_Touch picoTouch;

namespace PicoUI {

  static Mode currentMode = Mode::OWNER;

  static bool displayReady = false;
  static bool touchReady = false;
  static bool wifiPage = false;
  static bool settingsPage = false;
  static bool lastPressed = false;

  static uint32_t lastTap = 0;

  // Custom colors
  static const uint16_t BG        = 0x1082;
  static const uint16_t PANEL     = 0x2126;
  static const uint16_t PANEL2    = 0x294A;
  static const uint16_t PICO_WHITE = 0xFFFF;
  static const uint16_t MUTED     = 0xBDF7;
  static const uint16_t ACCENT    = 0x7DDF;
  static const uint16_t ACCENT2   = 0x5D9F;
  static const uint16_t OUTLINE   = 0x4A69;

  // Rounded card
  static void roundedCard(
      int x, int y, int w, int h,
      uint16_t fill,
      uint16_t outline = OUTLINE
  ) {
    picoPanel->fillRoundRect(x, y, w, h, 16, fill);
    picoPanel->drawRoundRect(x, y, w, h, 16, outline);
  }

  // Text helper
  static void label(
      const char *s,
      int x,
      int y,
      uint8_t size,
      uint16_t color = PICO_WHITE
  ) {
    picoPanel->setTextColor(color);
    picoPanel->setTextSize(size);
    picoPanel->setCursor(x, y);
    picoPanel->print(s);
  }

  // Top bar
  static void drawTopBar() {

    roundedCard(12, 10, 296, 58, PANEL);

    picoPanel->fillCircle(281, 39, 17, ACCENT);
    picoPanel->drawCircle(281, 39, 20, PICO_WHITE);
    picoPanel->fillCircle(281, 39, 7, BG);

    label("PICO", 25, 22, 2);
    label("Personal Assistant", 25, 45, 1, MUTED);
    label("OWNER", 213, 25, 1, ACCENT);
  }

  // Bottom navigation
  static void drawBottomBar() {

    roundedCard(12, 420, 296, 48, PANEL);

    picoPanel->drawFastVLine(110, 429, 30, OUTLINE);
    picoPanel->drawFastVLine(209, 429, 30, OUTLINE);

    label("SETTINGS", 27, 438, 1);
    label("WI-FI", 143, 438, 1);
    label("POWER", 236, 438, 1);
  }

  // Application card
  static void drawAppCard(
      int x,
      int y,
      const char *title,
      const char *sub,
      uint16_t accent,
      int symbol
  ) {

    roundedCard(x, y, 140, 88, PANEL);

    picoPanel->fillRoundRect(
        x + 12, y + 13, 34, 34, 11, accent
    );

    picoPanel->drawCircle(
        x + 29, y + 30, 8, PICO_WHITE
    );

    if (symbol == 1) {
      picoPanel->fillTriangle(
          x + 25, y + 23,
          x + 25, y + 37,
          x + 36, y + 30,
          PICO_WHITE
      );
    }

    if (symbol == 2) {
      picoPanel->drawRect(
          x + 21, y + 22, 16, 16, PICO_WHITE
      );
    }

    if (symbol == 3) {
      picoPanel->drawLine(
          x + 21, y + 35,
          x + 37, y + 21,
          PICO_WHITE
      );
    }

    label(title, x + 12, y + 57, 1);
    label(sub, x + 12, y + 73, 1, MUTED);
  }

  // Owner home screen
  static void drawHome() {

    wifiPage = false;
    settingsPage = false;

    picoPanel->fillScreen(BG);

    drawTopBar();

    label("Good day", 20, 88, 2);
    label("What would you like to do?", 20, 111, 1, MUTED);

    roundedCard(12, 132, 296, 62, PANEL2);

    picoPanel->fillCircle(42, 163, 16, ACCENT2);
    picoPanel->drawCircle(42, 163, 19, PICO_WHITE);

    label("PICO Assistant", 69, 148, 2);
    label("Tap to open assistant", 69, 171, 1, MUTED);

    drawAppCard(
        12, 207,
        "BROWSER",
        "Web access",
        ACCENT,
        2
    );

    drawAppCard(
        168, 207,
        "3D MODELS",
        "Model library",
        ACCENT2,
        3
    );

    drawAppCard(
        12, 307,
        "GAMES",
        "Your games",
        0x6B4D,
        1
    );

    drawAppCard(
        168, 307,
        "MY FILES",
        "Storage",
        0x4D75,
        2
    );

    drawBottomBar();
  }

  // Wi-Fi screen
  static void drawWifiPage() {

    wifiPage = true;
    settingsPage = false;

    picoPanel->fillScreen(BG);

    drawTopBar();

    label("Wi-Fi", 20, 91, 2);
    label("Network status", 20, 115, 1, MUTED);

    roundedCard(12, 135, 296, 78, PANEL);

    if (WiFi.status() == WL_CONNECTED) {

      label("CONNECTED", 27, 151, 1, ACCENT);
      label(WiFi.SSID().c_str(), 27, 173, 2);
      label(
          WiFi.localIP().toString().c_str(),
          27, 195, 1, MUTED
      );

    } else {

      label("NOT CONNECTED", 27, 157, 2);
      label(
          "Connect from Wi-Fi manager",
          27, 187, 1, MUTED
      );
    }

    roundedCard(12, 229, 296, 64, PANEL);

    label("SCAN NETWORKS", 28, 253, 2);
    label(
        "Available through Serial for now",
        28, 276, 1, MUTED
    );

    roundedCard(12, 307, 296, 64, PANEL);

    label("HOTSPOT", 28, 331, 2);
    label(
        "PICO hotspot control - next phase",
        28, 354, 1, MUTED
    );

    drawBottomBar();
  }

  // Settings screen
  static void drawSettingsPage() {

    wifiPage = false;
    settingsPage = true;

    picoPanel->fillScreen(BG);

    drawTopBar();

    label("Settings", 20, 91, 2);
    label("Device information", 20, 115, 1, MUTED);

    roundedCard(12, 139, 296, 64, PANEL);

    label("PICO Owner Mode", 28, 162, 2);
    label("320 x 480 display", 28, 185, 1, MUTED);

    roundedCard(12, 217, 296, 64, PANEL);

    label("Touch interface", 28, 240, 2);

    label(
        touchReady ? "Driver initialized" : "Driver not detected",
        28, 263, 1, MUTED
    );

    roundedCard(12, 295, 296, 64, PANEL);

    label("Wi-Fi", 28, 318, 2);

    label(
        WiFi.status() == WL_CONNECTED
            ? "Connected"
            : "Disconnected",
        28, 341, 1, MUTED
    );

    drawBottomBar();
  }

  // Temporary app screen
  static void drawAppPlaceholder(
      const char *name,
      const char *detail
  ) {

    picoPanel->fillScreen(BG);

    drawTopBar();

    label(name, 20, 104, 2);

    roundedCard(12, 133, 296, 190, PANEL);

    label(
        "Coming in the next module",
        29, 185, 1, ACCENT
    );

    label(detail, 29, 213, 1, MUTED);

    label(
        "The home screen and navigation",
        29, 250, 1, MUTED
    );

    label(
        "are ready for expansion.",
        29, 270, 1, MUTED
    );

    drawBottomBar();
  }

  // Touch navigation
  static void handleTap(int x, int y) {

    if (y >= 420) {

      if (x < 110) {
        drawSettingsPage();
      }
      else if (x < 210) {
        drawWifiPage();
      }
      else {
        drawHome();
      }

      return;
    }

    if (wifiPage || settingsPage) {

      if (y < 75 && x > 235) {
        drawHome();
      }

      return;
    }

    if (y >= 132 && y < 198) {

      drawAppPlaceholder(
          "PICO Assistant",
          "Voice and AI services are a separate module."
      );

    }
    else if (y >= 207 && y < 295) {

      if (x < 160) {

        drawAppPlaceholder(
            "Browser",
            "Online browser integration is not included yet."
        );

      } else {

        drawAppPlaceholder(
            "3D Models",
            "3D model viewer is a separate module."
        );
      }

    }
    else if (y >= 307 && y < 395) {

      if (x < 160) {

        drawAppPlaceholder(
            "Games",
            "Game launcher is a separate module."
        );

      } else {

        drawAppPlaceholder(
            "My Files",
            "SD card pin mapping must be verified first."
        );
      }

    }
  }

  // Initialize PICO UI
  void begin() {

    Serial.println("[UI] Initializing display...");

    pinMode(PICO_BL, OUTPUT);
    digitalWrite(PICO_BL, HIGH);

    displayReady = picoPanel->begin();

    if (displayReady) {

      picoPanel->fillScreen(BG);

      Serial.println(
          "[UI] Display initialized successfully."
      );

    } else {

      Serial.println(
          "[UI] Display initialization failed."
      );
    }

    Serial.println("[TOUCH] Initializing...");

    touchReady = picoTouch.begin();

    if (touchReady) {

      Serial.println(
          "[TOUCH] Initialized successfully."
      );

    } else {

      Serial.println(
          "[TOUCH] Initialization failed."
      );
    }

    if (displayReady) {
      drawHome();
    }
  }

  // Main update loop
  void update() {

    if (!displayReady || !touchReady) {
      return;
    }

    TouchPoint point;

    bool pressed =
        picoTouch.read(point) && point.touched;

    uint32_t now = millis();

    if (
        pressed &&
        !lastPressed &&
        (now - lastTap) > 220
    ) {

      lastTap = now;

      handleTap(point.x, point.y);
    }

    lastPressed = pressed;
  }

  void setMode(Mode mode) {

    currentMode = mode;

    if (currentMode == Mode::OWNER && displayReady) {
      drawHome();
    }
  }

  Mode getMode() {
    return currentMode;
  }

}
