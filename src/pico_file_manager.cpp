
#include "pico_file_manager.h"
#include "storage_manager.h"
#include "pico_theme.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>

namespace PicoFileManager {

static char currentPath[160] = "/PICO";

static lv_obj_t *content = nullptr;
static lv_obj_t *detailsLabel = nullptr;

static PicoStorage::FileInfo entries[40];
static int entryCount = 0;

static const lv_color_t WHITE  = lv_color_hex(0xFFFFFF);
static const lv_color_t BG     = lv_color_hex(0xF5F7FB);
static const lv_color_t TEXT   = lv_color_hex(0x202938);
static const lv_color_t MUTED  = lv_color_hex(0x788397);
static const lv_color_t BLUE   = lv_color_hex(0x3978E8);
static const lv_color_t GREEN  = lv_color_hex(0x20A477);
static const lv_color_t RED    = lv_color_hex(0xD94B55);
static const lv_color_t BORDER = lv_color_hex(0xE1E6EF);

static void renderList();

static lv_obj_t *makeLabel(
    lv_obj_t *parent,
    const char *text,
    lv_color_t color,
    uint16_t size
) {
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, LV_PCT(100));

    lv_obj_set_style_text_color(label, color, 0);

    lv_obj_set_style_text_font(
        label,
        size >= 20 ? &lv_font_montserrat_20 :
        size >= 16 ? &lv_font_montserrat_16 :
                     &lv_font_montserrat_14,
        0
    );

    return label;
}

static lv_obj_t *makeButton(
    lv_obj_t *parent,
    const char *text,
    lv_color_t color,
    lv_event_cb_t callback,
    void *data = nullptr
) {
    lv_obj_t *button = lv_button_create(parent);

    lv_obj_set_style_bg_color(button, color, 0);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_pad_all(button, 8, 0);

    lv_obj_t *label = lv_label_create(button);

    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, WHITE, 0);

    lv_obj_center(label);

    if (callback) {
        lv_obj_add_event_cb(
            button,
            callback,
            LV_EVENT_CLICKED,
            data
        );
    }

    return button;
}

static bool makePath(
    char *output,
    size_t outputSize,
    const char *name
) {
    if (!name || !name[0]) return false;

    if (strchr(name, '/') || strchr(name, '\\')) {
        return false;
    }

    if (strcmp(name, ".") == 0 ||
        strcmp(name, "..") == 0) {
        return false;
    }

    int result = snprintf(
        output,
        outputSize,
        "%s/%s",
        currentPath,
        name
    );

    return result > 0 &&
           result < (int)outputSize;
}

// --------------------------------------------------
// DIALOG
// --------------------------------------------------

static void closeDialog(lv_event_t *event) {
    lv_obj_t *dialog = (lv_obj_t *)
        lv_event_get_user_data(event);

    if (dialog) lv_obj_delete(dialog);
}

static lv_obj_t *createDialog(const char *title) {
    lv_obj_t *dialog = lv_obj_create(lv_screen_active());

    lv_obj_set_size(dialog, 285, 220);
    lv_obj_center(dialog);

    lv_obj_set_style_bg_color(dialog, WHITE, 0);
    lv_obj_set_style_border_color(dialog, BORDER, 0);
    lv_obj_set_style_radius(dialog, 18, 0);

    lv_obj_t *heading = makeLabel(
        dialog,
        title,
        TEXT,
        20
    );

    lv_obj_align(
        heading,
        LV_ALIGN_TOP_LEFT,
        0,
        0
    );

    return dialog;
}

// --------------------------------------------------
// DETAILS
// --------------------------------------------------

static void showDetails(int index) {
    if (index < 0 || index >= entryCount) return;

    PicoStorage::FileInfo &item = entries[index];

    char text[300];

    snprintf(
        text,
        sizeof(text),
        "Name: %s\nPath: %s\nType: %s\nSize: %llu bytes",
        item.name,
        item.path,
        item.isDirectory ? "Folder" : "File",
        (unsigned long long)item.size
    );

    if (detailsLabel) {
        lv_label_set_text(detailsLabel, text);
    }
}

