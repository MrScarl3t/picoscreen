#include "m3_tpl_date_picker.h"
#include <stdio.h>
#include <string.h>

static const m3_picker_locale_t english = {
    .months = {"January", "February", "March", "April", "May", "June", "July", "August",
               "September", "October", "November", "December"},
    .weekdays = {"S", "M", "T", "W", "T", "F", "S"},
    .single_title = "Select date",
    .range_title = "Select dates",
    .calendar = "Calendar",
    .input = "Input",
    .apply = "Apply",
    .invalid = "Enter valid dates",
};

static const m3_picker_locale_t *locale(const m3_tpl_date_picker_state_t *s) {
    return s->cfg.locale ? s->cfg.locale : &english;
}

static const char *fallback(const char *text, const char *english_text) {
    return text ? text : english_text;
}

int m3_picker_month_days(int year, int month) {
    static const int lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (year < 1 || year > 9999 || month < 1 || month > 12) {
        return 0;
    }
    const bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return lengths[month - 1] + (month == 2 && leap ? 1 : 0);
}

static bool valid(m3_picker_date_t date) {
    return date.day > 0 && date.day <= m3_picker_month_days(date.year, date.month);
}

static int ordinal(m3_picker_date_t date) {
    const int year = date.year - 1;
    int days = 365 * year + year / 4 - year / 100 + year / 400 + date.day - 1;
    for (int month = 1; month < date.month; ++month) {
        days += m3_picker_month_days(date.year, month);
    }
    return days;
}

static m3_picker_date_t from_ordinal(int days) {
    int low = 1;
    int high = 9999;
    while (low < high) {
        const int middle = (low + high + 1) / 2;
        if (ordinal((m3_picker_date_t){middle, 1, 1}) <= days) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }
    m3_picker_date_t date = {low, 1, days - ordinal((m3_picker_date_t){low, 1, 1}) + 1};
    int length = m3_picker_month_days(low, date.month);
    while (date.day > length) {
        date.day -= length;
        length = m3_picker_month_days(low, ++date.month);
    }
    return date;
}

static bool equal(m3_picker_date_t a, m3_picker_date_t b) {
    return a.year == b.year && a.month == b.month && a.day == b.day;
}

static bool selectable(const m3_tpl_date_picker_state_t *s, m3_picker_date_t date) {
    return valid(date) && (!s->cfg.blocked || !s->cfg.blocked(date, s->cfg.user));
}

static bool interval(const m3_tpl_date_picker_state_t *s, m3_picker_date_t start,
                     m3_picker_date_t end) {
    if (!selectable(s, start) || !selectable(s, end) || ordinal(start) > ordinal(end)) {
        return false;
    }
    if (s->cfg.blocked) {
        for (m3_picker_date_t date = start; !equal(date, end);) {
            if (++date.day > m3_picker_month_days(date.year, date.month)) {
                date.day = 1;
                if (++date.month > 12) {
                    date.month = 1;
                    ++date.year;
                }
            }
            if (!equal(date, end) && s->cfg.blocked(date, s->cfg.user)) {
                return false;
            }
        }
    }
    return true;
}

static void place(const m3_tpl_date_picker_state_t *s, lv_obj_t *obj, int x, int y, int w, int h) {
    const m3_density_t d = s->ctx->density;
    lv_obj_set_pos(obj, m3_dp(d, (float)x), m3_dp(d, (float)y));
    lv_obj_set_size(obj, m3_dp(d, (float)w), m3_dp(d, (float)h));
}

static void fill(lv_obj_t *obj, lv_color_t color, lv_opa_t opacity) {
    lv_obj_set_style_bg_color(obj, color, 0);
    lv_obj_set_style_bg_opa(obj, opacity, 0);
}

static lv_obj_t *label(m3_tpl_date_picker_state_t *s, lv_obj_t *parent, m3_type_role_t role) {
    lv_obj_t *obj = lv_label_create(parent);
    m3_type_apply(obj, s->ctx->density, role, false);
    lv_obj_set_style_text_color(obj, s->ctx->colors.on_surface, 0);
    lv_obj_set_clickable(obj, false);
    return obj;
}

static void single_line(lv_obj_t *label) {
    const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
    lv_obj_set_height(label, lv_font_get_line_height(font));
}

static void focus(lv_event_t *event) {
    const m3_tpl_date_picker_state_t *s = lv_event_get_user_data(event);
    const m3_context_t *ctx = s->ctx;
    m3_focus_ring(lv_event_get_current_target(event), ctx->density, ctx->colors.primary,
                  lv_event_get_code(event) == LV_EVENT_FOCUSED);
}

static void action(lv_event_t *event);

static lv_obj_t *control(m3_tpl_date_picker_state_t *s, lv_obj_t *parent, bool action_button) {
    lv_obj_t *obj = m3_box(parent);
    lv_obj_set_style_radius(obj, m3_dp(s->ctx->density, 20), 0);
    lv_obj_set_clickable(obj, true);
    lv_obj_set_click_focusable(obj, true);
    lv_obj_add_event_cb(obj, focus, LV_EVENT_FOCUSED, s);
    lv_obj_add_event_cb(obj, focus, LV_EVENT_DEFOCUSED, s);
    if (action_button) {
        lv_obj_add_event_cb(obj, action, LV_EVENT_CLICKED, s);
    }
    lv_obj_center(label(s, obj, M3_BODY_LARGE));
    lv_group_t *group = lv_group_get_default();
    if (group) {
        lv_group_add_obj(group, obj);
    }
    return obj;
}

static void caption(lv_obj_t *obj, const char *value) {
    lv_label_set_text(lv_obj_get_child(obj, 0), value);
}

