#include "m3_tpl_time_picker.h"

#include <math.h>

enum {
    HOUR_CONTROL,
    MINUTE_CONTROL,
    AM_CONTROL,
    PM_CONTROL,
    MODE_CONTROL,
    FIRST_KEY,
    DELETE_KEY = FIRST_KEY + 9,
    ZERO_KEY,
    CONFIRM_KEY,
    CONTROL_COUNT
};

static const float radians_per_degree = 0.01745329252f;
static const float outer_radius = 100.0f;
static const float inner_radius = 62.0f;

static bool is_pm(const m3_tpl_time_picker_state_t *state) {
    return state->cfg.hour >= 12u;
}

static unsigned display_hour(const m3_tpl_time_picker_state_t *state) {
    if (state->cfg.is_24_hour) {
        return state->cfg.hour;
    }
    const unsigned hour = state->cfg.hour % 12u;
    return hour == 0u ? 12u : hour;
}

static void format_number(char text[3], unsigned value, bool pad) {
    const char units = (char)('0' + (int)(value % 10u));
    if (pad || value >= 10u) {
        text[0] = (char)('0' + (int)(value / 10u));
        text[1] = units;
        text[2] = '\0';
    } else {
        text[0] = units;
        text[1] = '\0';
    }
}

static bool parse_number(const char *text, unsigned *value) {
    if (text == NULL || text[0] < '0' || text[0] > '9') {
        return false;
    }
    unsigned number = (unsigned)(text[0] - '0');
    if (text[1] != '\0') {
        if (text[1] < '0' || text[1] > '9' || text[2] != '\0') {
            return false;
        }
        number = number * 10u + (unsigned)(text[1] - '0');
    }
    *value = number;
    return true;
}

static bool valid_hour(const m3_tpl_time_picker_state_t *state, unsigned hour) {
    return state->cfg.is_24_hour ? hour < 24u : hour >= 1u && hour <= 12u;
}

static unsigned hour_in_day(const m3_tpl_time_picker_state_t *state, unsigned hour) {
    return state->cfg.is_24_hour ? hour : hour % 12u + (is_pm(state) ? 12u : 0u);
}

static void notify_time(m3_tpl_time_picker_state_t *state, unsigned hour, unsigned minute) {
    if (state->cfg.change != NULL && (hour != state->cfg.hour || minute != state->cfg.minute)) {
        state->cfg.change(state->cfg.user, state->cfg.hour, state->cfg.minute);
    }
}

static void set_bounds(const m3_tpl_time_picker_state_t *state, lv_obj_t *obj, float x, float y,
                       float width, float height) {
    const m3_density_t d = state->ctx->density;
    lv_obj_set_pos(obj, m3_dp(d, x), m3_dp(d, y));
    lv_obj_set_size(obj, m3_dp(d, width), m3_dp(d, height));
}

static bool shows_inner_ring(const m3_tpl_time_picker_state_t *state) {
    return state->cfg.is_24_hour && state->cfg.field == M3_TIME_PICKER_HOUR;
}

static float number_radius(unsigned index) {
    return index < 12u ? outer_radius : inner_radius;
}

static void sync_numbers(m3_tpl_time_picker_state_t *state) {
    const bool minutes = state->cfg.field == M3_TIME_PICKER_MINUTE;
    for (unsigned i = 0; i < 24u; ++i) {
        const unsigned slot = i % 12u;
        const bool inner = i >= 12u;
        lv_obj_set_hidden(state->numbers[i], inner && !shows_inner_ring(state));
        const unsigned hour = inner ? (slot == 0u ? 0u : i) : (slot == 0u ? 12u : slot);
        char text[3];
        format_number(text, minutes ? slot * 5u : hour, minutes || (inner && slot == 0u));
        lv_label_set_text(state->numbers[i], text);
    }
}

static lv_opa_t selection_alpha(float position) {
    return (lv_opa_t)lroundf(fminf(fmaxf(position, 0.0f), 1.0f) * (float)LV_OPA_COVER);
}

static void paint_numbers(m3_tpl_time_picker_state_t *state) {
    const m3_colors_t *colors = &state->ctx->colors;
    const unsigned count = shows_inner_ring(state) ? 24u : 12u;
    for (unsigned i = 0; i < count; ++i) {
        const float delta = ((float)(i % 12u) * 30.0f - state->hand.position) * radians_per_degree;
        const float radius = number_radius(i);
        const float radial_gap = radius - state->radius.position;
        const float distance_squared =
            radial_gap * radial_gap + 2.0f * radius * state->radius.position * (1.0f - cosf(delta));
        const lv_color_t color =
            distance_squared < 18.0f * 18.0f ? colors->on_primary : colors->on_surface;
        lv_obj_set_style_text_color(state->numbers[i], color, 0);
    }
    lv_obj_invalidate(state->dial);
}

