/*
 * Purpose: Builds the Console Macros tab grid and the Terminal-only quick command row.
 * Ownership: Creates children under the caller's parent; static grid/toggle refs only.
 * Threading: Single UI thread; clicks submit gcode intents through ps_ui_intent.
 * Lifetime: Macro button labels own their name text; widgets are LVGL-owned.
 * Related: ui/screens/ps_console.c, ps_console_macros.h, ps_console_commands.h
 */
#include "ui/screens/ps_console_macros.h"

#include <string.h>
#include <strings.h>

#include "config/ps_policy.h"
#include "m3_tpl_search_bar.h"
#include "ui/screens/ps_text_keyboard.h"
#include "ui/widgets/ps_ui_widgets.h"

#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_console_autocomplete.h"
#include "ui/screens/ps_console_commands.h"

#define MACRO_NAME_OFFSET 12

static bool s_show_internal;
static lv_obj_t *s_grid;
static lv_obj_t *s_toggle;
static lv_obj_t *s_search;
static m3_tpl_search_bar_state_t *s_search_bar;
static lv_obj_t *s_kb_toggle;

static void quick_pick(lv_event_t *e) {
    lv_obj_t *input = lv_event_get_user_data(e);
    lv_obj_t *chip = lv_event_get_current_target(e);
    lv_obj_t *label = lv_obj_get_child(chip, 0);
    if (!input || !label)
        return;
    lv_textarea_set_text(input, lv_label_get_text(label));
}

static void quick_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    lv_obj_t *row = lv_observer_get_target_obj(observer);
    lv_obj_t *input = lv_observer_get_user_data(observer);
    const char *names[PS_CONSOLE_QUICK_MAX];
    uint8_t count = ps_console_commands_rank(ps_ui_model_get(), names);
    while (lv_obj_get_child_count(row) > count)
        lv_obj_delete(lv_obj_get_child(row, -1));
    for (uint8_t i = 0; i < count; i++) {
        lv_obj_t *chip = lv_obj_get_child(row, i);
        if (chip) {
            lv_obj_t *label = lv_obj_get_child(chip, 0);
            if (label && strcmp(lv_label_get_text(label), names[i]) != 0)
                lv_label_set_text(label, names[i]);
            continue;
        }
        chip = ps_ui_m3_button_create(row, names[i], PS_UI_M3_BUTTON_TONAL);
        if (!chip)
            break;
        lv_obj_set_height(chip, ps_ui_m3_space(8));
        lv_obj_t *label = lv_obj_get_child(chip, 0);
        if (label) {
            lv_obj_remove_local_style_prop(label, LV_STYLE_TEXT_FONT, 0);
            lv_obj_add_style(label, ps_ui_m3_text_style(PS_UI_M3_TEXT_MICRO), 0);
        }
        lv_obj_set_ext_click_area(chip, ps_ui_m3_space(2));
        lv_obj_add_event_cb(chip, quick_pick, LV_EVENT_CLICKED, input);
    }
    ps_console_autocomplete_refresh_quick(row);
}

lv_obj_t *ps_console_quick_row(lv_obj_t *parent, lv_obj_t *input) {
    lv_obj_t *row = ps_ui_row(parent);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, ps_ui_m3_space(9));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(row, true);
    lv_obj_set_scroll_dir(row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(1));
    lv_subject_add_observer_obj(ps_subj_console_commands, quick_changed, row, input);
    return row;
}

static const char *macro_name(const char object[PS_OBJECT_NAME_MAX]) {
    const char *end = memchr(object, 0, PS_OBJECT_NAME_MAX);
    if (!end || end <= object + MACRO_NAME_OFFSET ||
        strncmp(object, "gcode_macro ", MACRO_NAME_OFFSET) != 0)
        return NULL;
    const char *name = object + MACRO_NAME_OFFSET;
    for (const char *p = name; p < end; p++) {
        char c = *p;
        if (!(c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (p != name && c >= '0' && c <= '9')))
            return NULL;
    }
    return name;
}

static int macro_count(const ps_ui_model *model, bool internal) {
    int count = 0;
    for (uint16_t i = 0; model && i < model->caps.object_count && i < PS_MAX_OBJECTS; i++) {
        const char *name = macro_name(model->caps.objects[i]);
        if (name && (name[0] == '_') == internal)
            count++;
    }
    return count;
}

static const char *macro_unavailable(const ps_ui_model *model) {
    if (!model || model->link_state != PS_LINK_LIVE || model->link_stale)
        return "Printer connection unavailable";
    if (!model->control_enabled || !ps_ui_intent_control() || !ps_policy_allow_terminal())
        return PS_UI_TR(read_only_session);
    if (ps_print_state_is_active(model->snap.state))
        return "Macros are available when the printer is idle";
    return "";
}

static void macro_gate(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    const char *reason = macro_unavailable(ps_ui_model_get());
    lv_obj_t *obj = lv_observer_get_target_obj(observer);
    if (lv_observer_get_user_data(observer)) {
        lv_label_set_text(obj, reason);
        lv_obj_set_hidden(obj, !*reason);
    } else {
        lv_obj_set_state(obj, LV_STATE_DISABLED, *reason != '\0');
    }
}