static void encode(m3_picker_order_t order, m3_picker_date_t date, char out[9]) {
    out[0] = '\0';
    if (!valid(date)) {
        return;
    }
    const bool year_first = order == M3_PICKER_YMD;
    const int first = order == M3_PICKER_DMY ? date.day : date.month;
    const int second = order == M3_PICKER_DMY ? date.month : date.day;
    int parts[] = {year_first ? date.year : first, year_first ? first : second,
                   year_first ? second : date.year};
    unsigned index = 0;
    for (int part = 0; part < 3; ++part) {
        const int width = part == (year_first ? 0 : 2) ? 4 : 2;
        for (int digit = width - 1; digit >= 0; --digit) {
            out[index + (unsigned)digit] = (char)('0' + parts[part] % 10);
            parts[part] /= 10;
        }
        index += (unsigned)width;
    }
    out[index] = '\0';
}

static void format(m3_picker_order_t order, const char *digits, char out[11]) {
    unsigned n = 0;
    for (unsigned i = 0; i < 8 && digits[i]; ++i) {
        if (i == 4 || i == (order == M3_PICKER_YMD ? 6U : 2U)) {
            out[n++] = '/';
        }
        out[n++] = digits[i];
    }
    out[n] = '\0';
}

static m3_picker_date_t parse(m3_picker_order_t order, const char *value) {
    const size_t size = value ? strlen(value) : 0;
    if (size != 8 && size != 10) {
        return (m3_picker_date_t){0};
    }
    const bool year_first = order == M3_PICKER_YMD;
    int parts[3] = {0};
    for (int part = 0; part < 3; ++part) {
        const int count = part == (year_first ? 0 : 2) ? 4 : 2;
        for (int digit = 0; digit < count; ++digit, ++value) {
            if (*value < '0' || *value > '9') {
                return (m3_picker_date_t){0};
            }
            parts[part] = parts[part] * 10 + (*value - '0');
        }
        if (size == 10 && part < 2 && *value++ != '/') {
            return (m3_picker_date_t){0};
        }
    }
    if (year_first) {
        return (m3_picker_date_t){parts[0], parts[1], parts[2]};
    }
    return order == M3_PICKER_DMY ? (m3_picker_date_t){parts[2], parts[1], parts[0]}
                                  : (m3_picker_date_t){parts[2], parts[0], parts[1]};
}

static void month_abbrev(const char *name, char out[16]) {
    unsigned bytes = 0;
    unsigned glyphs = 0;
    while (name && name[bytes] && glyphs < 3) {
        const unsigned char lead = (unsigned char)name[bytes];
        unsigned length = 1;
        if (lead >= 240U) {
            length = 4;
        } else if (lead >= 224U) {
            length = 3;
        } else if (lead >= 192U) {
            length = 2;
        }
        if (bytes + length >= 16) {
            break;
        }
        for (unsigned i = 0; i < length; ++i) {
            out[bytes + i] = name[bytes + i];
        }
        bytes += length;
        ++glyphs;
    }
    out[bytes] = '\0';
}

static void format_headline(const m3_tpl_date_picker_state_t *s, m3_picker_date_t date,
                            char out[32]) {
    out[0] = '\0';
    if (!valid(date)) {
        return;
    }
    const m3_picker_locale_t *l = locale(s);
    const char *name = fallback(l->months[date.month - 1], english.months[date.month - 1]);
    char month[16];
    month_abbrev(name, month);
    if (l->order == M3_PICKER_MDY) {
        snprintf(out, 32, "%s %d, %d", month, date.day, date.year);
    } else if (l->order == M3_PICKER_DMY) {
        snprintf(out, 32, "%d %s %d", date.day, month, date.year);
    } else {
        snprintf(out, 32, "%d %s %d", date.year, month, date.day);
    }
}

static int offset(const m3_tpl_date_picker_state_t *s) {
    const m3_picker_date_t first = {s->cursor.year, s->cursor.month, 1};
    const int weekday = (ordinal(first) + 1) % 7;
    return (weekday + 7 - (int)(locale(s)->first_weekday % 7U)) % 7;
}

static m3_picker_date_t grid_date(const m3_tpl_date_picker_state_t *s, int slot) {
    return (m3_picker_date_t){s->cursor.year, s->cursor.month, slot - offset(s) + 1};
}

static int column(const m3_tpl_date_picker_state_t *s, int logical, int count) {
    return s->cfg.rtl ? count - logical - 1 : logical;
}

static void paint_day(m3_tpl_date_picker_state_t *s, int slot) {
    const m3_colors_t *c = &s->ctx->colors;
    m3_picker_day_t *cell = &s->days[slot];
    const m3_picker_date_t date = grid_date(s, slot);
    const bool exists = valid(date);
    lv_obj_set_hidden(cell->face, !exists);
    lv_obj_set_hidden(cell->band, true);
    if (!exists) {
        return;
    }
    const bool enabled = selectable(s, date);
    const bool start = enabled && equal(s->cfg.start, date);
    const bool end = enabled && equal(s->cfg.end, date);
    const bool today = equal(s->cfg.today, date);
    const int x = 12 + column(s, slot % 7, 7) * 48;
    const int y = 93 + slot / 7 * 50;
    place(s, cell->face, x + 4, y, 40, 40);
    lv_obj_set_clickable(cell->face, enabled);
    lv_obj_set_click_focusable(cell->face, enabled);
    lv_obj_set_style_text_opa(cell->label, enabled ? LV_OPA_COVER : M3_DISABLED_CONTENT, 0);
    lv_obj_set_style_text_color(cell->label,
                                start || end ? c->on_primary
                                : today      ? c->primary
                                             : c->on_surface,
                                0);
    lv_obj_set_style_border_width(cell->face,
                                  today && !start && !end ? m3_dp(s->ctx->density, 1) : 0, 0);
    lv_obj_set_style_border_color(cell->face, c->primary, 0);
    fill(cell->face, c->primary, start || end ? LV_OPA_COVER : LV_OPA_TRANSP);
    lv_label_set_text_fmt(cell->label, "%d", date.day);
    if (s->cfg.range && valid(s->cfg.start) && valid(s->cfg.end) &&
        ordinal(date) >= ordinal(s->cfg.start) && ordinal(date) <= ordinal(s->cfg.end) &&
        !(start && end)) {
        const int left = (s->cfg.rtl ? end : start) ? 24 : 0;
        const int right = (s->cfg.rtl ? start : end) ? 24 : 48;
        place(s, cell->band, x + left, y, right - left, 40);
        lv_obj_set_hidden(cell->band, false);
    }
}

