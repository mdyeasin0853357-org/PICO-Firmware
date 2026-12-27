
#include "storage_manager.h"
#include "board_config.h"

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>

namespace PicoStorage {

  static SPIClass sdSPI(HSPI);
  static bool sdReady = false;
  static unsigned long lastStatusLog = 0;

  static void createFolder(const char* path) {
    if (!SD.exists(path)) {
      if (SD.mkdir(path)) {
        Serial.printf("[SD] Folder created: %s\n", path);
      } else {
        Serial.printf("[SD] Folder failed: %s\n", path);
      }
    }
  }

  void begin() {
    Serial.println("[SD] Initializing microSD...");

    sdReady = false;

    sdSPI.begin(
      PicoBoard::PIN_SD_SCK,
      PicoBoard::PIN_SD_MISO,
      PicoBoard::PIN_SD_MOSI,
      PicoBoard::PIN_SD_CS
    );

    if (!SD.begin(
      PicoBoard::PIN_SD_CS,
      sdSPI,
      4000000
    )) {
      Serial.println("[SD] Mount failed.");
      return;
    }

    uint8_t cardType = SD.cardType();

    if (cardType == CARD_NONE) {
      Serial.println("[SD] No card detected.");
      SD.end();
      return;
    }

    sdReady = true;

    Serial.println("[SD] Card mounted successfully.");

    Serial.printf(
      "[SD] Total: %llu MB\n",
      SD.totalBytes() / (1024ULL * 1024ULL)
    );

    Serial.printf(
      "[SD] Used: %llu MB\n",
      SD.usedBytes() / (1024ULL * 1024ULL)
    );

    // Create PICO folders without deleting existing files.
    createFolder("/PICO");
    createFolder("/PICO/Settings");
    createFolder("/PICO/Apps");
    createFolder("/PICO/Games");
    createFolder("/PICO/Models");
    createFolder("/PICO/Study");
    createFolder("/PICO/Media");
    createFolder("/PICO/Media/Photos");
    createFolder("/PICO/Media/Videos");
    createFolder("/PICO/Music");
    createFolder("/PICO/Files");
    createFolder("/PICO/Downloads");
    createFolder("/PICO/Notes");
    createFolder("/PICO/History");
    createFolder("/PICO/Backups");

    // Read/write test using a temporary file.
    File testFile = SD.open(
      "/PICO/.storage_test.tmp",
      FILE_WRITE
    );

    if (testFile) {
      testFile.println("PICO SD storage test");
      testFile.close();

      if (SD.remove("/PICO/.storage_test.tmp")) {
        Serial.println("[SD] Read/write test passed.");
      } else {
        Serial.println("[SD] Test file cleanup failed.");
      }
    } else {
      Serial.println("[SD] Write test failed.");
    }

    Serial.println("[SD] Initialization complete.");
  }

  void update() {
    if (!sdReady) return;

    if (millis() - lastStatusLog >= 30000) {
      lastStatusLog = millis();

      Serial.printf(
        "[SD] Free: %llu MB\n",
        (SD.totalBytes() - SD.usedBytes()) /
        (1024ULL * 1024ULL)
      );
    }
  }

}
