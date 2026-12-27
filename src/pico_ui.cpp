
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
static constexpr size_t MAX_PATH_SIZE = 160;

// --------------------------------------------------
// Path validation
// --------------------------------------------------

static bool validPath(const char* path) {
  if (!path || path[0] != '/') return false;

  size_t len = strlen(path);

  if (len < 5 || len >= MAX_PATH_SIZE) return false;
  if (strncmp(path, "/PICO", 5) != 0) return false;
  if (path[5] != '\0' && path[5] != '/') return false;

  if (strstr(path, "..") != nullptr) return false;
  if (strchr(path, '\\') != nullptr) return false;
  if (strstr(path, "//") != nullptr) return false;

  return true;
}

static bool protectedPath(const char* path) {
  if (!path) return true;

  if (strcmp(path, "/PICO") == 0) return true;
  if (strcmp(path, "/PICO/Settings") == 0) return true;

  return strncmp(path, "/PICO/Settings/", 15) == 0;
}

static bool ensureReady() {
  return sdReady;
}

static bool isDirectoryPath(const char* path) {
  File file = SD.open(path);

  if (!file) return false;

  bool result = file.isDirectory();
  file.close();

  return result;
}

static bool makeSiblingPath(
  const char* path,
  const char* suffix,
  char* output,
  size_t outputSize
) {
  if (!path || !suffix || !output) return false;

  int length = snprintf(
    output,
    outputSize,
    "%s%s",
    path,
    suffix
  );

  return length > 0 &&
         length < outputSize &&
         validPath(output);
}

static bool parentExists(const char* path) {
  if (!path) return false;

  char parent[MAX_PATH_SIZE];

  snprintf(parent, sizeof(parent), "%s", path);

  char* slash = strrchr(parent, '/');

  if (!slash || slash == parent) return false;

  *slash = '\0';

  if (!validPath(parent)) return false;

  return isDirectoryPath(parent);
}

// --------------------------------------------------
// Storage information
// --------------------------------------------------

bool isReady() {
  return sdReady;
}

bool getStorageInfo(StorageInfo &info) {
  memset(&info, 0, sizeof(info));

  if (!ensureReady()) return false;

  info.totalBytes = SD.totalBytes();
  info.usedBytes = SD.usedBytes();

  info.freeBytes =
    info.totalBytes >= info.usedBytes
      ? info.totalBytes - info.usedBytes
      : 0;

  info.ready = true;

  return true;
}

// --------------------------------------------------
// Folder operations
// --------------------------------------------------

bool createFolder(const char* path) {
  if (!ensureReady() || !validPath(path)) {
    return false;
  }

  if (SD.exists(path)) {
    return isDirectoryPath(path);
  }

  if (!parentExists(path)) {
    Serial.printf("[SD] Parent folder missing: %s\n", path);
    return false;
  }

  bool result = SD.mkdir(path);

  Serial.printf(
    "[SD] Create folder %s: %s\n",
    path,
    result ? "OK" : "FAILED"
  );

  return result;
}

int getEntryCount(const char* path) {
  if (!ensureReady() || !validPath(path)) return -1;

  File dir = SD.open(path);

  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return -1;
  }

  int count = 0;

  while (true) {
    File entry = dir.openNextFile();

    if (!entry) break;

    count++;
    entry.close();
  }

  dir.close();

  return count;
}

bool getEntry(
  const char* path,
  uint16_t index,
  FileInfo &info
) {
  memset(&info, 0, sizeof(info));

  if (!ensureReady() || !validPath(path)) {
    return false;
  }

  File dir = SD.open(path);

  if (!dir || !dir.isDirectory()) {
    if (dir) dir.close();
    return false;
  }

  uint16_t current = 0;

  while (true) {
    File entry = dir.openNextFile();

    if (!entry) break;

    if (current == index) {
      const char* rawName = entry.name();

      if (!rawName || !rawName[0]) {
        entry.close();
        dir.close();
        return false;
      }

      const char* baseName = strrchr(rawName, '/');
      baseName = baseName ? baseName + 1 : rawName;

      int nameLength = snprintf(
        info.name,
        sizeof(info.name),
        "%s",
        baseName
      );

      int pathLength = snprintf(
        info.path,
        sizeof(info.path),
        "%s/%s",
        path,
        baseName
      );

      bool valid =
        nameLength > 0 &&
        nameLength < sizeof(info.name) &&
        pathLength > 0 &&
        pathLength < sizeof(info.path) &&
        validPath(info.path);

      if (valid) {
        info.isDirectory = entry.isDirectory();
        info.size = entry.size();
      }

      entry.close();
      dir.close();

      if (!valid) {
        memset(&info, 0, sizeof(info));
      }

      return valid;
    }

    current++;
    entry.close();
  }

  dir.close();
  return false;
}

