#include "ui/screens/ps_console_terminal.h"
#include "config/ps_policy.h"
#include "m3_ime_bridge.h"
#include "m3_tpl_scroll_field.h"
#include "m3_tpl_text_field.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_console_autocomplete.h"
#include "ui/screens/ps_console_macros.h"
#include "ui/screens/ps_text_keyboard.h"
#include "ui/widgets/ps_ui_widgets.h"
#include <ctype.h>
#include <stdio.h>
#include <string.h>
typedef struct terminal_history {
    uint32_t sequence;
    uint32_t cleared_through;
    uint8_t count;
    bool cleared;
    ps_console_direction direction;
} terminal_history;
typedef struct terminal_anchor {
    int32_t index;
    int32_t offset;
} terminal_anchor;
typedef struct terminal_input_state {
    m3_tpl_text_field_state_t field;
    m3_ime_bridge_t ime;
    uint64_t ime_session;
    lv_obj_t *mirror;
    bool syncing;
} terminal_input_state;
static lv_obj_t *s_log_box;
static lv_obj_t *s_input;
static lv_obj_t *s_keyboard;
static lv_obj_t *s_send;
static bool s_auto_scroll = true;
static terminal_history s_history;
void ps_console_terminal_reset(void) {
    s_log_box = s_input = s_keyboard = s_send = NULL;
    s_history = (terminal_history){0};
}
bool ps_console_terminal_follows(const lv_obj_t *obj) {
    return obj && obj == s_log_box && s_auto_scroll;
}
static void follow_latest(lv_obj_t *box) {
    int32_t edge = s_history.direction == PS_CONSOLE_BOTTOM_TO_TOP ? 0 : LV_COORD_MAX;
    lv_obj_scroll_to_y(box, edge, LV_ANIM_OFF);
}
static void log_layout_changed(lv_event_t *e) {
    lv_obj_t *box = lv_event_get_current_target(e);
    if (ps_console_terminal_follows(box))
        follow_latest(box);
}
static uint32_t entry_age(ps_console_direction direction, uint8_t count, uint32_t index) {
    return direction == PS_CONSOLE_BOTTOM_TO_TOP ? index : count - 1u - index;
}
static terminal_anchor capture_anchor(lv_obj_t *box, const terminal_history *next) {
    terminal_anchor anchor = {.index = -1};
    lv_area_t viewport;
    lv_obj_get_content_coords(box, &viewport);
    for (uint32_t i = 0; i < s_history.count; i++) {
        uint32_t sequence = s_history.sequence - entry_age(s_history.direction, s_history.count, i);
        uint32_t age = next->sequence - sequence;
        lv_area_t row;
        lv_obj_get_coords(lv_obj_get_child(box, (int32_t)i), &row);
        if (row.y2 < viewport.y1 || age >= next->count)
            continue;
        if (row.y1 > viewport.y2)
            break;
        anchor.index = (int32_t)entry_age(next->direction, next->count, age);
        anchor.offset = row.y1 - viewport.y1;
        break;
    }
    return anchor;
}
static void render_log(lv_obj_t *box, const ps_ui_model *model) {
    terminal_history next = s_history;
    uint8_t count = LV_MIN(model->console_count, PS_UI_CONSOLE_LINES);
    next.sequence = model->console_seq;
    next.direction = model->console_direction;
    next.cleared = next.cleared && next.sequence - next.cleared_through < count;
    next.count = next.cleared ? (uint8_t)(next.sequence - next.cleared_through) : count;
    uint32_t rows = next.count ? next.count : 1;
    terminal_anchor anchor = {.index = -1};
    if (!s_auto_scroll && s_history.count && next.count) {
        lv_obj_update_layout(box);
        anchor = capture_anchor(box, &next);
    }
    while (lv_obj_get_child_count(box) > rows)
        lv_obj_delete(lv_obj_get_child(box, -1));
    for (uint32_t i = 0; i < rows; i++) {
        const char *text;
        if (next.count) {
            uint32_t age = entry_age(next.direction, next.count, i);
            text = model->console[count - 1u - age];
        } else if (next.cleared) {
            text = "";
        } else {
            text = model->link_state == PS_LINK_LIVE ? PS_UI_TR(console_empty)
                                                     : PS_UI_TR(console_waiting);
        }
        lv_obj_t *label = lv_obj_get_child(box, (int32_t)i);
        if (!label) {
            label = ps_ui_label(box, text, PS_UI_M3_TEXT_MICRO, PS_UI_M3_ROLE_ON_SURFACE);
            lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
            lv_obj_set_size(label, LV_PCT(100), LV_SIZE_CONTENT);
        } else if (strcmp(lv_label_get_text(label), text) != 0) {
            lv_label_set_text(label, text);
        }
    }
    bool had_history = s_history.count != 0;
    s_history = next;
    lv_obj_update_layout(box);
    if (s_auto_scroll || !had_history || !next.count) {
        follow_latest(box);
    } else if (anchor.index >= 0) {
        lv_area_t row, viewport;
        lv_obj_get_content_coords(box, &viewport);
        lv_obj_get_coords(lv_obj_get_child(box, anchor.index), &row);
        int32_t y = lv_obj_get_scroll_y(box) + row.y1 - viewport.y1 - anchor.offset;
        lv_obj_scroll_to_y(box, y, LV_ANIM_OFF);
    } else {
        int32_t edge = next.direction == PS_CONSOLE_BOTTOM_TO_TOP ? LV_COORD_MAX : 0;
        lv_obj_scroll_to_y(box, edge, LV_ANIM_OFF);
    }
}
static bool send_available(const char *text) {
    while (text && isspace((unsigned char)*text))
        text++;
    return text && *text && ps_policy_allow_terminal() && ps_ui_intent_control() &&
           ps_ui_model_get()->link_state == PS_LINK_LIVE;
}
static void sync_send(void) {
    if (s_send && s_input)
        lv_obj_set_state(s_send, LV_STATE_DISABLED, !send_available(lv_textarea_get_text(s_input)));
}
static bool terminal_ime_commit(void *user, const char *text) {
    terminal_input_state *st = user;
    if (!st || !st->field.root || !text)
        return false;
    m3_tpl_text_field_select(&st->field, 0, st->field.length);
    if (st->field.anchor == st->field.cursor && !*text)
        return true;
    return m3_tpl_text_field_replace_selection(&st->field, text);
}
static void terminal_text_changed(const char *text, void *user) {
    terminal_input_state *st = user;
    if (!st || st->syncing || !st->mirror)
        return;
    st->syncing = true;
    lv_textarea_set_text(st->mirror, text ? text : "");
    st->syncing = false;
    sync_send();
}
static void terminal_mirror_changed(lv_event_t *e) {
    terminal_input_state *st = lv_event_get_user_data(e);
    if (!st || st->syncing || !st->field.root) {
        sync_send();
        return;
    }
    const char *text = lv_textarea_get_text(st->mirror);
    st->syncing = true;
    if (st->ime_session) {
        (void)m3_ime_bridge_commit(&st->ime, st->ime_session, text ? text : "");
    } else {
        m3_tpl_text_field_select(&st->field, 0, st->field.length);
        if (st->field.anchor != st->field.cursor || (text && *text))
            (void)m3_tpl_text_field_replace_selection(&st->field, text ? text : "");
    }
    st->syncing = false;
    sync_send();
}
static void terminal_mirror_focus(lv_event_t *e) {
    terminal_input_state *st = lv_event_get_user_data(e);
    if (!st || !st->field.root)
        return;
    bool focused = lv_event_get_code(e) == LV_EVENT_FOCUSED;
    if (focused) {
        (void)lv_obj_send_event(st->field.root, LV_EVENT_FOCUSED, NULL);
        if (!st->ime_session)
            st->ime_session = m3_ime_bridge_open(&st->ime, st->field.root, terminal_ime_commit, st);
    } else {
        m3_ime_bridge_close(&st->ime);
        st->ime_session = 0;
        (void)lv_obj_send_event(st->field.root, LV_EVENT_DEFOCUSED, NULL);
    }
}
static void terminal_field_delete(lv_event_t *e) {
    terminal_input_state *st = lv_event_get_user_data(e);
    if (!st)
        return;
    m3_ime_bridge_close(&st->ime);
    st->ime_session = 0;
    if (st->mirror) {
        lv_obj_remove_event_cb_with_user_data(st->mirror, terminal_mirror_changed, st);
        lv_obj_remove_event_cb_with_user_data(st->mirror, terminal_mirror_focus, st);
        st->mirror = NULL;
    }
    lv_free(st);
}
static void scroll_state_free(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}
static void input_changed(lv_event_t *e) {
    (void)e;
    sync_send();
}
static void style_compact_text_field(m3_tpl_text_field_state_t *tf, int32_t height,
                                     const lv_font_t *font) {
    int32_t line_h = lv_font_get_line_height(font);
    int32_t inset = m3_dp(tf->ctx->density, 16);
    int32_t y = (height - line_h) / 2;
    lv_label_set_text(tf->floating, "");
    lv_obj_set_hidden(tf->floating, true);
    lv_obj_set_hidden(tf->supporting, true);
    ps_ui_m3_num(tf->root, LV_STYLE_MAX_WIDTH, LV_COORD_MAX, 0);
    ps_ui_m3_num(tf->root, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(tf->root, LV_STYLE_PAD_ROW, 0, 0);
    lv_obj_set_ext_draw_size(tf->face, 0);
    lv_obj_set_size(tf->root, LV_PCT(100), height);
    tf->field_height = height;
    lv_obj_set_height(tf->face, height);
    lv_obj_set_height(tf->viewport, line_h);
    ps_ui_m3_num(tf->row, LV_STYLE_PAD_TOP, 0, 0);
    ps_ui_m3_num(tf->row, LV_STYLE_PAD_BOTTOM, 0, 0);
    ps_ui_m3_num(tf->row, LV_STYLE_PAD_LEFT, inset, 0);
    ps_ui_m3_num(tf->row, LV_STYLE_PAD_RIGHT, m3_dp(tf->ctx->density, 12), 0);
    ps_ui_text_font(tf->label, font);
    ps_ui_text_font(tf->value, font);
    ps_ui_m3_num(tf->label, LV_STYLE_MAX_WIDTH, LV_PCT(96), 0);
    lv_label_set_long_mode(tf->label, LV_LABEL_LONG_DOT);
    lv_obj_set_pos(tf->label, inset, y);
    lv_obj_update_layout(tf->root);
}
static lv_obj_t *log_box(lv_obj_t *parent) {
    lv_obj_t *box = lv_obj_create(parent);
    m3_density_t d = ps_ui_m3_context()->density;
    lv_obj_set_size(box, LV_PCT(100), LV_PCT(100));
    lv_obj_set_scrollable(box, true);
    lv_obj_set_scroll_dir(box, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(box, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_transparent(box);
    ps_ui_m3_role(box, LV_STYLE_BG_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT, LV_PART_SCROLLBAR);
    ps_ui_m3_num(box, LV_STYLE_BG_OPA, LV_OPA_60, LV_PART_SCROLLBAR);
    ps_ui_m3_num(box, LV_STYLE_WIDTH, m3_dp(d, 3), LV_PART_SCROLLBAR);
    ps_ui_m3_num(box, LV_STYLE_RADIUS, m3_dp(d, 1.5f), LV_PART_SCROLLBAR);
    ps_ui_m3_num(box, LV_STYLE_PAD_RIGHT, m3_dp(d, 2), LV_PART_SCROLLBAR);
    ps_ui_m3_num(box, LV_STYLE_PAD_TOP, m3_dp(d, 4), LV_PART_SCROLLBAR);
    ps_ui_m3_num(box, LV_STYLE_PAD_BOTTOM, m3_dp(d, 4), LV_PART_SCROLLBAR);
    ps_ui_pad(box, ps_ui_m3_space(1), 0, 0);
    lv_obj_add_event_cb(box, log_layout_changed, LV_EVENT_LAYOUT_CHANGED, NULL);
    return box;
}
static lv_obj_t *log_viewport(lv_obj_t *parent, int32_t min_height) {
    lv_obj_t *host = NULL;
    m3_tpl_scroll_field_state_t *sf = lv_malloc_zeroed(sizeof(*sf));
    if (sf) {
        const m3_tpl_scroll_field_cfg_t cfg = {.empty_text = ""};
        host = m3_tpl_scroll_field_create(parent, ps_ui_m3_context(), sf, &cfg);
        if (!host || !lv_obj_add_event_cb(host, scroll_state_free, LV_EVENT_DELETE, sf)) {
            m3_tpl_scroll_field_destroy(sf);
            lv_free(sf);
            host = NULL;
        } else {
            lv_obj_set_size(host, LV_PCT(100), 0);
            lv_obj_set_flex_grow(host, 1);
            ps_ui_min_height(host, min_height);
            lv_obj_set_scrollable(host, false);
            lv_obj_set_clickable(host, false);
            lv_obj_set_click_focusable(host, false);
            lv_obj_set_hidden(sf->content, true);
            lv_obj_set_hidden(sf->empty, true);
            if (sf->clock)
                lv_timer_pause(sf->clock);
            ps_ui_m3_style_apply_outline(host, PS_UI_M3_ROLE_OUTLINE_VARIANT);
        }
    }
    if (!host) {
        host = lv_obj_create(parent);
        lv_obj_set_size(host, LV_PCT(100), 0);
        lv_obj_set_flex_grow(host, 1);
        ps_ui_min_height(host, min_height);
        lv_obj_set_scrollable(host, false);
        ps_ui_m3_style_apply_bg(host, PS_UI_M3_ROLE_SURFACE_LOW);
        ps_ui_m3_style_apply_outline(host, PS_UI_M3_ROLE_OUTLINE_VARIANT);
        ps_ui_m3_style_apply_shape(host, PS_UI_M3_SHAPE_MD);
        ps_ui_pad(host, 0, 0, 0);
    }
    return log_box(host);
}
static void link_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)observer;
    (void)subject;
    sync_send();
    if (s_log_box && s_history.count == 0 && !s_history.cleared)
        render_log(s_log_box, ps_ui_model_get());
}
static void clear_pressed(lv_event_t *e) {
    (void)e;
    if (!s_log_box)
        return;
    const ps_ui_model *model = ps_ui_model_get();
    s_history.cleared_through = model->console_seq;
    s_history.cleared = true;
    render_log(s_log_box, model);
}
static void scroll_caption(char *out, size_t capacity, bool enabled) {
    snprintf(out, capacity, "%s: %s", PS_UI_TR(console_auto_scroll),
             enabled ? PS_UI_TR(on) : PS_UI_TR(off));
}
static int32_t scroll_width(void) {
    char text[64];
    lv_point_t on, off;
    const lv_font_t *font = ps_ui_m3_font_resolve(ps_ui_m3_font_base(10));
    scroll_caption(text, sizeof(text), true);
    lv_text_get_size(&on, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    scroll_caption(text, sizeof(text), false);
    lv_text_get_size(&off, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return LV_MAX(on.x, off.x) + ps_ui_m3_scale_px(16);
}
static void scroll_changed(bool checked, void *user) {
    lv_obj_t *label = user;
    s_auto_scroll = checked;
    char text[64];
    scroll_caption(text, sizeof(text), s_auto_scroll);
    if (label)
        lv_label_set_text(label, text);
    if (s_auto_scroll && s_log_box) {
        lv_obj_update_layout(s_log_box);
        follow_latest(s_log_box);
    }
}
void ps_console_terminal_tools(lv_obj_t *parent) {
    lv_obj_t *clear = ps_ui_m3_button_create(parent, PS_UI_TR(clear), PS_UI_M3_BUTTON_OUTLINED);
    if (clear) {
        ps_ui_dense(clear);
        lv_obj_set_height(clear, ps_ui_m3_scale_px(32));
        lv_obj_set_ext_click_area(clear, ps_ui_m3_space(2));
        ps_ui_text_font(lv_obj_get_child(clear, 0), ps_ui_m3_font_base(10));
        lv_obj_add_event_cb(clear, clear_pressed, LV_EVENT_CLICKED, NULL);
    }

    m3_tpl_switch_cfg_t cfg = {.checked = s_auto_scroll, .change = scroll_changed};
    m3_tpl_switch_state_t *state;
    lv_obj_t *scroll = ps_ui_m3_switch_create(parent, &cfg, &state);
    if (!scroll)
        return;
    char text[64];
    scroll_caption(text, sizeof(text), s_auto_scroll);
    lv_obj_t *label =
        ps_ui_m3_label_create(scroll, text, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_ON_SURFACE);
    if (label) {
        int32_t offset = m3_dp(ps_ui_m3_context()->density, 56);
        lv_obj_set_width(scroll, offset + scroll_width());
        ps_ui_text_font(label, ps_ui_m3_font_base(10));
        lv_obj_align(label, LV_ALIGN_LEFT_MID, offset, 0);
        cfg.user = label;
        m3_tpl_switch_sync(state, &cfg);
    }
}
static void send_pressed(lv_event_t *e) {
    lv_obj_t *input = lv_event_get_user_data(e);
    const char *text = input ? lv_textarea_get_text(input) : NULL;
    if (!send_available(text))
        return;
    (void)ps_ui_intent_submit_console_gcode(text, true);
}
static void keyboard_toggled(lv_event_t *e) {
    (void)e;
    if (!s_keyboard)
        return;
    bool show = lv_obj_is_hidden(s_keyboard);
    lv_obj_t *pane = lv_obj_get_parent(s_keyboard);
    lv_obj_set_hidden(s_keyboard, !show);
    lv_obj_update_layout(pane);
    if (show) {
        if (s_input)
            lv_textarea_set_cursor_pos(s_input, LV_TEXTAREA_CURSOR_LAST);
        lv_obj_scroll_to_y(pane, LV_COORD_MAX, LV_ANIM_OFF);
    } else {
        lv_obj_scroll_to_y(pane, 0, LV_ANIM_OFF);
    }
}
static void console_changed(lv_observer_t *observer, lv_subject_t *subject) {
    (void)subject;
    render_log(lv_observer_get_target_obj(observer), ps_ui_model_get());
}
lv_obj_t *ps_console_terminal_pane(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *pane = ps_ui_col(parent);
    (void)ctx;
    lv_obj_set_size(pane, LV_PCT(100), 0);
    lv_obj_set_flex_grow(pane, 1);
    lv_obj_set_scrollable(pane, true);
    lv_obj_set_scroll_dir(pane, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(pane, LV_SCROLLBAR_MODE_OFF);
    ps_ui_pad(pane, 0, ps_ui_m3_space(1), 0);
    const lv_font_t *log_font = ps_ui_m3_font_resolve(ps_ui_m3_font_base(10));
    s_log_box = log_viewport(pane, lv_font_get_line_height(log_font) + ps_ui_m3_space(2));
    lv_obj_t *row = ps_ui_row(pane);
    int32_t field_h = ps_ui_m3_scale_px(36);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_height(row, field_h);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, 0, 0, ps_ui_m3_space(1));
    lv_obj_t *field = lv_obj_create(row);
    lv_obj_remove_style_all(field);
    lv_obj_set_width(field, 0);
    lv_obj_set_flex_grow(field, 1);
    lv_obj_set_height(field, field_h);
    lv_obj_set_scrollable(field, false);
    const char *placeholder = "Send G-code (G28, M105, PID_CALIBRATE)";
    const lv_font_t *input_font = ps_ui_m3_font_resolve(ps_ui_m3_font_base(12));
    lv_obj_t *input = lv_textarea_create(field);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_placeholder_text(input, placeholder);
    lv_obj_set_size(input, LV_PCT(100), LV_PCT(100));
    ps_ui_text_font(input, input_font);
    lv_obj_set_ext_click_area(input, ps_ui_m3_scale_px(10));
    terminal_input_state *st = lv_malloc_zeroed(sizeof(*st));
    if (st) {
        const m3_tpl_text_field_cfg_t tf_cfg = {
            .variant = M3_TEXT_FIELD_OUTLINED,
            .label = placeholder,
            .changed = terminal_text_changed,
            .user = st,
        };
        lv_obj_t *tf_root =
            m3_tpl_text_field_create(field, ps_ui_m3_context(), &st->field, &tf_cfg);
        if (!tf_root || !lv_obj_add_event_cb(tf_root, terminal_field_delete, LV_EVENT_DELETE, st)) {
            m3_tpl_text_field_destroy(&st->field);
            lv_free(st);
            ps_ui_input_style(input);
        } else {
            st->mirror = input;
            style_compact_text_field(&st->field, field_h, input_font);
            ps_ui_transparent(input);
            ps_ui_m3_num(input, LV_STYLE_OPA, LV_OPA_TRANSP, LV_PART_MAIN);
            ps_ui_m3_num(input, LV_STYLE_TEXT_OPA, LV_OPA_TRANSP, LV_PART_MAIN);
            ps_ui_m3_num(input, LV_STYLE_TEXT_OPA, LV_OPA_TRANSP, LV_PART_TEXTAREA_PLACEHOLDER);
            ps_ui_m3_num(input, LV_STYLE_BG_OPA, LV_OPA_TRANSP, LV_PART_CURSOR);
            lv_obj_move_foreground(input);
            lv_obj_add_event_cb(input, terminal_mirror_changed, LV_EVENT_VALUE_CHANGED, st);
            lv_obj_add_event_cb(input, terminal_mirror_focus, LV_EVENT_FOCUSED, st);
            lv_obj_add_event_cb(input, terminal_mirror_focus, LV_EVENT_DEFOCUSED, st);
        }
    } else {
        ps_ui_input_style(input);
    }
    s_input = input;
    lv_obj_t *kb = ps_ui_m3_button_create(row, LV_SYMBOL_KEYBOARD, PS_UI_M3_BUTTON_OUTLINED);
    ps_ui_dense(kb);
    ps_ui_compact_button(kb, ps_ui_m3_scale_px(32));
    lv_obj_set_width(kb, ps_ui_m3_scale_px(40));
    lv_obj_set_ext_click_area(kb, ps_ui_m3_space(2));
    lv_obj_add_event_cb(kb, keyboard_toggled, LV_EVENT_CLICKED, NULL);
    lv_obj_t *send = ps_ui_m3_button_create(row, PS_UI_TR(console_send), PS_UI_M3_BUTTON_PILL);
    ps_ui_dense(send);
    lv_obj_set_height(send, ps_ui_m3_scale_px(32));
    lv_obj_set_ext_click_area(send, ps_ui_m3_space(2));
    if (lv_obj_get_child(send, 0)) {
        ps_ui_m3_role(lv_obj_get_child(send, 0), LV_STYLE_TEXT_COLOR,
                      PS_UI_M3_ROLE_ON_SURFACE_VARIANT, LV_STATE_DISABLED);
        ps_ui_m3_num(lv_obj_get_child(send, 0), LV_STYLE_TEXT_OPA, LV_OPA_COVER, LV_STATE_DISABLED);
    }
    lv_obj_t *send_face = ps_ui_m3_button_face(send);
    if (send_face) {
        ps_ui_m3_role(send_face, LV_STYLE_BORDER_COLOR, PS_UI_M3_ROLE_OUTLINE_VARIANT,
                      LV_STATE_DISABLED);
        ps_ui_m3_num(send_face, LV_STYLE_BORDER_WIDTH, 1, LV_STATE_DISABLED);
        ps_ui_m3_num(send_face, LV_STYLE_BORDER_OPA, LV_OPA_COVER, LV_STATE_DISABLED);
    }
    lv_obj_add_event_cb(send, send_pressed, LV_EVENT_CLICKED, input);
    lv_obj_add_event_cb(input, send_pressed, LV_EVENT_READY, input);
    s_send = send;
    lv_obj_add_event_cb(input, input_changed, LV_EVENT_VALUE_CHANGED, NULL);
    lv_subject_add_observer_obj(ps_subj_link, link_changed, send, NULL);
    sync_send();
    lv_obj_t *quick = ps_console_quick_row(pane, input);
    lv_obj_move_to_index(quick, 1);
    lv_obj_t *suggest = ps_console_autocomplete_create(pane, input, quick);
    lv_obj_move_to_index(suggest, 2);
    s_keyboard = ps_text_keyboard(pane, input);
    if (s_keyboard) {
        lv_obj_set_width(s_keyboard, LV_PCT(100));
        lv_obj_set_hidden(s_keyboard, true);
    }
    lv_subject_add_observer_obj(ps_subj_console, console_changed, s_log_box, NULL);
    return pane;
}