static void draw_chevron(lv_layer_t *layer, const lv_area_t *area, m3_density_t d, lv_color_t color,
                         bool right) {
    const float width = (float)lv_area_get_width(area);
    const float height = (float)lv_area_get_height(area);
    const float cx = (float)area->x1 + width * 0.5f;
    const float cy = (float)area->y1 + height * 0.5f;
    const float direction = right ? 1.0f : -1.0f;
    const float tip_x = cx + direction * width * 0.14f;
    const float arm_x = cx - direction * width * 0.16f;
    const float arm_y = height * 0.25f;

    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color = color;
    line.width = m3_dp(d, 2.0f);
    line.round_start = 1;
    line.round_end = 1;
    line.p1.x = (lv_value_precise_t)arm_x;
    line.p1.y = (lv_value_precise_t)(cy - arm_y);
    line.p2.x = (lv_value_precise_t)tip_x;
    line.p2.y = (lv_value_precise_t)cy;
    lv_draw_line(layer, &line);
    line.p1 = line.p2;
    line.p2.x = (lv_value_precise_t)arm_x;
    line.p2.y = (lv_value_precise_t)(cy + arm_y);
    lv_draw_line(layer, &line);
}

static void draw_dropdown(lv_layer_t *layer, const lv_area_t *area, lv_color_t color,
                          bool expanded) {
    const float x = (float)area->x1;
    const float y = (float)area->y1;
    const float width = (float)lv_area_get_width(area);
    const float height = (float)lv_area_get_height(area);
    const float cx = x + width * 0.5f;
    const float cy = y + height * 0.5f;
    static const float px[3] = {7.0f / 24.0f, 17.0f / 24.0f, 12.0f / 24.0f};
    static const float py[3] = {10.0f / 24.0f, 10.0f / 24.0f, 15.0f / 24.0f};
    lv_draw_triangle_dsc_t triangle;
    lv_draw_triangle_dsc_init(&triangle);
    triangle.color = color;
    triangle.opa = LV_OPA_COVER;
    for (unsigned i = 0; i < 3; ++i) {
        float point_x = x + width * px[i];
        float point_y = y + height * py[i];
        if (expanded) {
            point_x = 2.0f * cx - point_x;
            point_y = 2.0f * cy - point_y;
        }
        triangle.p[i].x = (lv_value_precise_t)point_x;
        triangle.p[i].y = (lv_value_precise_t)point_y;
    }
    lv_draw_triangle(layer, &triangle);
}

static void draw_icon(lv_event_t *event) {
    const m3_tpl_date_picker_state_t *s = lv_event_get_user_data(event);
    lv_obj_t *obj = lv_event_get_current_target(event);
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    const lv_color_t color = s->ctx->colors.on_surface;
    lv_layer_t *layer = lv_event_get_layer(event);
    if (obj == s->month_icon) {
        draw_dropdown(layer, &area, color, s->cfg.view == M3_PICKER_YEAR);
        return;
    }
    const bool previous = obj == s->previous_icon;
    const bool right = previous ? s->cfg.rtl : !s->cfg.rtl;
    draw_chevron(layer, &area, s->ctx->density, color, right);
}

static lv_obj_t *icon_slot(m3_tpl_date_picker_state_t *s, lv_obj_t *parent) {
    lv_obj_t *obj = m3_box(parent);
    lv_obj_set_size(obj, m3_dp(s->ctx->density, 24), m3_dp(s->ctx->density, 24));
    lv_obj_add_event_cb(obj, draw_icon, LV_EVENT_DRAW_MAIN, s);
    return obj;
}

static int year_page(const m3_tpl_date_picker_state_t *s) {
    return (s->cursor.year - 1) / 12 * 12 + 1;
}

static void render_calendar(m3_tpl_date_picker_state_t *s, int header) {
    const m3_picker_locale_t *l = locale(s);
    const m3_colors_t *c = &s->ctx->colors;
    const bool years = s->cfg.view == M3_PICKER_YEAR;
    const int page = year_page(s);
    lv_obj_set_hidden(s->panels[M3_PICKER_YEAR], !years);
    lv_obj_set_hidden(s->panels[M3_PICKER_MONTH], years);
    lv_obj_set_hidden(s->previous, years ? page == 1 : s->cursor.year == 1 && s->cursor.month == 1);
    lv_obj_set_hidden(s->next,
                      years ? page + 12 > 9999 : s->cursor.year == 9999 && s->cursor.month == 12);
    place(s, s->previous, s->cfg.rtl ? 304 : 16, header + 8, 40, 40);
    place(s, s->next, s->cfg.rtl ? 16 : 304, header + 8, 40, 40);
    place(s, s->month, 62, header + 8, 236, 40);
    if (years) {
        const int last = page + 11 > 9999 ? 9999 : page + 11;
        lv_label_set_text_fmt(lv_obj_get_child(s->month, 0), "%d - %d", page, last);
        for (int i = 0; i < 12; ++i) {
            const int year = page + i;
            lv_obj_set_hidden(s->years[i], year > 9999);
            place(s, s->years[i], 32 + column(s, i % 3, 3) * 112, 62 + i / 3 * 60, 72, 36);
            lv_label_set_text_fmt(lv_obj_get_child(s->years[i], 0), "%d", year);
            fill(s->years[i], c->primary_container,
                 year == s->cursor.year ? LV_OPA_COVER : LV_OPA_TRANSP);
            lv_obj_set_style_text_color(
                lv_obj_get_child(s->years[i], 0),
                year == s->cursor.year ? c->on_primary_container : c->on_surface, 0);
        }
    } else {
        const unsigned month = (unsigned)(s->cursor.month - 1);
        lv_label_set_text_fmt(lv_obj_get_child(s->month, 0), "%s %d",
                              fallback(l->months[month], english.months[month]), s->cursor.year);
        for (unsigned i = 0; i < 7; ++i) {
            const unsigned day = (l->first_weekday % 7U + i) % 7U;
            lv_label_set_text(s->weekdays[i], fallback(l->weekdays[day], english.weekdays[day]));
            lv_obj_set_pos(s->weekdays[i],
                           m3_dp(s->ctx->density, (float)(12 + column(s, (int)i, 7) * 48)),
                           m3_dp(s->ctx->density, 60));
        }
        for (int i = 0; i < 42; ++i) {
            paint_day(s, i);
        }
    }
    if (s->previous_icon) {
        lv_obj_invalidate(s->previous_icon);
    }
    if (s->next_icon) {
        lv_obj_invalidate(s->next_icon);
    }
    if (s->month_icon) {
        lv_obj_invalidate(s->month_icon);
    }
}