static bool draft_value(const m3_tpl_time_picker_state_t *state, unsigned *value) {
    return parse_number(state->draft, value) &&
           (state->cfg.field == M3_TIME_PICKER_HOUR ? valid_hour(state, *value) : *value < 60u);
}

static void paint_controls(m3_tpl_time_picker_state_t *state) {
    const m3_context_t *ctx = state->ctx;
    const m3_colors_t *colors = &ctx->colors;
    const lv_opa_t field = selection_alpha(state->field_effect.position);
    const lv_opa_t period = selection_alpha(state->period_effect.position);
    const lv_opa_t weights[] = {(lv_opa_t)(LV_OPA_COVER - field), field,
                                (lv_opa_t)(LV_OPA_COVER - period), period};
    unsigned value;
    const bool invalid = state->editing && !draft_value(state, &value);
    for (unsigned i = HOUR_CONTROL; i <= PM_CONTROL; ++i) {
        const bool time = i <= MINUTE_CONTROL;
        const bool active = time && i == (unsigned)state->cfg.field;
        const bool error = invalid && active;
        const bool input = active && state->cfg.mode == M3_TIME_PICKER_INPUT;
        const lv_color_t selected = time ? colors->primary_container : colors->tertiary_container;
        const lv_color_t ink = time ? colors->on_primary_container : colors->on_tertiary_container;
        const lv_color_t fill =
            lv_color_mix(selected, colors->surface_container_highest, weights[i]);
        lv_obj_t *box = state->controls[i].box;
        lv_obj_set_style_bg_color(box, fill, 0);
        lv_obj_set_style_text_color(
            state->controls[i].label,
            error ? colors->error : lv_color_mix(ink, colors->on_surface, weights[i]), 0);
        lv_obj_set_style_border_color(box, error ? colors->error : colors->primary, 0);
        lv_obj_set_style_border_width(box, input ? m3_dp(ctx->density, 2.0f) : 0, 0);
    }
}

static void sync_control_text(m3_tpl_time_picker_state_t *state) {
    char hour[3], minute[3];
    format_number(hour, display_hour(state), state->cfg.is_24_hour);
    format_number(minute, state->cfg.minute, true);
    const bool editing_hour = state->editing && state->cfg.field == M3_TIME_PICKER_HOUR;
    const bool editing_minute = state->editing && state->cfg.field == M3_TIME_PICKER_MINUTE;
    lv_label_set_text(state->controls[HOUR_CONTROL].label, editing_hour ? state->draft : hour);
    lv_label_set_text(state->controls[MINUTE_CONTROL].label,
                      editing_minute ? state->draft : minute);
}

static void layout_picker(m3_tpl_time_picker_state_t *state) {
    const m3_density_t d = state->ctx->density;
    const bool input = state->cfg.mode == M3_TIME_PICKER_INPUT;
    const bool landscape = state->cfg.landscape;
    const bool has_period = !state->cfg.is_24_hour;
    const float height = input ? 72.0f : 80.0f;
    const lv_obj_t *parent = lv_obj_get_parent(state->root);
    const int32_t parent_width = parent != NULL ? lv_obj_get_content_width(parent) : 0;
    const int32_t design_width = m3_dp(d, 556.0f);
    float landscape_width = 556.0f;
    if (landscape && !has_period && parent_width > 0 && parent_width < design_width) {
        const float available = (float)parent_width * 160.0f / d.dpi;
        landscape_width = fmaxf(480.0f, fminf(556.0f, available));
    }
    float time_x = landscape ? (has_period ? 0.0f : 30.0f) : 20.0f;
    const float dial_x = landscape ? landscape_width - 256.0f : 0.0f;
    if (landscape && !has_period) {
        time_x = fminf(30.0f, fmaxf(0.0f, (dial_x - 216.0f) * 0.5f));
    }
    const float time_y = landscape ? (256.0f - height - 52.0f) / 2.0f : 0.0f;
    const float period_y = time_y + height;
    /* The 6 dp overlap joins same-colored shapes and keeps the toggle within short viewports. */
    const float dial_y = landscape ? 0.0f : (has_period ? period_y + 38.0f : period_y);
    const float toggle_y = landscape ? time_y + height + 12.0f : dial_y + 250.0f;
    lv_obj_set_size(state->root, m3_dp(d, landscape ? landscape_width : 256.0f),
                    m3_dp(d, landscape ? 256.0f : toggle_y + 40.0f));
    set_bounds(state, state->controls[HOUR_CONTROL].box, time_x, time_y, 96.0f, height);
    set_bounds(state, state->controls[MINUTE_CONTROL].box, time_x + 120.0f, time_y, 96.0f, height);
    lv_obj_set_pos(state->separator, m3_dp(d, time_x + 96.0f),
                   m3_dp(d, time_y + (height - 68.0f) / 2.0f));

    lv_obj_set_hidden(state->period, !has_period);
    set_bounds(state, state->period, landscape ? 224.0f : time_x, landscape ? time_y : period_y,
               landscape ? 52.0f : 216.0f, landscape ? 80.0f : 38.0f);
    set_bounds(state, state->controls[AM_CONTROL].box, 1.0f, 1.0f, landscape ? 50.0f : 107.0f,
               landscape ? 39.0f : 36.0f);
    set_bounds(state, state->controls[PM_CONTROL].box, landscape ? 1.0f : 109.0f,
               landscape ? 41.0f : 1.0f, landscape ? 50.0f : 106.0f, landscape ? 38.0f : 36.0f);
    set_bounds(state, state->dial, dial_x, dial_y, 256.0f, 256.0f);
    set_bounds(state, state->keypad, dial_x, dial_y, 256.0f, 256.0f);
    lv_obj_set_hidden(state->dial, input);
    lv_obj_set_hidden(state->keypad, !input);
    set_bounds(state, state->controls[MODE_CONTROL].box, time_x, toggle_y, 128.0f, 40.0f);
    lv_label_set_text(state->controls[MODE_CONTROL].label, input ? "Use clock" : "Enter time");
}

