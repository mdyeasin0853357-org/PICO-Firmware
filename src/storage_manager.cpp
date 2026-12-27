
#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace PicoStorage {

  // File information
  struct FileInfo {
    char name[64];
    char path[160];
    bool isDirectory;
    uint64_t size;
  };

  // Storage information
  struct StorageInfo {
    uint64_t totalBytes;
    uint64_t usedBytes;
    uint64_t freeBytes;
    bool ready;
  };

  // Initialization and status
  void begin();
  void update();

  bool isReady();
  bool getStorageInfo(StorageInfo &info);

  // Directory operations
  bool createFolder(const char* path);
  int getEntryCount(const char* path);
  bool getEntry(
    const char* path,
    uint16_t index,
    FileInfo &info
  );

  // File operations
  bool fileExists(const char* path);
  bool readTextFile(
    const char* path,
    String &content
  );
  bool writeTextFile(
    const char* path,
    const char* content
  );

  bool copyFile(
    const char* source,
    const char* destination
  );

  bool moveFile(
    const char* source,
    const char* destination
  );

  bool renameFile(
    const char* oldPath,
    const char* newPath
  );

  bool deleteFile(const char* path);
  bool deleteEmptyFolder(const char* path);

}
