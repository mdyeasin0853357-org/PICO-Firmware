
#include <Arduino.h>
#include <WiFi.h>
#include <Arduino_GFX_Library.h>
#include <string.h>

#include "pico_ui.h"
#include "JC3248W535_Touch.h"
#include "wifi_manager.h"

#define PICO_BL 1

static Arduino_DataBus *picoBus = new Arduino_ESP32QSPI(
    45, 47, 21, 48, 40, 39
);

static Arduino_GFX *picoPanelOutput = new Arduino_AXS15231B(
    picoBus,
    GFX_NOT_DEFINED,
    0,
    false,
    320,
    480
);

static Arduino_Canvas *picoPanel = new Arduino_Canvas(
    320, 480, picoPanelOutput, 0, 0, 0
);

static JC3248W535_Touch picoTouch;

namespace PicoUI {

enum class Page {
  HOME,
  WIFI,
  PASSWORD,
  APP,
  FILES,
  MEDIA,
  SETTINGS
};

static Mode currentMode = Mode::OWNER;
static Page currentPage = Page::HOME;

static bool displayReady = false;
static bool touchReady = false;
static bool lastPressed = false;

static uint32_t lastTap = 0;

static int appPage = 0;
static int selectedNetwork = -1;

static char password[65] = "";
static int passwordLength = 0;

// PICO color constants: avoid Arduino_GFX macro conflicts
static const uint16_t PICO_BG       = 0x1082;
static const uint16_t PICO_CARD     = 0x2128;
static const uint16_t PICO_CARD2    = 0x318C;
static const uint16_t PICO_WHITE    = 0xFFFF;
static const uint16_t PICO_MUTED    = 0xBDF7;
static const uint16_t PICO_PURPLE   = 0x9B7F;
static const uint16_t PICO_GOLD     = 0xFEA0;
static const uint16_t PICO_GREEN    = 0x47E9;
static const uint16_t PICO_RED      = 0xF986;
static const uint16_t PICO_BORDER   = 0x5AEB;

static const char* appNames[] = {
  "AI Assistant",
  "Browser",
  "Voice Studio",
  "3D Models",
  "Game Center",
  "Game Creator",
  "Block World",
  "Learning Lab",
  "My Files",
  "Media Player",
  "IoT Control",
  "Security",
  "History",
  "Private Files",
  "Downloads",
  "Settings"
};

static const char* appDetails[] = {
  "PICO AI services",
  "Internet browser",
  "Voice controls",
  "3D model viewer",
  "Game library",
  "Create your games",
  "Block game world",
  "Study and learning",
  "SD card files",
  "Video and audio",
  "Smart device control",
  "Owner protection",
  "Conversation history",
  "Private storage",
  "Downloaded files",
  "Device preferences"
};

static void present() {
  if (displayReady && picoPanel) {
    picoPanel->flush();
  }
}

static void card(
    int x, int y, int w, int h,
    uint16_t color = PICO_CARD
) {
  picoPanel->fillRoundRect(x, y, w, h, 12, color);
  picoPanel->drawRoundRect(x, y, w, h, 12, PICO_BORDER);
}

static void text(
    const char* value,
    int x, int y,
    uint8_t size = 1,
    uint16_t color = PICO_WHITE
) {
  picoPanel->setTextColor(color);
  picoPanel->setTextSize(size);
  picoPanel->setCursor(x, y);
  picoPanel->print(value);
}

static void drawTopBar() {
  card(10, 8, 300, 58);

  picoPanel->fillCircle(278, 36, 19, PICO_PURPLE);
  picoPanel->drawCircle(278, 36, 22, PICO_GOLD);
  picoPanel->fillCircle(278, 36, 8, PICO_BG);

  text("PICO", 23, 19, 2);
  text("Personal Intelligence", 23, 43, 1, PICO_MUTED);

  text(
    WiFi.status() == WL_CONNECTED ? "ONLINE" : "OFFLINE",
    208, 15, 1,
    WiFi.status() == WL_CONNECTED ? PICO_GREEN : PICO_MUTED
  );
}

static void drawBottomBar() {
  card(10, 430, 300, 42);

  text("HOME", 25, 445, 1);
  text("WI-FI", 115, 445, 1);
  text("FILES", 205, 445, 1);
  text("SET", 278, 445, 1);
}

static void drawHome() {
  currentPage = Page::HOME;

  picoPanel->fillScreen(PICO_BG);
  drawTopBar();

  text("Good day!", 18, 80, 2);
  text("Your personal smart space", 18, 104, 1, PICO_MUTED);

  card(12, 121, 296, 49, PICO_CARD2);
  picoPanel->fillCircle(37, 145, 12, PICO_GOLD);
  text("PICO Assistant", 58, 133, 2);
  text("Ready for your command", 58, 153, 1, PICO_MUTED);

  int start = appPage * 8;

  for (int i = 0; i < 8; i++) {
    int index = start + i;
    int x = (i % 2) == 0 ? 12 : 166;
    int y = 181 + (i / 2) * 57;

    card(x, y, 142, 51);

    picoPanel->fillCircle(
      x + 17, y + 17, 7,
      (index % 2) ? PICO_GOLD : PICO_PURPLE
    );

    text(appNames[index], x + 31, y + 10, 1);
    text("Open app", x + 31, y + 29, 1, PICO_MUTED);
  }

  card(110, 410, 100, 16, PICO_CARD2);
  text(
    appPage == 0 ? "PAGE 1 / 2" : "PAGE 2 / 2",
    126, 413, 1, PICO_WHITE
  );

  drawBottomBar();
  present();
}

static void drawWifi() {
  currentPage = Page::WIFI;

  picoPanel->fillScreen(PICO_BG);
  drawTopBar();

  text("Wi-Fi Networks", 17, 82, 2);
  text("Choose a network to connect", 17, 105, 1, PICO_MUTED);

  card(12, 117, 296, 38, PICO_CARD2);
  text("SCAN NETWORKS", 85, 130, 1, PICO_WHITE);

  int count = WiFiManagerPico::getNetworkCount();

  if (count == 0) {
    card(12, 164, 296, 70);
    text("No networks loaded", 25, 184, 1, PICO_MUTED);
    text("Tap SCAN NETWORKS", 25, 205, 1, PICO_GOLD);
  }

  if (count > 5) count = 5;

  for (int i = 0; i < count; i++) {
    int y = 164 + i * 49;

    card(12, y, 296, 43);

    String name = WiFiManagerPico::getNetworkSSID(i);

    text(name.c_str(), 24, y + 7, 1);
    text(
      WiFiManagerPico::isNetworkSecure(i) ? "LOCK" : "OPEN",
      24, y + 25, 1, PICO_MUTED
    );

    char signal[20];

    snprintf(
      signal, sizeof(signal), "%d dBm",
      WiFiManagerPico::getNetworkRSSI(i)
    );

    text(signal, 238, y + 14, 1, PICO_GOLD);
  }

  if (WiFi.status() == WL_CONNECTED) {
    text("Connected:", 18, 414, 1, PICO_GREEN);
    text(WiFi.SSID().c_str(), 100, 414, 1, PICO_WHITE);
  }

  drawBottomBar();
  present();
}

static void drawPassword() {
  currentPage = Page::PASSWORD;

  picoPanel->fillScreen(PICO_BG);
  drawTopBar();

  text("Wi-Fi Password", 17, 80, 2);

  String ssid = WiFiManagerPico::getNetworkSSID(selectedNetwork);
  text(ssid.c_str(), 18, 106, 1, PICO_GOLD);

  card(12, 125, 296, 43, PICO_CARD2);

  char hidden[65];

  for (int i = 0; i < passwordLength; i++) {
    hidden[i] = '*';
  }

  hidden[passwordLength] = '\0';

  text(hidden, 24, 140, 2);

  const char* rows[] = {
    "1234567890",
    "qwertyuiop",
    "asdfghjkl",
    "zxcvbnm<"
  };

  for (int r = 0; r < 4; r++) {
    int len = strlen(rows[r]);
    int keyWidth = 27;
    int total = len * keyWidth;
    int startX = (320 - total) / 2;

    for (int c = 0; c < len; c++) {
      int x = startX + c * keyWidth;
      int y = 185 + r * 43;

      card(x, y, 25, 36, PICO_CARD2);

      char key[2] = {rows[r][c], '\0'};
      text(key, x + 8, y + 11, 1);
    }
  }

  card(12, 360, 140, 36, PICO_CARD2);
  text("SPACE", 58, 373, 1);

  card(166, 360, 142, 36, PICO_GREEN);
  text("CONNECT", 204, 373, 1, PICO_BG);

  text("Tap keys to enter password", 47, 411, 1, PICO_MUTED);

  drawBottomBar();
  present();
}

static void drawApp(int index) {
  currentPage = Page::APP;

  picoPanel->fillScreen(PICO_BG);
  drawTopBar();

  text(appNames[index], 18, 86, 2);

  card(12, 117, 296, 200);

  picoPanel->fillCircle(160, 174, 29, PICO_PURPLE);
  picoPanel->drawCircle(160, 174, 34, PICO_GOLD);

  text("PICO APP", 125, 222, 1, PICO_GOLD);
  text(appDetails[index], 35, 254, 1, PICO_WHITE);

  text("Module status:", 35, 280, 1, PICO_MUTED);
  text("Integration pending", 35, 298, 1, PICO_GOLD);

  if (index == 8 || index == 14) {
    text("SD storage module", 35, 336, 1, PICO_MUTED);
  }

  if (index == 9) {
    text("MJPEG-AVI player planned", 35, 336, 1, PICO_MUTED);
  }

  card(70, 370, 180, 38, PICO_CARD2);
  text("BACK TO HOME", 112, 383, 1);

  drawBottomBar();
  present();
}

static void drawFiles() {
  currentPage = Page::FILES;

  picoPanel->fillScreen(PICO_BG);
  drawTopBar();

  text("My Files", 18, 86, 2);
  text("Storage manager", 18, 110, 1, PICO_MUTED);

  card(12, 130, 296, 65);
  text("SD CARD", 28, 148, 2);
  text("Card detection pending", 28, 174, 1, PICO_MUTED);

  card(12, 207, 296, 65);
  text("VIDEOS", 28, 225, 2);
  text("Open media player", 28, 251, 1, PICO_MUTED);

  card(12, 284, 296, 65);
  text("DOWNLOADS", 28, 302, 2);
  text("Downloaded files", 28, 328, 1, PICO_MUTED);

  text("SD pins must be verified first", 30, 390, 1, PICO_GOLD);

  drawBottomBar();
  present();
}

static void drawMedia() {
  currentPage = Page::MEDIA;

  picoPanel->fillScreen(PICO_BG);
  drawTopBar();

  text("Media Player", 18, 86, 2);

  card(12, 120, 296, 190);

  picoPanel->fillCircle(160, 205, 38, PICO_PURPLE);

  picoPanel->fillTriangle(
    150, 185, 150, 225, 181, 205, PICO_WHITE
  );

  text("SD VIDEO PLAYER", 94, 265, 1, PICO_GOLD);

  card(12, 329, 296, 53, PICO_CARD2);
  text("MJPEG-AVI support planned", 32, 348, 1);
  text("SD card setup required", 32, 367, 1, PICO_MUTED);

  drawBottomBar();
  present();
}

static void drawSettings() {
  currentPage = Page::SETTINGS;

  picoPanel->fillScreen(PICO_BG);
  drawTopBar();

  text("Settings", 18, 86, 2);

  card(12, 120, 296, 60);
  text("Owner Mode", 28, 137, 2);
  text("PICO device profile", 28, 160, 1, PICO_MUTED);

  card(12, 193, 296, 60);
  text("Display", 28, 210, 2);
  text("320 x 480", 28, 233, 1, PICO_MUTED);

  card(12, 266, 296, 60);
  text("Wi-Fi", 28, 283, 2);

  text(
    WiFi.status() == WL_CONNECTED ?
    "Connected" : "Disconnected",
    28, 306, 1, PICO_MUTED
  );

  card(12, 339, 296, 60);
  text("Touch", 28, 356, 2);

  text(
    touchReady ? "Initialized" : "Unavailable",
    28, 379, 1, PICO_MUTED
  );

  drawBottomBar();
  present();
}

static void openApp(int index) {
  if (index < 0 || index >= 16) return;

  if (index == 8 || index == 14) {
    drawFiles();
    return;
  }

  if (index == 9) {
    drawMedia();
    return;
  }

  if (index == 15) {
    drawSettings();
    return;
  }

  drawApp(index);
}

static void handlePasswordTap(int x, int y) {
  if (y >= 185 && y < 357) {
    int row = (y - 185) / 43;

    const char* rows[] = {
      "1234567890",
      "qwertyuiop",
      "asdfghjkl",
      "zxcvbnm<"
    };

    int len = strlen(rows[row]);
    int keyWidth = 27;
    int startX = (320 - len * keyWidth) / 2;

    int col = (x - startX) / keyWidth;

    if (col >= 0 && col < len) {
      char key = rows[row][col];

      if (key == '<') {
        if (passwordLength > 0) {
          password[--passwordLength] = '\0';
        }
      } else if (passwordLength < 63) {
        password[passwordLength++] = key;
        password[passwordLength] = '\0';
      }
    }

    drawPassword();
    return;
  }

  if (y >= 360 && y < 396) {
    if (x < 160) {
      if (passwordLength < 63) {
        password[passwordLength++] = ' ';
        password[passwordLength] = '\0';
      }
    } else {
      String ssid = WiFiManagerPico::getNetworkSSID(
        selectedNetwork
      );

      if (selectedNetwork >= 0 && ssid.length() > 0) {
        WiFiManagerPico::connect(
          ssid.c_str(),
          password
        );

        currentPage = Page::WIFI;
        drawWifi();
      }
    }
  }
}

static void handleTap(int x, int y) {

  if (y >= 430) {
    if (x < 95) {
      appPage = 0;
      drawHome();
    } else if (x < 185) {
      drawWifi();
    } else if (x < 265) {
      drawFiles();
    } else {
      drawSettings();
    }
    return;
  }

  if (currentPage == Page::PASSWORD) {
    handlePasswordTap(x, y);
    return;
  }

  if (currentPage == Page::HOME) {

    if (y >= 181 && y < 395) {
      int row = (y - 181) / 57;
      int col = x < 160 ? 0 : 1;
      int index = appPage * 8 + row * 2 + col;

      openApp(index);
      return;
    }

    if (y >= 395 && y < 427) {
      appPage = appPage == 0 ? 1 : 0;
      drawHome();
      return;
    }

    if (y >= 121 && y < 170) {
      drawApp(0);
    }

    return;
  }

  if (currentPage == Page::WIFI) {
    if (y >= 117 && y < 155) {
      WiFiManagerPico::scan();
      drawWifi();
      return;
    }

    int count = WiFiManagerPico::getNetworkCount();
    if (count > 5) count = 5;

    for (int i = 0; i < count; i++) {
      int itemY = 164 + i * 49;

      if (y >= itemY && y < itemY + 43) {
        selectedNetwork = i;
        passwordLength = 0;
        password[0] = '\0';

        if (WiFiManagerPico::isNetworkSecure(i)) {
          drawPassword();
        } else {
          String ssid =
            WiFiManagerPico::getNetworkSSID(i);

          WiFiManagerPico::connect(
            ssid.c_str(), ""
          );

          drawWifi();
        }

        return;
      }
    }

    return;
  }

  if (currentPage == Page::APP) {
    if (y >= 370 && y < 410) {
      drawHome();
    }
    return;
  }

  if (currentPage == Page::FILES) {
    if (y >= 207 && y < 272) {
      drawMedia();
    }
    return;
  }

  if (currentPage == Page::MEDIA) {
    return;
  }
}

void begin() {
  Serial.println("[UI] Starting PICO Owner UI...");

  pinMode(PICO_BL, OUTPUT);
  digitalWrite(PICO_BL, HIGH);

  if (psramFound()) {
    Serial.printf(
      "[UI] PSRAM: %u bytes\n",
      (unsigned int)ESP.getPsramSize()
    );
  } else {
    Serial.println("[UI] PSRAM not detected.");
  }

  displayReady = picoPanel->begin();

  if (!displayReady) {
    Serial.println("[UI] Display initialization failed.");
    return;
  }

  Serial.println("[UI] Display initialized.");

  picoPanel->fillScreen(PICO_BG);
  present();

  Serial.println("[TOUCH] Initializing...");
  touchReady = picoTouch.begin();

  Serial.println(
    touchReady
      ? "[TOUCH] Touch initialized."
      : "[TOUCH] Touch initialization failed."
  );

  drawHome();
}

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
    now - lastTap > 220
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
