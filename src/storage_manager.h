
#pragma once

#include <Arduino.h>
#include <stdint.h>
#include <FS.h>

namespace PicoStorage {

  struct FileInfo {
    char name[64];
    char path[160];
    bool isDirectory;
    uint64_t size;
  };

  struct StorageInfo {
    uint64_t totalBytes;
    uint64_t usedBytes;
    uint64_t freeBytes;
    bool ready;
  };

  // Initialization
  void begin();
  void update();

  bool isReady();
  bool getStorageInfo(StorageInfo &info);

  // Directory operations
  bool createFolder(const char* path);

  bool renameFolder(
    const char* oldPath,
    const char* newPath
  );

  bool deleteEmptyFolder(const char* path);

  int getEntryCount(const char* path);

  bool getEntry(
    const char* path,
    uint16_t index,
    FileInfo &info
  );

  // File information
  bool fileExists(const char* path);

  // Text file operations
  bool readTextFile(
    const char* path,
    String &content
  );

  bool writeTextFile(
    const char* path,
    const char* content
  );

  // File management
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

  // Binary file access for previews
  File openReadFile(const char* path);

  uint64_t getFileSize(const char* path);

}
