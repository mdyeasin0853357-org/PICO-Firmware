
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

static lv_color_t WHITE = lv_color_hex(0xFFFFFF);
static lv_color_t BG = lv_color_hex(0xF3F6FC);
static lv_color_t TEXT = lv_color_hex(0x202A44);
static lv_color_t MUTED = lv_color_hex(0x7C879D);
static lv_color_t BLUE = lv_color_hex(0x438BFA);
static lv_color_t GREEN = lv_color_hex(0x35B987);
static lv_color_t BORDER = lv_color_hex(0xE4EAF4);

static void renderList();

static lv_obj_t *makeLabel(
    lv_obj_t *parent,
    const char *text,
    int size,
    lv_color_t color
) {
    lv_obj_t *label = lv_label_create(parent);

    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(
        label,
        size == 18 ? &lv_font_montserrat_18 :
        size == 16 ? &lv_font_montserrat_16 :
                     &lv_font_montserrat_14,
        0
    );

    lv_obj_set_style_text_color(label, color, 0);

    return label;
}

static lv_obj_t *makeButton(
    lv_obj_t *parent,
    const char *text,
    int width,
    int height,
    lv_color_t color
) {
    lv_obj_t *button = lv_button_create(parent);

    lv_obj_set_size(button, width, height);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_bg_color(button, color, 0);
    lv_obj_set_style_bg_opa(
        button, LV_OPA_COVER, 0
    );
    lv_obj_set_style_border_width(button, 0, 0);

    lv_obj_t *label = makeLabel(
        button, text, 14, WHITE
    );

    lv_obj_center(label);

    return button;
}

static void showDetails(int index) {
    if (index < 0 || index >= entryCount) return;

    const PicoStorage::FileInfo &info = entries[index];

    char message[320];

    snprintf(
        message,
        sizeof(message),
        "Name: %s\nPath: %s\nType: %s\nSize: %llu bytes",
        info.name,
        info.path,
        info.isDirectory ? "Folder" : "File",
        (unsigned long long)info.size
    );

    if (detailsLabel) {
        lv_label_set_text(detailsLabel, message);
    }
}

static void entryEvent(lv_event_t *event) {
    if (lv_event_get_code(event) != LV_EVENT_CLICKED) {
        return;
    }

    int index = (int)(intptr_t)
        lv_event_get_user_data(event);

    if (index < 0 || index >= entryCount) return;

    if (entries[index].isDirectory) {
        snprintf(
            currentPath,
            sizeof(currentPath),
            "%s",
            entries[index].path
        );

        renderList();
    } else {
        showDetails(index);
    }
}

static void refreshEvent(lv_event_t *event) {
    (void)event;
    renderList();
}

static void parentEvent(lv_event_t *event) {
    (void)event;

    if (strcmp(currentPath, "/PICO") == 0) {
        return;
    }

    char *lastSlash = strrchr(currentPath, '/');

    if (lastSlash && lastSlash != currentPath) {
        *lastSlash = '\0';
    } else {
        snprintf(currentPath, sizeof(currentPath), "/PICO");
    }

    renderList();
}

