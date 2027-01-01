#include "pico_file_manager.h"
#include "storage_manager.h"

#include <Arduino.h>
#include <lvgl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace PicoFileManager {

static constexpr uint8_t PAGE_SIZE = 8;
static constexpr size_t PATH_SIZE = 160;
static constexpr size_t NAME_SIZE = 64;

enum class Action : uint8_t {
    NONE,
    CREATE_FOLDER,
    RENAME,
    COPY,
    MOVE,
    DELETE_ITEM,
    PREVIEW,
    DETAILS,
    PACKAGE_INFO
};

struct Item {
    char name[NAME_SIZE];
    char path[PATH_SIZE];
    bool isDirectory;
    uint64_t size;
};

struct DialogContext {
    Action action = Action::NONE;
    Item item{};
};

static lv_obj_t *root = nullptr;
static lv_obj_t *pathLabel = nullptr;
static lv_obj_t *statusLabel = nullptr;
static lv_obj_t *entryContainer = nullptr;
static lv_obj_t *pageLabel = nullptr;
static lv_obj_t *searchBox = nullptr;
static lv_obj_t *dialog = nullptr;
static lv_obj_t *dialogInput = nullptr;
static lv_obj_t *dialogMessage = nullptr;

static char currentPath[PATH_SIZE] = "/PICO";
static char searchText[NAME_SIZE] = "";
static int totalEntries = 0;
static int currentPage = 0;
static int filteredEntries = 0;

static DialogContext dialogContext;
static Item visibleItems[PAGE_SIZE];

static bool validPath(const char *path) {
    if (path == nullptr || path[0] != '/') return false;
    if (strstr(path, "..") != nullptr) return false;
    if (strchr(path, '\\') != nullptr) return false;
    if (strstr(path, "//") != nullptr) return false;

    return strcmp(path, "/PICO") == 0 ||
           strncmp(path, "/PICO/", 6) == 0;
}

static bool validName(const char *name) {
    if (name == nullptr || name[0] == '\0') return false;
    if (strlen(name) >= NAME_SIZE) return false;

    if (strcmp(name, ".") == 0 ||
        strcmp(name, "..") == 0) {
        return false;
    }

    for (size_t i = 0; name[i] != '\0'; ++i) {
        char c = name[i];

        if (c == '/' || c == '\\' || c == ':' ||
            c == '*' || c == '?' || c == '"' ||
            c == '<' || c == '>' || c == '|') {
            return false;
        }
    }

    return true;
}

static bool joinPath(const char *base,
                     const char *name,
                     char *output,
                     size_t outputSize) {
    if (!base || !name || !output || outputSize == 0) {
        return false;
    }

    if (!validName(name)) return false;

    int written = snprintf(output, outputSize,
                           "%s/%s", base, name);

    if (written <= 0 ||
        static_cast<size_t>(written) >= outputSize) {
        output[0] = '\0';
        return false;
    }

    return validPath(output);
}

static void setStatus(const char *message) {
    if (statusLabel) {
        lv_label_set_text(statusLabel,
                          message ? message : "");
    }
}

static void closeDialog() {
    if (dialog) {
        lv_obj_delete(dialog);

        dialog = nullptr;
        dialogInput = nullptr;
        dialogMessage = nullptr;
    }
}

static void updatePathLabel() {
    if (pathLabel) {
        lv_label_set_text(pathLabel, currentPath);
    }
}

static bool nameMatches(const char *name) {
    if (searchText[0] == '\0') return true;
    if (!name) return false;

    String a(name);
    String b(searchText);

    a.toLowerCase();
    b.toLowerCase();

    return a.indexOf(b) >= 0;
}

// Compact, font-safe file type labels (ASCII works with the bundled LVGL font).
static const char *fileTypeTag(const char *name, bool isDirectory) {
    if (isDirectory) return "[DIR]";
    if (!name) return "[FILE]";

    const char *dot = strrchr(name, '.');
    if (!dot || dot[1] == '\0') return "[FILE]";

    String ext(dot + 1);
    ext.toLowerCase();

    if (ext == "png" || ext == "jpg" || ext == "jpeg" ||
        ext == "gif" || ext == "bmp" || ext == "webp") return "[IMG]";
    if (ext == "mp4" || ext == "mkv" || ext == "avi" ||
        ext == "mov" || ext == "webm") return "[VID]";
    if (ext == "mp3" || ext == "wav" || ext == "aac" ||
        ext == "ogg" || ext == "flac" || ext == "m4a") return "[AUD]";
    if (ext == "pdf") return "[PDF]";
    if (ext == "zip" || ext == "7z" || ext == "rar" ||
        ext == "tar" || ext == "gz") return "[ZIP]";
    if (ext == "txt" || ext == "log" || ext == "md" ||
        ext == "csv" || ext == "json" || ext == "xml") return "[TXT]";
    if (ext == "cpp" || ext == "c" || ext == "h" ||
        ext == "ino" || ext == "py" || ext == "js") return "[CODE]";
    return "[FILE]";
}

