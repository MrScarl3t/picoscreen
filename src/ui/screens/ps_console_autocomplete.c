/*
 * Purpose: Provides prefix-matched, tappable G-code completions in a fixed-height console row.
 * Ownership: Creates row/chip children under the caller's parent; static pointers are module-local.
 * Threading: Single UI thread only; callbacks mutate the attached textarea inline.
 * Lifetime: Chip children are replaced on match changes; the quick row shares their slot.
 * Related: ui/screens/ps_console_autocomplete.h, ui/screens/ps_console.c, ui/widgets/ps_ui_button.h
 */
#include "ui/screens/ps_console_autocomplete.h"

#include <stdint.h>
#include <string.h>

#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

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
    "GET_POSITION",
    "QUERY_ENDSTOPS",
    "QUERY_PROBE",
};

static const char *const s_default_commands[] = {
    "STATUS", "M105", "GET_POSITION", "QUERY_ENDSTOPS", "QUERY_PROBE", "HELP",
};

static lv_obj_t *s_row;
static lv_obj_t *s_defaults;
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

bool ps_console_autocomplete_is_command(const char *name) {
    for (size_t i = 0; i < sizeof(s_commands) / sizeof(s_commands[0]); i++) {
        if (strcmp(s_commands[i], name) == 0)
            return true;
    }
    return false;
}

static void show_suggestions(bool show) {
    if (s_quick) {
        bool have_ranked = lv_obj_get_child_count(s_quick) != 0;
        lv_obj_set_hidden(s_quick, show || !have_ranked);
        lv_obj_set_hidden(s_defaults, show || have_ranked);
        lv_obj_set_hidden(s_row, !show);
    }
}

void ps_console_autocomplete_refresh_quick(lv_obj_t *quick) {
    if (s_row && quick == s_quick)
        show_suggestions(!lv_obj_is_hidden(s_row));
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
    s_defaults = NULL;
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

static void add_chip(lv_obj_t *row, const char *command, int32_t height) {
    lv_obj_t *chip = ps_ui_m3_button_create(row, command, PS_UI_M3_BUTTON_TONAL);
    if (!chip)
        return;
    lv_obj_set_height(chip, height);
    lv_obj_t *label = lv_obj_get_child(chip, 0);
    if (label) {
        lv_obj_remove_local_style_prop(label, LV_STYLE_TEXT_FONT, 0);
        lv_obj_add_style(label, ps_ui_m3_text_style(PS_UI_M3_TEXT_MICRO), 0);
    }
    int32_t target = ps_ui_m3_scale_px(48);
    int32_t ext = ps_ui_m3_space(2);
    if (height + 2 * ext < target)
        ext = (target - height + 1) / 2;
    lv_obj_set_ext_click_area(chip, ext);
    lv_obj_add_event_cb(chip, suggest_clicked, LV_EVENT_CLICKED, (void *)command);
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
    for (uint8_t i = 0; i < count; i++)
        add_chip(s_row, matches[i], 26);
}

static void input_changed(lv_event_t *e) {
    (void)e;
    if (!s_suppress)
        update_suggestions();
}

static lv_obj_t *chips_row(lv_obj_t *parent, int32_t height) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, height);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, true);
    lv_obj_set_scroll_dir(row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(1));
    return row;
}

lv_obj_t *ps_console_autocomplete_create(lv_obj_t *parent, lv_obj_t *textarea, lv_obj_t *quick) {
    ps_console_autocomplete_reset();
    s_textarea = textarea;
    s_quick = quick;
    s_row = chips_row(parent, quick ? ps_ui_m3_space(9) : ps_ui_m3_scale_px(30));
    if (quick) {
        /* Keep the standard shortcuts available until there is useful command history. */
        s_defaults = chips_row(parent, ps_ui_m3_space(9));
        lv_obj_move_to_index(s_defaults, lv_obj_get_index(quick) + 1);
        for (size_t i = 0; i < sizeof(s_default_commands) / sizeof(s_default_commands[0]); i++)
            add_chip(s_defaults, s_default_commands[i], ps_ui_m3_space(8));
    }
    lv_obj_add_event_cb(s_row, row_deleted, LV_EVENT_DELETE, NULL);
    if (textarea)
        lv_obj_add_event_cb(textarea, input_changed, LV_EVENT_VALUE_CHANGED, NULL);
    show_suggestions(false);
    return s_row;
}
