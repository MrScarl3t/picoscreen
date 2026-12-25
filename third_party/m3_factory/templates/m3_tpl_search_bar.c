#include "m3_tpl_search_bar.h"

#include <math.h>
#include <string.h>

enum { DOCKED_MAX_ROWS = 4 };

static bool expanded(m3_search_bar_variant_t variant) {
    return variant != M3_SEARCH_BAR_COLLAPSED;
}

static bool continuation(unsigned char byte) {
    return (byte & 192U) == 128U;
}

static size_t previous_letter(const char *query, size_t offset) {
    if (offset > 0) {
        do {
            --offset;
        } while (offset > 0 && continuation((unsigned char)query[offset]));
    }
    return offset;
}

static size_t next_letter(const char *query, size_t offset) {
    if (query[offset] != '\0') {
        do {
            ++offset;
        } while (continuation((unsigned char)query[offset]));
    }
    return offset;
}

static unsigned char folded(unsigned char byte) {
    if (byte >= 'A' && byte <= 'Z') {
        return (unsigned char)(byte + ('a' - 'A'));
    }
    return byte;
}

static bool matches(const char *text, const char *query) {
    if (query[0] == '\0') {
        return true;
    }
    for (const char *start = text; *start != '\0'; ++start) {
        const char *candidate = start;
        const char *needle = query;
        while (*candidate != '\0' && *needle != '\0' &&
               folded((unsigned char)*candidate) == folded((unsigned char)*needle)) {
            ++candidate;
            ++needle;
        }
        if (*needle == '\0') {
            return true;
        }
    }
    return false;
}

static float unit_position(const m3_spring_t *spring) {
    return fminf(1.0f, fmaxf(0.0f, spring->position));
}

static int32_t parent_height(const m3_tpl_search_bar_state_t *state) {
    return lv_obj_get_content_height(lv_obj_get_parent(state->root));
}

static void layout(m3_tpl_search_bar_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const float full = unit_position(&state->full_screen);
    const int32_t header_height = m3_dp(d, m3_lerp(56.0f, 72.0f, full));
    const size_t rows = state->result_rows < DOCKED_MAX_ROWS ? state->result_rows : DOCKED_MAX_ROWS;
    const int32_t docked_height = m3_dp(d, 48.0f) * (int32_t)rows;
    state->panel_height = parent_height(state);
    const int32_t available = state->panel_height - header_height;
    const int32_t full_height = available > 0 ? available : 0;
    const float open_height = m3_lerp((float)docked_height, (float)full_height, full);
    const int32_t body_height = (int32_t)roundf(open_height * unit_position(&state->expansion));

    lv_obj_set_style_radius(state->root, m3_dp(d, 28.0f * (1.0f - full)), 0);
    lv_obj_set_height(state->root, header_height + body_height);
    lv_obj_set_height(state->header, header_height);
    lv_obj_set_y(state->results, header_height);
    lv_obj_set_height(state->results, body_height);
    lv_obj_set_hidden(state->results, body_height == 0);
}

static void wake_clock(m3_tpl_search_bar_state_t *state) {
    state->last_tick = lv_tick_get();
    lv_timer_resume(state->clock);
}

static bool moving(const m3_spring_t *spring) {
    return spring->position != spring->target || spring->velocity != 0.0f;
}

static void tick(lv_timer_t *timer) {
    m3_tpl_search_bar_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = fminf((float)(now - state->last_tick) / 1000.0f, 0.05f);
    state->last_tick = now;

    if (moving(&state->expansion) || moving(&state->full_screen)) {
        (void)m3_spring_step(&state->expansion, seconds);
        (void)m3_spring_step(&state->full_screen, seconds);
        layout(state);
    } else if (state->cfg.variant == M3_SEARCH_BAR_FULL_SCREEN &&
               state->panel_height != parent_height(state)) {
        layout(state);
    }
    if (state->ripple.active) {
        (void)m3_ripple_tick(&state->ripple, now, state->ctx->colors.on_surface,
                             state->ctx->motion == M3_REDUCED);
    }
    if (!moving(&state->expansion) && !moving(&state->full_screen) && !state->ripple.active &&
        state->cfg.variant != M3_SEARCH_BAR_FULL_SCREEN) {
        lv_timer_pause(timer);
    }
}