static int getPageCount() {
    if (filteredEntries <= 0) return 1;

    return (filteredEntries + PAGE_SIZE - 1) /
           PAGE_SIZE;
}

static void updatePageLabel() {
    if (!pageLabel) return;

    char text[48];

    snprintf(text, sizeof(text),
             "Page %d / %d",
             currentPage + 1,
             getPageCount());

    lv_label_set_text(pageLabel, text);
}

static void refreshList();

static void openDirectory(const char *path) {
    if (!validPath(path)) {
        setStatus("Invalid folder path.");
        return;
    }

    if (strlen(path) >= sizeof(currentPath)) {
        setStatus("Folder path is too long.");
        return;
    }

    strlcpy(currentPath, path, sizeof(currentPath));

    currentPage = 0;
    searchText[0] = '\0';

    if (searchBox) {
        lv_textarea_set_text(searchBox, "");
    }

    updatePathLabel();
    refreshList();
}

static void goUpDirectory() {
    if (strcmp(currentPath, "/PICO") == 0) {
        setStatus("Already at PICO root folder.");
        return;
    }

    char parent[PATH_SIZE];

    strlcpy(parent, currentPath, sizeof(parent));

    char *lastSlash = strrchr(parent, '/');

    if (!lastSlash || lastSlash == parent) {
        openDirectory("/PICO");
        return;
    }

    *lastSlash = '\0';

    if (!validPath(parent)) {
        openDirectory("/PICO");
        return;
    }

    openDirectory(parent);
}