// --------------------------------------------------
// NAVIGATION
// --------------------------------------------------

static void entryEvent(lv_event_t *event) {
    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;

    if (entries[index].isDirectory) {
        strlcpy(
            currentPath,
            entries[index].path,
            sizeof(currentPath)
        );

        renderList();
    } else {
        showDetails(index);
    }
}

static void refreshEvent(lv_event_t *) {
    renderList();
}

static void parentEvent(lv_event_t *) {
    if (strcmp(currentPath, "/PICO") == 0) {
        return;
    }

    char *slash = strrchr(currentPath, '/');

    if (slash && slash != currentPath) {
        *slash = '\0';
    } else {
        strlcpy(
            currentPath,
            "/PICO",
            sizeof(currentPath)
        );
    }

    renderList();
}

// --------------------------------------------------
// CREATE FOLDER
// --------------------------------------------------

static void createFolderEvent(lv_event_t *event) {
    lv_obj_t *input = (lv_obj *)
        lv_event_get_user_data(event);

    const char *name = lv_textarea_get_text(input);

    char path[160];

    if (!makePath(path, sizeof(path), name)) {
        return;
    }

    if (PicoStorage::fileExists(path)) {
        return;
    }

    if (PicoStorage::createFolder(path)) {
        renderList();
    }
}

static void newFolderEvent(lv_event_t *) {
    lv_obj_t *dialog = createDialog("New Folder");

    lv_obj_t *input = lv_textarea_create(dialog);

    lv_obj_set_size(input, 245, 42);
    lv_obj_align(input, LV_ALIGN_TOP_MID, 0, 48);

    lv_textarea_set_one_line(input, true);
    lv_textarea_set_placeholder_text(
        input,
        "Folder name"
    );

    lv_obj_t *create = makeButton(
        dialog,
        "Create",
        GREEN,
        createFolderEvent,
        input
    );

    lv_obj_set_size(create, 105, 40);
    lv_obj_align(create, LV_ALIGN_BOTTOM_LEFT, 0, -5);

    lv_obj_t *cancel = makeButton(
        dialog,
        "Cancel",
        BLUE,
        closeDialog,
        dialog
    );

    lv_obj_set_size(cancel, 105, 40);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_RIGHT, 0, -5);
}

// --------------------------------------------------
// DELETE CONFIRMATION
// --------------------------------------------------

struct DeleteData {
    char path[160];
    bool directory;
};

static void confirmDelete(lv_event_t *event) {
    DeleteData *data = (DeleteData *)
        lv_event_get_user_data(event);

    if (!data) return;

    bool success = data->directory
        ? PicoStorage::deleteEmptyFolder(data->path)
        : PicoStorage::deleteFile(data->path);

    if (success) {
        renderList();
    }
}

static void deleteEvent(lv_event_t *event) {
    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;

    DeleteData *data = new DeleteData();

    strlcpy(
        data->path,
        entries[index].path,
        sizeof(data->path)
    );

    data->directory = entries[index].isDirectory;

    lv_obj_t *dialog = createDialog("Confirm Delete");

    makeLabel(
        dialog,
        "Are you sure you want to delete this item?",
        MUTED,
        14
    );

    lv_obj_t *confirm = makeButton(
        dialog,
        "Delete",
        RED,
        confirmDelete,
        data
    );

    lv_obj_set_size(confirm, 105, 40);
    lv_obj_align(confirm, LV_ALIGN_BOTTOM_LEFT, 0, -5);

    lv_obj_t *cancel = makeButton(
        dialog,
        "Cancel",
        BLUE,
        closeDialog,
        dialog
    );

    lv_obj_set_size(cancel, 105, 40);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_RIGHT, 0, -5);
}

// --------------------------------------------------
// RENAME FILE
// --------------------------------------------------