static void position_caret(m3_tpl_search_bar_state_t *state) {
    const m3_density_t d = state->ctx->density;
    if (!state->focused || !expanded(state->cfg.variant)) {
        lv_obj_set_hidden(state->caret, true);
        lv_obj_set_style_translate_x(state->text, 0, 0);
        return;
    }

    uint32_t letter = 0;
    for (size_t byte = 0; byte < state->cursor; byte = next_letter(state->query, byte)) {
        ++letter;
    }
    lv_point_t position = {0, 0};
    if (letter > 0) {
        lv_label_get_letter_pos(state->text, letter, &position);
    }
    const int32_t inset = m3_dp(d, 8.0f);
    const int32_t available = lv_obj_get_content_width(state->input) - inset - m3_dp(d, 10.0f);
    const int32_t end = available > 0 ? available : 0;
    const int32_t scroll = position.x > end ? position.x - end : 0;
    lv_obj_set_style_translate_x(state->text, -scroll, 0);
    lv_obj_align(state->caret, LV_ALIGN_LEFT_MID, inset + position.x - scroll, 0);
    lv_obj_set_hidden(state->caret, false);
}

static void render_text(m3_tpl_search_bar_state_t *state) {
    const bool empty = state->query[0] == '\0';
    const char *placeholder = state->cfg.placeholder != NULL ? state->cfg.placeholder : "Search";
    lv_label_set_text(state->text, empty ? placeholder : state->query);
    lv_obj_set_style_text_color(
        state->text, empty ? state->ctx->colors.on_surface_variant : state->ctx->colors.on_surface,
        0);
    lv_obj_update_layout(state->input);
    position_caret(state);
}

static void set_focus(m3_tpl_search_bar_state_t *state, bool focused) {
    state->focused = focused;
    m3_focus_ring(state->input, state->ctx->density, state->ctx->colors.primary, focused);
    position_caret(state);
}

static void focus_input(m3_tpl_search_bar_state_t *state) {
    if (lv_obj_get_group(state->input) != NULL) {
        lv_group_focus_obj(state->input);
    }
    set_focus(state, true);
}

static void submit_query(m3_tpl_search_bar_state_t *state) {
    if (state->cfg.submit != NULL) {
        char query[M3_SEARCH_BAR_QUERY_CAPACITY];
        memcpy(query, state->query, sizeof(query));
        state->cfg.submit(query, state->cfg.user);
    }
}

static void result_clicked(lv_event_t *event) {
    m3_tpl_search_bar_state_t *state = lv_event_get_user_data(event);
    if (!expanded(state->cfg.variant)) {
        return;
    }
    lv_obj_t *row = lv_event_get_current_target(event);
    const char *text = lv_label_get_text(lv_obj_get_child(row, 0));
    m3_tpl_search_bar_set_query(state, text);
    submit_query(state);
}

static void append_result(m3_tpl_search_bar_state_t *state, const char *text, bool selectable) {
    const m3_density_t d = state->ctx->density;
    lv_obj_t *row = m3_box(state->results);
    lv_obj_set_size(row, lv_pct(100), m3_dp(d, 48.0f));
    lv_obj_set_scrollable(row, false);
    lv_obj_set_clickable(row, selectable);
    lv_obj_set_click_focusable(row, false);

    lv_obj_t *label = lv_label_create(row);
    lv_obj_set_width(label, lv_pct(88));
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    m3_type_apply(label, d, M3_BODY_LARGE, false);
    lv_obj_set_style_text_color(
        label, selectable ? state->ctx->colors.on_surface : state->ctx->colors.on_surface_variant,
        0);
    lv_label_set_text(label, text);
    lv_obj_align(label, LV_ALIGN_LEFT_MID, m3_dp(d, 16.0f), 0);
    if (selectable) {
        lv_obj_add_event_cb(row, result_clicked, LV_EVENT_CLICKED, state);
    }
    ++state->result_rows;
}

static void refresh_results(m3_tpl_search_bar_state_t *state) {
    lv_obj_clean(state->results);
    state->result_rows = 0;
    for (size_t i = 0; state->cfg.suggestions != NULL && i < state->cfg.suggestion_count; ++i) {
        const char *suggestion = state->cfg.suggestions[i];
        if (suggestion != NULL && matches(suggestion, state->query)) {
            append_result(state, suggestion, true);
        }
    }
    if (state->result_rows == 0) {
        const char *empty =
            state->cfg.empty_text != NULL ? state->cfg.empty_text : "No suggestions";
        append_result(state, empty, false);
    }
    lv_obj_scroll_to_y(state->results, 0, LV_ANIM_OFF);
}

