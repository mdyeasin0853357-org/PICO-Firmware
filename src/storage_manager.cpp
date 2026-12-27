
#include "storage_manager.h"
#include "board_config.h"

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <string.h>

namespace PicoStorage {

static SPIClass sdSPI(HSPI);
static bool sdReady = false;
static unsigned long lastStatusLog = 0;

static constexpr size_t MAX_TEXT_SIZE = 16384;
static constexpr size_t COPY_BUFFER_SIZE = 1024;

// Only allow operations inside /PICO.
static bool validPath(const char* path) {
  if (!path || path[0] != '/') return false;

  size_t len = strlen(path);
  if (len < 5 || len >= 160) return false;

  if (strncmp(path, "/PICO", 5) != 0) return false;
  if (path[5] != '\0' && path[5] != '/') return false;

  if (strstr(path, "..") != nullptr) return false;
  if (strchr(path, '\\') != nullptr) return false;
  if (strstr(path, "//") != nullptr) return false;

  return true;
}

static bool protectedPath(const char* path) {
  if (!path) return true;

  return strcmp(path, "/PICO") == 0 ||
         strcmp(path, "/PICO/Settings") == 0;
}

static bool ensureReady() {
  return sdReady;
}

bool createFolder(const char* path) {
  if (!ensureReady() || !validPath(path)) return false;

  if (SD.exists(path)) {
    File existing = SD.open(path);
    bool isDir = existing && existing.isDirectory();
    if (existing) existing.close();
    return isDir;
  }

  bool result = SD.mkdir(path);

  if (result) {
    Serial.printf("[SD] Folder created: %s\n", path);
  } else {
    Serial.printf("[SD] Folder creation failed: %s\n", path);
  }

  return result;
}

bool isReady() {
  return sdReady;
}

bool getStorageInfo(StorageInfo &info) {
  if (!ensureReady()) {
    info = {};
    return false;
  }

  info.totalBytes = SD.totalBytes();
  info.usedBytes = SD.usedBytes();

  info.freeBytes =
    info.totalBytes >= info.usedBytes
      ? info.totalBytes - info.usedBytes
      : 0;

  info.ready = true;
  return true;
}

int getEntryCount(const char* path) {
  if (!ensureReady() || !validPath(path)) return -1;

  File dir = SD.open(path);

  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return -1;
  }

  int count = 0;
  File entry = dir.openNextFile();

  while (entry) {
    count++;
    entry.close();
    entry = dir.openNextFile();
  }

  dir.close();
  return count;
}

bool getEntry(
  const char* path,
  uint16_t index,
  FileInfo &info
) {
  if (!ensureReady() || !validPath(path)) return false;

  File dir = SD.open(path);

  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return false;
  }

  uint16_t current = 0;
  File entry = dir.openNextFile();

  while (entry) {
    if (current == index) {
      const char* name = entry.name();

      memset(&info, 0, sizeof(info));

      if (name) {
        snprintf(info.name, sizeof(info.name), "%s", name);
      }

      snprintf(
        info.path,
        sizeof(info.path),
        "%s",
        info.name[0] == '/' ? info.name : ""
      );

      if (info.path[0] == '\0') {
        if (strcmp(path, "/") == 0) {
          snprintf(info.path, sizeof(info.path), "/%s", info.name);
        } else {
          snprintf(
            info.path,
            sizeof(info.path),
            "%s/%s",
            path,
            info.name
          );
        }
      }

      info.isDirectory = entry.isDirectory();
      info.size = entry.size();

      entry.close();
      dir.close();
      return true;
    }

    current++;
    entry.close();
    entry = dir.openNextFile();
  }

  dir.close();
  return false;
}

bool fileExists(const char* path) {
  if (!ensureReady() || !validPath(path)) return false;
  return SD.exists(path);
}


