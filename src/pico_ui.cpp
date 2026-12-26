
#include "pico_ui.h"
#include "JC3248W535_Touch.h"

#include <Arduino.h>
#include <Arduino_GFX_Library.h>

#define GFX_BL 1

#define BLACK       0x0000
#define WHITE       0xFFFF
#define DARK_BG     0x1082
#define PANEL_BG    0x2104
#define ACCENT      0x07FF
#define SOFT_TEXT   0xBDF7
#define GREEN       0x07E0
#define ORANGE      0xFD20

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    45, 47, 21, 48, 40, 39
);

Arduino_GFX *panel = new Arduino_AXS15231B(
    bus,
    GFX_NOT_DEFINED,
    0,
    false,
    320,
    480
);

Arduino_Canvas *gfx = new Arduino_Canvas(
    320, 480, panel, 0, 0, 0
);

namespace {
    PicoUI::Mode currentMode = PicoUI::Mode::OWNER;

    JC3248W535_Touch touch;

    bool touchReady = false;
    bool previousTouch = false;

    String currentApp = "HOME";

    void drawText(
        const char *text,
        int x,
        int y,
        uint16_t color,
        uint8_t size = 1
    ) {
        gfx->setTextColor(color);
        gfx->setTextSize(size);
        gfx->setCursor(x, y);
        gfx->print(text);
    }

    void drawCard(
        int x,
        int y,
        int w,
        int h,
        const char *title,
        const char *subtitle
    ) {
        gfx->fillRoundRect(
            x, y, w, h, 12, PANEL_BG
        );

        gfx->drawRoundRect(
            x, y, w, h, 12, 0x4208
        );

        gfx->fillCircle(x + 25, y + 27, 10, ACCENT);

        drawText(title, x + 15, y + 53, WHITE, 2);
        drawText(subtitle, x + 15, y + 78, SOFT_TEXT, 1);
    }

    void drawCore() {
        gfx->fillCircle(267, 42, 25, 0x3186);
        gfx->drawCircle(267, 42, 25, ACCENT);
        gfx->drawCircle(267, 42, 18, WHITE);
        gfx->fillCircle(267, 42, 9, ACCENT);

        drawText("PICO", 232, 75, SOFT_TEXT, 1);
    }

    void drawBottomBar() {
        gfx->fillRoundRect(
            10, 420, 300, 48, 14, PANEL_BG
        );

        gfx->drawRoundRect(
            10, 420, 300, 48, 14, 0x4208
        );

        drawText("Settings", 20, 438, WHITE, 1);
        drawText("WiFi", 125, 438, WHITE, 1);
        drawText("Power", 230, 438, WHITE, 1);
    }

    void drawHome() {
        gfx->fillScreen(DARK_BG);

        drawText("YEASIN AI POCKET", 15, 18, SOFT_TEXT, 1);

        drawCore();

        gfx->fillRoundRect(
            12, 105, 296, 48, 12, PANEL_BG
        );

        if (currentMode == PicoUI::Mode::OWNER) {
            drawText("Welcome, Owner!", 25, 122, WHITE, 2);

            drawCard(12, 170, 142, 105,
                     "AI Assistant", "Talk with PICO");

            drawCard(166, 170, 142, 105,
                     "Browser", "Internet search");

            drawCard(12, 290, 142, 105,
                     "3D Models", "Model library");

            drawCard(166, 290, 142, 105,
                     "Games", "Play games");
        } else {
            drawText("Welcome!", 25, 122, WHITE, 2);

            drawCard(12, 180, 142, 105,
                     "YouTube", "Video");

            drawCard(166, 180, 142, 105,
                     "Google", "Search");

            drawCard(12, 300, 142, 105,
                     "My Files", "File manager");
        }

        drawBottomBar();

        gfx->flush();
    }

    void drawApp(const char *name) {
        gfx->fillScreen(DARK_BG);

        drawText("PICO", 15, 20, ACCENT, 2);
        drawText(name, 15, 85, WHITE, 3);

        gfx->fillRoundRect(
            15, 145, 290, 190, 15, PANEL_BG
        );

        drawText("App module is ready", 35, 190, WHITE, 2);
        drawText("Feature implementation", 35, 225, SOFT_TEXT, 1);
        drawText("will be added next.", 35, 245, SOFT_TEXT, 1);

        gfx->fillRoundRect(
            15, 370, 290, 48, 12, PANEL_BG
        );

        drawText("< BACK TO HOME", 75, 388, WHITE, 2);

        gfx->flush();
    }

    void openApp(const char *name) {
        currentApp = name;

        Serial.print("[APP] Opening: ");
        Serial.println(name);

        drawApp(name);
    }

    void handleTouch(uint16_t x, uint16_t y) {
        Serial.printf(
            "[UI] Touch X:%u Y:%u\n", x, y
        );

        if (currentApp != "HOME") {
            if (y >= 350) {
                currentApp = "HOME";
                drawHome();
            }
            return;
        }

        if (y >= 420) {
            if (x < 110) {
                openApp("Settings");
            } else if (x < 215) {
                openApp("WiFi");
            } else {
                openApp("Power");
            }
            return;
        }

        if (currentMode == PicoUI::Mode::OWNER) {
            if (y >= 165 && y <= 280) {
                if (x < 160) openApp("AI Assistant");
                else openApp("Browser");
            } else if (y >= 285 && y <= 405) {
                if (x < 160) openApp("3D Models");
                else openApp("Games");
            }
        } else {
            if (y >= 175 && y <= 290) {
                if (x < 160) openApp("YouTube");
                else openApp("Google");
            } else if (y >= 295 && y <= 410) {
                if (x < 160) openApp("My Files");
            }
        }
    }
}

namespace PicoUI {

    void begin() {
        Serial.println("[UI] Initializing display...");

        pinMode(GFX_BL, OUTPUT);
        digitalWrite(GFX_BL, HIGH);

        if (!gfx->begin()) {
            Serial.println("[UI] Display initialization FAILED");
            return;
        }

        gfx->fillScreen(BLACK);
        gfx->flush();

        Serial.println("[UI] Display initialized successfully.");

        Serial.println("[TOUCH] Initializing...");

        touchReady = touch.begin();

        if (touchReady) {
            touch.setRotation(0, 320, 480);
            Serial.println("[TOUCH] Initialized successfully.");
        } else {
            Serial.println("[TOUCH] Initialization FAILED");
        }

        drawHome();

        Serial.println("[UI] PICO Home UI ready.");
    }

    void update() {
        if (!touchReady) return;

        TouchPoint point;

        bool touched = touch.read(point);

        if (touched && !previousTouch) {
            handleTouch(point.x, point.y);
        }

        previousTouch = touched;
    }

    void setMode(Mode mode) {
        currentMode = mode;
        currentApp = "HOME";
        drawHome();
    }

    Mode getMode() {
        return currentMode;
    }
}
