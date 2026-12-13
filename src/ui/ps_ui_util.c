/*
 * Purpose: Implements shared container, card, label, and subject-binding helpers.
 * Ownership: Creates LVGL children under the caller's parent.
 * Threading: Single UI thread only.
 * Lifetime: Borrowed object pointers; no heap beyond LVGL objects.
 * Related: ui/ps_ui_util.h, libs/m3e/m3e_tokens.h
 */
#include "ui/ps_ui_util.h"

#include <string.h>

typedef struct ps_bool_text {
    lv_obj_t *label;
    const char *on_text;
    const char *off_text;
} ps_bool_text;

lv_obj_t *ps_ui_row(lv_obj_t *parent) {
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_size(row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_transparent(row);
    return row;
}

lv_obj_t *ps_ui_col(lv_obj_t *parent) {
    lv_obj_t *col = lv_obj_create(parent);
    lv_obj_set_scrollable(col, false);
    lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    ps_ui_transparent(col);
    return col;
}

void ps_ui_transparent(lv_obj_t *obj) {
    if (!obj)
        return;
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}

void ps_ui_pad(lv_obj_t *obj, int32_t all, int32_t row_gap, int32_t col_gap) {
    if (!obj)
        return;
    lv_obj_set_style_pad_all(obj, all, 0);
    lv_obj_set_style_pad_row(obj, row_gap, 0);
    lv_obj_set_style_pad_column(obj, col_gap, 0);
}

void ps_ui_min_height(lv_obj_t *obj, int32_t height) {
    if (!obj)
        return;
    lv_obj_set_style_min_height(obj, height, 0);
}

ps_card_parts ps_ui_card(lv_obj_t *parent, const char *title, m3e_card_variant_t variant) {
    ps_card_parts parts = {0};
    parts.card = m3e_card_create(parent, variant);
    parts.header = m3e_card_header(parts.card);
    parts.body = m3e_card_body(parts.card);
    parts.footer = m3e_card_footer(parts.card);
    if (title)
        m3e_card_set_title(parts.card, title);
    lv_obj_set_flex_grow(parts.body, 0);
    return parts;
}

void ps_ui_card_fill(ps_card_parts *parts) {
    if (parts && parts->body)
        lv_obj_set_flex_grow(parts->body, 1);
}

lv_obj_t *ps_ui_label(lv_obj_t *parent, const char *text, m3e_text_role_t text_role,
                      m3e_role_t color_role) {
    return m3e_label_create(parent, text ? text : "", text_role, color_role);
}

lv_obj_t *ps_ui_bind_int(lv_obj_t *parent, lv_subject_t *subject, const char *fmt,
                         m3e_text_role_t text_role, m3e_role_t color_role) {
    lv_obj_t *label = ps_ui_label(parent, "", text_role, color_role);
    lv_label_bind_text(label, subject, fmt);
    return label;
}

lv_obj_t *ps_ui_bind_str(lv_obj_t *parent, lv_subject_t *subject, m3e_text_role_t text_role,
                         m3e_role_t color_role) {
    lv_obj_t *label = ps_ui_label(parent, "", text_role, color_role);
    lv_label_bind_text(label, subject, NULL);
    return label;
}

lv_obj_t *ps_ui_caption(lv_obj_t *parent, const char *text, m3e_role_t color_role) {
    return m3e_label_create(parent, text, M3E_TEXT_LABEL, color_role);
}

lv_obj_t *ps_ui_chip(lv_obj_t *parent, const char *text, m3e_role_t bg_role, m3e_role_t fg_role) {
    lv_obj_t *chip = m3e_label_create(parent, text, M3E_TEXT_LABEL, fg_role);
    lv_obj_set_style_bg_opa(chip, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(chip, m3e_color(bg_role), 0);
    lv_obj_set_style_radius(chip, m3e_shape_radius(M3E_SHAPE_FULL), 0);
    lv_obj_set_style_pad_hor(chip, m3e_space(2), 0);
    lv_obj_set_style_pad_ver(chip, m3e_space(1), 0);
    return chip;
}

static void bool_text_cb(lv_observer_t *observer, lv_subject_t *subject) {
    ps_bool_text *ctx = lv_observer_get_user_data(observer);
    if (!ctx || !ctx->label)
        return;
    lv_label_set_text(ctx->label, lv_subject_get_int(subject) ? ctx->on_text : ctx->off_text);
}

static void bool_text_delete(lv_event_t *e) {
    ps_bool_text *ctx = lv_event_get_user_data(e);
    if (ctx)
        lv_free(ctx);
}

void ps_ui_bind_bool_text(lv_obj_t *label, lv_subject_t *subject, const char *on_text,
                          const char *off_text) {
    if (!label || !subject)
        return;
    ps_bool_text *ctx = lv_malloc(sizeof(*ctx));
    if (!ctx)
        return;
    ctx->label = label;
    ctx->on_text = on_text;
    ctx->off_text = off_text;
    lv_subject_add_observer_obj(subject, bool_text_cb, label, ctx);
    lv_obj_add_event_cb(label, bool_text_delete, LV_EVENT_DELETE, ctx);
    lv_label_set_text(label, lv_subject_get_int(subject) ? on_text : off_text);
}

void ps_ui_text_center(lv_obj_t *obj) {
    if (obj)
        lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, 0);
}

void ps_ui_dense(lv_obj_t *obj) {
    if (!obj)
        return;
    lv_obj_set_style_min_height(obj, 34, 0);
    lv_obj_set_style_min_width(obj, 0, 0);
    lv_obj_set_style_pad_ver(obj, 4, 0);
    lv_obj_set_style_pad_hor(obj, 8, 0);
    lv_obj_set_style_text_font(obj, &lv_font_montserrat_14, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *child = lv_obj_get_child(obj, (int32_t)i);
        if (child && lv_obj_check_type(child, &lv_label_class))
            lv_obj_set_style_text_font(child, &lv_font_montserrat_14, 0);
    }
}

void ps_ui_button_fit(lv_obj_t *button) {
    if (!button)
        return;
    lv_obj_t *label = lv_obj_get_child(button, 0);
    if (!label)
        return;
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_width(label, LV_PCT(100));
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
}

lv_obj_t *ps_ui_dot(lv_obj_t *parent, m3e_role_t role, int32_t size) {
    lv_obj_t *dot = lv_obj_create(parent);
    lv_obj_set_size(dot, size, size);
    lv_obj_set_scrollable(dot, false);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(dot, m3e_color(role), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_set_style_pad_all(dot, 0, 0);
    return dot;
}

lv_obj_t *ps_ui_color_swatch(lv_obj_t *parent, uint32_t rgb, int32_t size) {
    lv_obj_t *swatch;
    if (rgb == 0) {
        return ps_ui_dot(parent, M3E_ROLE_OUTLINE, size);
    }
    swatch = ps_ui_dot(parent, M3E_ROLE_OUTLINE, size);
    lv_obj_set_style_bg_color(
        swatch, lv_color_make((uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb), 0);
    lv_obj_set_style_border_width(swatch, 1, 0);
    lv_obj_set_style_border_color(swatch, m3e_color(M3E_ROLE_OUTLINE), 0);
    lv_obj_set_style_border_opa(swatch, LV_OPA_COVER, 0);
    return swatch;
}

void ps_ui_input_style(lv_obj_t *textarea) {
    if (!textarea)
        return;
    lv_obj_set_height(textarea, 48);
    lv_obj_set_style_bg_color(textarea, m3e_color(M3E_ROLE_SURFACE_CONTAINER_HIGH), 0);
    lv_obj_set_style_bg_opa(textarea, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(textarea, m3e_color(M3E_ROLE_ON_SURFACE), 0);
    lv_obj_set_style_text_color(textarea, m3e_color(M3E_ROLE_ON_SURFACE_VARIANT),
                                LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(textarea, m3e_color(M3E_ROLE_OUTLINE_VARIANT), 0);
    lv_obj_set_style_border_width(textarea, 1, 0);
    lv_obj_set_style_radius(textarea, m3e_shape_radius(M3E_SHAPE_SM), 0);
    lv_obj_set_style_pad_hor(textarea, m3e_space(2), 0);
}

void ps_ui_compact_button(lv_obj_t *button, int32_t size) {
    if (!button)
        return;
    lv_obj_set_style_min_width(button, 0, 0);
    lv_obj_set_style_pad_hor(button, 0, 0);
    lv_obj_set_size(button, size, size);
}

void ps_ui_single_line(lv_obj_t *label) {
    if (!label)
        return;
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_LEFT, 0);
}

bool ps_ui_module_enabled(const ps_ui_model *model, ps_module_id id) {
    if (!model || id < 0 || id >= PS_MODULE_COUNT)
        return false;
    return model->modules == 0 || (model->modules & (1u << (uint32_t)id)) != 0;
}

bool ps_ui_queue_available(const ps_ui_model *model) {
    return model && (model->caps.flags & PS_CAP_JOB_QUEUE) != 0 &&
           ps_ui_module_enabled(model, PS_MODULE_JOB_QUEUE);
}

bool ps_ui_history_available(const ps_ui_model *model) {
    return model && (model->caps.flags & PS_CAP_HISTORY) != 0 &&
           ps_ui_module_enabled(model, PS_MODULE_HISTORY);
}

static ps_thumb_cache s_thumbs;
static bool s_thumbs_ready;

ps_thumb_cache *ps_ui_thumb_cache(void) {
    if (!s_thumbs_ready) {
        ps_thumb_cache_init(&s_thumbs);
        s_thumbs_ready = true;
    }
    return &s_thumbs;
}

typedef struct ps_thumb_image {
    lv_image_dsc_t dsc;
    uint16_t *pixels;
    lv_obj_t *obj;
} ps_thumb_image;

static void thumb_image_delete(lv_event_t *e) {
    ps_thumb_image *image = lv_event_get_user_data(e);
    if (image) {
        lv_free(image->pixels);
        lv_free(image);
    }
}

lv_obj_t *ps_ui_thumb(lv_obj_t *parent, const char *key, int32_t size) {
    ps_thumb_view view;
    ps_thumb_cache *cache = ps_ui_thumb_cache();
    if (key && key[0] != '\0' && ps_thumb_cache_get(cache, key, &view)) {
        ps_thumb_image *image = lv_malloc(sizeof(*image));
        size_t bytes = (size_t)view.width * view.height * sizeof(uint16_t);
        uint16_t *pixels = lv_malloc(bytes);
        if (image && pixels) {
            memset(image, 0, sizeof(*image));
            memcpy(pixels, view.pixels, bytes);
            image->pixels = pixels;
            image->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
            image->dsc.header.cf = LV_COLOR_FORMAT_RGB565;
            image->dsc.header.w = view.width;
            image->dsc.header.h = view.height;
            image->dsc.header.stride = (uint32_t)view.width * 2u;
            image->dsc.data_size = (uint32_t)bytes;
            image->dsc.data = (const uint8_t *)pixels;
            image->obj = lv_image_create(parent);
            if (image->obj) {
                lv_image_set_src(image->obj, &image->dsc);
                lv_image_set_scale(image->obj, (uint32_t)((size * 256) / PS_THUMB_TILE));
                lv_obj_set_size(image->obj, size, size);
                lv_obj_add_event_cb(image->obj, thumb_image_delete, LV_EVENT_DELETE, image);
                return image->obj;
            }
        }
        lv_free(pixels);
        lv_free(image);
    }
    lv_obj_t *fallback =
        ps_ui_label(parent, LV_SYMBOL_FILE, M3E_TEXT_HEADLINE, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_size(fallback, size, size);
    ps_ui_text_center(fallback);
    return fallback;
}
