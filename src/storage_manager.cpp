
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

static constexpr size_t PATH_SIZE = 160;
static constexpr size_t BUFFER_SIZE = 1024;
static constexpr size_t MAX_TEXT_SIZE = 16384;

// --------------------------------------------------
// PATH VALIDATION
// --------------------------------------------------

static bool validPath(const char *path) {
    if (!sdReady || !path || path[0] != '/') {
        return false;
    }

    size_t length = strlen(path);

    if (length == 0 || length >= PATH_SIZE) {
        return false;
    }

    if (strncmp(path, "/PICO", 5) != 0) {
        return false;
    }

    if (path[5] != '\0' && path[5] != '/') {
        return false;
    }

    if (strstr(path, "..") ||
        strstr(path, "//") ||
        strchr(path, '\\')) {
        return false;
    }

    return true;
}

static bool protectedPath(const char *path) {
    if (!path) return true;

    if (strcmp(path, "/PICO") == 0) return true;
    if (strcmp(path, "/PICO/Settings") == 0) return true;

    return false;
}

static bool writablePath(const char *path) {
    return validPath(path) && !protectedPath(path);
}

static bool parentExists(const char *path) {
    char parent[PATH_SIZE];

    strlcpy(parent, path, sizeof(parent));

    char *slash = strrchr(parent, '/');

    if (!slash || slash == parent) return false;

    *slash = '\0';

    File folder = SD.open(parent);

    bool result = folder && folder.isDirectory();

    if (folder) folder.close();

    return result;
}

static bool isDirectory(const char *path) {
    File file = SD.open(path);

    if (!file) return false;

    bool result = file.isDirectory();

    file.close();

    return result;
}

// --------------------------------------------------
// INITIALIZATION
// --------------------------------------------------

void begin() {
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
        Serial.println("[STORAGE] SD initialization failed");
        return;
    }

    sdReady = true;

    Serial.println("[STORAGE] SD initialized");

    const char *folders[] = {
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

    for (size_t i = 0;
         i < sizeof(folders) / sizeof(folders[0]);
         i++) {

        if (!SD.exists(folders[i])) {
            SD.mkdir(folders[i]);
        }
    }
}

void update() {
}

bool isReady() {
    return sdReady;
}

// --------------------------------------------------
// STORAGE INFORMATION
// --------------------------------------------------

bool getStorageInfo(StorageInfo &info) {
    if (!sdReady) {
        info = {};
        return false;
    }

    info.totalBytes = SD.totalBytes();
    info.usedBytes = SD.usedBytes();

    info.freeBytes =
        info.totalBytes > info.usedBytes
        ? info.totalBytes - info.usedBytes
        : 0;

    info.ready = true;

    return true;
}

// --------------------------------------------------
// DIRECTORY OPERATIONS
// --------------------------------------------------

bool createFolder(const char *path) {
    if (!writablePath(path)) return false;
    if (SD.exists(path)) return false;
    if (!parentExists(path)) return false;

    return SD.mkdir(path);
}

int getEntryCount(const char *path) {
    if (!validPath(path)) return -1;

    File folder = SD.open(path);

    if (!folder || !folder.isDirectory()) {
        if (folder) folder.close();
        return -1;
    }

    int count = 0;

    File entry = folder.openNextFile();

    while (entry) {
        count++;
        entry.close();
        entry = folder.openNextFile();
    }

    folder.close();

    return count;
}

bool getEntry(
    const char *path,
    uint16_t index,
    FileInfo &info
) {
    if (!validPath(path)) return false;

    File folder = SD.open(path);

    if (!folder || !folder.isDirectory()) {
        if (folder) folder.close();
        return false;
    }

    uint16_t current = 0;
    bool found = false;

    File entry = folder.openNextFile();

    while (entry) {
        if (current == index) {
            const char *rawName = entry.name();

            const char *name = strrchr(rawName, '/');

            name = name ? name + 1 : rawName;

            strlcpy(
                info.name,
                name,
                sizeof(info.name)
            );

            int result = snprintf(
                info.path,
                sizeof(info.path),
                "%s/%s",
                path,
                name
            );

            if (result <= 0 ||
                result >= (int)sizeof(info.path)) {
                entry.close();
                folder.close();
                return false;
            }

            info.isDirectory = entry.isDirectory();
            info.size = entry.size();

            found = true;

            entry.close();
            break;
        }

        current++;
        entry.close();
        entry = folder.openNextFile();
    }

    folder.close();

    return found;
}

bool renameFolder(
    const char *oldPath,
    const char *newPath
) {
    if (!writablePath(oldPath) ||
        !writablePath(newPath)) {
        return false;
    }

    if (!isDirectory(oldPath)) return false;
    if (SD.exists(newPath)) return false;
    if (!parentExists(newPath)) return false;

    return SD.rename(oldPath, newPath);
}