static void macro_bind_gate(lv_obj_t *obj, void *status) {
    lv_subject_add_observer_obj(ps_subj_state, macro_gate, obj, status);
    lv_subject_add_observer_obj(ps_subj_link, macro_gate, obj, status);
}

static bool contains_ci(const char *text, const char *needle) {
    size_t length = strlen(needle);
    for (; *text; text++) {
        if (strncasecmp(text, needle, length) == 0)
            return true;
    }
    return length == 0;
}

static void macro_run(lv_event_t *e) {
    lv_obj_t *btn = lv_event_get_current_target(e);
    lv_obj_t *label = btn ? lv_obj_get_child(btn, 0) : NULL;
    const char *name = label ? lv_label_get_text(label) : NULL;
    if (!name || *macro_unavailable(ps_ui_model_get()))
        return;
    static const char *const risky[] = {"CALIBRATE", "RESTART", "SHUTDOWN", "HOME", "BED_MESH"};
    bool confirm = false;
    for (size_t i = 0; i < sizeof(risky) / sizeof(risky[0]); i++) {
        if (contains_ci(name, risky[i])) {
            confirm = true;
            break;
        }
    }
    (void)ps_ui_intent_submit_console_gcode(name, confirm);
}

static bool macro_add_button(lv_obj_t *grid, const char *name) {
    lv_obj_t *button = ps_ui_m3_button_create(grid, name, PS_UI_M3_BUTTON_TONAL);
    if (!button)
        return false;
    lv_obj_set_size(button, LV_PCT(48), ps_ui_m3_scale_px(48));
    lv_obj_t *label = lv_obj_get_child(button, 0);
    ps_ui_text_font(label, ps_ui_m3_font_base(12));
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(label, LV_PCT(100));
    ps_ui_text_center(label);
    macro_bind_gate(button, NULL);
    if (!lv_obj_add_event_cb(button, macro_run, LV_EVENT_CLICKED, NULL)) {
        lv_obj_delete(button);
        return false;
    }
    return true;
}

