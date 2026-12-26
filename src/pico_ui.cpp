#include "pico_ui.h"
#include "JC3248W535_Touch.h"
#include "wifi_manager.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <WiFi.h>

#define GFX_BL 1

static Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    45, 47, 21, 48, 40, 39
);

static Arduino_GFX *panel = new Arduino_AXS15231B(
    bus, GFX_NOT_DEFINED, 0, false, 320, 480
);

static Arduino_Canvas *gfx = new Arduino_Canvas(
    320, 480, panel, 0, 0, 0
);

namespace {
  constexpr uint16_t C_BG      = 0x10A2;
  constexpr uint16_t C_PANEL   = 0x2104;
  constexpr uint16_t C_PANEL2  = 0x3186;
  constexpr uint16_t C_WHITE   = 0xFFFF;
  constexpr uint16_t C_MUTED   = 0xBDF7;
  constexpr uint16_t C_ACCENT  = 0x5DDF;
  constexpr uint16_t C_GREEN   = 0x07E0;
  constexpr uint16_t C_RED     = 0xF800;

  enum class Screen : uint8_t {
    HOME, WIFI, WIFI_PASSWORD, APP
  };

  PicoUI::Mode currentMode = PicoUI::Mode::OWNER;
  Screen screen = Screen::HOME;
  JC3248W535_Touch touch;

  bool touchReady = false;
  bool previousTouch = false;
  uint32_t lastTouchMs = 0;
  uint32_t lastWifiPollMs = 0;

  String selectedSSID;
  String passwordText;
  String appTitle = "App";
  String wifiMessage = "Tap SCAN to find networks";
  String networks[12];
  int networkCount = 0;
  int selectedNetwork = -1;
  int scrollOffset = 0;

  void text(const String &s, int x, int y, uint16_t color,
            uint8_t size = 1) {
    gfx->setTextColor(color);
    gfx->setTextSize(size);
    gfx->setCursor(x, y);
    gfx->print(s);
  }

  void button(int x, int y, int w, int h, const String &label,
              uint16_t fill = C_PANEL2) {
    gfx->fillRoundRect(x, y, w, h, 10, fill);
    gfx->drawRoundRect(x, y, w, h, 10, C_MUTED);
    int approx = (int)label.length() * 6;
    text(label, x + (w - approx) / 2, y + (h - 8) / 2, C_WHITE);
  }

  void header(const String &title) {
    gfx->fillScreen(C_BG);
    gfx->fillRect(0, 0, 320, 62, C_PANEL);
    text("PICO", 16, 13, C_ACCENT, 2);
    text(title, 16, 42, C_WHITE, 1);
    gfx->fillCircle(278, 29, 17, C_PANEL2);
    gfx->drawCircle(278, 29, 17, C_ACCENT);
    gfx->fillCircle(278, 29, 6, C_ACCENT);
  }

  void footer() {
    gfx->fillRoundRect(10, 426, 300, 43, 10, C_PANEL);
    button(18, 432, 82, 31, "HOME");
    button(118, 432, 82, 31, "WIFI");
    button(218, 432, 82, 31, "BACK");
  }

  void drawHome() {
    screen = Screen::HOME;
    header(currentMode == PicoUI::Mode::OWNER ? "OWNER MODE" : "PUBLIC MODE");

    text("Hello!", 18, 83, C_WHITE, 2);
    text("Personal Intelligence & Creative Operator", 18, 111,
         C_MUTED, 1);

    if (currentMode == PicoUI::Mode::OWNER) {
      button(14, 150, 140, 76, "AI ASSISTANT");
      button(166, 150, 140, 76, "BROWSER");
      button(14, 239, 140, 76, "VIDEO PLAYER");
      button(166, 239, 140, 76, "AUDIO PLAYER");
      button(14, 328, 140, 76, "GAMES");
      button(166, 328, 140, 76, "3D MODELS");
      button(14, 410, 140, 0, ""); // no-op: keeps layout bounds explicit
      text("MY FILES", 183, 413, C_MUTED);
    } else {
      button(14, 165, 140, 82, "YOUTUBE");
      button(166, 165, 140, 82, "GOOGLE");
      button(14, 263, 140, 82, "MY FILES");
    }
    footer();
    gfx->flush();
  }