// --------------------------------------------------
// File information
// --------------------------------------------------

bool fileExists(const char* path) {
  if (!ensureReady() || !validPath(path)) {
    return false;
  }

  return SD.exists(path);
}

// --------------------------------------------------
// Read text file
// --------------------------------------------------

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

  size_t expected = file.size();

  if (expected > MAX_TEXT_SIZE) {
    file.close();
    return false;
  }

  if (!content.reserve(expected + 1)) {
    file.close();
    return false;
  }

  char buffer[256];
  bool success = true;

  while (file.available()) {
    size_t amount = file.read(
      reinterpret_cast<uint8_t*>(buffer),
      sizeof(buffer)
    );

    if (amount == 0) {
      success = false;
      break;
    }

    size_t previous = content.length();

    if (!content.concat(buffer, amount) ||
        content.length() != previous + amount) {
      success = false;
      break;
    }
  }

  file.close();

  if (!success || content.length() != expected) {
    content = "";
    return false;
  }

  return true;
}

// --------------------------------------------------
// Write text file with temporary file and backup
// --------------------------------------------------

bool writeTextFile(
  const char* path,
  const char* content
) {
  if (!ensureReady() ||
      !validPath(path) ||
      !content ||
      protectedPath(path)) {
    return false;
  }

  size_t expected = strlen(content);

  if (expected > MAX_TEXT_SIZE) {
    return false;
  }

  if (!parentExists(path)) {
    return false;
  }

  if (SD.exists(path) && isDirectoryPath(path)) {
    return false;
  }

  char tempPath[MAX_PATH_SIZE];
  char backupPath[MAX_PATH_SIZE];

  if (!makeSiblingPath(path, ".tmp", tempPath, sizeof(tempPath)) ||
      !makeSiblingPath(path, ".bak", backupPath, sizeof(backupPath))) {
    return false;
  }

  // Never overwrite an existing backup.
  if (SD.exists(backupPath)) {
    Serial.println("[SD] Existing backup needs recovery.");
    return false;
  }

  if (SD.exists(tempPath) && !SD.remove(tempPath)) {
    return false;
  }

  File output = SD.open(tempPath, FILE_WRITE);

  if (!output) return false;

  size_t written = output.write(
    reinterpret_cast<const uint8_t*>(content),
    expected
  );

  output.flush();
  output.close();

  if (written != expected) {
    SD.remove(tempPath);
    return false;
  }

  // Verify temporary file byte by byte.
  File verify = SD.open(tempPath, FILE_READ);

  if (!verify || verify.size() != expected) {
    if (verify) verify.close();
    SD.remove(tempPath);
    return false;
  }

  char buffer[256];
  size_t offset = 0;
  bool verified = true;

  while (offset < expected) {
    size_t amount = expected - offset;

    if (amount > sizeof(buffer)) {
      amount = sizeof(buffer);
    }

    size_t received = verify.read(
      reinterpret_cast<uint8_t*>(buffer),
      amount
    );

    if (received != amount ||
        memcmp(buffer, content + offset, amount) != 0) {
      verified = false;
      break;
    }

    offset += received;
  }

  verify.close();

  if (!verified) {
    SD.remove(tempPath);
    return false;
  }

  bool hadOldFile = SD.exists(path);

  if (hadOldFile) {
    if (!SD.rename(path, backupPath)) {
      SD.remove(tempPath);
      return false;
    }
  }

  if (!SD.rename(tempPath, path)) {
    bool restored = true;

    if (hadOldFile) {
      restored = SD.rename(backupPath, path);
    }

    SD.remove(tempPath);

    Serial.printf(
      "[SD] Install failed. Backup restore: %s\n",
      restored ? "OK" : "FAILED"
    );

    return false;
  }

  if (hadOldFile && SD.exists(backupPath)) {
    if (!SD.remove(backupPath)) {
      Serial.println("[SD] Warning: Backup remains.");
    }
  }

  Serial.println("[SD] Text file saved.");

  return true;
}