bool readTextFile(
  const char* path,
  String &content
) {
  content = "";

  if (!ensureReady() || !validPath(path)) {
    return false;
  }

  File file = SD.open(path, FILE_READ);

  if (!file || file.isDirectory()) {
    if (file) file.close();
    return false;
  }

  size_t fileSize = file.size();

  if (fileSize > MAX_TEXT_SIZE) {
    file.close();
    Serial.println("[SD] Text file exceeds read limit.");
    return false;
  }

  if (!content.reserve(fileSize + 1)) {
    file.close();
    Serial.println("[SD] Not enough memory to read file.");
    return false;
  }

  char buffer[256];
  bool success = true;

  while (file.available()) {
    size_t bytesRead = file.read(
      reinterpret_cast<uint8_t*>(buffer),
      sizeof(buffer)
    );

    if (bytesRead == 0) {
      success = false;
      break;
    }

    size_t previousLength = content.length();
    content.concat(buffer, bytesRead);

    if (content.length() != previousLength + bytesRead) {
      success = false;
      break;
    }
  }

  file.close();

  if (!success || content.length() != fileSize) {
    content = "";
    Serial.println("[SD] File read verification failed.");
    return false;
  }

  return true;
}

bool writeTextFile(
  const char* path,
  const char* content
) {
  if (!ensureReady() || !validPath(path) ||
      !content || protectedPath(path)) {
    return false;
  }

  char tempPath[180];

  snprintf(
    tempPath,
    sizeof(tempPath),
    "%s.tmp",
    path
  );

  if (SD.exists(tempPath)) {
    SD.remove(tempPath);
  }

  File file = SD.open(tempPath, FILE_WRITE);

  if (!file) return false;

  size_t length = strlen(content);
  size_t written = file.write(
    reinterpret_cast<const uint8_t*>(content),
    length
  );

  file.flush();
  file.close();

  if (written != length) {
    SD.remove(tempPath);
    return false;
  }

  if (SD.exists(path)) {
    if (!SD.remove(path)) {
      SD.remove(tempPath);
      return false;
    }
  }

  if (!SD.rename(tempPath, path)) {
    SD.remove(tempPath);
    return false;
  }

  return true;
}

bool copyFile(
  const char* source,
  const char* destination
) {
  if (!ensureReady() ||
      !validPath(source) ||
      !validPath(destination) ||
      protectedPath(source) ||
      protectedPath(destination) ||
      strcmp(source, destination) == 0 ||
      SD.exists(destination)) {
    return false;
  }

  File input = SD.open(source, FILE_READ);

  if (!input || input.isDirectory()) {
    if (input) input.close();
    return false;
  }

  File output = SD.open(destination, FILE_WRITE);

  if (!output) {
    input.close();
    return false;
  }

  uint8_t buffer[COPY_BUFFER_SIZE];
  bool success = true;

  while (input.available()) {
    size_t bytesRead = input.read(buffer, sizeof(buffer));

    if (bytesRead == 0) break;

    if (output.write(buffer, bytesRead) != bytesRead) {
      success = false;
      break;
    }
  }

  output.flush();
  output.close();
  input.close();

  if (!success) {
    SD.remove(destination);
  }

  return success;
}

bool moveFile(
  const char* source,
  const char* destination
) {
  return renameFile(source, destination);
}

bool renameFile(
  const char* oldPath,
  const char* newPath
) {
  if (!ensureReady() ||
      !validPath(oldPath) ||
      !validPath(newPath) ||
      protectedPath(oldPath) ||
      protectedPath(newPath) ||
      SD.exists(newPath)) {
    return false;
  }

  File file = SD.open(oldPath);

  if (!file || file.isDirectory()) {
    if (file) file.close();
    return false;
  }

  file.close();

  return SD.rename(oldPath, newPath);
}

bool deleteFile(const char* path) {
  if (!ensureReady() ||
      !validPath(path) ||
      protectedPath(path)) {
    return false;
  }

  File file = SD.open(path);

  if (!file || file.isDirectory()) {
    if (file) file.close();
    return false;
  }

  file.close();
  return SD.remove(path);
}

bool deleteEmptyFolder(const char* path) {
  if (!ensureReady() ||
      !validPath(path) ||
      protectedPath(path)) {
    return false;
  }

  File dir = SD.open(path);

  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return false;
  }

  File child = dir.openNextFile();

  if (child) {
    child.close();
    dir.close();
    return false;
  }

  dir.close();
  return SD.rmdir(path);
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

  if (SD.cardType() == CARD_NONE) {
    Serial.println("[SD] No card detected.");
    SD.end();
    return;
  }

  sdReady = true;

  Serial.println("[SD] Card mounted.");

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

  Serial.printf(
    "[SD] Card size: %llu MB\n",
    SD.cardSize() / (1024ULL * 1024ULL)
  );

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
