
#include "pico_file_manager.h"
#include "storage_manager.h"
#include "pico_theme.h"

#include <Arduino.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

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

struct DialogData {
    char oldPath[160];
    bool directory;
    lv_obj_t *dialog;
    lv_obj_t *input;
};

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
    lv_obj_set_style_radius(button, 10, 0);
    lv_obj_set_style_pad_all(button, 7, 0);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, WHITE, 0);
    lv_obj_center(label);

    if (callback) {
        lv_obj_add_event_cb(
            button, callback, LV_EVENT_CLICKED, data
        );
    }

    return button;
}

static lv_obj_t *createDialog(const char *title) {
    lv_obj_t *dialog = lv_obj_create(lv_screen_active());
    lv_obj_set_size(dialog, 285, 230);
    lv_obj_center(dialog);
    lv_obj_set_style_bg_color(dialog, WHITE, 0);
    lv_obj_set_style_border_color(dialog, BORDER, 0);
    lv_obj_set_style_radius(dialog, 16, 0);
    lv_obj_set_style_pad_all(dialog, 12, 0);

    makeLabel(dialog, title, TEXT, 20);
    return dialog;
}

static void closeDialog(lv_obj_t *dialog) {
    if (dialog) lv_obj_delete(dialog);
}

static bool makePath(
    char *output,
    size_t outputSize,
    const char *name
) {
    if (!name || !name[0]) return false;
    if (strchr(name, '/') || strchr(name, '\\')) return false;
    if (strcmp(name, ".") == 0 ||
        strcmp(name, "..") == 0) return false;
    if (strlen(name) >= 64) return false;

    int result = snprintf(
        output, outputSize, "%s/%s", currentPath, name
    );

    return result > 0 && result < (int)outputSize;
}

static bool isPicoPackage(const char *name) {
    if (!name) return false;
    size_t length = strlen(name);

    return length >= 5 &&
        strcmp(name + length - 5, ".pico") == 0;
}

// --------------------------------------------------
// DETAILS
// --------------------------------------------------