static void draft(m3_tpl_date_picker_state_t *s) {
    encode(locale(s)->order, s->cfg.start, s->digits[0]);
    encode(locale(s)->order, s->cfg.end, s->digits[1]);
    s->field = 0;
    s->invalid = false;
}

static void render_input(m3_tpl_date_picker_state_t *s) {
    const m3_picker_locale_t *l = locale(s);
    const m3_colors_t *c = &s->ctx->colors;
    const char *pattern = l->order == M3_PICKER_YMD   ? "YYYY/MM/DD"
                          : l->order == M3_PICKER_DMY ? "DD/MM/YYYY"
                                                      : "MM/DD/YYYY";
    for (unsigned i = 0; i < 2; ++i) {
        char display[11];
        format(l->order, s->digits[i], display);
        const char *hint = display[0] ? display : pattern;
        caption(s->fields[i], hint);
        lv_obj_set_style_border_color(s->fields[i],
                                      s->invalid      ? c->error
                                      : i == s->field ? c->primary
                                                      : c->outline,
                                      0);
        lv_obj_set_hidden(s->fields[i], i == 1 && !s->cfg.range);
    }
    place(s, s->apply, s->cfg.rtl ? 32 : 208, 326, 88, 40);
    caption(s->apply, fallback(l->apply, english.apply));
    lv_label_set_text(s->error, fallback(l->invalid, english.invalid));
    lv_obj_set_hidden(s->error, !s->invalid);
}

static void render(m3_tpl_date_picker_state_t *s) {
    const m3_picker_locale_t *l = locale(s);
    const bool input = s->cfg.view == M3_PICKER_INPUT;
    const int width = input ? 328 : 360;
    const int height = input ? 512 : 568;
    const int header = s->cfg.range ? 128 : 120;
    const m3_density_t d = s->ctx->density;
    lv_obj_set_size(s->root, m3_dp(d, (float)width), m3_dp(d, (float)height));
    place(s, s->header, 0, 0, width, header);
    place(s, s->toggle, s->cfg.rtl ? 12 : width - 124, 8, 112, 40);
    lv_obj_set_width(s->title, m3_dp(d, (float)(width - 156)));
    lv_obj_set_pos(s->title, m3_dp(d, s->cfg.rtl ? 132.0f : 24.0f), m3_dp(d, 18));
    lv_obj_set_width(s->headline, m3_dp(d, (float)(width - 48)));
    lv_obj_set_pos(s->headline, m3_dp(d, 24), m3_dp(d, 59));
    m3_type_apply(s->headline, d, s->cfg.range ? M3_TITLE_LARGE : M3_HEADLINE_LARGE, false);
    if (s->cfg.range) {
        const lv_font_t *font = lv_obj_get_style_text_font(s->headline, LV_PART_MAIN);
        const int32_t line_height = lv_font_get_line_height(font);
        const int32_t range_height = line_height + line_height;
        lv_label_set_long_mode(s->headline, LV_LABEL_LONG_WRAP);
        lv_obj_set_height(s->headline, range_height);
    } else {
        lv_label_set_long_mode(s->headline, LV_LABEL_LONG_DOT);
        single_line(s->headline);
    }
    const lv_text_align_t align = s->cfg.rtl ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_LEFT;
    lv_obj_set_style_text_align(s->title, align, 0);
    lv_obj_set_style_text_align(s->headline, align, 0);
    lv_label_set_text(s->title, s->cfg.range ? fallback(l->range_title, english.range_title)
                                             : fallback(l->single_title, english.single_title));
    caption(s->toggle,
            input ? fallback(l->calendar, english.calendar) : fallback(l->input, english.input));

    char start[32];
    char end[32];
    format_headline(s, s->cfg.start, start);
    format_headline(s, s->cfg.end, end);
    if (s->cfg.range && start[0]) {
        if (end[0]) {
            lv_label_set_text_fmt(s->headline, "%s - %s", start, end);
        } else {
            lv_label_set_text_fmt(s->headline, "%s - ...", start);
        }
    } else {
        lv_label_set_text(s->headline, start[0] ? start : "—");
    }
    for (int i = 0; i < 3; ++i) {
        place(s, s->panels[i], 0, header, width, height - header);
        lv_obj_set_hidden(s->panels[i], (int)s->cfg.view != i);
        lv_obj_set_style_translate_y(s->panels[i], m3_dp(d, 12.0f * s->panel_motion.position), 0);
    }
    lv_obj_set_hidden(s->month, input);
    lv_obj_set_hidden(s->previous, input);
    lv_obj_set_hidden(s->next, input);
    if (input) {
        render_input(s);
    } else {
        render_calendar(s, header);
    }
}

static void picker_resized(lv_event_t *event) {
    m3_tpl_date_picker_state_t *s = lv_event_get_user_data(event);
    if (s == NULL || s->relayouting || s->root == NULL || s->ctx == NULL || s->header == NULL ||
        s->title == NULL || s->headline == NULL || s->toggle == NULL || s->panels[0] == NULL ||
        s->panels[1] == NULL || s->panels[2] == NULL) {
        return;
    }
    s->relayouting = true;
    render(s);
    s->relayouting = false;
}