bool deleteEmptyFolder(const char *path) {
    if (!writablePath(path)) return false;
    if (!isDirectory(path)) return false;

    File folder = SD.open(path);

    if (!folder) return false;

    File child = folder.openNextFile();

    if (child) {
        child.close();
        folder.close();
        return false;
    }

    folder.close();

    return SD.rmdir(path);
}

// --------------------------------------------------
// FILE INFORMATION
// --------------------------------------------------

bool fileExists(const char *path) {
    return validPath(path) && SD.exists(path);
}

uint64_t getFileSize(const char *path) {
    if (!validPath(path)) return 0;

    File file = SD.open(path);

    if (!file || file.isDirectory()) {
        if (file) file.close();
        return 0;
    }

    uint64_t size = file.size();

    file.close();

    return size;
}

// --------------------------------------------------
// TEXT FILE OPERATIONS
// --------------------------------------------------

bool readTextFile(
    const char *path,
    String &content
) {
    if (!validPath(path)) return false;

    File file = SD.open(path, FILE_READ);

    if (!file || file.isDirectory()) {
        if (file) file.close();
        return false;
    }

    if (file.size() > MAX_TEXT_SIZE) {
        file.close();
        return false;
    }

    content = "";

    while (file.available()) {
        content += (char)file.read();
    }

    file.close();

    return true;
}

bool writeTextFile(
    const char *path,
    const char *content
) {
    if (!writablePath(path) || !content) return false;
    if (!parentExists(path)) return false;
    if (SD.exists(path)) return false;

    char temp[PATH_SIZE];

    int result = snprintf(
        temp,
        sizeof(temp),
        "%s.tmp",
        path
    );

    if (result <= 0 || result >= (int)sizeof(temp)) {
        return false;
    }

    if (SD.exists(temp)) return false;

    File file = SD.open(temp, FILE_WRITE);

    if (!file) return false;

    size_t expected = strlen(content);

    size_t written = file.write(
        (const uint8_t *)content,
        expected
    );

    file.flush();
    file.close();

    if (written != expected) {
        SD.remove(temp);
        return false;
    }

    if (!SD.rename(temp, path)) {
        SD.remove(temp);
        return false;
    }

    return true;
}

// --------------------------------------------------
// COPY FILE
// --------------------------------------------------

bool copyFile(
    const char *source,
    const char *destination
) {
    if (!validPath(source) ||
        !writablePath(destination)) {
        return false;
    }

    if (isDirectory(source)) return false;
    if (SD.exists(destination)) return false;
    if (!parentExists(destination)) return false;

    File input = SD.open(source, FILE_READ);

    if (!input) return false;

    char temp[PATH_SIZE];

    int result = snprintf(
        temp,
        sizeof(temp),
        "%s.tmp",
        destination
    );

    if (result <= 0 || result >= (int)sizeof(temp)) {
        input.close();
        return false;
    }

    if (SD.exists(temp)) {
        input.close();
        return false;
    }

    File output = SD.open(temp, FILE_WRITE);

    if (!output) {
        input.close();
        return false;
    }

    uint8_t buffer[BUFFER_SIZE];

    bool success = true;

    while (input.available()) {
        size_t amount = input.read(
            buffer,
            sizeof(buffer)
        );

        if (amount == 0) break;

        if (output.write(buffer, amount) != amount) {
            success = false;
            break;
        }
    }

    output.flush();

    uint64_t sourceSize = input.size();
    uint64_t copiedSize = output.size();

    input.close();
    output.close();

    if (!success || sourceSize != copiedSize) {
        SD.remove(temp);
        return false;
    }

    if (!SD.rename(temp, destination)) {
        SD.remove(temp);
        return false;
    }

    return true;
}

// --------------------------------------------------
// RENAME FILE
// --------------------------------------------------

bool renameFile(
    const char *oldPath,
    const char *newPath
) {
    if (!writablePath(oldPath) ||
        !writablePath(newPath)) {
        return false;
    }

    if (isDirectory(oldPath)) return false;
    if (SD.exists(newPath)) return false;
    if (!parentExists(newPath)) return false;

    return SD.rename(oldPath, newPath);
}

// --------------------------------------------------
// MOVE FILE
// --------------------------------------------------

bool moveFile(
    const char *source,
    const char *destination
) {
    return renameFile(source, destination);
}

// --------------------------------------------------
// DELETE FILE
// --------------------------------------------------

bool deleteFile(const char *path) {
    if (!writablePath(path)) return false;
    if (isDirectory(path)) return false;

    return SD.remove(path);
}

// --------------------------------------------------
// BINARY FILE ACCESS
// --------------------------------------------------

File openReadFile(const char *path) {
    if (!validPath(path)) return File();

    File file = SD.open(path, FILE_READ);

    if (!file || file.isDirectory()) {
        if (file) file.close();
        return File();
    }

    return file;
}

} // namespace PicoStorage