static void renameEvent(lv_event_t *event) {
    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;

    if (entries[index].isDirectory) return;

    lv_obj_t *dialog = createDialog("Rename File");

    lv_obj_t *input = lv_textarea_create(dialog);

    lv_obj_set_size(input, 245, 42);
    lv_obj_align(input, LV_ALIGN_TOP_MID, 0, 48);

    lv_textarea_set_one_line(input, true);
    lv_textarea_set_text(input, entries[index].name);

    char *oldPath = new char[160];

    strlcpy(
        oldPath,
        entries[index].path,
        160
    );

    lv_obj_t *rename = makeButton(
        dialog,
        "Rename",
        GREEN,
        [](lv_event_t *e) {
            lv_obj_t *input = (lv_obj *)
                lv_event_get_user_data(e);

            const char *name = lv_textarea_get_text(input);

            char newPath[160];

            if (!makePath(newPath, sizeof(newPath), name)) {
                return;
            }

            // Rename action is handled by its dedicated
            // callback in the next integration step.
        },
        input
    );

    lv_obj_set_size(rename, 105, 40);
    lv_obj_align(rename, LV_ALIGN_BOTTOM_LEFT, 0, -5);

    lv_obj_t *cancel = makeButton(
        dialog,
        "Cancel",
        BLUE,
        closeDialog,
        dialog
    );

    lv_obj_set_size(cancel, 105, 40);
    lv_obj_align(cancel, LV_ALIGN_BOTTOM_RIGHT, 0, -5);

    (void)oldPath;
}

// --------------------------------------------------
// STORAGE INFORMATION
// --------------------------------------------------

static void storageInfoEvent(lv_event_t *) {
    PicoStorage::StorageInfo info;

    if (!PicoStorage::getStorageInfo(info)) return;

    char text[220];

    snprintf(
        text,
        sizeof(text),
        "SD CARD STORAGE\n\nTotal: %llu MB\nUsed: %llu MB\nFree: %llu MB",
        (unsigned long long)(info.totalBytes / 1048576),
        (unsigned long long)(info.usedBytes / 1048576),
        (unsigned long long)(info.freeBytes / 1048576)
    );

    lv_obj_t *dialog = createDialog("Storage Info");

    makeLabel(dialog, text, TEXT, 16);

    lv_obj_t *close = makeButton(
        dialog,
        "Close",
        BLUE,
        closeDialog,
        dialog
    );

    lv_obj_set_size(close, 110, 40);
    lv_obj_align(close, LV_ALIGN_BOTTOM_MID, 0, -5);
}

// --------------------------------------------------
// PACKAGE INSTALLER
// --------------------------------------------------

static void packageEvent(lv_event_t *event) {
    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;

    if (entries[index].isDirectory) return;

    const char *name = entries[index].name;

    size_t length = strlen(name);

    if (length < 6 ||
        strcmp(name + length - 5, ".pico") != 0) {
        return;
    }

    lv_obj_t *dialog = createDialog("PICO Package");

    char text[220];

    snprintf(
        text,
        sizeof(text),
        "Package: %s\n\nPICO package detected.\nPackage installation requires a verified package manifest and extraction support.",
        name
    );

    makeLabel(dialog, text, TEXT, 14);

    lv_obj_t *close = makeButton(
        dialog,
        "Close",
        BLUE,
        closeDialog,
        dialog
    );

    lv_obj_set_size(close, 110, 40);
    lv_obj_align(close, LV_ALIGN_BOTTOM_MID, 0, -5);
}

// --------------------------------------------------
// FILE LIST
// --------------------------------------------------

