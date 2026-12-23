/*
 * Purpose: Provides prefix-matched, tappable G-code completions in a fixed-height console row.
 * Ownership: Creates row/chip children under the caller's parent; static pointers are module-local.
 * Threading: Single UI thread only; callbacks mutate the attached textarea inline.
 * Lifetime: Chip children are replaced on match changes; the quick row shares their slot.
 * Related: ui/screens/ps_console_autocomplete.h, ui/screens/ps_console.c, m3e/m3e_button.h
 */
#include "ui/screens/ps_console_autocomplete.h"

#include <stdint.h>
#include <string.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui_util.h"

#define SUGGEST_MAX 5

static const char *const s_commands[] = {
    "G28",
    "G1",
    "G0",
    "G90",
    "G91",
    "M104",
    "M105",
    "M109",
    "M140",
    "M190",
    "M106",
    "M107",
    "M114",
    "STATUS",
    "HELP",
    "PID_CALIBRATE",
    "BED_MESH_CALIBRATE",
    "BED_MESH_CLEAR",
    "BED_MESH_PROFILE",
    "SET_PRESSURE_ADVANCE",
    "SET_VELOCITY_LIMIT",
    "MPC_SET",
    "EXCLUDE_OBJECT",
};

static lv_obj_t *s_row;
static lv_obj_t *s_textarea;
static lv_obj_t *s_quick;
static bool s_suppress;

static char lower_char(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static bool prefix_ci(const char *text, const char *command) {
    while (*text) {
        if (*command == '\0' || lower_char(*text) != lower_char(*command))
            return false;
        text++;
        command++;
    }
    return true;
}

static bool equal_ci(const char *a, const char *b) {
    while (*a && *b) {
        if (lower_char(*a) != lower_char(*b))
            return false;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static void show_suggestions(bool show) {
    if (s_quick) {
        lv_obj_set_hidden(s_quick, show);
        lv_obj_set_hidden(s_row, !show);
    }
}

static void clear_chips(void) {
    if (s_row) {
        lv_obj_clean(s_row);
        show_suggestions(false);
    }
}

static void row_deleted(lv_event_t *e) {
    (void)e;
    ps_console_autocomplete_reset();
}

void ps_console_autocomplete_reset(void) {
    s_row = NULL;
    s_textarea = NULL;
    s_quick = NULL;
    s_suppress = false;
}

static void suggest_clicked(lv_event_t *e) {
    const char *command = lv_event_get_user_data(e);
    if (!s_textarea || !command)
        return;
    s_suppress = true;
    lv_textarea_set_text(s_textarea, command);
    s_suppress = false;
    lv_textarea_set_cursor_pos(s_textarea, LV_TEXTAREA_CURSOR_LAST);
    lv_obj_add_state(s_textarea, LV_STATE_FOCUSED);
    if (s_row) {
        show_suggestions(false);
        uint32_t count = lv_obj_get_child_count(s_row);
        for (uint32_t i = 0; i < count; i++)
            lv_obj_delete_async(lv_obj_get_child(s_row, (int32_t)i));
    }
}

static void update_suggestions(void) {
    const char *raw;
    const char *text;
    const char *matches[SUGGEST_MAX];
    uint8_t count = 0;
    bool exact = false;
    if (!s_row || !s_textarea)
        return;
    raw = lv_textarea_get_text(s_textarea);
    text = raw ? raw : "";
    while (*text == ' ')
        text++;
    if (*text == '\0' || strchr(text, ' ') != NULL) {
        clear_chips();
        return;
    }
    for (size_t i = 0; i < sizeof(s_commands) / sizeof(s_commands[0]); i++) {
        const char *command = s_commands[i];
        if (!prefix_ci(text, command))
            continue;
        if (equal_ci(text, command)) {
            exact = true;
            break;
        }
        if (count < SUGGEST_MAX)
            matches[count++] = command;
    }
    if (exact || count == 0) {
        clear_chips();
        return;
    }
    clear_chips();
    show_suggestions(true);
    lv_obj_scroll_to_x(s_row, 0, LV_ANIM_OFF);
    for (uint8_t i = 0; i < count; i++) {
        lv_obj_t *chip = m3e_button_create(s_row, matches[i], M3E_BUTTON_TONAL);
        lv_obj_set_height(chip, 26);
        ps_ui_text_font(lv_obj_get_child(chip, 0), &lv_font_montserrat_10);
        lv_obj_set_ext_click_area(chip, 8);
        lv_obj_add_event_cb(chip, suggest_clicked, LV_EVENT_CLICKED, (void *)matches[i]);
    }
}

static void input_changed(lv_event_t *e) {
    (void)e;
    if (!s_suppress)
        update_suggestions();
}

lv_obj_t *ps_console_autocomplete_create(lv_obj_t *parent, lv_obj_t *textarea, lv_obj_t *quick) {
    ps_console_autocomplete_reset();
    s_textarea = textarea;
    s_quick = quick;
    s_row = ps_ui_row(parent);
    lv_obj_set_width(s_row, LV_PCT(100));
    lv_obj_set_height(s_row, quick ? m3e_space(9) : m3e_scale_px(30));
    lv_obj_set_flex_align(s_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(s_row, true);
    lv_obj_set_scroll_dir(s_row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(s_row, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(s_row, 0, 0, 4);
    lv_obj_add_event_cb(s_row, row_deleted, LV_EVENT_DELETE, NULL);
    if (textarea)
        lv_obj_add_event_cb(textarea, input_changed, LV_EVENT_VALUE_CHANGED, NULL);
    show_suggestions(false);
    return s_row;
}