  void drawWifi() {
    screen = Screen::WIFI;
    header("WI-FI MANAGER");

    text(WiFiManagerPico::isConnected() ? "CONNECTED" : "NOT CONNECTED",
         16, 78, WiFiManagerPico::isConnected() ? C_GREEN : C_MUTED, 2);

    if (WiFiManagerPico::isConnected()) {
      text("Network: " + WiFiManagerPico::getSSID(), 16, 109, C_WHITE);
      text("IP: " + WiFiManagerPico::getIP(), 16, 129, C_MUTED);
    } else {
      text(wifiMessage, 16, 109, C_MUTED);
    }

    button(16, 145, 88, 34, "SCAN");
    button(116, 145, 88, 34, "DISCONNECT");
    button(216, 145, 88, 34, "HOTSPOT");

    text("AVAILABLE NETWORKS", 16, 198, C_ACCENT);
    for (int i = 0; i < networkCount && i < 7; ++i) {
      int y = 218 + i * 27;
      int idx = i + scrollOffset;
      if (idx >= networkCount) break;
      gfx->fillRoundRect(14, y, 292, 24, 5, C_PANEL);
      String label = String(idx + 1) + ". " + networks[idx];
      text(label, 22, y + 7, C_WHITE);
    }
    footer();
    gfx->flush();
  }