static void renderList() {
    if (!content) return;

    lv_obj_clean(content);
    detailsLabel = nullptr;

    if (!PicoStorage::isReady()) {
        makeLabel(
            content,
            "SD Card is not ready.",
            16,
            MUTED
        );
        return;
    }

    lv_obj_t *toolbar = lv_obj_create(content);

    lv_obj_set_size(toolbar, 250, 42);
    lv_obj_set_style_bg_opa(
        toolbar, LV_OPA_TRANSP, 0
    );
    lv_obj_set_style_border_width(toolbar, 0, 0);
    lv_obj_set_style_pad_all(toolbar, 0, 0);

    lv_obj_t *refresh = makeButton(
        toolbar, "REFRESH", 110, 38, BLUE
    );

    lv_obj_align(
        refresh, LV_ALIGN_RIGHT_MID, 0, 0
    );

    lv_obj_add_event_cb(
        refresh,
        refreshEvent,
        LV_EVENT_CLICKED,
        nullptr
    );

    if (strcmp(currentPath, "/PICO") != 0) {
        lv_obj_t *back = makeButton(
            toolbar, "BACK", 110, 38, GREEN
        );

        lv_obj_align(
            back, LV_ALIGN_LEFT_MID, 0, 0
        );

        lv_obj_add_event_cb(
            back,
            parentEvent,
            LV_EVENT_CLICKED,
            nullptr
        );
    }

    lv_obj_t *pathLabel = makeLabel(
        content,
        currentPath,
        14,
        MUTED
    );

    lv_obj_set_width(pathLabel, 250);
    lv_label_set_long_mode(
        pathLabel, LV_LABEL_LONG_WRAP
    );

    int count = PicoStorage::getEntryCount(currentPath);

    if (count < 0) {
        makeLabel(
            content,
            "Cannot open this folder.",
            14,
            MUTED
        );
        return;
    }

    entryCount = count;

    if (entryCount > 40) {
        entryCount = 40;
    }

    if (entryCount == 0) {
        makeLabel(
            content,
            "This folder is empty.",
            16,
            MUTED
        );
    }

    for (int i = 0; i < entryCount; i++) {
        if (!PicoStorage::getEntry(
            currentPath,
            i,
            entries[i]
        )) {
            continue;
        }

        char rowText[110];

        snprintf(
            rowText,
            sizeof(rowText),
            "%s  %s",
            entries[i].isDirectory ? "[FOLDER]" : "[FILE]",
            entries[i].name
        );

        lv_obj_t *row = lv_button_create(content);

        lv_obj_set_size(row, 250, 48);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_bg_color(row, WHITE, 0);
        lv_obj_set_style_bg_opa(
            row, LV_OPA_COVER, 0
        );
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_color(
            row, BORDER, 0
        );

        lv_obj_t *name = makeLabel(
            row, rowText, 14, TEXT
        );

        lv_obj_set_width(name, 226);
        lv_label_set_long_mode(
            name, LV_LABEL_LONG_DOT
        );
        lv_obj_center(name);

        lv_obj_add_event_cb(
            row,
            entryEvent,
            LV_EVENT_CLICKED,
            (void *)(intptr_t)i
        );
    }

    lv_obj_t *detailsCard = lv_obj_create(content);

    lv_obj_set_size(detailsCard, 250, 110);
    lv_obj_set_style_radius(detailsCard, 14, 0);
    lv_obj_set_style_bg_color(
        detailsCard, BG, 0
    );
    lv_obj_set_style_bg_opa(
        detailsCard, LV_OPA_COVER, 0
    );
    lv_obj_set_style_border_color(
        detailsCard, BORDER, 0
    );
    lv_obj_set_style_border_width(
        detailsCard, 1, 0
    );

    detailsLabel = makeLabel(
        detailsCard,
        "Tap a file to view its details.",
        14,
        TEXT
    );

    lv_obj_set_width(detailsLabel, 226);
    lv_label_set_long_mode(
        detailsLabel, LV_LABEL_LONG_WRAP
    );

    lv_obj_align(
        detailsLabel,
        LV_ALIGN_TOP_LEFT,
        4,
        4
    );

    if (count > 40) {
        makeLabel(
            content,
            "Showing first 40 items.",
            14,
            MUTED
        );
    }
}

void show(lv_obj_t *parent) {
    snprintf(
        currentPath,
        sizeof(currentPath),
        "/PICO"
    );

    content = lv_obj_create(parent);

    lv_obj_set_width(content, 278);
    lv_obj_set_height(content, LV_SIZE_CONTENT);

    lv_obj_set_style_radius(content, 16, 0);
    lv_obj_set_style_bg_color(content, WHITE, 0);
    lv_obj_set_style_bg_opa(
        content, LV_OPA_COVER, 0
    );
    lv_obj_set_style_border_color(
        content, BORDER, 0
    );
    lv_obj_set_style_border_width(content, 1, 0);
    lv_obj_set_style_pad_all(content, 10, 0);
    lv_obj_set_style_pad_row(content, 8, 0);

    lv_obj_set_flex_flow(
        content,
        LV_FLEX_FLOW_COLUMN
    );

    renderList();
}

}
