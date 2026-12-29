#include "storage_manager.h"
#include "board_config.h"

#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <string.h>
#include <stdio.h>

namespace PicoStorage {

static SPIClass sdSPI(HSPI);

static bool sdReady = false;
static unsigned long lastStatusLog = 0;

static constexpr size_t MAX_TEXT_SIZE = 16384;
static constexpr size_t MAX_PATH_SIZE = 160;

static const char* DEFAULT_FOLDERS[] = {
    "/PICO",
    "/PICO/Settings",
    "/PICO/Apps",
    "/PICO/Games",
    "/PICO/Models",
    "/PICO/Study",
    "/PICO/Media",
    "/PICO/Photos",
    "/PICO/Videos",
    "/PICO/Music",
    "/PICO/Files",
    "/PICO/Downloads",
    "/PICO/Notes",
    "/PICO/History",
    "/PICO/Backups"
};

static constexpr int DEFAULT_FOLDER_COUNT =
    sizeof(DEFAULT_FOLDERS) / sizeof(DEFAULT_FOLDERS[0]);

// ============================================================
// PATH VALIDATION
// ============================================================

static bool validPath(const char* path) {

    if (path == nullptr) return false;

    size_t length = strlen(path);

    if (length == 0 || length >= MAX_PATH_SIZE) {
        return false;
    }

    if (path[0] != '/') return false;

    if (strstr(path, "..") != nullptr) return false;

    if (strchr(path, '\\') != nullptr) return false;

    if (strstr(path, "//") != nullptr) return false;

    if (
        strcmp(path, "/PICO") != 0 &&
        strncmp(path, "/PICO/", 6) != 0
    ) {
        return false;
    }

    return true;
}

static bool protectedPath(const char* path) {

    if (path == nullptr) return true;

    if (strcmp(path, "/PICO") == 0) {
        return true;
    }

    if (strcmp(path, "/PICO/Settings") == 0) {
        return true;
    }

    return false;
}

static bool pathExists(const char* path) {

    if (!sdReady || !validPath(path)) {
        return false;
    }

    return SD.exists(path);
}

static bool isDirectoryPath(const char* path) {

    if (!pathExists(path)) return false;

    File file = SD.open(path);

    if (!file) return false;

    bool result = file.isDirectory();

    file.close();

    return result;
}

static bool parentExists(const char* path) {

    if (path == nullptr) return false;

    char parent[MAX_PATH_SIZE];

    strncpy(parent, path, sizeof(parent) - 1);
    parent[sizeof(parent) - 1] = '\0';

    char* slash = strrchr(parent, '/');

    if (slash == nullptr) return false;

    if (slash == parent) {
        return false;
    }

    *slash = '\0';

    return isDirectoryPath(parent);
}

// ============================================================
// INTERNAL DIRECTORY CREATION
// ============================================================

static bool createFolderInternal(const char* path) {

    if (!sdReady || !validPath(path)) {
        return false;
    }

    if (SD.exists(path)) {
        return isDirectoryPath(path);
    }

    char current[MAX_PATH_SIZE] = {0};

    size_t length = strlen(path);

    for (size_t i = 0; i < length; i++) {

        current[i] = path[i];

        if (path[i] == '/' && i == 0) {
            continue;
        }

        if (path[i] == '/' || i == length - 1) {

            current[i + 1] = '\0';

            if (!SD.exists(current)) {

                if (!SD.mkdir(current)) {
                    return false;
                }
            }
        }
    }

    return isDirectoryPath(path);
}

// ============================================================
// FILE SIZE
// ============================================================

static uint64_t internalFileSize(const char* path) {

    if (!sdReady || !validPath(path)) {
        return 0;
    }

    File file = SD.open(path, FILE_READ);

    if (!file) return 0;

    if (file.isDirectory()) {
        file.close();
        return 0;
    }

    uint64_t size = file.size();

    file.close();

    return size;
}

// ============================================================
// INITIALIZATION
// ============================================================

void begin() {

    sdReady = false;

    Serial.println("[Storage] Initializing SD card...");

    sdSPI.begin(
        PicoBoard::PIN_SD_SCK,
        PicoBoard::PIN_SD_MISO,
        PicoBoard::PIN_SD_MOSI,
        PicoBoard::PIN_SD_CS
    );

    if (
        !SD.begin(
            PicoBoard::PIN_SD_CS,
            sdSPI,
            4000000
        )
    ) {

        Serial.println("[Storage] SD initialization failed.");

        sdReady = false;
        return;
    }

    uint8_t cardType = SD.cardType();

    if (cardType == CARD_NONE) {

        Serial.println("[Storage] No SD card detected.");

        SD.end();

        sdReady = false;
        return;
    }

    sdReady = true;

    Serial.println("[Storage] SD card initialized.");

    for (int i = 0; i < DEFAULT_FOLDER_COUNT; i++) {

        if (!createFolderInternal(DEFAULT_FOLDERS[i])) {

            Serial.print("[Storage] Folder creation failed: ");
            Serial.println(DEFAULT_FOLDERS[i]);
        }
    }

    Serial.println("[Storage] Initialization complete.");
}

// ============================================================
// UPDATE
// ============================================================

void update() {

    if (!sdReady) return;

    unsigned long now = millis();

    if (now - lastStatusLog >= 30000) {

        lastStatusLog = now;

        uint64_t total = SD.totalBytes();
        uint64_t used = SD.usedBytes();

        Serial.printf(
            "[Storage] Total: %llu MB | Used: %llu MB | Free: %llu MB\n",
            (unsigned long long)(total / 1048576ULL),
            (unsigned long long)(used / 1048576ULL),
            (unsigned long long)((total - used) / 1048576ULL)
        );
    }
}

bool isReady() {
    return sdReady;
}

// ============================================================
// STORAGE INFORMATION
// ============================================================

bool getStorageInfo(StorageInfo &info) {

    info.totalBytes = 0;
    info.usedBytes = 0;
    info.freeBytes = 0;
    info.ready = sdReady;

    if (!sdReady) return false;

    info.totalBytes = SD.totalBytes();
    info.usedBytes = SD.usedBytes();

    if (info.usedBytes > info.totalBytes) {
        info.usedBytes = info.totalBytes;
    }

    info.freeBytes =
        info.totalBytes - info.usedBytes;

    info.ready = true;

    return true;
}

// ============================================================
// DIRECTORY OPERATIONS
// ============================================================

bool createFolder(const char* path) {

    if (!sdReady) return false;

    return createFolderInternal(path);
}

bool renameFolder(
    const char* oldPath,
    const char* newPath
) {

    if (
        !sdReady ||
        !validPath(oldPath) ||
        !validPath(newPath)
    ) {
        return false;
    }

    if (
        protectedPath(oldPath) ||
        protectedPath(newPath)
    ) {
        return false;
    }

    if (!isDirectoryPath(oldPath)) {
        return false;
    }

    if (SD.exists(newPath)) {
        return false;
    }

    if (!parentExists(newPath)) {
        return false;
    }

    return SD.rename(oldPath, newPath);
}

bool deleteEmptyFolder(const char* path) {

    if (!sdReady || !validPath(path)) {
        return false;
    }

    if (protectedPath(path)) {
        return false;
    }

    if (!isDirectoryPath(path)) {
        return false;
    }

    File directory = SD.open(path);

    if (!directory) return false;

    File entry = directory.openNextFile();

    if (entry) {

        entry.close();
        directory.close();

        return false;
    }

    directory.close();

    return SD.rmdir(path);
}

// ============================================================
// DIRECTORY ENTRY COUNT
// ============================================================

int getEntryCount(const char* path) {

    if (!sdReady || !validPath(path)) {
        return -1;
    }

    File directory = SD.open(path);

    if (!directory || !directory.isDirectory()) {

        if (directory) directory.close();

        return -1;
    }

    int count = 0;

    File entry = directory.openNextFile();

    while (entry) {

        count++;

        entry.close();

        entry = directory.openNextFile();
    }

    directory.close();

    return count;
}

// ============================================================
// DIRECTORY ENTRY INFORMATION
// ============================================================

bool getEntry(
    const char* path,
    uint16_t index,
    FileInfo &info
) {

    memset(&info, 0, sizeof(info));

    if (!sdReady || !validPath(path)) {
        return false;
    }

    File directory = SD.open(path);

    if (!directory || !directory.isDirectory()) {

        if (directory) directory.close();

        return false;
    }

    uint16_t current = 0;

    File entry = directory.openNextFile();

    while (entry) {

        if (current == index) {

            const char* entryName = entry.name();

            if (entryName != nullptr) {

                const char* shortName =
                    strrchr(entryName, '/');

                if (shortName != nullptr) {
                    shortName++;
                } else {
                    shortName = entryName;
                }

                strncpy(
                    info.name,
                    shortName,
                    sizeof(info.name) - 1
                );
            }

            snprintf(
                info.path,
                sizeof(info.path),
                "%s/%s",
                path,
                info.name
            );

            info.isDirectory = entry.isDirectory();

            info.size = info.isDirectory
                ? 0
                : entry.size();

            entry.close();
            directory.close();

            return true;
        }

        current++;

        entry.close();

        entry = directory.openNextFile();
    }

    directory.close();

    return false;
}
// ============================================================
// FILE INFORMATION
// ============================================================

bool fileExists(const char* path) {

    if (!sdReady || !validPath(path)) {
        return false;
    }

    return SD.exists(path);
}

uint64_t getFileSize(const char* path) {

    return internalFileSize(path);
}

// ============================================================
// READ TEXT FILE
// ============================================================

bool readTextFile(
    const char* path,
    String &content
) {

    content = "";

    if (!sdReady || !validPath(path)) {
        return false;
    }

    File file = SD.open(path, FILE_READ);

    if (!file) return false;

    if (file.isDirectory()) {

        file.close();
        return false;
    }

    size_t fileSize = file.size();

    if (fileSize > MAX_TEXT_SIZE) {

        file.close();

        Serial.println(
            "[Storage] Text file exceeds maximum size."
        );

        return false;
    }

    content.reserve(fileSize + 1);

    while (file.available()) {
        content += (char)file.read();
    }

    file.close();

    return true;
}

// ============================================================
// WRITE TEXT FILE
// ============================================================

bool writeTextFile(
    const char* path,
    const char* content
) {

    if (
        !sdReady ||
        !validPath(path) ||
        content == nullptr
    ) {
        return false;
    }

    if (!parentExists(path)) {
        return false;
    }

    if (isDirectoryPath(path)) {
        return false;
    }

    size_t contentSize = strlen(content);

    if (contentSize > MAX_TEXT_SIZE) {
        return false;
    }

    char tempPath[MAX_PATH_SIZE];
    char backupPath[MAX_PATH_SIZE];

    if (
        snprintf(
            tempPath,
            sizeof(tempPath),
            "%s.tmp",
            path
        ) >= sizeof(tempPath)
    ) {
        return false;
    }

    if (
        snprintf(
            backupPath,
            sizeof(backupPath),
            "%s.bak",
            path
        ) >= sizeof(backupPath)
    ) {
        return false;
    }

    if (SD.exists(tempPath)) {
        SD.remove(tempPath);
    }

    if (SD.exists(backupPath)) {
        SD.remove(backupPath);
    }

    File file = SD.open(tempPath, FILE_WRITE);

    if (!file) return false;

    size_t written = file.write(
        (const uint8_t*)content,
        contentSize
    );

    file.flush();
    file.close();

    if (written != contentSize) {

        SD.remove(tempPath);

        return false;
    }

    if (internalFileSize(tempPath) != contentSize) {

        SD.remove(tempPath);

        return false;
    }

    bool hadOriginal = SD.exists(path);

    if (hadOriginal) {

        if (!SD.rename(path, backupPath)) {

            SD.remove(tempPath);

            return false;
        }
    }

    if (!SD.rename(tempPath, path)) {

        if (hadOriginal) {
            SD.rename(backupPath, path);
        }

        SD.remove(tempPath);

        return false;
    }

    if (hadOriginal) {
        SD.remove(backupPath);
    }

    Serial.println("[Storage] Text file saved.");

    return true;
}

// ============================================================
// COPY FILE
// ============================================================

bool copyFile(
    const char* source,
    const char* destination
) {

    if (
        !sdReady ||
        !validPath(source) ||
        !validPath(destination)
    ) {
        return false;
    }

    if (strcmp(source, destination) == 0) {
        return false;
    }

    if (!SD.exists(source)) {
        return false;
    }

    if (isDirectoryPath(source)) {
        return false;
    }

    if (SD.exists(destination)) {
        return false;
    }

    if (!parentExists(destination)) {
        return false;
    }

    char tempPath[MAX_PATH_SIZE];

    if (
        snprintf(
            tempPath,
            sizeof(tempPath),
            "%s.tmp",
            destination
        ) >= sizeof(tempPath)
    ) {
        return false;
    }

    if (SD.exists(tempPath)) {
        SD.remove(tempPath);
    }

    File input = SD.open(source, FILE_READ);

    if (!input) return false;

    File output = SD.open(tempPath, FILE_WRITE);

    if (!output) {

        input.close();

        return false;
    }

    uint8_t buffer[512];

    bool success = true;

    while (input.available()) {

        size_t bytesRead = input.read(
            buffer,
            sizeof(buffer)
        );

        if (bytesRead == 0) break;

        size_t bytesWritten = output.write(
            buffer,
            bytesRead
        );

        if (bytesWritten != bytesRead) {

            success = false;
            break;
        }
    }

    output.flush();

    uint64_t originalSize = input.size();

    input.close();
    output.close();

    if (!success) {

        SD.remove(tempPath);

        return false;
    }

    if (internalFileSize(tempPath) != originalSize) {

        SD.remove(tempPath);

        return false;
    }

    if (!SD.rename(tempPath, destination)) {

        SD.remove(tempPath);

        return false;
    }

    Serial.println("[Storage] File copied.");

    return true;
}

// ============================================================
// MOVE FILE
// ============================================================

bool moveFile(
    const char* source,
    const char* destination
) {

    if (
        !sdReady ||
        !validPath(source) ||
        !validPath(destination)
    ) {
        return false;
    }

    if (strcmp(source, destination) == 0) {
        return false;
    }

    if (!SD.exists(source)) {
        return false;
    }

    if (isDirectoryPath(source)) {
        return false;
    }

    if (SD.exists(destination)) {
        return false;
    }

    if (!parentExists(destination)) {
        return false;
    }

    bool result = SD.rename(
        source,
        destination
    );

    if (result) {
        Serial.println("[Storage] File moved.");
    }

    return result;
}

// ============================================================
// RENAME FILE
// ============================================================

bool renameFile(
    const char* oldPath,
    const char* newPath
) {

    if (
        !sdReady ||
        !validPath(oldPath) ||
        !validPath(newPath)
    ) {
        return false;
    }

    if (strcmp(oldPath, newPath) == 0) {
        return false;
    }

    if (protectedPath(oldPath)) {
        return false;
    }

    if (!SD.exists(oldPath)) {
        return false;
    }

    if (isDirectoryPath(oldPath)) {
        return false;
    }

    if (SD.exists(newPath)) {
        return false;
    }

    if (!parentExists(newPath)) {
        return false;
    }

    bool result = SD.rename(
        oldPath,
        newPath
    );

    if (result) {
        Serial.println("[Storage] File renamed.");
    }

    return result;
}

// ============================================================
// DELETE FILE
// ============================================================

bool deleteFile(const char* path) {

    if (!sdReady || !validPath(path)) {
        return false;
    }

    if (protectedPath(path)) {
        return false;
    }

    if (!SD.exists(path)) {
        return false;
    }

    if (isDirectoryPath(path)) {
        return false;
    }

    bool result = SD.remove(path);

    if (result) {
        Serial.println("[Storage] File deleted.");
    }

    return result;
}

// ============================================================
// OPEN FILE FOR BINARY PREVIEW
// ============================================================

File openReadFile(const char* path) {

    if (!sdReady || !validPath(path)) {
        return File();
    }

    File file = SD.open(path, FILE_READ);

    if (!file) {
        return File();
    }

    if (file.isDirectory()) {

        file.close();

        return File();
    }

    return file;
}

} // namespace PicoStorage