  void drawPassword() {
    screen = Screen::WIFI_PASSWORD;
    header("WI-FI PASSWORD");
    text("Network: " + selectedSSID, 14, 83, C_WHITE);
    gfx->fillRoundRect(14, 111, 292, 38, 8, C_PANEL);
    String shown = passwordText;
    if (shown.length() > 29) shown = shown.substring(shown.length() - 29);
    text(shown, 23, 126, C_WHITE);

    const char *rows[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
    int rowY[] = {165, 209, 253, 297};
    for (int r = 0; r < 4; ++r) {
      int n = strlen(rows[r]);
      int keyW = (292 - (n - 1) * 3) / n;
      for (int k = 0; k < n; ++k) {
        int x = 14 + k * (keyW + 3);
        gfx->fillRoundRect(x, rowY[r], keyW, 36, 5, C_PANEL2);
        text(String(rows[r][k]), x + keyW / 2 - 3, rowY[r] + 13, C_WHITE);
      }
    }
    button(14, 350, 88, 34, "SPACE");
    button(116, 350, 88, 34, "DELETE");
    button(218, 350, 88, 34, "CONNECT", C_GREEN);
    button(14, 390, 140, 30, "CANCEL");
    button(166, 390, 140, 30, "CLEAR");
    footer();
    gfx->flush();
  }

  void drawApp() {
    screen = Screen::APP;
    header(appTitle);
    gfx->fillRoundRect(14, 100, 292, 250, 14, C_PANEL);
    text(appTitle, 28, 125, C_WHITE, 2);
    text("This app screen is a UI shell.", 28, 176, C_MUTED);
    text("Its playback / browser / game", 28, 200, C_MUTED);
    text("engine is not implemented yet.", 28, 220, C_MUTED);
    text("No fake playback is shown.", 28, 260, C_ACCENT);
    button(14, 370, 292, 42, "BACK TO HOME");
    footer();
    gfx->flush();
  }

  void scanNetworks() {
    wifiMessage = "Scanning...";
    drawWifi();
    WiFi.scanDelete();
    int found = WiFi.scanNetworks(false, true);
    networkCount = 0;
    if (found < 0) {
      wifiMessage = "Scan failed. Try again.";
    } else {
      for (int i = 0; i < found && networkCount < 12; ++i) {
        String s = WiFi.SSID(i);
        if (s.length() == 0) s = "<hidden network>";
        networks[networkCount++] = s;
      }
      wifiMessage = String(found) + " network(s) found";
    }
    WiFi.scanDelete();
    drawWifi();
  }

  void connectSelected() {
    if (selectedSSID.length() == 0) return;
    wifiMessage = "Connecting...";
    drawWifi();
    bool started = WiFiManagerPico::connect(
      selectedSSID.c_str(), passwordText.c_str()
    );
    if (started) wifiMessage = "Connection started; checking...";
    else wifiMessage = "Could not start connection";
    screen = Screen::WIFI;
    drawWifi();
  }

  void openApp(const String &name) {
    appTitle = name;
    drawApp();
  }

  void handleWifiTouch(uint16_t x, uint16_t y) {
    if (y >= 426) {
      if (x < 108) drawHome();
      else if (x < 210) scanNetworks();
      else drawHome();
      return;
    }
    if (y >= 145 && y <= 180) {
      if (x < 108) scanNetworks();
      else if (x < 210) {
        WiFiManagerPico::disconnect();
        wifiMessage = "Disconnected";
        drawWifi();
      } else {
        bool ok = WiFiManagerPico::startHotspot(
          "PICO-Hotspot", "PICO12345"
        );
        wifiMessage = ok ? "Hotspot: PICO-Hotspot / PICO12345"
                         : "Hotspot could not start";
        drawWifi();
      }
      return;
    }
    if (y >= 218 && y < 407) {
      int idx = (y - 218) / 27 + scrollOffset;
      if (idx >= 0 && idx < networkCount) {
        selectedNetwork = idx;
        selectedSSID = networks[idx];
        passwordText = "";
        drawPassword();
      }
    }
  }

  void handlePasswordTouch(uint16_t x, uint16_t y) {
    if (y >= 426) {
      if (x < 108) drawHome();
      else if (x < 210) drawWifi();
      else drawWifi();
      return;
    }
    if (y >= 165 && y < 341) {
      const char *rows[] = {"1234567890", "qwertyuiop", "asdfghjkl", "zxcvbnm"};
      int row = (y - 165) / 44;
      if (row < 0 || row > 3) return;
      int n = strlen(rows[row]);
      int keyW = (292 - (n - 1) * 3) / n;
      int col = (x - 14) / (keyW + 3);
      if (x >= 14 && col >= 0 && col < n &&
          x < 14 + n * (keyW + 3)) {
        passwordText += rows[row][col];
        drawPassword();
      }
      return;
    }
    if (y >= 350 && y < 384) {
      if (x < 108) passwordText += " ";
      else if (x < 210) {
        if (passwordText.length()) passwordText.remove(passwordText.length() - 1);
      } else {
        connectSelected();
        return;
      }
      drawPassword();
      return;
    }
    if (y >= 390 && y < 421) {
      if (x < 160) drawWifi();
      else passwordText = "";
      drawPassword();
    }
  }

  void handleTouch(uint16_t x, uint16_t y) {
    if (screen == Screen::WIFI) {
      handleWifiTouch(x, y);
      return;
    }
    if (screen == Screen::WIFI_PASSWORD) {
      handlePasswordTouch(x, y);
      return;
    }
    if (screen == Screen::APP) {
      if (y >= 360 || (y >= 426)) drawHome();
      return;
    }

    if (y >= 426) {
      if (x < 108) drawHome();
      else if (x < 210) drawWifi();
      else drawHome();
      return;
    }

    if (currentMode == PicoUI::Mode::OWNER) {
      if (y >= 150 && y < 226) {
        if (x < 160) openApp("AI Assistant");
        else openApp("Browser");
      } else if (y >= 239 && y < 315) {
        if (x < 160) openApp("Video Player");
        else openApp("Audio Player");
      } else if (y >= 328 && y < 404) {
        if (x < 160) openApp("Games");
        else openApp("3D Models");
      } else if (y >= 405 && x >= 160) {
        openApp("My Files");
      }
    } else {
      if (y >= 165 && y < 247) {
        if (x < 160) openApp("YouTube");
        else openApp("Google");
      } else if (y >= 263 && y < 345 && x < 160) {
        openApp("My Files");
      }
    }
  }
}

namespace PicoUI {
  void begin() {
    Serial.println("[UI] Starting PICO UI...");
    pinMode(GFX_BL, OUTPUT);
    digitalWrite(GFX_BL, HIGH);

    if (!gfx->begin()) {
      Serial.println("[UI] Display initialization failed");
      return;
    }

    gfx->fillScreen(C_BG);
    gfx->flush();

    touchReady = touch.begin();
    if (touchReady) {
      touch.setRotation(0, 320, 480);
      Serial.println("[TOUCH] I2C initialized");
    } else {
      Serial.println("[TOUCH] Initialization failed");
    }

    drawHome();
    Serial.println("[UI] Home screen ready");
  }

  void update() {
    if (!touchReady) return;

    TouchPoint p;
    bool down = touch.read(p);
    uint32_t now = millis();

    // One action per press; debounce noisy touch edges.
    if (down && !previousTouch && now - lastTouchMs > 220) {
      lastTouchMs = now;
      handleTouch(p.x, p.y);
    }
    previousTouch = down;

    if (screen == Screen::WIFI && now - lastWifiPollMs > 1500) {
      lastWifiPollMs = now;
      if (WiFiManagerPico::isConnected()) {
        // Refresh only status when a connection state is available.
        // Full screen redraw is deliberately avoided to prevent flicker.
      }
    }
  }

  void setMode(Mode mode) {
    currentMode = mode;
    drawHome();
  }

  Mode getMode() {
    return currentMode;
  }
}