static void picker_resized(lv_event_t *event) {
    m3_tpl_time_picker_state_t *state = lv_event_get_user_data(event);
    if (state == NULL || state->relayouting || state->root == NULL || state->ctx == NULL ||
        state->dial == NULL || state->period == NULL || state->separator == NULL ||
        state->keypad == NULL) {
        return;
    }
    for (unsigned i = 0; i < CONTROL_COUNT; ++i) {
        if (state->controls[i].box == NULL) {
            return;
        }
    }
    state->relayouting = true;
    layout_picker(state);
    state->relayouting = false;
}

static void wake_clock(m3_tpl_time_picker_state_t *state) {
    if (!state->running && state->clock != NULL) {
        state->running = true;
        state->last_tick = lv_tick_get();
        lv_timer_reset(state->clock);
        lv_timer_resume(state->clock);
    }
}

static bool spring_pending(const m3_spring_t *spring) {
    return fabsf(spring->target - spring->position) > 0.005f || fabsf(spring->velocity) > 0.02f;
}

static void target_spring(m3_tpl_time_picker_state_t *state, m3_spring_t *spring, float target,
                          m3_motion_token_t token) {
    if (!state->ready || state->clock == NULL || state->ctx->motion == M3_REDUCED) {
        spring->position = target;
        spring->target = target;
        spring->velocity = 0.0f;
        return;
    }
    if (fabsf(spring->target - target) > 0.001f) {
        m3_spring_target(spring, target, state->ctx->motion, token);
    }
    if (spring_pending(spring)) {
        wake_clock(state);
    }
}

static void refresh_picker(m3_tpl_time_picker_state_t *state) {
    const bool minutes = state->cfg.field == M3_TIME_PICKER_MINUTE;
    const bool inner = shows_inner_ring(state) && (state->cfg.hour == 0u || state->cfg.hour > 12u);
    const float target =
        minutes ? (float)state->cfg.minute * 6.0f : (float)(state->cfg.hour % 12u) * 30.0f;
    const float closest = state->hand.position + remainderf(target - state->hand.position, 360.0f);
    target_spring(state, &state->hand, closest, M3_DEFAULT_SPATIAL);
    target_spring(state, &state->radius, inner ? inner_radius : outer_radius, M3_DEFAULT_SPATIAL);
    target_spring(state, &state->field_effect, minutes ? 1.0f : 0.0f, M3_FAST_EFFECTS);
    target_spring(state, &state->period_effect, is_pm(state) ? 1.0f : 0.0f, M3_FAST_EFFECTS);
    sync_control_text(state);
    paint_controls(state);
    if (state->cfg.mode == M3_TIME_PICKER_DIAL) {
        paint_numbers(state);
    }
}

static bool step_spring(m3_spring_t *spring, float seconds) {
    if (spring_pending(spring)) {
        (void)m3_spring_step(spring, seconds);
        if (spring_pending(spring)) {
            return true;
        }
    }
    spring->position = spring->target;
    spring->velocity = 0.0f;
    return false;
}