static void wake(m3_tpl_date_picker_state_t *s) {
    if (s->clock && !s->ticking) {
        s->last_tick = lv_tick_get();
        s->ticking = true;
        lv_timer_resume(s->clock);
    }
}

static void animate(lv_timer_t *timer) {
    m3_tpl_date_picker_state_t *s = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const uint32_t elapsed = now - s->last_tick;
    s->last_tick = now;
    const float seconds = (float)(elapsed > 32U ? 32U : elapsed) / 1000.0f;
    bool active = m3_spring_step(&s->panel_motion, seconds);
    active = m3_spring_step(&s->day_motion, seconds) || active;
    const m3_density_t d = s->ctx->density;
    for (int i = 0; i < 3; ++i) {
        lv_obj_set_style_translate_y(s->panels[i], m3_dp(d, 12.0f * s->panel_motion.position), 0);
    }
    const m3_colors_t *c = &s->ctx->colors;
    for (int i = 0; i < 42; ++i) {
        m3_picker_day_t *day = &s->days[i];
        const m3_picker_date_t date = grid_date(s, i);
        const bool selected = equal(date, s->cfg.start) || equal(date, s->cfg.end);
        if (selected && equal(s->animated, date) && s->cfg.view == M3_PICKER_MONTH) {
            const float p = s->day_motion.position;
            const float fraction = p < 0.0f ? 0.0f : p > 1.0f ? 1.0f : p;
            const uint8_t mix = (uint8_t)(255.0f * fraction);
            fill(day->face, lv_color_mix(c->primary_container, c->primary, mix), LV_OPA_COVER);
            lv_obj_set_style_text_color(
                day->label, lv_color_mix(c->on_primary_container, c->on_primary, mix), 0);
        }
        if (day->ripple.active) {
            const bool reduced = s->ctx->motion == M3_REDUCED;
            const lv_color_t ink = selected ? c->on_primary : c->primary;
            active = m3_ripple_tick(&day->ripple, now, ink, reduced) || active;
        }
    }
    if (!active) {
        s->ticking = false;
        lv_timer_pause(timer);
    }
}

static void spring(m3_tpl_date_picker_state_t *s, m3_spring_t *motion, float from, float to,
                   m3_motion_token_t token) {
    *motion = (m3_spring_t){.position = from};
    m3_spring_target(motion, to, s->ctx->motion, token);
    if (s->ctx->motion == M3_REDUCED || !s->clock) {
        motion->position = to;
    } else {
        wake(s);
    }
}

static void panel(m3_tpl_date_picker_state_t *s) {
    spring(s, &s->panel_motion, 1.0f, 0.0f, M3_DEFAULT_SPATIAL);
    render(s);
}

static void commit(m3_tpl_date_picker_state_t *s, m3_picker_date_t start, m3_picker_date_t end,
                   m3_picker_date_t cursor) {
    s->cfg.start = start;
    s->cfg.end = end;
    s->cursor = cursor;
    s->animated = cursor;
    if (s->root) {
        spring(s, &s->day_motion, 1.0f, 0.0f, M3_FAST_EFFECTS);
        draft(s);
        render(s);
    }
    if (s->cfg.changed) {
        s->cfg.changed(start, end, s->cfg.user);
    }
}

bool m3_tpl_date_picker_select(m3_tpl_date_picker_state_t *s, m3_picker_date_t date) {
    if (!selectable(s, date)) {
        return false;
    }
    m3_picker_date_t start = date;
    m3_picker_date_t end = {0};
    if (s->cfg.range && valid(s->cfg.start) && !valid(s->cfg.end)) {
        start = s->cfg.start;
        end = date;
        if (ordinal(end) < ordinal(start)) {
            end = start;
            start = date;
        }
        if (!interval(s, start, end)) {
            return false;
        }
    }
    commit(s, start, end, date);
    return true;
}

bool m3_tpl_date_picker_submit(m3_tpl_date_picker_state_t *s, const char *start_text,
                               const char *end_text) {
    const m3_picker_order_t order = locale(s)->order;
    const m3_picker_date_t start = parse(order, start_text);
    const m3_picker_date_t end = s->cfg.range ? parse(order, end_text) : (m3_picker_date_t){0};
    if (s->cfg.range ? !interval(s, start, end) : !selectable(s, start)) {
        s->invalid = true;
        if (s->root && s->cfg.view == M3_PICKER_INPUT) {
            render_input(s);
        }
        return false;
    }
    s->invalid = false;
    commit(s, start, end, start);
    return true;
}

bool m3_tpl_date_picker_move(m3_tpl_date_picker_state_t *s, int32_t days) {
    if (!valid(s->cursor)) {
        return false;
    }
    const int64_t next = (int64_t)ordinal(s->cursor) + days;
    if (next < 0 || next > ordinal((m3_picker_date_t){9999, 12, 31})) {
        return false;
    }
    const m3_picker_date_t date = from_ordinal((int)next);
    const bool new_month = date.year != s->cursor.year || date.month != s->cursor.month;
    s->cursor = date;
    if (s->root && new_month) {
        panel(s);
    }
    return true;
}

static void jump(m3_tpl_date_picker_state_t *s, int year, int month) {
    const int days = m3_picker_month_days(year, month);
    if (days) {
        s->cursor = (m3_picker_date_t){year, month, s->cursor.day > days ? days : s->cursor.day};
        panel(s);
    }
}

static void navigate(m3_tpl_date_picker_state_t *s, int direction) {
    if (s->cfg.view == M3_PICKER_YEAR) {
        jump(s, year_page(s) + direction * 12, s->cursor.month);
    } else {
        const int month = (s->cursor.year - 1) * 12 + s->cursor.month - 1 + direction;
        if (month >= 0) {
            jump(s, month / 12 + 1, month % 12 + 1);
        }
    }
}