static void query_changed(m3_tpl_search_bar_state_t *state) {
    if (expanded(state->cfg.variant)) {
        refresh_results(state);
        layout(state);
    }
    render_text(state);
}

void m3_tpl_search_bar_set_query(m3_tpl_search_bar_state_t *state, const char *query) {
    if (query == NULL) {
        query = "";
    }
    size_t length = strcspn(query, "\r\n");
    if (length >= sizeof(state->query)) {
        length = sizeof(state->query) - 1;
        while (continuation((unsigned char)query[length])) {
            --length;
        }
    }
    memmove(state->query, query, length);
    state->query[length] = '\0';
    state->cursor = length;
    if (state->root != NULL) {
        query_changed(state);
    }
}

static void show(m3_tpl_search_bar_state_t *state, m3_search_bar_variant_t variant) {
    m3_tpl_search_bar_cfg_t cfg = state->cfg;
    cfg.variant = variant;
    m3_tpl_search_bar_sync(state, &cfg);
}

static void open_search(m3_tpl_search_bar_state_t *state) {
    show(state, state->cfg.expanded_variant == M3_SEARCH_BAR_FULL_SCREEN ? M3_SEARCH_BAR_FULL_SCREEN
                                                                         : M3_SEARCH_BAR_DOCKED);
    focus_input(state);
}

static void back(m3_tpl_search_bar_state_t *state) {
    show(state, M3_SEARCH_BAR_COLLAPSED);
    if (state->cfg.back != NULL) {
        state->cfg.back(state->cfg.user);
    }
}

static size_t encode(char text[4], uint32_t key) {
    unsigned char *bytes = (unsigned char *)text;
    if (key < 128U) {
        bytes[0] = (unsigned char)key;
        return 1;
    }
    if (key < 2048U) {
        bytes[0] = (unsigned char)(192U | (key >> 6));
        bytes[1] = (unsigned char)(128U | (key & 63U));
        return 2;
    }
    if (key < 65536U) {
        bytes[0] = (unsigned char)(224U | (key >> 12));
        bytes[1] = (unsigned char)(128U | ((key >> 6) & 63U));
        bytes[2] = (unsigned char)(128U | (key & 63U));
        return 3;
    }
    bytes[0] = (unsigned char)(240U | (key >> 18));
    bytes[1] = (unsigned char)(128U | ((key >> 12) & 63U));
    bytes[2] = (unsigned char)(128U | ((key >> 6) & 63U));
    bytes[3] = (unsigned char)(128U | (key & 63U));
    return 4;
}

static void replace_query_range(m3_tpl_search_bar_state_t *state, size_t first, size_t last,
                                const char *insert, size_t count) {
    const size_t length = strlen(state->query);
    if (length - (last - first) + count >= sizeof(state->query) || (first == last && count == 0)) {
        return;
    }
    memmove(state->query + first + count, state->query + last, length - last + 1);
    memcpy(state->query + first, insert, count);
    state->cursor = first + count;
    query_changed(state);
}

static void handle_key(m3_tpl_search_bar_state_t *state, uint32_t key) {
    const bool is_open = expanded(state->cfg.variant);
    if (key == LV_KEY_ENTER) {
        if (is_open) {
            submit_query(state);
        } else {
            open_search(state);
        }
        return;
    }
    if (!is_open) {
        return;
    }

    const size_t cursor = state->cursor;
    switch (key) {
    case LV_KEY_ESC:
        back(state);
        return;
    case LV_KEY_BACKSPACE:
        replace_query_range(state, previous_letter(state->query, cursor), cursor, "", 0);
        return;
    case LV_KEY_DEL:
        replace_query_range(state, cursor, next_letter(state->query, cursor), "", 0);
        return;
    case LV_KEY_LEFT:
        state->cursor = previous_letter(state->query, cursor);
        break;
    case LV_KEY_RIGHT:
        state->cursor = next_letter(state->query, cursor);
        break;
    case LV_KEY_HOME:
        state->cursor = 0;
        break;
    case LV_KEY_END:
        state->cursor = strlen(state->query);
        break;
    default:
        if ((key >= 32U && key < 127U) ||
            (key >= 160U && key <= 1114111U && (key < 55296U || key > 57343U))) {
            char text[4];
            const size_t count = encode(text, key);
            replace_query_range(state, cursor, cursor, text, count);
        }
        return;
    }
    position_caret(state);
}