static void tick_picker(lv_timer_t *timer) {
    m3_tpl_time_picker_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const float seconds = fminf((float)(now - state->last_tick) * 0.001f, 0.032f);
    state->last_tick = now;
    const bool turning = step_spring(&state->hand, seconds);
    const bool moving_ring = step_spring(&state->radius, seconds);
    const bool field = step_spring(&state->field_effect, seconds);
    const bool period = step_spring(&state->period_effect, seconds);
    if (!turning) {
        state->hand.position = remainderf(state->hand.position, 360.0f);
        state->hand.target = state->hand.position;
    }
    bool active = turning || moving_ring || field || period;
    for (unsigned i = 0; i < CONTROL_COUNT; ++i) {
        m3_ripple_t *ripple = &state->controls[i].ripple;
        if (ripple->active) {
            (void)m3_ripple_tick(ripple, now, state->ctx->colors.on_surface,
                                 state->ctx->motion == M3_REDUCED);
            active = active || ripple->active;
        }
    }
    paint_controls(state);
    if (state->cfg.mode == M3_TIME_PICKER_DIAL) {
        paint_numbers(state);
    }
    if (!active) {
        state->running = false;
        lv_timer_pause(timer);
    }
}

static void draw_dot(lv_layer_t *layer, lv_color_t color, int32_t x, int32_t y, int32_t diameter) {
    const int32_t left = x - diameter / 2;
    const int32_t top = y - diameter / 2;
    const lv_area_t area = {left, top, left + diameter - 1, top + diameter - 1};
    lv_draw_rect_dsc_t dot;
    lv_draw_rect_dsc_init(&dot);
    dot.bg_color = color;
    dot.bg_opa = LV_OPA_COVER;
    dot.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(layer, &dot, &area);
}

static void draw_dial(lv_event_t *event) {
    const m3_tpl_time_picker_state_t *state = lv_event_get_user_data(event);
    const m3_context_t *ctx = state->ctx;
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t area;
    lv_obj_get_coords(state->dial, &area);
    const int32_t x = area.x1 + lv_area_get_width(&area) / 2;
    const int32_t y = area.y1 + lv_area_get_height(&area) / 2;
    const float angle = state->hand.position * radians_per_degree;
    const float radius = (float)m3_dp(ctx->density, state->radius.position);
    const int32_t tip_x = x + (int32_t)lroundf(radius * sinf(angle));
    const int32_t tip_y = y - (int32_t)lroundf(radius * cosf(angle));
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.p1.x = (lv_value_precise_t)x;
    line.p1.y = (lv_value_precise_t)y;
    line.p2.x = (lv_value_precise_t)tip_x;
    line.p2.y = (lv_value_precise_t)tip_y;
    line.color = ctx->colors.primary;
    line.opa = LV_OPA_COVER;
    line.width = m3_dp(ctx->density, 2.0f);
    lv_draw_line(layer, &line);
    draw_dot(layer, ctx->colors.primary, x, y, m3_dp(ctx->density, 8.0f));
    draw_dot(layer, ctx->colors.primary, tip_x, tip_y, m3_dp(ctx->density, 48.0f));
    if (state->cfg.field == M3_TIME_PICKER_MINUTE && state->cfg.minute % 5u != 0u) {
        draw_dot(layer, ctx->colors.on_primary, tip_x, tip_y, m3_dp(ctx->density, 4.0f));
    }
}

bool m3_tpl_time_picker_set_text(m3_tpl_time_picker_state_t *state, const char *hour,
                                 const char *minute) {
    unsigned h, m;
    if (state == NULL || state->root == NULL || !parse_number(hour, &h) || !valid_hour(state, h) ||
        !parse_number(minute, &m) || m >= 60u) {
        return false;
    }
    const unsigned old_hour = state->cfg.hour;
    const unsigned old_minute = state->cfg.minute;
    state->cfg.hour = hour_in_day(state, h);
    state->cfg.minute = m;
    state->editing = false;
    refresh_picker(state);
    notify_time(state, old_hour, old_minute);
    return true;
}

void m3_tpl_time_picker_select_angle(m3_tpl_time_picker_state_t *state, float degrees,
                                     bool inner_ring) {
    if (state == NULL || state->root == NULL || !isfinite(degrees)) {
        return;
    }
    const unsigned old_hour = state->cfg.hour;
    const unsigned old_minute = state->cfg.minute;
    float angle = fmodf(degrees, 360.0f);
    if (angle < 0.0f) {
        angle += 360.0f;
    }
    if (state->cfg.field == M3_TIME_PICKER_MINUTE) {
        state->cfg.minute = (unsigned)lroundf(angle / 6.0f) % 60u;
    } else {
        const unsigned slot = (unsigned)lroundf(angle / 30.0f) % 12u;
        if (state->cfg.is_24_hour) {
            const bool upper_half = slot == 0u ? !inner_ring : inner_ring;
            state->cfg.hour = upper_half ? slot + 12u : slot;
        } else {
            state->cfg.hour = hour_in_day(state, slot);
        }
    }
    if (old_hour != state->cfg.hour || old_minute != state->cfg.minute) {
        state->editing = false;
        refresh_picker(state);
        notify_time(state, old_hour, old_minute);
    }
}