static void edit(m3_tpl_date_picker_state_t *s, uint32_t key) {
    char *digits = s->digits[s->field];
    const size_t length = strlen(digits);
    if (key == LV_KEY_BACKSPACE || key == LV_KEY_DEL) {
        if (length > 0) {
            digits[length - 1] = '\0';
        }
    } else if (key >= '0' && key <= '9') {
        if (length < 8) {
            digits[length] = (char)key;
            digits[length + 1] = '\0';
        }
    } else {
        return;
    }
    s->invalid = false;
    render_input(s);
}

static void field_key(lv_event_t *event) {
    m3_tpl_date_picker_state_t *s = lv_event_get_user_data(event);
    s->field = lv_event_get_current_target(event) == s->fields[1] ? 1U : 0U;
    edit(s, lv_event_get_key(event));
}

static void action(lv_event_t *event) {
    m3_tpl_date_picker_state_t *s = lv_event_get_user_data(event);
    lv_obj_t *obj = lv_event_get_current_target(event);
    if (obj == s->toggle) {
        s->cfg.view = s->cfg.view == M3_PICKER_INPUT ? M3_PICKER_MONTH : M3_PICKER_INPUT;
        draft(s);
        panel(s);
    } else if (obj == s->month) {
        s->cfg.view = s->cfg.view == M3_PICKER_MONTH ? M3_PICKER_YEAR : M3_PICKER_MONTH;
        panel(s);
    } else if (obj == s->previous || obj == s->next) {
        navigate(s, obj == s->previous ? -1 : 1);
    } else if (obj == s->apply) {
        (void)m3_tpl_date_picker_submit(s, s->digits[0], s->digits[1]);
    } else if (obj == s->fields[0] || obj == s->fields[1]) {
        s->field = obj == s->fields[1] ? 1U : 0U;
        render_input(s);
    } else {
        for (int i = 0; i < 12; ++i) {
            if (obj == s->years[i]) {
                const int year = year_page(s) + i;
                s->cfg.view = M3_PICKER_MONTH;
                jump(s, year, s->cursor.month);
                return;
            }
            if (obj == s->keys[i]) {
                if (i == 9) {
                    s->digits[s->field][0] = '\0';
                    s->invalid = false;
                    render_input(s);
                } else {
                    edit(s, i == 11   ? LV_KEY_BACKSPACE
                            : i == 10 ? (uint32_t)'0'
                                      : (uint32_t)('1' + i));
                }
                return;
            }
        }
    }
}

static void day_event(lv_event_t *event) {
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_KEY && code != LV_EVENT_CLICKED && code != LV_EVENT_PRESSED &&
        code != LV_EVENT_RELEASED && code != LV_EVENT_PRESS_LOST) {
        return;
    }
    m3_tpl_date_picker_state_t *s = lv_event_get_user_data(event);
    lv_obj_t *obj = lv_event_get_current_target(event);
    int slot = 0;
    while (slot < 42 && s->days[slot].face != obj) {
        ++slot;
    }
    if (slot == 42) {
        return;
    }
    const m3_picker_date_t date = grid_date(s, slot);
    m3_ripple_t *ripple = &s->days[slot].ripple;
    if (code == LV_EVENT_KEY && valid(date)) {
        const uint32_t key = lv_event_get_key(event);
        const int right = s->cfg.rtl ? -1 : 1;
        const int delta = key == LV_KEY_RIGHT  ? right
                          : key == LV_KEY_LEFT ? -right
                          : key == LV_KEY_DOWN ? 7
                          : key == LV_KEY_UP   ? -7
                                               : 0;
        if (delta) {
            const m3_picker_date_t previous = s->cursor;
            s->cursor = date;
            if (m3_tpl_date_picker_move(s, delta)) {
                lv_obj_t *target = s->days[offset(s) + s->cursor.day - 1].face;
                if (lv_obj_get_group(target)) {
                    lv_group_focus_obj(target);
                }
            } else {
                s->cursor = previous;
            }
        }
    } else if (code == LV_EVENT_CLICKED) {
        (void)m3_tpl_date_picker_select(s, date);
    } else if (code == LV_EVENT_PRESSED && selectable(s, date)) {
        m3_ripple_press(ripple, lv_tick_get());
        wake(s);
    } else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && ripple->active) {
        m3_ripple_release(ripple, lv_tick_get());
        wake(s);
    }
}