static void activate_control(m3_tpl_search_bar_state_t *state, lv_obj_t *control) {
    const bool is_open = expanded(state->cfg.variant);
    if (control == state->input) {
        lv_indev_t *indev = lv_indev_active();
        if (indev != NULL && lv_indev_get_type(indev) == LV_INDEV_TYPE_KEYPAD) {
            return;
        }
        if (is_open) {
            focus_input(state);
        } else {
            open_search(state);
        }
    } else if (control == state->leading) {
        if (is_open) {
            back(state);
        } else {
            open_search(state);
        }
    } else if (is_open) {
        submit_query(state);
    } else if (state->cfg.trailing != NULL) {
        state->cfg.trailing(state->cfg.user);
    }
}

static void control_event(lv_event_t *event) {
    m3_tpl_search_bar_state_t *state = lv_event_get_user_data(event);
    lv_obj_t *control = lv_event_get_current_target(event);
    const bool input = control == state->input;
    const lv_event_code_t code = lv_event_get_code(event);
    switch (code) {
    case LV_EVENT_CLICKED:
        activate_control(state, control);
        break;
    case LV_EVENT_KEY:
        if (input) {
            handle_key(state, lv_event_get_key(event));
        }
        break;
    case LV_EVENT_FOCUSED:
    case LV_EVENT_DEFOCUSED:
        if (input) {
            set_focus(state, code == LV_EVENT_FOCUSED);
        } else {
            m3_focus_ring(control, state->ctx->density, state->ctx->colors.primary,
                          code == LV_EVENT_FOCUSED);
        }
        break;
    case LV_EVENT_SIZE_CHANGED:
        if (input) {
            position_caret(state);
        }
        break;
    case LV_EVENT_PRESSED:
    case LV_EVENT_RELEASED:
    case LV_EVENT_PRESS_LOST:
        if (input) {
            if (code == LV_EVENT_PRESSED) {
                m3_ripple_press(&state->ripple, lv_tick_get());
            } else {
                m3_ripple_release(&state->ripple, lv_tick_get());
            }
            wake_clock(state);
        }
        break;
    default:
        break;
    }
}

static lv_obj_t *control_box(lv_obj_t *parent, m3_density_t d, float width) {
    lv_obj_t *obj = m3_box(parent);
    lv_obj_set_size(obj, m3_dp(d, width), m3_dp(d, 40.0f));
    lv_obj_set_style_radius(obj, m3_dp(d, 20.0f), 0);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, true);
    lv_obj_set_click_focusable(obj, true);
    return obj;
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_search_bar_state_t *state = lv_event_get_user_data(event);
    lv_obj_remove_event_dsc(state->leading, state->leading_events);
    lv_obj_remove_event_dsc(state->input, state->input_events);
    lv_obj_remove_event_dsc(state->trailing, state->trailing_events);
    lv_timer_delete(state->clock);
    *state = (m3_tpl_search_bar_state_t){0};
}