static void set_field(m3_tpl_time_picker_state_t *state, m3_time_picker_field_t field) {
    state->cfg.field = field;
    sync_numbers(state);
}

static void select_pointer(m3_tpl_time_picker_state_t *state, lv_indev_t *indev) {
    lv_point_t point;
    lv_area_t area;
    lv_indev_get_point(indev, &point);
    lv_obj_get_coords(state->dial, &area);
    const float x = (float)(point.x - area.x1 - lv_area_get_width(&area) / 2);
    const float y = (float)(point.y - area.y1 - lv_area_get_height(&area) / 2);
    const float distance = hypotf(x, y);
    const m3_density_t d = state->ctx->density;
    if (distance >= (float)m3_dp(d, 16.0f)) {
        state->dragging = true;
        const bool inner = distance < (float)m3_dp(d, (inner_radius + outer_radius) * 0.5f);
        m3_tpl_time_picker_select_angle(state, atan2f(x, -y) / radians_per_degree, inner);
    }
}

static void dial_event(lv_event_t *event) {
    m3_tpl_time_picker_state_t *state = lv_event_get_user_data(event);
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        lv_indev_t *indev = lv_indev_active();
        if (indev != NULL && lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
            select_pointer(state, indev);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        const bool advance =
            state->dragging && code == LV_EVENT_RELEASED && state->cfg.field == M3_TIME_PICKER_HOUR;
        state->dragging = false;
        if (advance) {
            set_field(state, M3_TIME_PICKER_MINUTE);
            refresh_picker(state);
        }
    } else if (code == LV_EVENT_KEY) {
        const uint32_t key = lv_event_get_key(event);
        const bool forward = key == LV_KEY_RIGHT || key == LV_KEY_UP;
        if (key == LV_KEY_ENTER && state->cfg.field == M3_TIME_PICKER_HOUR) {
            set_field(state, M3_TIME_PICKER_MINUTE);
            refresh_picker(state);
        } else if (forward || key == LV_KEY_LEFT || key == LV_KEY_DOWN) {
            const unsigned h = state->cfg.hour;
            const unsigned m = state->cfg.minute;
            if (state->cfg.field == M3_TIME_PICKER_MINUTE) {
                state->cfg.minute = (m + (forward ? 1u : 59u)) % 60u;
            } else if (state->cfg.is_24_hour) {
                state->cfg.hour = (h + (forward ? 1u : 23u)) % 24u;
            } else {
                state->cfg.hour = hour_in_day(state, (h + (forward ? 1u : 11u)) % 12u);
            }
            refresh_picker(state);
            notify_time(state, h, m);
        }
    } else if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        m3_focus_ring(state->dial, state->ctx->density, state->ctx->colors.primary,
                      code == LV_EVENT_FOCUSED);
    }
}

static bool commit_draft(m3_tpl_time_picker_state_t *state) {
    if (!state->editing) {
        return true;
    }
    unsigned value;
    if (!draft_value(state, &value)) {
        return false;
    }
    if (state->cfg.field == M3_TIME_PICKER_HOUR) {
        state->cfg.hour = hour_in_day(state, value);
    } else {
        state->cfg.minute = value;
    }
    state->editing = false;
    return true;
}

static void edit_digit(m3_tpl_time_picker_state_t *state, char digit) {
    if (!state->editing || state->draft[1] != '\0' || state->draft[0] == '\0') {
        state->draft[0] = digit;
        state->draft[1] = '\0';
    } else {
        state->draft[1] = digit;
    }
    state->draft[2] = '\0';
    state->editing = true;
}

static void delete_digit(m3_tpl_time_picker_state_t *state) {
    if (state->editing && state->draft[1] != '\0') {
        state->draft[1] = '\0';
    } else {
        state->draft[0] = '\0';
        state->draft[1] = '\0';
    }
    state->editing = true;
}