static void build_calendar(m3_tpl_date_picker_state_t *s) {
    lv_obj_t *month = s->panels[M3_PICKER_MONTH];
    lv_obj_t *years = s->panels[M3_PICKER_YEAR];
    s->previous = control(s, s->root, true);
    s->month = control(s, s->root, true);
    s->next = control(s, s->root, true);
    lv_obj_set_hidden(lv_obj_get_child(s->previous, 0), true);
    lv_obj_set_hidden(lv_obj_get_child(s->next, 0), true);
    s->previous_icon = icon_slot(s, s->previous);
    lv_obj_center(s->previous_icon);
    s->next_icon = icon_slot(s, s->next);
    lv_obj_center(s->next_icon);
    s->month_icon = icon_slot(s, s->month);
    lv_obj_set_flex_flow(s->month, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(s->month, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    for (int i = 0; i < 7; ++i) {
        s->weekdays[i] = label(s, month, M3_LABEL_LARGE);
        lv_obj_set_width(s->weekdays[i], m3_dp(s->ctx->density, 48));
        lv_obj_set_style_text_align(s->weekdays[i], LV_TEXT_ALIGN_CENTER, 0);
    }
    for (int i = 0; i < 42; ++i) {
        m3_picker_day_t *cell = &s->days[i];
        cell->band = m3_box(month);
        lv_obj_set_clickable(cell->band, false);
        fill(cell->band, s->ctx->colors.secondary_container, LV_OPA_COVER);
    }
    for (int i = 0; i < 42; ++i) {
        m3_picker_day_t *cell = &s->days[i];
        cell->face = control(s, month, false);
        lv_obj_set_style_radius(cell->face, LV_RADIUS_CIRCLE, 0);
        cell->label = lv_obj_get_child(cell->face, 0);
        m3_ripple_init(&cell->ripple, cell->face);
        lv_obj_move_foreground(cell->label);
        lv_obj_add_event_cb(cell->face, day_event, LV_EVENT_ALL, s);
    }
    for (int i = 0; i < 12; ++i) {
        s->years[i] = control(s, years, true);
    }
}

static void build_input(m3_tpl_date_picker_state_t *s) {
    lv_obj_t *input = s->panels[M3_PICKER_INPUT];
    const m3_colors_t *c = &s->ctx->colors;
    const m3_density_t d = s->ctx->density;
    for (int i = 0; i < 2; ++i) {
        s->fields[i] = control(s, input, true);
        place(s, s->fields[i], 32, 8 + i * 49, 264, 44);
        lv_obj_set_style_radius(s->fields[i], m3_dp(d, 8), 0);
        lv_obj_set_style_border_width(s->fields[i], m3_dp(d, 1), 0);
        fill(s->fields[i], c->surface_container_highest, LV_OPA_COVER);
        lv_obj_add_event_cb(s->fields[i], field_key, LV_EVENT_KEY, s);
    }
    s->error = label(s, input, M3_LABEL_MEDIUM);
    lv_obj_set_style_text_color(s->error, c->error, 0);
    lv_obj_set_pos(s->error, m3_dp(d, 32), m3_dp(d, 104));
    static const char *const keys[] = {"1", "2", "3", "4",     "5", "6",
                                       "7", "8", "9", "Clear", "0", NULL};
    for (int i = 0; i < 12; ++i) {
        s->keys[i] = control(s, input, true);
        place(s, s->keys[i], 32 + i % 3 * 90, 126 + i / 3 * 47, 84, 40);
        fill(s->keys[i], c->surface_container_highest, LV_OPA_COVER);
        if (keys[i] != NULL) {
            caption(s->keys[i], keys[i]);
        } else {
            lv_obj_set_hidden(lv_obj_get_child(s->keys[i], 0), true);
            lv_obj_t *slot = m3_box(s->keys[i]);
            /* Compensate for the demo's density scaling so the glyph renders at
             * 20-24 dp on screen while its live bounds stay inside the key. */
            const float backspace_dp = 44.0f;
            lv_obj_set_size(slot, m3_dp(d, backspace_dp), m3_dp(d, backspace_dp));
            lv_obj_set_clickable(slot, false);
            lv_obj_set_scrollable(slot, false);
            lv_obj_t *icon = lv_image_create(slot);
            lv_obj_set_clickable(icon, false);
            lv_obj_set_scrollable(icon, false);
            if (m3_material_symbol_apply_sized(icon, M3_MATERIAL_SYMBOL_BACKSPACE, d, c->on_surface,
                                               backspace_dp)) {
                lv_obj_center(icon);
            } else {
                lv_obj_set_hidden(icon, true);
            }
            lv_obj_center(slot);
        }
    }
    s->apply = control(s, input, true);
    fill(s->apply, c->primary, LV_OPA_COVER);
    lv_obj_set_style_text_color(lv_obj_get_child(s->apply, 0), c->on_primary, 0);
}

static void deleted(lv_event_t *event) {
    m3_tpl_date_picker_state_t *s = lv_event_get_user_data(event);
    lv_obj_t *root = lv_event_get_current_target(event);
    if (s->size_event != NULL && root != NULL) {
        lv_obj_remove_event_dsc(root, s->size_event);
    }
    s->size_event = NULL;
    lv_obj_clean(root);
    if (s->clock) {
        lv_timer_delete(s->clock);
    }
    s->clock = NULL;
    s->root = NULL;
    s->ticking = false;
    s->relayouting = false;
}

lv_obj_t *m3_tpl_date_picker_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_date_picker_state_t *s,
                                    const m3_tpl_date_picker_cfg_t *cfg) {
    const m3_tpl_date_picker_cfg_t initial = *cfg;
    *s = (m3_tpl_date_picker_state_t){.ctx = ctx};
    s->root = m3_box(parent);
    lv_obj_set_style_radius(s->root, m3_dp(ctx->density, 28), 0);
    lv_obj_set_overflow_visible(s->root, false);
    fill(s->root, ctx->colors.surface_container_high, LV_OPA_COVER);
    s->header = m3_box(s->root);
    s->title = label(s, s->header, M3_LABEL_LARGE);
    lv_label_set_long_mode(s->title, LV_LABEL_LONG_DOT);
    single_line(s->title);
    s->headline = label(s, s->header, M3_HEADLINE_LARGE);
    lv_label_set_long_mode(s->headline, LV_LABEL_LONG_DOT);
    s->toggle = control(s, s->header, true);
    lv_obj_t *toggle_label = lv_obj_get_child(s->toggle, 0);
    m3_type_apply(toggle_label, ctx->density, M3_LABEL_LARGE, false);
    lv_obj_set_width(toggle_label, m3_dp(ctx->density, 112));
    lv_label_set_long_mode(toggle_label, LV_LABEL_LONG_DOT);
    single_line(toggle_label);
    lv_obj_set_style_text_align(toggle_label, LV_TEXT_ALIGN_CENTER, 0);
    for (int i = 0; i < 3; ++i) {
        s->panels[i] = m3_box(s->root);
    }
    build_calendar(s);
    build_input(s);
    s->clock = lv_timer_create(animate, 16, s);
    if (s->clock) {
        lv_timer_pause(s->clock);
    }
    lv_obj_add_event_cb(s->root, deleted, LV_EVENT_DELETE, s);
    m3_tpl_date_picker_sync(s, &initial);
    s->size_event = lv_obj_add_event_cb(s->root, picker_resized, LV_EVENT_SIZE_CHANGED, s);
    if (s->size_event == NULL) {
        m3_tpl_date_picker_destroy(s);
        return NULL;
    }
    return s->root;
}

void m3_tpl_date_picker_sync(m3_tpl_date_picker_state_t *s, const m3_tpl_date_picker_cfg_t *cfg) {
    s->cfg = *cfg;
    if (s->cfg.view != M3_PICKER_YEAR && s->cfg.view != M3_PICKER_INPUT) {
        s->cfg.view = M3_PICKER_MONTH;
    }
    if (!selectable(s, s->cfg.start)) {
        s->cfg.start = (m3_picker_date_t){0};
    }
    if (!s->cfg.range || !valid(s->cfg.start) || !interval(s, s->cfg.start, s->cfg.end)) {
        s->cfg.end = (m3_picker_date_t){0};
    }
    if (valid(s->cfg.start)) {
        s->cursor = s->cfg.start;
    } else if (!valid(s->cursor)) {
        s->cursor = valid(s->cfg.today) ? s->cfg.today : (m3_picker_date_t){2000, 1, 1};
    }
    if (s->root) {
        draft(s);
        render(s);
    }
}

void m3_tpl_date_picker_destroy(m3_tpl_date_picker_state_t *s) {
    if (s->root) {
        lv_obj_delete(s->root);
    }
}

static bool demo_blocked(m3_picker_date_t date, void *user) {
    (void)user;
    return date.day == 12 || date.day == 13;
}

typedef struct {
    m3_tpl_date_picker_state_t state;
    m3_context_t ctx;
} m3_picker_demo_t;

static void demo_free(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

void m3_tpl_date_picker_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    static const m3_picker_locale_t french = {
        .months = {"Janvier", "Fevrier", "Mars", "Avril", "Mai", "Juin", "Juillet", "Aout",
                   "Septembre", "Octobre", "Novembre", "Decembre"},
        .weekdays = {"D", "L", "M", "M", "J", "V", "S"},
        .first_weekday = 1,
        .order = M3_PICKER_DMY,
        .range_title = "Choisir les dates",
        .calendar = "Calendrier",
        .input = "Saisie",
        .apply = "Valider",
        .invalid = "Dates invalides",
    };
    static const m3_picker_locale_t compact_french = {
        .months = {"Janvier", "Fevrier", "Mars", "Avril", "Mai", "Juin", "Juillet", "Aout",
                   "Septembre", "Octobre", "Novembre", "Decembre"},
        .weekdays = {"D", "L", "M", "M", "J", "V", "S"},
        .first_weekday = 1,
        .order = M3_PICKER_DMY,
        .range_title = "Dates",
        .calendar = "Agenda",
        .input = "Saisie",
        .apply = "Valider",
        .invalid = "Dates invalides",
    };
    static const m3_tpl_date_picker_cfg_t examples[] = {
        {.start = {2024, 2, 29}, .today = {2024, 2, 16}, .blocked = demo_blocked},
        {.start = {2024, 2, 27},
         .end = {2024, 3, 4},
         .today = {2024, 2, 29},
         .locale = &french,
         .range = true,
         .rtl = true},
        {.start = {2024, 3, 4},
         .end = {2024, 3, 9},
         .locale = &french,
         .range = true,
         .view = M3_PICKER_INPUT},
        {.start = {2024, 6, 8}, .view = M3_PICKER_YEAR},
        {.start = {2024, 3, 4},
         .end = {2024, 3, 9},
         .locale = &compact_french,
         .range = true,
         .view = M3_PICKER_INPUT},
    };
    lv_display_t *display = lv_obj_get_display(stage);
    const int32_t screen_w = lv_display_get_horizontal_resolution(display);
    const int32_t screen_h = lv_display_get_vertical_resolution(display);
    const m3_density_t caller = ctx->density;
    const int32_t pad = m3_dp(caller, 16);
    const int32_t toolbar = m3_dp(caller, 56);
    const int32_t avail_w = screen_w - pad * 2;
    const int32_t avail_h = screen_h - toolbar - pad * 2;
    const float dpi = caller.dpi > 0.0f ? caller.dpi : 160.0f;
    const float px_per_dp = dpi / 160.0f;
    const float screen_w_dp = (float)screen_w / px_per_dp;
    unsigned count = 2;
    if (screen_w_dp >= 780.0f) {
        count = 4;
    } else if (screen_w_dp >= 620.0f) {
        count = 3;
    }
    static const unsigned choices[3][4] = {{0, 4, 0, 0}, {0, 1, 2, 0}, {0, 1, 2, 3}};
    const unsigned *picked = choices[count - 2U];
    float total_w = 12.0f;
    float max_h = 0.0f;
    for (unsigned i = 0; i < count; ++i) {
        const bool input = examples[picked[i]].view == M3_PICKER_INPUT;
        total_w += input ? 328.0f : 360.0f;
        const float item_h = input ? 512.0f : 568.0f;
        if (item_h > max_h) {
            max_h = item_h;
        }
    }
    float scale = (float)avail_w / (total_w * px_per_dp);
    const float height_scale = (float)avail_h / (max_h * px_per_dp);
    if (height_scale < scale) {
        scale = height_scale;
    }
    if (scale > 1.0f) {
        scale = 1.0f;
    }
    if (scale < 0.05f) {
        scale = 0.05f;
    }
    m3_density_t demo_density = caller;
    demo_density.dpi = dpi * scale * 0.99f;
    if (demo_density.dpi < 1.0f) {
        demo_density.dpi = 1.0f;
    }
    lv_obj_t *row = m3_box(stage);
    lv_obj_set_size(row, avail_w, avail_h);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, m3_dp(demo_density, 4), 0);
    for (unsigned i = 0; i < count; ++i) {
        m3_picker_demo_t *item = lv_malloc(sizeof *item);
        if (item) {
            item->ctx = *ctx;
            item->ctx.density = demo_density;
            lv_obj_t *root =
                m3_tpl_date_picker_create(row, &item->ctx, &item->state, &examples[picked[i]]);
            lv_obj_add_event_cb(root, demo_free, LV_EVENT_DELETE, item);
        }
    }
}
