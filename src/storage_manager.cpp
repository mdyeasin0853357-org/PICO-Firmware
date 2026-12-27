
#include "storage_manager.h"
#include "board_config.h"

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>

namespace PicoStorage {

  static SPIClass sdSPI(HSPI);
  static bool sdReady = false;
  static unsigned long lastStatusLog = 0;

  static bool createFolder(const char* path) {
    if (SD.exists(path)) {
      return true;
    }

    if (SD.mkdir(path)) {
      Serial.printf("[SD] Folder created: %s\n", path);
      return true;
    }

    Serial.printf("[SD] Folder failed: %s\n", path);
    return false;
  }

  static bool testReadWrite() {
    char testPath[48];

    snprintf(
      testPath,
      sizeof(testPath),
      "/PICO/.test_%lu.tmp",
      millis()
    );

    const char* testText = "PICO SD storage test";

    File writeFile = SD.open(testPath, FILE_WRITE);

    if (!writeFile) {
      Serial.println("[SD] Write test failed.");
      return false;
    }

    writeFile.println(testText);
    writeFile.flush();
    writeFile.close();

    File readFile = SD.open(testPath, FILE_READ);

    if (!readFile) {
      Serial.println("[SD] Read test failed.");
      SD.remove(testPath);
      return false;
    }

    String result = readFile.readStringUntil('\n');
    readFile.close();

    bool passed = (result == testText);

    if (SD.exists(testPath)) {
      SD.remove(testPath);
    }

    if (passed) {
      Serial.println("[SD] Read/write test passed.");
    } else {
      Serial.println("[SD] Read/write verification failed.");
    }

    return passed;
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
      "[SD] Card size: %llu MB\n",
      SD.cardSize() / (1024ULL * 1024ULL)
    );

    Serial.printf(
      "[SD] Total: %llu MB\n",
      SD.totalBytes() / (1024ULL * 1024ULL)
    );

    Serial.printf(
      "[SD] Used: %llu MB\n",
      SD.usedBytes() / (1024ULL * 1024ULL)
    );

    const char* folders[] = {
      "/PICO",
      "/PICO/Settings",
      "/PICO/Apps",
      "/PICO/Games",
      "/PICO/Models",
      "/PICO/Study",
      "/PICO/Media",
      "/PICO/Media/Photos",
      "/PICO/Media/Videos",
      "/PICO/Music",
      "/PICO/Files",
      "/PICO/Downloads",
      "/PICO/Notes",
      "/PICO/History",
      "/PICO/Backups"
    };

    for (const char* folder : folders) {
      createFolder(folder);
    }

    bool testPassed = testReadWrite();

    if (!testPassed) {
      Serial.println("[SD] Warning: Storage test did not pass.");
    }

    Serial.println("[SD] Initialization complete.");
  }

  void update() {
    if (!sdReady) return;

    if (millis() - lastStatusLog >= 30000) {
      lastStatusLog = millis();

      uint64_t total = SD.totalBytes();
      uint64_t used = SD.usedBytes();

      Serial.printf(
        "[SD] Free: %llu MB\n",
        (total >= used ? total - used : 0) /
        (1024ULL * 1024ULL)
      );
    }
  }

}