static void activate_control(m3_tpl_time_picker_state_t *state, unsigned index) {
    const unsigned old_hour = state->cfg.hour;
    const unsigned old_minute = state->cfg.minute;
    if (index <= MINUTE_CONTROL) {
        const m3_time_picker_field_t field =
            index == HOUR_CONTROL ? M3_TIME_PICKER_HOUR : M3_TIME_PICKER_MINUTE;
        if (field != state->cfg.field && commit_draft(state)) {
            set_field(state, field);
        }
    } else if (index == AM_CONTROL || index == PM_CONTROL) {
        if (!state->cfg.is_24_hour) {
            state->cfg.hour = state->cfg.hour % 12u + (index == PM_CONTROL ? 12u : 0u);
        }
    } else if (index == MODE_CONTROL) {
        if (commit_draft(state)) {
            state->cfg.mode =
                state->cfg.mode == M3_TIME_PICKER_DIAL ? M3_TIME_PICKER_INPUT : M3_TIME_PICKER_DIAL;
            layout_picker(state);
        }
    } else if (state->cfg.mode == M3_TIME_PICKER_INPUT) {
        if (index == CONFIRM_KEY) {
            if (commit_draft(state) && state->cfg.field == M3_TIME_PICKER_HOUR) {
                set_field(state, M3_TIME_PICKER_MINUTE);
            }
        } else if (index == DELETE_KEY) {
            delete_digit(state);
        } else {
            edit_digit(state, index == ZERO_KEY ? '0' : (char)('1' + (int)(index - FIRST_KEY)));
        }
    }
    refresh_picker(state);
    notify_time(state, old_hour, old_minute);
}

static void control_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST &&
        code != LV_EVENT_FOCUSED && code != LV_EVENT_DEFOCUSED && code != LV_EVENT_CLICKED &&
        code != LV_EVENT_KEY) {
        return;
    }
    m3_tpl_time_picker_state_t *state = lv_event_get_user_data(event);
    lv_obj_t *box = lv_event_get_current_target(event);
    unsigned index = 0;
    while (index < CONTROL_COUNT && state->controls[index].box != box) {
        ++index;
    }
    if (index == CONTROL_COUNT) {
        return;
    }
    if (code == LV_EVENT_CLICKED) {
        activate_control(state, index);
    } else if (code == LV_EVENT_FOCUSED || code == LV_EVENT_DEFOCUSED) {
        m3_focus_ring(box, state->ctx->density, state->ctx->colors.primary,
                      code == LV_EVENT_FOCUSED);
    } else if (code == LV_EVENT_PRESSED) {
        m3_ripple_press(&state->controls[index].ripple, lv_tick_get());
        wake_clock(state);
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        m3_ripple_release(&state->controls[index].ripple, lv_tick_get());
        wake_clock(state);
    } else if (state->cfg.mode == M3_TIME_PICKER_INPUT) {
        const uint32_t key = lv_event_get_key(event);
        if (key >= '0' && key <= '9') {
            edit_digit(state, (char)key);
        } else if (key == LV_KEY_BACKSPACE || key == LV_KEY_DEL) {
            delete_digit(state);
        } else if (key == LV_KEY_ESC) {
            state->editing = false;
        } else {
            return;
        }
        refresh_picker(state);
    }
}

static void enable_focus(lv_obj_t *obj) {
    lv_obj_set_clickable(obj, true);
    lv_obj_set_click_focusable(obj, true);
    lv_group_t *group = lv_group_get_default();
    if (group != NULL) {
        lv_group_add_obj(group, obj);
    }
}

static lv_obj_t *make_label(lv_obj_t *parent, const m3_context_t *ctx, m3_type_role_t role) {
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_clickable(label, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface, 0);
    m3_type_apply(label, ctx->density, role, false);
    return label;
}

static lv_obj_t *make_box(lv_obj_t *parent) {
    lv_obj_t *box = m3_box(parent);
    lv_obj_set_scrollable(box, false);
    lv_obj_set_clickable(box, false);
    lv_obj_set_overflow_visible(box, false);
    return box;
}

static void make_control(m3_tpl_time_picker_state_t *state, lv_obj_t *parent, unsigned index,
                         const char *text, m3_type_role_t role) {
    const m3_context_t *ctx = state->ctx;
    lv_obj_t *box = make_box(parent);
    state->controls[index].box = box;
    lv_obj_set_style_radius(box, m3_dp(ctx->density, index == MODE_CONTROL ? 20.0f : 8.0f), 0);
    lv_obj_set_style_bg_color(box, ctx->colors.surface_container_highest, 0);
    lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
    lv_obj_set_style_clip_corner(box, true, 0);
    m3_ripple_init(&state->controls[index].ripple, box);
    lv_obj_t *label = make_label(box, ctx, role);
    state->controls[index].label = label;
    lv_label_set_text(label, text);
    lv_obj_center(label);
    lv_obj_add_event_cb(box, control_event, LV_EVENT_ALL, state);
    enable_focus(box);
}