static void showDetails(int index) {
    if (index < 0 || index >= entryCount) return;

    PicoStorage::FileInfo &item = entries[index];
    char text[300];

    snprintf(
        text, sizeof(text),
        "Name: %s\nPath: %s\nType: %s\nSize: %llu bytes",
        item.name, item.path,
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
    if (strcmp(currentPath, "/PICO") == 0) return;

    char *slash = strrchr(currentPath, '/');

    if (slash && slash != currentPath) {
        *slash = '\0';
    } else {
        strlcpy(currentPath, "/PICO", sizeof(currentPath));
    }

    renderList();
}

// --------------------------------------------------
// CREATE FOLDER
// --------------------------------------------------

static void createFolderConfirm(lv_event_t *event) {
    DialogData *data = (DialogData *)
        lv_event_get_user_data(event);

    if (!data) return;

    const char *name = lv_textarea_get_text(data->input);
    char path[160];

    if (makePath(path, sizeof(path), name) &&
        !PicoStorage::fileExists(path)) {
        PicoStorage::createFolder(path);
    }

    lv_obj_t *dialog = data->dialog;
    delete data;
    closeDialog(dialog);
    renderList();
}

static void newFolderEvent(lv_event_t *) {
    lv_obj_t *dialog = createDialog("New Folder");
    lv_obj_t *input = lv_textarea_create(dialog);

    lv_obj_set_size(input, 250, 42);
    lv_obj_align(input, LV_ALIGN_TOP_MID, 0, 42);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_placeholder_text(input, "Folder name");

    DialogData *data = new DialogData();
    memset(data, 0, sizeof(*data));
    data->dialog = dialog;
    data->input = input;

    makeButton(
        dialog, "Create", GREEN,
        createFolderConfirm, data
    );

    makeButton(
        dialog, "Cancel", BLUE,
        [](lv_event_t *e) {
            DialogData *d = (DialogData *)
                lv_event_get_user_data(e);
            if (!d) return;
            lv_obj_t *dialog = d->dialog;
            delete d;
            closeDialog(dialog);
        },
        data
    );
}

// --------------------------------------------------
// DELETE
// --------------------------------------------------

static void deleteConfirmEvent(lv_event_t *event) {
    DialogData *data = (DialogData *)
        lv_event_get_user_data(event);

    if (!data) return;

    bool success = data->directory
        ? PicoStorage::deleteEmptyFolder(data->oldPath)
        : PicoStorage::deleteFile(data->oldPath);

    lv_obj_t *dialog = data->dialog;
    delete data;
    closeDialog(dialog);

    if (success) renderList();
}

static void deleteEvent(lv_event_t *event) {
    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;

    DialogData *data = new DialogData();
    memset(data, 0, sizeof(*data));

    strlcpy(
        data->oldPath,
        entries[index].path,
        sizeof(data->oldPath)
    );

    data->directory = entries[index].isDirectory;

    lv_obj_t *dialog = createDialog("Confirm Delete");
    data->dialog = dialog;

    makeLabel(
        dialog,
        data->directory
            ? "Delete this empty folder?"
            : "Delete this file?",
        MUTED, 14
    );

    makeButton(
        dialog, "Delete", RED,
        deleteConfirmEvent, data
    );

    makeButton(
        dialog, "Cancel", BLUE,
        [](lv_event_t *e) {
            DialogData *d = (DialogData *)
                lv_event_get_user_data(e);
            if (!d) return;
            lv_obj_t *dialog = d->dialog;
            delete d;
            closeDialog(dialog);
        },
        data
    );
}

// --------------------------------------------------
// RENAME
// --------------------------------------------------

static void renameConfirmEvent(lv_event_t *event) {
    DialogData *data = (DialogData *)
        lv_event_get_user_data(event);

    if (!data) return;

    const char *name = lv_textarea_get_text(data->input);
    char newPath[160];

    bool success = false;

    if (makePath(newPath, sizeof(newPath), name)) {
        success = data->directory
            ? PicoStorage::renameFolder(data->oldPath, newPath)
            : PicoStorage::renameFile(data->oldPath, newPath);
    }

    lv_obj_t *dialog = data->dialog;
    delete data;
    closeDialog(dialog);

    if (success) renderList();
}

static void renameEvent(lv_event_t *event) {
    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;

    DialogData *data = new DialogData();
    memset(data, 0, sizeof(*data));

    strlcpy(
        data->oldPath,
        entries[index].path,
        sizeof(data->oldPath)
    );

    data->directory = entries[index].isDirectory;

    lv_obj_t *dialog = createDialog("Rename");
    data->dialog = dialog;

    lv_obj_t *input = lv_textarea_create(dialog);
    data->input = input;

    lv_obj_set_size(input, 250, 42);
    lv_obj_align(input, LV_ALIGN_TOP_MID, 0, 42);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_text(input, entries[index].name);

    makeButton(
        dialog, "Rename", GREEN,
        renameConfirmEvent, data
    );

    makeButton(
        dialog, "Cancel", BLUE,
        [](lv_event_t *e) {
            DialogData *d = (DialogData *)
                lv_event_get_user_data(e);
            if (!d) return;
            lv_obj_t *dialog = d->dialog;
            delete d;
            closeDialog(dialog);
        },
        data
    );
}

// --------------------------------------------------
// TEXT PREVIEW
// --------------------------------------------------

static void textPreviewEvent(lv_event_t *event) {
    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;
    if (entries[index].isDirectory) return;

    String text;

    if (!PicoStorage::readTextFile(
        entries[index].path, text
    )) return;

    lv_obj_t *dialog = createDialog("Text Preview");
    lv_obj_set_size(dialog, 300, 300);

    lv_obj_t *preview = lv_textarea_create(dialog);
    lv_obj_set_size(preview, 270, 205);
    lv_obj_align(preview, LV_ALIGN_TOP_MID, 0, 38);

    lv_textarea_set_text(preview, text.c_str());
    lv_textarea_set_cursor_click_pos(preview, false);

    makeButton(
        dialog, "Close", BLUE,
        [](lv_event_t *e) {
            closeDialog(
                (lv_obj_t *)lv_event_get_user_data(e)
            );
        },
        dialog
    );
}

// --------------------------------------------------
// COPY FILE
// --------------------------------------------------

static void copyConfirmEvent(lv_event_t *event) {
    DialogData *data = (DialogData *)
        lv_event_get_user_data(event);

    if (!data) return;

    const char *destination =
        lv_textarea_get_text(data->input);

    bool success = false;

    if (destination[0] == '/') {
        success = PicoStorage::copyFile(
            data->oldPath, destination
        );
    }

    lv_obj_t *dialog = data->dialog;
    delete data;
    closeDialog(dialog);

    if (success) renderList();
}

static void copyEvent(lv_event_t *event) {
    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;
    if (entries[index].isDirectory) return;

    DialogData *data = new DialogData();
    memset(data, 0, sizeof(*data));

    strlcpy(
        data->oldPath,
        entries[index].path,
        sizeof(data->oldPath)
    );

    lv_obj_t *dialog = createDialog("Copy File");
    data->dialog = dialog;

    lv_obj_t *input = lv_textarea_create(dialog);
    data->input = input;

    lv_obj_set_size(input, 250, 45);
    lv_obj_align(input, LV_ALIGN_TOP_MID, 0, 42);

    lv_textarea_set_one_line(input, true);
    lv_textarea_set_placeholder_text(
        input, "/PICO/Files/copy.txt"
    );

    makeLabel(
        dialog,
        "Enter complete destination path.",
        MUTED, 12
    );

    makeButton(
        dialog, "Copy", GREEN,
        copyConfirmEvent, data
    );

    makeButton(
        dialog, "Cancel", BLUE,
        [](lv_event_t *e) {
            DialogData *d = (DialogData *)
                lv_event_get_user_data(e);
            if (!d) return;
            lv_obj_t *dialog = d->dialog;
            delete d;
            closeDialog(dialog);
        },
        data
    );
}

// --------------------------------------------------
// STORAGE INFORMATION
// --------------------------------------------------

static void storageInfoEvent(lv_event_t *) {
    PicoStorage::StorageInfo info;

    if (!PicoStorage::getStorageInfo(info)) return;

    char text[220];

    snprintf(
        text, sizeof(text),
        "SD CARD STORAGE\n\nTotal: %llu MB\nUsed: %llu MB\nFree: %llu MB",
        (unsigned long long)(info.totalBytes / 1048576),
        (unsigned long long)(info.usedBytes / 1048576),
        (unsigned long long)(info.freeBytes / 1048576)
    );

    lv_obj_t *dialog = createDialog("Storage Info");
    makeLabel(dialog, text, TEXT, 16);

    makeButton(
        dialog, "Close", BLUE,
        [](lv_event_t *e) {
            closeDialog(
                (lv_obj_t *)lv_event_get_user_data(e)
            );
        },
        dialog
    );
}

// --------------------------------------------------
// PACKAGE DETECTION
// --------------------------------------------------

static void packageEvent(lv_event_t *event) {
    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;
    if (entries[index].isDirectory) return;
    if (!isPicoPackage(entries[index].name)) return;

    lv_obj_t *dialog = createDialog("PICO Package");

    char text[220];

    snprintf(
        text, sizeof(text),
        "Package: %s\n\n.pico file detected.\nA validated manifest and extractor are required for installation.",
        entries[index].name
    );

    makeLabel(dialog, text, TEXT, 14);

    makeButton(
        dialog, "Close", BLUE,
        [](lv_event_t *e) {
            closeDialog(
                (lv_obj_t *)lv_event_get_user_data(e)
            );
        },
        dialog
    );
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
            content, "SD Card is not ready.",
            RED, 16
        );
        return;
    }

    lv_obj_t *toolbar = lv_obj_create(content);

    lv_obj_set_size(toolbar, LV_PCT(100), 48);
    lv_obj_set_style_bg_opa(toolbar, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(toolbar, 0, 0);
    lv_obj_set_style_pad_all(toolbar, 0, 0);

    lv_obj_set_flex_flow(toolbar, LV_FLEX_FLOW_ROW);

    lv_obj_set_flex_align(
        toolbar,
        LV_FLEX_ALIGN_SPACE_BETWEEN,
        LV_FLEX_ALIGN_CENTER,
        LV_FLEX_ALIGN_CENTER
    );

    if (strcmp(currentPath, "/PICO") != 0) {
        makeButton(toolbar, "Back", BLUE, parentEvent);
    }

    makeButton(toolbar, "New Folder", GREEN, newFolderEvent);
    makeButton(toolbar, "Refresh", BLUE, refreshEvent);

    makeLabel(content, currentPath, TEXT, 16);

    int total = PicoStorage::getEntryCount(currentPath);
    if (total < 0) total = 0;

    entryCount = total > 40 ? 40 : total;

    for (int i = 0; i < entryCount; i++) {
        if (!PicoStorage::getEntry(
            currentPath, i, entries[i]
        )) continue;

        char rowText[100];

        snprintf(
            rowText, sizeof(rowText),
            "%s %s",
            entries[i].isDirectory ? "[FOLDER]" : "[FILE]",
            entries[i].name
        );

        lv_obj_t *row = lv_obj_create(content);

        lv_obj_set_width(row, LV_PCT(100));
        lv_obj_set_height(row, LV_SIZE_CONTENT);

        lv_obj_set_style_bg_color(row, BG, 0);
        lv_obj_set_style_border_color(row, BORDER, 0);
        lv_obj_set_style_radius(row, 10, 0);
        lv_obj_set_style_pad_all(row, 5, 0);

        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_COLUMN);

        makeButton(
            row, rowText,
            entries[i].isDirectory ? GREEN : BLUE,
            entryEvent, (void *)(intptr_t)i
        );

        if (!entries[i].isDirectory) {
            makeButton(
                row, "Text Preview", BLUE,
                textPreviewEvent, (void *)(intptr_t)i
            );

            makeButton(
                row, "Copy", GREEN,
                copyEvent, (void *)(intptr_t)i
            );

            if (isPicoPackage(entries[i].name)) {
                makeButton(
                    row, "Install", GREEN,
                    packageEvent, (void *)(intptr_t)i
                );
            }
        }

        makeButton(
            row, "Rename", BLUE,
            renameEvent, (void *)(intptr_t)i
        );

        makeButton(
            row, "Delete", RED,
            deleteEvent, (void *)(intptr_t)i
        );
    }

    if (total == 0) {
        makeLabel(
            content, "This folder is empty.",
            MUTED, 14
        );
    }

    if (total > 40) {
        makeLabel(
            content, "Showing first 40 items.",
            MUTED, 14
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
        TEXT, 14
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
        content, LV_FLEX_FLOW_COLUMN
    );

    lv_obj_set_style_pad_row(content, 8, 0);

    renderList();
}

} // namespace PicoFileManager