static void showDetails(const Item &item) {
    char message[512];

    snprintf(message, sizeof(message),
             "Name: %s\n"
             "Type: %s\n"
             "Path: %s\n"
             "Size: %llu bytes",
             item.name,
             item.isDirectory ? "Folder" : "File",
             item.path,
             static_cast<unsigned long long>(item.size));

    dialogContext.action = Action::DETAILS;
    dialogContext.item = item;

    closeDialog();

    dialog = lv_obj_create(lv_screen_active());

    lv_obj_set_size(dialog, 292, 250);
    lv_obj_center(dialog);
    lv_obj_set_style_pad_all(dialog, 12, 0);
    lv_obj_set_style_radius(dialog, 12, 0);
    lv_obj_set_style_bg_color(
        dialog, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(dialog, 1, 0);

    lv_obj_t *title = lv_label_create(dialog);

    lv_label_set_text(title, "Item Details");
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *body = lv_label_create(dialog);

    lv_label_set_text(body, message);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(body, 265);
    lv_obj_align(body, LV_ALIGN_TOP_LEFT, 0, 32);

    lv_obj_t *closeButton = lv_button_create(dialog);

    lv_obj_set_size(closeButton, 90, 34);
    lv_obj_align(closeButton, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

    lv_obj_t *closeText = lv_label_create(closeButton);

    lv_label_set_text(closeText, "Close");
    lv_obj_center(closeText);

    lv_obj_add_event_cb(
        closeButton,
        [](lv_event_t *e) {
            (void)e;
            closeDialog();
        },
        LV_EVENT_CLICKED,
        nullptr);
}

static void showTextPreview(const Item &item) {
    if (item.isDirectory) {
        setStatus("Folder preview is not available.");
        return;
    }

    String content;

    if (!PicoStorage::readTextFile(item.path, content)) {
        setStatus(
            "Cannot preview this file. It may be binary or too large.");
        return;
    }

    closeDialog();

    dialog = lv_obj_create(lv_screen_active());

    lv_obj_set_size(dialog, 300, 390);
    lv_obj_center(dialog);
    lv_obj_set_style_pad_all(dialog, 10, 0);
    lv_obj_set_style_radius(dialog, 12, 0);
    lv_obj_set_style_bg_color(
        dialog, lv_color_hex(0xFFFFFF), 0);

    lv_obj_t *title = lv_label_create(dialog);

    lv_label_set_text(title, item.name);
    lv_obj_set_width(title, 270);
    lv_label_set_long_mode(title, LV_LABEL_LONG_DOT);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *preview = lv_textarea_create(dialog);

    lv_obj_set_size(preview, 278, 305);
    lv_obj_align(preview, LV_ALIGN_TOP_LEFT, 0, 30);

    lv_textarea_set_text(preview, content.c_str());
    lv_textarea_set_one_line(preview, false);
    lv_textarea_set_cursor_click_pos(preview, true);

    lv_obj_set_style_text_font(
        preview, LV_FONT_DEFAULT, 0);

    lv_obj_t *closeButton = lv_button_create(dialog);

    lv_obj_set_size(closeButton, 90, 34);
    lv_obj_align(closeButton, LV_ALIGN_BOTTOM_RIGHT, 0, 0);

    lv_obj_t *closeText = lv_label_create(closeButton);

    lv_label_set_text(closeText, "Close");
    lv_obj_center(closeText);

    lv_obj_add_event_cb(
        closeButton,
        [](lv_event_t *e) {
            (void)e;
            closeDialog();
        },
        LV_EVENT_CLICKED,
        nullptr);
}

static void performAction(Action action,
                          const Item &item,
                          const char *inputText) {
    bool success = false;
    char destination[PATH_SIZE];

    switch (action) {

        case Action::CREATE_FOLDER: {
            if (!validName(inputText)) {
                setStatus("Invalid folder name.");
                return;
            }

            if (!joinPath(currentPath, inputText,
                          destination, sizeof(destination))) {
                setStatus("Invalid folder path.");
                return;
            }

            success = PicoStorage::createFolder(destination);

            setStatus(success ?
                      "Folder created." :
                      "Folder creation failed.");
            break;
        }

        case Action::RENAME: {
            if (!validName(inputText)) {
                setStatus("Invalid new name.");
                return;
            }

            if (!joinPath(currentPath, inputText,
                          destination, sizeof(destination))) {
                setStatus("Invalid destination path.");
                return;
            }

            if (strcmp(item.path, destination) == 0) {
                setStatus("Name is unchanged.");
                return;
            }

            if (item.isDirectory) {
                success = PicoStorage::renameFolder(
                    item.path, destination);
            } else {
                success = PicoStorage::renameFile(
                    item.path, destination);
            }

            setStatus(success ?
                      "Rename completed." :
                      "Rename failed. Folder may not be empty.");
            break;
        }

        case Action::COPY:
        case Action::MOVE: {
            if (item.isDirectory) {
                setStatus(
                    "Folder copy/move is not supported by current storage API.");
                return;
            }

            if (inputText == nullptr ||
                inputText[0] != '/') {
                setStatus("Enter a full destination path.");
                return;
            }

            if (!validPath(inputText) ||
                strlen(inputText) >= sizeof(destination)) {
                setStatus("Invalid destination path.");
                return;
            }

            strlcpy(destination, inputText,
                    sizeof(destination));

            if (strcmp(item.path, destination) == 0) {
                setStatus(
                    "Source and destination are identical.");
                return;
            }

            if (PicoStorage::fileExists(destination)) {
                setStatus(
                    "A file already exists at destination.");
                return;
            }

            if (action == Action::COPY) {
                success = PicoStorage::copyFile(
                    item.path, destination);
            } else {
                success = PicoStorage::moveFile(
                    item.path, destination);
            }

            setStatus(success ?
                (action == Action::COPY ?
                 "File copied." : "File moved.") :
                "Copy/move failed. Check destination folder.");

            break;
        }

        case Action::DELETE_ITEM: {
            if (item.isDirectory) {
                success = PicoStorage::deleteEmptyFolder(
                    item.path);

                setStatus(success ?
                    "Empty folder deleted." :
                    "Folder is not empty or delete failed.");
            } else {
                success = PicoStorage::deleteFile(item.path);

                setStatus(success ?
                    "File deleted." :
                    "File deletion failed.");
            }

            break;
        }

        default:
            return;
    }

    if (success) {
        refreshList();
    }
}

static void dialogConfirm(lv_event_t *e) {
    (void)e;

    Action action = dialogContext.action;
    Item item = dialogContext.item;

    char input[PATH_SIZE] = "";

    if (dialogInput) {
        const char *value =
            lv_textarea_get_text(dialogInput);

        if (value) {
            strlcpy(input, value, sizeof(input));
        }
    }

    closeDialog();

    if (action == Action::PACKAGE_INFO) {
        return;
    }

    performAction(action, item, input);
}

static void dialogCancel(lv_event_t *e) {
    (void)e;
    closeDialog();
}

static void showDialog(Action action,
                       const char *titleText,
                       const char *messageText,
                       const char *placeholder,
                       const char *initialText,
                       const Item *item = nullptr) {
    closeDialog();

    dialogContext.action = action;

    if (item) {
        dialogContext.item = *item;
    } else {
        memset(&dialogContext.item, 0,
               sizeof(dialogContext.item));
    }

    dialog = lv_obj_create(lv_screen_active());

    lv_obj_set_size(dialog, 292, 235);
    lv_obj_center(dialog);
    lv_obj_set_style_pad_all(dialog, 12, 0);
    lv_obj_set_style_radius(dialog, 12, 0);
    lv_obj_set_style_bg_color(
        dialog, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(dialog, 1, 0);

    lv_obj_t *title = lv_label_create(dialog);

    lv_label_set_text(title, titleText);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    dialogMessage = lv_label_create(dialog);

    lv_label_set_text(
        dialogMessage,
        messageText ? messageText : "");

    lv_obj_set_width(dialogMessage, 265);

    lv_label_set_long_mode(
        dialogMessage, LV_LABEL_LONG_WRAP);

    lv_obj_align(dialogMessage,
                 LV_ALIGN_TOP_LEFT, 0, 28);

    bool needsInput =
        action == Action::CREATE_FOLDER ||
        action == Action::RENAME ||
        action == Action::COPY ||
        action == Action::MOVE;

    dialogInput = nullptr;

    if (needsInput) {
        dialogInput = lv_textarea_create(dialog);

        lv_obj_set_size(dialogInput, 265, 42);

        lv_obj_align(dialogInput,
                     LV_ALIGN_TOP_LEFT, 0, 90);

        lv_textarea_set_one_line(dialogInput, true);

        lv_textarea_set_placeholder_text(
            dialogInput,
            placeholder ? placeholder : "Enter value");

        if (initialText && initialText[0]) {
            lv_textarea_set_text(
                dialogInput, initialText);
        }
    }

    lv_obj_t *cancelButton = lv_button_create(dialog);

    lv_obj_set_size(cancelButton, 92, 36);

    lv_obj_align(cancelButton,
                 LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t *cancelLabel = lv_label_create(cancelButton);

    lv_label_set_text(cancelLabel, "Cancel");
    lv_obj_center(cancelLabel);

    lv_obj_add_event_cb(
        cancelButton,
        dialogCancel,
        LV_EVENT_CLICKED,
        nullptr);

    lv_obj_t *confirmButton = lv_button_create(dialog);

    lv_obj_set_size(confirmButton, 92, 36);

    lv_obj_align(confirmButton,
                 LV_ALIGN_BOTTOM_RIGHT, 0, 0);

    lv_obj_t *confirmLabel = lv_label_create(confirmButton);

    lv_label_set_text(
        confirmLabel,
        action == Action::PACKAGE_INFO ?
        "Close" : "Confirm");

    lv_obj_center(confirmLabel);

    lv_obj_add_event_cb(
        confirmButton,
        dialogConfirm,
        LV_EVENT_CLICKED,
        nullptr);
}
static void openItemMenu(const Item &item) {
    closeDialog();

    dialogContext.item = item;

    lv_obj_t *menu = lv_obj_create(lv_screen_active());

    dialog = menu;

    lv_obj_set_size(menu, 286, 350);
    lv_obj_center(menu);

    lv_obj_set_style_pad_all(menu, 10, 0);
    lv_obj_set_style_radius(menu, 12, 0);

    lv_obj_set_style_bg_color(
        menu, lv_color_hex(0xFFFFFF), 0);

    lv_obj_t *title = lv_label_create(menu);

    lv_label_set_text(title, item.name);
    lv_obj_set_width(title, 260);

    lv_label_set_long_mode(
        title, LV_LABEL_LONG_DOT);

    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    struct MenuActionData {
        Action action;
        Item item;
    };

    static MenuActionData actionData[8];

    auto addAction = [&](const char *label,
                         Action action,
                         int index) {
        lv_obj_t *button = lv_button_create(menu);

        lv_obj_set_size(button, 260, 34);

        lv_obj_align(button,
                     LV_ALIGN_TOP_LEFT,
                     0,
                     30 + index * 38);

        lv_obj_t *text = lv_label_create(button);

        lv_label_set_text(text, label);
        lv_obj_center(text);

        actionData[index].action = action;
        actionData[index].item = item;

        lv_obj_add_event_cb(
            button,
            [](lv_event_t *event) {
                MenuActionData *data =
                    static_cast<MenuActionData *>(
                        lv_event_get_user_data(event));

                if (!data) return;

                Action selectedAction = data->action;
                Item selectedItem = data->item;

                closeDialog();

                switch (selectedAction) {

                    // FIX: Open Folder now works.
                    case Action::NONE:
                        if (selectedItem.isDirectory) {
                            openDirectory(selectedItem.path);
                        }
                        break;

                    case Action::PREVIEW:
                        showTextPreview(selectedItem);
                        break;

                    case Action::DETAILS:
                        showDetails(selectedItem);
                        break;

                    case Action::RENAME:
                        showDialog(
                            Action::RENAME,
                            "Rename Item",
                            "Enter the new name.",
                            "New name",
                            selectedItem.name,
                            &selectedItem);
                        break;

                    case Action::COPY:
                        showDialog(
                            Action::COPY,
                            "Copy File",
                            "Enter full destination path inside /PICO.",
                            "Example: /PICO/Files/copy.txt",
                            "",
                            &selectedItem);
                        break;

                    case Action::MOVE:
                        showDialog(
                            Action::MOVE,
                            "Move File",
                            "Enter full destination path inside /PICO.",
                            "Example: /PICO/Downloads/file.txt",
                            "",
                            &selectedItem);
                        break;

                    case Action::DELETE_ITEM:
                        showDialog(
                            Action::DELETE_ITEM,
                            "Confirm Delete",
                            selectedItem.isDirectory ?
                            "Delete this empty folder?" :
                            "Delete this file? This cannot be undone.",
                            nullptr,
                            nullptr,
                            &selectedItem);
                        break;

                    default:
                        break;
                }
            },
            LV_EVENT_CLICKED,
            &actionData[index]);
    };

    int index = 0;

    addAction(
        item.isDirectory ? "Open Folder" : "Preview File",
        item.isDirectory ? Action::NONE : Action::PREVIEW,
        index++);

    if (item.isDirectory) {
        addAction(
            "Folder Details",
            Action::DETAILS,
            index++);
    } else {
        addAction(
            "File Details",
            Action::DETAILS,
            index++);

        addAction(
            "Copy File",
            Action::COPY,
            index++);

        addAction(
            "Move File",
            Action::MOVE,
            index++);
    }

    addAction("Rename", Action::RENAME, index++);
    addAction("Delete", Action::DELETE_ITEM, index++);

    lv_obj_t *closeButton = lv_button_create(menu);

    lv_obj_set_size(closeButton, 90, 32);

    lv_obj_align(closeButton,
                 LV_ALIGN_BOTTOM_RIGHT, 0, 0);

    lv_obj_t *closeText = lv_label_create(closeButton);

    lv_label_set_text(closeText, "Close");
    lv_obj_center(closeText);

    lv_obj_add_event_cb(
        closeButton,
        dialogCancel,
        LV_EVENT_CLICKED,
        nullptr);
}

static void openEntryCallback(lv_event_t *event) {
    Item *item =
        static_cast<Item *>(
            lv_event_get_user_data(event));

    if (!item) return;

    if (item->isDirectory) {
        openDirectory(item->path);
    } else {
        showTextPreview(*item);
    }
}

static void entryMenuCallback(lv_event_t *event) {
    Item *item =
        static_cast<Item *>(
            lv_event_get_user_data(event));

    if (!item) return;

    openItemMenu(*item);
}

static void searchChanged(lv_event_t *event) {

    // FIX: Explicit LVGL 9 pointer conversion.
    lv_obj_t *textarea =
        (lv_obj_t *)lv_event_get_target(event);

    const char *value =
        lv_textarea_get_text(textarea);

    strlcpy(
        searchText,
        value ? value : "",
        sizeof(searchText));

    currentPage = 0;

    refreshList();
}

static void refreshList() {
    if (!entryContainer) return;

    lv_obj_clean(entryContainer);

    totalEntries =
        PicoStorage::getEntryCount(currentPath);

    if (totalEntries < 0) {
        totalEntries = 0;
    }

    filteredEntries = 0;

    for (int i = 0; i < totalEntries; ++i) {
        PicoStorage::FileInfo info{};

        if (!PicoStorage::getEntry(
                currentPath,
                static_cast<uint16_t>(i),
                info)) {
            continue;
        }

        if (!nameMatches(info.name)) {
            continue;
        }

        ++filteredEntries;
    }

    int pageCount = getPageCount();

    if (currentPage >= pageCount) {
        currentPage = pageCount - 1;
    }

    if (currentPage < 0) {
        currentPage = 0;
    }

    int startIndex = currentPage * PAGE_SIZE;
    int matchingIndex = 0;
    int visibleIndex = 0;

    for (int i = 0;
         i < totalEntries && visibleIndex < PAGE_SIZE;
         ++i) {

        PicoStorage::FileInfo info{};

        if (!PicoStorage::getEntry(
                currentPath,
                static_cast<uint16_t>(i),
                info)) {
            continue;
        }

        if (!nameMatches(info.name)) {
            continue;
        }

        if (matchingIndex < startIndex) {
            ++matchingIndex;
            continue;
        }

        Item &item = visibleItems[visibleIndex];

        memset(&item, 0, sizeof(item));

        strlcpy(item.name,
                info.name,
                sizeof(item.name));

        strlcpy(item.path,
                info.path,
                sizeof(item.path));

        item.isDirectory = info.isDirectory;
        item.size = info.size;

        lv_obj_t *row = lv_obj_create(entryContainer);

        lv_obj_set_width(row, lv_pct(100));
        lv_obj_set_height(row, 48);

        lv_obj_set_style_pad_all(row, 4, 0);
        lv_obj_set_style_radius(row, 7, 0);
        lv_obj_set_style_border_width(row, 1, 0);

        lv_obj_set_style_border_color(
            row, lv_color_hex(0xE2E7EF), 0);

        lv_obj_set_flex_flow(
            row, LV_FLEX_FLOW_ROW);

        lv_obj_set_flex_align(
            row,
            LV_FLEX_ALIGN_START,
            LV_FLEX_ALIGN_CENTER,
            LV_FLEX_ALIGN_CENTER);

        lv_obj_t *nameLabel = lv_label_create(row);

        char displayName[NAME_SIZE + 8];

        snprintf(
            displayName,
            sizeof(displayName),
            "%s %s",
            fileTypeTag(item.name, item.isDirectory),
            item.name);

        lv_label_set_text(nameLabel, displayName);

        lv_label_set_long_mode(
            nameLabel, LV_LABEL_LONG_DOT);

        lv_obj_set_flex_grow(nameLabel, 1);

        lv_obj_t *openButton = lv_button_create(row);

        lv_obj_set_size(openButton, 48, 32);

        lv_obj_t *openLabel = lv_label_create(openButton);

        lv_label_set_text(
            openLabel,
            item.isDirectory ? "Open" : "View");

        lv_obj_center(openLabel);

        lv_obj_add_event_cb(
            openButton,
            openEntryCallback,
            LV_EVENT_CLICKED,
            &item);

        lv_obj_t *menuButton = lv_button_create(row);

        lv_obj_set_size(menuButton, 36, 32);

        lv_obj_t *menuLabel = lv_label_create(menuButton);

        lv_label_set_text(menuLabel, "...");
        lv_obj_center(menuLabel);

        lv_obj_add_event_cb(
            menuButton,
            entryMenuCallback,
            LV_EVENT_CLICKED,
            &item);

        ++visibleIndex;
        ++matchingIndex;
    }

    if (filteredEntries == 0) {
        lv_obj_t *emptyLabel =
            lv_label_create(entryContainer);

        lv_label_set_text(
            emptyLabel,
            searchText[0] ?
            "No matching files or folders." :
            "This folder is empty.");

        lv_obj_set_width(
            emptyLabel, lv_pct(100));
    }

    updatePageLabel();

    char status[96];

    snprintf(
        status,
        sizeof(status),
        "%d item(s) | %d shown | SD storage",
        filteredEntries,
        visibleIndex);

    setStatus(status);
}

static void previousPageCallback(lv_event_t *event) {
    (void)event;

    if (currentPage > 0) {
        --currentPage;
        refreshList();
    }
}

static void nextPageCallback(lv_event_t *event) {
    (void)event;

    if (currentPage + 1 < getPageCount()) {
        ++currentPage;
        refreshList();
    }
}

static void refreshCallback(lv_event_t *event) {
    (void)event;

    refreshList();
    setStatus("File list refreshed.");
}

static void upCallback(lv_event_t *event) {
    (void)event;
    goUpDirectory();
}

static void createFolderCallback(lv_event_t *event) {
    (void)event;

    showDialog(
        Action::CREATE_FOLDER,
        "Create Folder",
        "Enter a new folder name.",
        "Folder name",
        "");
}

static void storageInfoCallback(lv_event_t *event) {
    (void)event;

    PicoStorage::StorageInfo info{};

    if (!PicoStorage::getStorageInfo(info) ||
        !info.ready) {
        setStatus("SD card is not ready.");
        return;
    }

    char message[256];

    snprintf(
        message,
        sizeof(message),
        "SD Card Storage\n\n"
        "Total: %llu bytes\n"
        "Used: %llu bytes\n"
        "Free: %llu bytes",
        static_cast<unsigned long long>(
            info.totalBytes),
        static_cast<unsigned long long>(
            info.usedBytes),
        static_cast<unsigned long long>(
            info.freeBytes));

    closeDialog();

    dialog = lv_obj_create(lv_screen_active());

    lv_obj_set_size(dialog, 285, 220);
    lv_obj_center(dialog);

    lv_obj_set_style_pad_all(dialog, 12, 0);
    lv_obj_set_style_radius(dialog, 12, 0);

    lv_obj_set_style_bg_color(
        dialog, lv_color_hex(0xFFFFFF), 0);

    lv_obj_t *title = lv_label_create(dialog);

    lv_label_set_text(title, "Storage Information");

    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    lv_obj_t *body = lv_label_create(dialog);

    lv_label_set_text(body, message);
    lv_obj_set_width(body, 260);

    lv_obj_align(body, LV_ALIGN_TOP_LEFT, 0, 32);

    lv_obj_t *closeButton = lv_button_create(dialog);

    lv_obj_set_size(closeButton, 90, 34);

    lv_obj_align(
        closeButton,
        LV_ALIGN_BOTTOM_RIGHT,
        0,
        0);

    lv_obj_t *closeText = lv_label_create(closeButton);

    lv_label_set_text(closeText, "Close");
    lv_obj_center(closeText);

    lv_obj_add_event_cb(
        closeButton,
        [](lv_event_t *e) {
            (void)e;
            closeDialog();
        },
        LV_EVENT_CLICKED,
        nullptr);
}

static void packageInfoCallback(lv_event_t *event) {
    (void)event;

    showDialog(
        Action::PACKAGE_INFO,
        "PICO Package Information",
        "Package installation is not enabled yet. "
        "A secure package installer with validation, "
        "permission checks and rollback is required "
        "before installing external packages.",
        nullptr,
        nullptr);
}

static lv_obj_t *createToolbarButton(
    lv_obj_t *parent,
    const char *label,
    lv_event_cb_t callback,
    int width = 65) {

    lv_obj_t *button = lv_button_create(parent);

    lv_obj_set_size(button, width, 34);

    lv_obj_t *text = lv_label_create(button);

    lv_label_set_text(text, label);
    lv_obj_center(text);

    lv_obj_add_event_cb(
        button,
        callback,
        LV_EVENT_CLICKED,
        nullptr);

    return button;
}

static void buildToolbar(lv_obj_t *parent) {
    lv_obj_t *toolbar = lv_obj_create(parent);

    lv_obj_set_width(toolbar, lv_pct(100));
    lv_obj_set_height(toolbar, 42);

    lv_obj_set_style_pad_all(toolbar, 2, 0);
    lv_obj_set_style_border_width(toolbar, 0, 0);

    lv_obj_set_style_bg_opa(
        toolbar, LV_OPA_TRANSP, 0);

    lv_obj_set_flex_flow(
        toolbar, LV_FLEX_FLOW_ROW);

    lv_obj_set_flex_align(
        toolbar,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER);

    createToolbarButton(
        toolbar, "Up", upCallback, 42);

    createToolbarButton(
        toolbar, "Refresh", refreshCallback, 58);

    createToolbarButton(
        toolbar, "+Folder", createFolderCallback, 65);

    createToolbarButton(
        toolbar, "Storage", storageInfoCallback, 58);

    createToolbarButton(
        toolbar, "Package", packageInfoCallback, 58);
}

static void buildPagination(lv_obj_t *parent) {
    lv_obj_t *pagination = lv_obj_create(parent);

    lv_obj_set_width(pagination, lv_pct(100));
    lv_obj_set_height(pagination, 38);

    lv_obj_set_style_pad_all(pagination, 1, 0);
    lv_obj_set_style_border_width(pagination, 0, 0);

    lv_obj_set_style_bg_opa(
        pagination, LV_OPA_TRANSP, 0);

    lv_obj_set_flex_flow(
        pagination, LV_FLEX_FLOW_ROW);

    lv_obj_set_flex_align(
        pagination,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER);

    createToolbarButton(
        pagination,
        "< Prev",
        previousPageCallback,
        75);

    pageLabel = lv_label_create(pagination);

    lv_label_set_text(pageLabel, "Page 1 / 1");

    createToolbarButton(
        pagination,
        "Next >",
        nextPageCallback,
        75);
}

void show(lv_obj_t *parent) {
    if (parent == nullptr) return;

    root = parent;

    lv_obj_clean(root);

    pathLabel = nullptr;
    statusLabel = nullptr;
    entryContainer = nullptr;
    pageLabel = nullptr;
    searchBox = nullptr;

    dialog = nullptr;
    dialogInput = nullptr;
    dialogMessage = nullptr;

    currentPage = 0;
    searchText[0] = '\0';

    strlcpy(
        currentPath,
        "/PICO",
        sizeof(currentPath));

    lv_obj_set_width(root, lv_pct(100));
    lv_obj_set_height(root, lv_pct(100));

    lv_obj_set_style_pad_all(root, 5, 0);
    lv_obj_set_style_pad_row(root, 4, 0);
    lv_obj_set_style_pad_column(root, 4, 0);

    lv_obj_set_flex_flow(
        root, LV_FLEX_FLOW_COLUMN);

    lv_obj_set_style_bg_color(
        root, lv_color_hex(0xF4F7FC), 0);

    // Header
    lv_obj_t *header = lv_obj_create(root);

    lv_obj_set_width(header, lv_pct(100));
    lv_obj_set_height(header, 34);

    lv_obj_set_style_pad_all(header, 2, 0);
    lv_obj_set_style_border_width(header, 0, 0);

    lv_obj_set_style_bg_opa(
        header, LV_OPA_TRANSP, 0);

    lv_obj_t *heading = lv_label_create(header);

    lv_label_set_text(
        heading, "PICO File Manager");

    lv_obj_align(
        heading, LV_ALIGN_LEFT_MID, 0, 0);

    // Current directory path
    lv_obj_t *pathRow = lv_obj_create(root);

    lv_obj_set_width(pathRow, lv_pct(100));
    lv_obj_set_height(pathRow, 28);

    lv_obj_set_style_pad_all(pathRow, 2, 0);
    lv_obj_set_style_border_width(pathRow, 0, 0);

    lv_obj_set_style_bg_opa(
        pathRow, LV_OPA_TRANSP, 0);

    pathLabel = lv_label_create(pathRow);

    lv_label_set_text(pathLabel, currentPath);

    lv_label_set_long_mode(
        pathLabel, LV_LABEL_LONG_DOT);

    lv_obj_set_width(pathLabel, lv_pct(100));

    lv_obj_align(
        pathLabel, LV_ALIGN_LEFT_MID, 0, 0);

    // Toolbar
    buildToolbar(root);

    // Search
    searchBox = lv_textarea_create(root);

    lv_obj_set_width(searchBox, lv_pct(100));
    lv_obj_set_height(searchBox, 36);

    lv_textarea_set_one_line(searchBox, true);

    lv_textarea_set_placeholder_text(
        searchBox,
        "Search files and folders...");

    lv_obj_add_event_cb(
        searchBox,
        searchChanged,
        LV_EVENT_VALUE_CHANGED,
        nullptr);

    // File and folder list
    entryContainer = lv_obj_create(root);

    lv_obj_set_width(entryContainer, lv_pct(100));

    lv_obj_set_flex_grow(entryContainer, 1);

    lv_obj_set_style_pad_all(
        entryContainer, 3, 0);

    lv_obj_set_style_pad_row(
        entryContainer, 4, 0);

    lv_obj_set_style_border_width(
        entryContainer, 0, 0);

    lv_obj_set_style_bg_opa(
        entryContainer, LV_OPA_TRANSP, 0);

    lv_obj_set_flex_flow(
        entryContainer, LV_FLEX_FLOW_COLUMN);

    lv_obj_set_scroll_dir(
        entryContainer, LV_DIR_VER);

    // Pagination
    buildPagination(root);

    // Status
    statusLabel = lv_label_create(root);

    lv_obj_set_width(statusLabel, lv_pct(100));

    lv_label_set_long_mode(
        statusLabel, LV_LABEL_LONG_DOT);

    lv_label_set_text(
        statusLabel, "Loading SD card...");

    if (!PicoStorage::isReady()) {
        setStatus(
            "SD card is not ready. Check SD card connection.");

        lv_obj_t *warning =
            lv_label_create(entryContainer);

        lv_label_set_text(
            warning,
            "Storage unavailable. Insert/check SD card.");

        return;
    }

    if (!PicoStorage::fileExists("/PICO")) {
        setStatus(
            "PICO storage folder is not available.");

        return;
    }

    refreshList();

    setStatus("File Manager ready.");
}

} // namespace PicoFileManager