static void make_dial(m3_tpl_time_picker_state_t *state) {
    const m3_context_t *ctx = state->ctx;
    state->dial = make_box(state->root);
    lv_obj_set_style_radius(state->dial, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(state->dial, ctx->colors.surface_container_highest, 0);
    lv_obj_set_style_bg_opa(state->dial, LV_OPA_COVER, 0);
    lv_obj_add_event_cb(state->dial, draw_dial, LV_EVENT_DRAW_MAIN, state);
    lv_obj_add_event_cb(state->dial, dial_event, LV_EVENT_ALL, state);
    enable_focus(state->dial);
    for (unsigned i = 0; i < 24u; ++i) {
        const float angle = (float)(i % 12u) * 30.0f * radians_per_degree;
        const float radius = number_radius(i);
        lv_obj_t *label = make_label(state->dial, ctx, M3_BODY_LARGE);
        state->numbers[i] = label;
        lv_obj_align(label, LV_ALIGN_CENTER, m3_dp(ctx->density, radius * sinf(angle)),
                     m3_dp(ctx->density, -radius * cosf(angle)));
    }
}

static void make_keypad(m3_tpl_time_picker_state_t *state) {
    state->keypad = make_box(state->root);
    for (unsigned key = FIRST_KEY; key < CONTROL_COUNT; ++key) {
        const unsigned position = key - FIRST_KEY;
        char digit[2] = {(char)('1' + (int)position), '\0'};
        const char *text = key == DELETE_KEY    ? "Del"
                           : key == ZERO_KEY    ? "0"
                           : key == CONFIRM_KEY ? "Set"
                                                : digit;
        make_control(state, state->keypad, key, text, M3_TITLE_MEDIUM);
        set_bounds(state, state->controls[key].box, 16.0f + (float)(position % 3u) * 76.0f,
                   12.0f + (float)(position / 3u) * 60.0f, 72.0f, 52.0f);
    }
    lv_obj_set_style_bg_color(state->controls[CONFIRM_KEY].box, state->ctx->colors.primary, 0);
    lv_obj_set_style_text_color(state->controls[CONFIRM_KEY].label, state->ctx->colors.on_primary,
                                0);
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_time_picker_state_t *state = lv_event_get_user_data(event);
    lv_obj_t *root = state->root;
    lv_obj_t *parent = root != NULL ? lv_obj_get_parent(root) : NULL;
    if (state->size_event != NULL && root != NULL) {
        lv_obj_remove_event_dsc(root, state->size_event);
    }
    if (state->parent_size_event != NULL && parent != NULL) {
        lv_obj_remove_event_dsc(parent, state->parent_size_event);
    }
    for (unsigned i = 0; i < CONTROL_COUNT; ++i) {
        lv_obj_remove_event_cb_with_user_data(state->controls[i].box, control_event, state);
    }
    lv_obj_remove_event_cb_with_user_data(state->dial, dial_event, state);
    lv_obj_remove_event_cb_with_user_data(state->dial, draw_dial, state);
    if (state->clock != NULL) {
        lv_timer_delete(state->clock);
    }
    *state = (m3_tpl_time_picker_state_t){0};
}

lv_obj_t *m3_tpl_time_picker_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_time_picker_state_t *state,
                                    const m3_tpl_time_picker_cfg_t *cfg) {
    if (parent == NULL || ctx == NULL || state == NULL || cfg == NULL) {
        return NULL;
    }
    const m3_tpl_time_picker_cfg_t initial = *cfg;
    *state = (m3_tpl_time_picker_state_t){.ctx = ctx};
    state->root = make_box(parent);
    state->period = make_box(state->root);
    lv_obj_set_style_radius(state->period, m3_dp(ctx->density, 8.0f), 0);
    lv_obj_set_style_bg_color(state->period, ctx->colors.outline, 0);
    lv_obj_set_style_bg_opa(state->period, LV_OPA_COVER, 0);
    make_control(state, state->root, HOUR_CONTROL, "00", M3_DISPLAY_LARGE);
    make_control(state, state->root, MINUTE_CONTROL, "00", M3_DISPLAY_LARGE);
    state->separator = make_label(state->root, ctx, M3_DISPLAY_LARGE);
    lv_label_set_text(state->separator, ":");
    lv_obj_set_width(state->separator, m3_dp(ctx->density, 24.0f));
    lv_obj_set_style_text_align(state->separator, LV_TEXT_ALIGN_CENTER, 0);
    make_control(state, state->period, AM_CONTROL, "AM", M3_LABEL_LARGE);
    make_control(state, state->period, PM_CONTROL, "PM", M3_LABEL_LARGE);
    make_control(state, state->root, MODE_CONTROL, "Enter time", M3_LABEL_LARGE);
    make_dial(state);
    make_keypad(state);
    state->clock = lv_timer_create(tick_picker, 16, state);
    if (state->clock != NULL) {
        lv_timer_pause(state->clock);
    }
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);
    m3_tpl_time_picker_sync(state, &initial);
    state->size_event =
        lv_obj_add_event_cb(state->root, picker_resized, LV_EVENT_SIZE_CHANGED, state);
    if (state->size_event == NULL) {
        m3_tpl_time_picker_destroy(state);
        return NULL;
    }
    lv_obj_t *parent_obj = lv_obj_get_parent(state->root);
    if (parent_obj != NULL) {
        state->parent_size_event =
            lv_obj_add_event_cb(parent_obj, picker_resized, LV_EVENT_SIZE_CHANGED, state);
        if (state->parent_size_event == NULL) {
            m3_tpl_time_picker_destroy(state);
            return NULL;
        }
    }
    return state->root;
}