static void configure_macro_grid(bool empty) {
    if (!s_grid)
        return;
    if (empty) {
        lv_obj_set_flex_flow(s_grid, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(s_grid, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        lv_obj_set_height(s_grid, 0);
        lv_obj_set_flex_grow(s_grid, 1);
    } else {
        lv_obj_set_flex_flow(s_grid, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_flex_align(s_grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START);
        lv_obj_set_flex_grow(s_grid, 0);
        lv_obj_set_height(s_grid, LV_SIZE_CONTENT);
    }
}

static void rebuild_grid(const ps_ui_model *model) {
    int added = 0;
    if (!s_grid)
        return;
    lv_obj_clean(s_grid);
    configure_macro_grid(false);
    const char *filter = s_search ? lv_textarea_get_text(s_search) : "";
    for (int pass = 0; pass < 2; pass++) {
        bool internal = pass == 1;
        if (internal && !s_show_internal)
            continue;
        for (uint16_t i = 0; model && i < model->caps.object_count && i < PS_MAX_OBJECTS; i++) {
            const char *name = macro_name(model->caps.objects[i]);
            if (name && (name[0] == '_') == internal && contains_ci(name, filter) &&
                macro_add_button(s_grid, name))
                added++;
        }
    }
    if (added == 0) {
        configure_macro_grid(true);
        (void)ps_ui_empty_state(s_grid,
                                *filter ? PS_UI_TR(macro_no_matches) : PS_UI_TR(macro_empty));
    }
}

static void toggle_pressed(lv_event_t *e) {
    (void)e;
    if (macro_count(ps_ui_model_get(), true) == 0)
        return;
    s_show_internal = !s_show_internal;
    ps_ui_m3_button_set_label(s_toggle,
                              s_show_internal ? "Internal macros: On" : "Internal macros: Off");
    ps_ui_m3_button_set_checked(s_toggle, s_show_internal);
    rebuild_grid(ps_ui_model_get());
}

static void macros_deleted(lv_event_t *e) {
    (void)e;
    s_grid = NULL;
    s_toggle = NULL;
    s_search = NULL;
    s_search_bar = NULL;
    s_kb_toggle = NULL;
}

static void search_bar_free(lv_event_t *e) {
    m3_tpl_search_bar_state_t *sb = lv_event_get_user_data(e);
    if (s_search_bar == sb)
        s_search_bar = NULL;
    lv_free(sb);
}

static void search_bar_activate(lv_event_t *e) {
    lv_event_stop_processing(e);
    if (s_kb_toggle)
        lv_obj_send_event(s_kb_toggle, LV_EVENT_CLICKED, NULL);
}

static void search_changed(lv_event_t *e) {
    (void)e;
    if (s_search_bar && s_search) {
        m3_tpl_search_bar_set_query(s_search_bar, lv_textarea_get_text(s_search));
        if (s_search_bar->clock)
            lv_timer_pause(s_search_bar->clock);
    }
    rebuild_grid(ps_ui_model_get());
}

lv_obj_t *ps_console_macros_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    const ps_ui_model *model = ctx->model;
    lv_obj_t *pane = lv_obj_create(parent);
    lv_obj_set_size(pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(pane, true);
    lv_obj_set_scroll_dir(pane, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(pane, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(pane, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(pane, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_transparent(pane);
    ps_ui_pad(pane, 0, ps_ui_m3_space(1), 0);

    lv_obj_t *top = ps_ui_row(pane);
    lv_obj_set_size(top, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(top, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *title =
        ps_ui_label(top, "Printer macros", PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, ps_ui_m3_font_base(12));
    int internal_count = macro_count(model, true);
    if (internal_count > 0) {
        s_toggle = ps_ui_m3_button_create(
            top, s_show_internal ? "Internal macros: On" : "Internal macros: Off",
            PS_UI_M3_BUTTON_TONAL);
        ps_ui_dense(s_toggle);
        lv_obj_set_height(s_toggle, ps_ui_m3_scale_px(36));
        ps_ui_text_font(lv_obj_get_child(s_toggle, 0), ps_ui_m3_font_base(12));
        lv_obj_set_ext_click_area(s_toggle, ps_ui_m3_space(2));
        ps_ui_m3_button_set_checked(s_toggle, s_show_internal);
        lv_obj_add_event_cb(s_toggle, toggle_pressed, LV_EVENT_CLICKED, NULL);
    }

    lv_obj_t *status = ps_ui_caption(pane, "", PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(status, LV_PCT(100));
    macro_bind_gate(status, pane);

    if (macro_count(model, false) + internal_count > 1) {
        lv_obj_t *filter = ps_ui_row(pane);
        lv_obj_set_width(filter, LV_PCT(100));
        ps_ui_pad(filter, 0, 0, ps_ui_m3_space(1));
        m3_tpl_search_bar_state_t *sb = lv_malloc_zeroed(sizeof(*sb));
        if (sb) {
            const m3_tpl_search_bar_cfg_t sb_cfg = {
                .variant = M3_SEARCH_BAR_COLLAPSED,
                .expanded_variant = M3_SEARCH_BAR_COLLAPSED,
                .placeholder = PS_UI_TR(search),
            };
            lv_obj_t *root = m3_tpl_search_bar_create(filter, ps_ui_m3_context(), sb, &sb_cfg);
            if (!root || !lv_obj_add_event_cb(root, search_bar_free, LV_EVENT_DELETE, sb)) {
                m3_tpl_search_bar_destroy(sb);
                lv_free(sb);
            } else {
                int32_t h = ps_ui_m3_scale_px(36);
                s_search_bar = sb;
                if (sb->clock)
                    lv_timer_pause(sb->clock);
                lv_obj_set_flex_grow(root, 1);
                lv_obj_set_width(root, 0);
                lv_obj_set_height(root, h);
                lv_obj_set_height(sb->header, h);
                lv_obj_set_size(sb->leading, h, h);
                lv_obj_set_height(sb->input, h);
                ps_ui_m3_num(root, LV_STYLE_RADIUS, h / 2, 0);
                ps_ui_m3_num(sb->input, LV_STYLE_RADIUS, h / 2, 0);
                lv_obj_set_ext_click_area(sb->input, 6);
                lv_obj_set_ext_click_area(sb->leading, 6);
                lv_obj_add_event_cb(sb->input, search_bar_activate,
                                    LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
                lv_obj_add_event_cb(sb->leading, search_bar_activate,
                                    LV_EVENT_CLICKED | LV_EVENT_PREPROCESS, NULL);
            }
        }
        s_search = lv_textarea_create(filter);
        lv_textarea_set_one_line(s_search, true);
        lv_textarea_set_max_length(s_search, PS_OBJECT_NAME_MAX - MACRO_NAME_OFFSET - 1);
        lv_obj_set_hidden(s_search, true);
        lv_obj_add_event_cb(s_search, search_changed, LV_EVENT_VALUE_CHANGED, NULL);
        s_kb_toggle = ps_text_keyboard_toggle_button(filter, pane, s_search);
    }

    s_grid = lv_obj_create(pane);
    lv_obj_set_width(s_grid, LV_PCT(100));
    lv_obj_set_height(s_grid, LV_SIZE_CONTENT);
    lv_obj_set_scrollable(s_grid, false);
    lv_obj_set_flex_flow(s_grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(s_grid, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_transparent(s_grid);
    ps_ui_pad(s_grid, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));
    rebuild_grid(model);
    if (!lv_obj_add_event_cb(pane, macros_deleted, LV_EVENT_DELETE, NULL)) {
        s_grid = NULL;
        s_toggle = NULL;
        s_search = NULL;
        lv_obj_delete(pane);
        return NULL;
    }
    return pane;
}