// --------------------------------------------------
// Copy file with verification
// --------------------------------------------------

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
      SD.exists(destination) ||
      !parentExists(destination)) {
    return false;
  }

  if (isDirectoryPath(source)) return false;

  char tempPath[MAX_PATH_SIZE];

  if (!makeSiblingPath(
        destination,
        ".part",
        tempPath,
        sizeof(tempPath))) {
    return false;
  }

  if (SD.exists(tempPath)) return false;

  File input = SD.open(source, FILE_READ);

  if (!input || input.isDirectory()) {
    if (input) input.close();
    return false;
  }

  size_t expected = input.size();

  File output = SD.open(tempPath, FILE_WRITE);

  if (!output) {
    input.close();
    return false;
  }

  uint8_t buffer[COPY_BUFFER_SIZE];
  size_t copied = 0;
  bool success = true;

  while (input.available()) {
    size_t amount = input.read(buffer, sizeof(buffer));

    if (amount == 0) {
      success = false;
      break;
    }

    size_t written = output.write(buffer, amount);

    if (written != amount) {
      success = false;
      break;
    }

    copied += written;
  }

  output.flush();
  output.close();
  input.close();

  if (!success || copied != expected) {
    SD.remove(tempPath);
    return false;
  }

  // Compare source and temporary copy.
  File original = SD.open(source, FILE_READ);
  File copiedFile = SD.open(tempPath, FILE_READ);

  if (!original || !copiedFile ||
      original.size() != copiedFile.size()) {
    if (original) original.close();
    if (copiedFile) copiedFile.close();

    SD.remove(tempPath);
    return false;
  }

  bool verified = true;

  while (original.available()) {
    size_t a = original.read(buffer, sizeof(buffer));

    uint8_t checkBuffer[COPY_BUFFER_SIZE];

    size_t b = copiedFile.read(
      checkBuffer,
      sizeof(checkBuffer)
    );

    if (a == 0 || a != b ||
        memcmp(buffer, checkBuffer, a) != 0) {
      verified = false;
      break;
    }
  }

  original.close();
  copiedFile.close();

  if (!verified) {
    SD.remove(tempPath);
    return false;
  }

  if (!SD.rename(tempPath, destination)) {
    SD.remove(tempPath);
    return false;
  }

  Serial.println("[SD] File copied and verified.");

  return true;
}

// --------------------------------------------------
// Rename and Move
// --------------------------------------------------

bool renameFile(
  const char* oldPath,
  const char* newPath
) {
  if (!ensureReady() ||
      !validPath(oldPath) ||
      !validPath(newPath) ||
      protectedPath(oldPath) ||
      protectedPath(newPath) ||
      strcmp(oldPath, newPath) == 0 ||
      SD.exists(newPath) ||
      !parentExists(newPath)) {
    return false;
  }

  File source = SD.open(oldPath);

  if (!source || source.isDirectory()) {
    if (source) source.close();
    return false;
  }

  source.close();

  return SD.rename(oldPath, newPath);
}

bool moveFile(
  const char* source,
  const char* destination
) {
  return renameFile(source, destination);
}

// --------------------------------------------------
// Delete file
// --------------------------------------------------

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

// --------------------------------------------------
// Delete empty folder only
// --------------------------------------------------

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

// --------------------------------------------------
// SD initialization
// --------------------------------------------------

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

  Serial.println("[SD] Card mounted successfully.");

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
    if (!SD.exists(folder)) {
      if (!SD.mkdir(folder)) {
        Serial.printf("[SD] Folder creation failed: %s\n", folder);
      }
    }
  }

  Serial.printf(
    "[SD] Card size: %llu MB\n",
    SD.cardSize() / (1024ULL * 1024ULL)
  );

  StorageInfo info;

  if (getStorageInfo(info)) {
    Serial.printf(
      "[SD] Used: %llu MB | Free: %llu MB\n",
      info.usedBytes / (1024ULL * 1024ULL),
      info.freeBytes / (1024ULL * 1024ULL)
    );
  }

  Serial.println("[SD] Initialization complete.");
}

// --------------------------------------------------
// Periodic status
// --------------------------------------------------

void update() {
  if (!sdReady) return;

  if (millis() - lastStatusLog >= 30000) {
    lastStatusLog = millis();

    StorageInfo info;

    if (getStorageInfo(info)) {
      Serial.printf(
        "[SD] Free: %llu MB\n",
        info.freeBytes / (1024ULL * 1024ULL)
      );
    }
  }
}

}