void m3_tpl_time_picker_sync(m3_tpl_time_picker_state_t *state,
                             const m3_tpl_time_picker_cfg_t *cfg) {
    if (state == NULL || state->root == NULL || cfg == NULL) {
        return;
    }
    state->cfg = *cfg;
    state->cfg.hour %= 24u;
    state->cfg.minute %= 60u;
    state->cfg.field =
        cfg->field == M3_TIME_PICKER_MINUTE ? M3_TIME_PICKER_MINUTE : M3_TIME_PICKER_HOUR;
    state->cfg.mode =
        cfg->mode == M3_TIME_PICKER_INPUT ? M3_TIME_PICKER_INPUT : M3_TIME_PICKER_DIAL;
    state->editing = false;
    state->dragging = false;
    layout_picker(state);
    sync_numbers(state);
    refresh_picker(state);
    state->ready = true;
}

void m3_tpl_time_picker_destroy(m3_tpl_time_picker_state_t *state) {
    if (state != NULL && state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

typedef struct {
    m3_tpl_time_picker_state_t state;
    m3_context_t ctx;
} m3_time_demo_t;

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_time_picker_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    lv_obj_t *container = make_box(stage);
    lv_obj_set_size(container, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(container, 0, 0);
    lv_obj_set_style_pad_row(container, 0, 0);
    lv_obj_set_style_pad_column(container, 0, 0);
    lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(container, 0, 0);
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_display_t *display = lv_obj_get_display(stage);
    if (display != NULL) {
        lv_obj_t *screen = lv_display_get_screen_active(display);
        if (screen != NULL) {
            lv_obj_update_layout(screen);
        }
    }
    const m3_density_t caller = ctx->density;
    const float dpi = caller.dpi > 0.0f ? caller.dpi : 160.0f;
    const float px_per_dp = dpi / 160.0f;
    int32_t avail_w = lv_obj_get_content_width(stage);
    int32_t avail_h = lv_obj_get_content_height(stage);
    if (avail_w <= 0 && display != NULL) {
        avail_w = lv_display_get_horizontal_resolution(display) -
                  lv_obj_get_style_pad_left(stage, LV_PART_MAIN) -
                  lv_obj_get_style_pad_right(stage, LV_PART_MAIN);
    }
    if (avail_h <= 0 && display != NULL) {
        avail_h = lv_display_get_vertical_resolution(display) - m3_dp(caller, 56) -
                  lv_obj_get_style_pad_top(stage, LV_PART_MAIN) -
                  lv_obj_get_style_pad_bottom(stage, LV_PART_MAIN);
    }
    const float avail_w_dp = avail_w > 0 ? (float)avail_w / px_per_dp : 812.0f;
    const float avail_h_dp = avail_h > 0 ? (float)avail_h / px_per_dp : 408.0f;
    float scale = fminf(avail_w_dp / 812.0f, avail_h_dp / 408.0f);
    if (scale >= 1.0f) {
        scale = 1.0f;
    } else {
        scale *= 0.995f;
    }
    if (scale < 0.05f) {
        scale = 0.05f;
    }
    m3_density_t demo_density = caller;
    if (scale < 1.0f) {
        demo_density.dpi = dpi * scale;
        if (demo_density.dpi < 1.0f) {
            demo_density.dpi = 1.0f;
        }
    }
    const m3_tpl_time_picker_cfg_t previews[] = {
        {.mode = M3_TIME_PICKER_DIAL, .field = M3_TIME_PICKER_MINUTE, .hour = 10, .minute = 10},
        {.mode = M3_TIME_PICKER_INPUT,
         .field = M3_TIME_PICKER_HOUR,
         .hour = 21,
         .minute = 34,
         .is_24_hour = true,
         .landscape = true},
    };
    for (size_t i = 0; i < sizeof(previews) / sizeof(previews[0]); ++i) {
        m3_time_demo_t *item = lv_malloc(sizeof *item);
        if (item != NULL) {
            item->ctx = *ctx;
            item->ctx.density = demo_density;
            lv_obj_t *root =
                m3_tpl_time_picker_create(container, &item->ctx, &item->state, &previews[i]);
            if (root != NULL) {
                lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, item);
            } else {
                lv_free(item);
            }
        }
    }
}