lv_obj_t *m3_tpl_search_bar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                   m3_tpl_search_bar_state_t *state,
                                   const m3_tpl_search_bar_cfg_t *cfg) {
    const m3_density_t d = ctx->density;
    *state = (m3_tpl_search_bar_state_t){.ctx = ctx, .cfg = *cfg};
    state->expansion.position = expanded(cfg->variant) ? 1.0f : 0.0f;
    state->full_screen.position = cfg->variant == M3_SEARCH_BAR_FULL_SCREEN ? 1.0f : 0.0f;

    state->root = m3_box(parent);
    lv_obj_set_width(state->root, lv_pct(100));
    lv_obj_set_scrollable(state->root, false);
    lv_obj_set_overflow_visible(state->root, false);
    lv_obj_set_style_clip_corner(state->root, true, 0);

    state->header = m3_box(state->root);
    lv_obj_set_width(state->header, lv_pct(100));
    lv_obj_set_scrollable(state->header, false);
    lv_obj_set_flex_flow(state->header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(state->header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(state->header, m3_dp(d, 4.0f), 0);
    state->leading = control_box(state->header, d, 48.0f);
    state->leading_icon = lv_image_create(state->leading);
    state->input = control_box(state->header, d, 0.0f);
    lv_obj_set_flex_grow(state->input, 1);
    lv_obj_set_overflow_visible(state->input, false);
    lv_obj_set_style_clip_corner(state->input, true, 0);
    m3_ripple_init(&state->ripple, state->input);

    state->text = lv_label_create(state->input);
    lv_obj_set_clickable(state->text, false);
    m3_type_apply(state->text, d, M3_BODY_LARGE, false);
    lv_obj_align(state->text, LV_ALIGN_LEFT_MID, m3_dp(d, 8.0f), 0);
    state->caret = m3_box(state->input);
    lv_obj_set_clickable(state->caret, false);
    lv_obj_set_size(state->caret, m3_dp(d, 2.0f), m3_dp(d, 20.0f));
    lv_obj_set_style_bg_color(state->caret, ctx->colors.primary, 0);
    lv_obj_set_style_bg_opa(state->caret, LV_OPA_COVER, 0);

    state->trailing = control_box(state->header, d, 48.0f);
    state->avatar = m3_box(state->trailing);
    lv_obj_set_size(state->avatar, m3_dp(d, 30.0f), m3_dp(d, 30.0f));
    lv_obj_set_style_radius(state->avatar, m3_dp(d, 15.0f), 0);
    lv_obj_set_style_bg_color(state->avatar, ctx->colors.secondary_container, 0);
    lv_obj_set_style_bg_opa(state->avatar, LV_OPA_COVER, 0);
    lv_obj_set_clickable(state->avatar, false);
    lv_obj_center(state->avatar);
    state->avatar_text = lv_label_create(state->avatar);
    lv_obj_set_clickable(state->avatar_text, false);
    m3_type_apply(state->avatar_text, d, M3_LABEL_LARGE, false);
    lv_obj_set_style_text_color(state->avatar_text, ctx->colors.on_secondary_container, 0);
    lv_obj_center(state->avatar_text);
    state->trailing_icon = lv_image_create(state->trailing);

    state->results = m3_box(state->root);
    lv_obj_set_width(state->results, lv_pct(100));
    lv_obj_set_overflow_visible(state->results, false);
    lv_obj_set_scrollable(state->results, true);
    lv_obj_set_scroll_dir(state->results, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(state->results, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(state->results, ctx->colors.outline_variant, LV_PART_SCROLLBAR);
    lv_obj_set_flex_flow(state->results, LV_FLEX_FLOW_COLUMN);

    state->clock = lv_timer_create(tick, 16, state);
    state->leading_events = lv_obj_add_event_cb(state->leading, control_event, LV_EVENT_ALL, state);
    state->input_events = lv_obj_add_event_cb(state->input, control_event, LV_EVENT_ALL, state);
    state->trailing_events =
        lv_obj_add_event_cb(state->trailing, control_event, LV_EVENT_ALL, state);
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);
    m3_tpl_search_bar_sync(state, cfg);

    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, state->input);
        lv_group_add_obj(group, state->leading);
        lv_group_add_obj(group, state->trailing);
    }
    return state->root;
}

void m3_tpl_search_bar_sync(m3_tpl_search_bar_state_t *state, const m3_tpl_search_bar_cfg_t *cfg) {
    const bool was_open = expanded(state->cfg.variant);
    state->cfg = *cfg;
    const bool is_open = expanded(state->cfg.variant);
    const bool full = state->cfg.variant == M3_SEARCH_BAR_FULL_SCREEN;
    const bool has_avatar = state->cfg.avatar != NULL && state->cfg.avatar[0] != '\0';

    lv_obj_set_style_bg_color(
        state->root, full ? state->ctx->colors.surface : state->ctx->colors.surface_container_high,
        0);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(state->header, state->ctx->colors.surface_container_high, 0);
    lv_obj_set_style_bg_opa(state->header, full ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    m3_elevation_apply(state->root, state->ctx->density, state->ctx->colors.shadow, M3_ELEVATION_6,
                       full);
    (void)m3_material_symbol_apply(
        state->leading_icon, is_open ? M3_MATERIAL_SYMBOL_ARROW_BACK : M3_MATERIAL_SYMBOL_SEARCH,
        state->ctx->density, state->ctx->colors.on_surface_variant);
    lv_obj_center(state->leading_icon);
    (void)m3_material_symbol_apply(state->trailing_icon, M3_MATERIAL_SYMBOL_ARROW_FORWARD,
                                   state->ctx->density, state->ctx->colors.on_surface_variant);
    lv_obj_center(state->trailing_icon);
    lv_obj_set_hidden(state->trailing_icon, !is_open);
    lv_obj_set_hidden(state->avatar, is_open || !has_avatar);
    lv_label_set_text(state->avatar_text, has_avatar ? state->cfg.avatar : "");
    lv_obj_set_hidden(state->trailing, !is_open && !has_avatar);
    lv_obj_set_clickable(state->trailing, is_open || state->cfg.trailing != NULL);
    lv_obj_set_click_focusable(state->trailing, is_open || state->cfg.trailing != NULL);
    if (is_open) {
        refresh_results(state);
    }

    const m3_motion_t motion = state->ctx->motion;
    m3_spring_target(&state->expansion, is_open ? 1.0f : 0.0f, motion, M3_DEFAULT_SPATIAL);
    m3_spring_target(&state->full_screen, full ? 1.0f : 0.0f, motion, M3_DEFAULT_SPATIAL);
    if (motion == M3_REDUCED) {
        state->expansion.position = state->expansion.target;
        state->full_screen.position = state->full_screen.target;
        state->expansion.velocity = 0.0f;
        state->full_screen.velocity = 0.0f;
    }
    layout(state);
    render_text(state);
    lv_obj_invalidate(state->leading);
    lv_obj_invalidate(state->trailing);
    if (was_open && !is_open) {
        focus_input(state);
    }
    wake_clock(state);
}

void m3_tpl_search_bar_destroy(m3_tpl_search_bar_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void demo_deleted(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void demo_bar(lv_obj_t *parent, const m3_context_t *ctx, const m3_tpl_search_bar_cfg_t *cfg,
                     const char *query, bool active) {
    m3_tpl_search_bar_state_t *state = lv_malloc(sizeof(*state));
    if (state != NULL) {
        lv_obj_t *root = m3_tpl_search_bar_create(parent, ctx, state, cfg);
        lv_obj_add_event_cb(root, demo_deleted, LV_EVENT_DELETE, state);
        if (query != NULL) {
            m3_tpl_search_bar_set_query(state, query);
        }
        if (active) {
            state->focused = true;
            position_caret(state);
        }
    }
}

void m3_tpl_search_bar_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const char *const places[] = {
        "Cedar Park",    "Cedar Library", "Cedar Trail", "Cedar Market",
        "Cedar Gallery", "Cedar Station", "Harbor Walk",
    };
    const m3_density_t d = ctx->density;
    lv_obj_t *columns = m3_box(stage);
    lv_obj_set_size(columns, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(columns, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(columns, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(columns, m3_dp(d, 4.0f), 0);
    lv_obj_t *left = m3_box(columns);
    lv_obj_set_size(left, 0, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(left, 1);
    lv_obj_t *right = m3_box(columns);
    lv_obj_set_size(right, 0, LV_SIZE_CONTENT);
    lv_obj_set_flex_grow(right, 1);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(right, m3_dp(d, 4.0f), 0);

    m3_tpl_search_bar_cfg_t cfg = {
        .variant = M3_SEARCH_BAR_DOCKED,
        .expanded_variant = M3_SEARCH_BAR_DOCKED,
        .placeholder = "Search places",
        .avatar = "JD",
        .suggestions = places,
        .suggestion_count = sizeof(places) / sizeof(places[0]),
    };
    demo_bar(left, ctx, &cfg, "Cedar", true);
    cfg.variant = M3_SEARCH_BAR_COLLAPSED;
    cfg.expanded_variant = M3_SEARCH_BAR_DOCKED;
    demo_bar(right, ctx, &cfg, NULL, false);

    lv_obj_t *viewport = m3_box(right);
    lv_obj_set_size(viewport, lv_pct(100), m3_dp(d, 196.0f));
    lv_obj_set_scrollable(viewport, false);
    cfg.variant = M3_SEARCH_BAR_FULL_SCREEN;
    cfg.expanded_variant = M3_SEARCH_BAR_FULL_SCREEN;
    cfg.empty_text = "No matching places";
    demo_bar(viewport, ctx, &cfg, "Harbor Museum", true);
}