static void renderList() {
    if (!content) return;

    lv_obj_clean(content);
    detailsLabel = nullptr;

    if (!PicoStorage::isReady()) {
        makeLabel(
            content,
            "SD Card is not ready.",
            RED,
            16
        );

        return;
    }

    lv_obj_t *toolbar = lv_obj_create(content);

    lv_obj_set_size(toolbar, LV_PCT(100), 48);

    lv_obj_set_style_bg_opa(
        toolbar,
        LV_OPA_TRANSP,
        0
    );

    lv_obj_set_style_border_width(toolbar, 0, 0);
    lv_obj_set_style_pad_all(toolbar, 0, 0);

    lv_obj_set_flex_flow(
        toolbar,
        LV_FLEX_FLOW_ROW
    );

    lv_obj_set_flex_align(
        toolbar,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    if (strcmp(currentPath, "/PICO") != 0) {
        makeButton(
            toolbar,
            "Back",
            BLUE,
            parentEvent
        );
    }

    makeButton(
        toolbar,
        "New Folder",
        GREEN,
        newFolderEvent
    );

    makeButton(
        toolbar,
        "Refresh",
        BLUE,
        refreshEvent
    );

    makeLabel(content, currentPath, TEXT, 16);

    int total = PicoStorage::getEntryCount(currentPath);

    if (total < 0) total = 0;

    entryCount = total > 40 ? 40 : total;

    for (int i = 0; i < entryCount; i++) {
        if (!PicoStorage::getEntry(
            currentPath,
            i,
            entries[i]
        )) {
            continue;
        }

        char rowText[100];

        snprintf(
            rowText,
            sizeof(rowText),
            "%s %s",
            entries[i].isDirectory ? "[FOLDER]" : "[FILE]",
            entries[i].name
        );

        lv_obj_t *row = lv_obj_create(content);

        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, 48);

        lv_obj_set_style_bg_color(row, BG, 0);
        lv_obj_set_style_border_color(row, BORDER, 0);
        lv_obj_set_style_radius(row, 10, 0);

        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(
            row,
            LV_FLEX_ALIGN_SPACE_BETWEEN,
            LV_FLEX_ALIGN_CENTER,
            LV_FLEX_ALIGN_CENTER
        );

        lv_obj_t *open = makeButton(
            row,
            rowText,
            entries[i].isDirectory ? GREEN : BLUE,
            entryEvent,
            (void *)(intptr_t)i
        );

        lv_obj_set_width(open, 125);

        if (!entries[i].isDirectory) {
            size_t nameLength = strlen(entries[i].name);

            if (nameLength >= 5 &&
                strcmp(
                    entries[i].name + nameLength - 5,
                    ".pico"
                ) == 0) {

                makeButton(
                    row,
                    "Install",
                    GREEN,
                    packageEvent,
                    (void *)(intptr_t)i
                );
            }

            makeButton(
                row,
                "Rename",
                BLUE,
                renameEvent,
                (void *)(intptr_t)i
            );
        }

        makeButton(
            row,
            "Delete",
            RED,
            deleteEvent,
            (void *)(intptr_t)i
        );
    }

    if (total == 0) {
        makeLabel(
            content,
            "This folder is empty.",
            MUTED,
            14
        );
    }

    if (total > 40) {
        makeLabel(
            content,
            "Showing first 40 items.",
            MUTED,
            14
        );
    }

    lv_obj_t *details = lv_obj_create(content);

    lv_obj_set_width(details, LV_PCT(100));
    lv_obj_set_height(details, LV_SIZE_CONTENT);

    lv_obj_set_style_bg_color(details, BG, 0);
    lv_obj_set_style_border_color(details, BORDER, 0);
    lv_obj_set_style_radius(details, 12, 0);

    detailsLabel = makeLabel(
        details,
        "Select a file to view details.",
        TEXT,
        14
    );

    makeButton(
        content,
        "Storage Information",
        BLUE,
        storageInfoEvent
    );
}

// --------------------------------------------------
// PUBLIC ENTRY
// --------------------------------------------------

void show(lv_obj_t *parent) {
    if (!parent) return;

    strlcpy(
        currentPath,
        "/PICO",
        sizeof(currentPath)
    );

    content = lv_obj_create(parent);

    lv_obj_set_width(content, LV_PCT(100));
    lv_obj_set_height(content, LV_SIZE_CONTENT);

    lv_obj_set_style_bg_color(content, WHITE, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_pad_all(content, 8, 0);

    lv_obj_set_flex_flow(
        content,
        LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_row(content, 8, 0);

    renderList();
}

} // namespace PicoFileManager
