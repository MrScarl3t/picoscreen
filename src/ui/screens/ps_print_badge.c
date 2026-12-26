/*
 * Purpose: Implements M3 file-type pill badges and overlay thumbnail holders.
 * Ownership: Creates LVGL children under the caller's parent.
 * Thread/reentrancy: Single UI thread only.
 * Allocation/lifetime: Widgets are owned by the parent tree; no heap state.
 * Related: ui/screens/ps_print_badge.h, ui/ps_ui_util.h, ui/ps_ui_m3.h
 */
#include "ui/screens/ps_print_badge.h"

#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

void ps_print_badge_roles(ps_print_file_type type, ps_ui_m3_role_t *bg, ps_ui_m3_role_t *fg) {
    ps_ui_m3_role_t background = PS_UI_M3_ROLE_ERROR_CONTAINER;
    ps_ui_m3_role_t foreground = PS_UI_M3_ROLE_ON_ERROR_CONTAINER;
    switch (type) {
    case PS_PRINT_FILE_GCODE:
        background = PS_UI_M3_ROLE_PRIMARY_CONTAINER;
        foreground = PS_UI_M3_ROLE_ON_PRIMARY_CONTAINER;
        break;
    case PS_PRINT_FILE_3MF:
        background = PS_UI_M3_ROLE_SECONDARY_CONTAINER;
        foreground = PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER;
        break;
    case PS_PRINT_FILE_TEXT:
        background = PS_UI_M3_ROLE_SURFACE_HIGH;
        foreground = PS_UI_M3_ROLE_ON_SURFACE;
        break;
    case PS_PRINT_FILE_UNKNOWN:
    default:
        break;
    }
    if (bg)
        *bg = background;
    if (fg)
        *fg = foreground;
}

lv_obj_t *ps_print_type_badge(lv_obj_t *parent, const char *filename) {
    ps_print_file_type type;
    ps_ui_m3_role_t bg = PS_UI_M3_ROLE_ERROR_CONTAINER;
    ps_ui_m3_role_t fg = PS_UI_M3_ROLE_ON_ERROR_CONTAINER;
    lv_obj_t *badge;
    if (!parent)
        return NULL;
    type = ps_print_file_type_of(filename);
    ps_print_badge_roles(type, &bg, &fg);
    badge = ps_ui_chip(parent, ps_print_file_type_label(type), bg, fg);
    if (!badge)
        return NULL;
    ps_ui_text_font(badge, ps_ui_m3_font_base(12));
    ps_ui_pad(badge, ps_ui_m3_space(1), 0, 0);
    ps_ui_pad_horizontal(badge, ps_ui_m3_space(2));
    lv_obj_set_clickable(badge, false);
    lv_obj_set_event_bubble(badge, true);
    return badge;
}

lv_obj_t *ps_print_badged_thumb_box(lv_obj_t *parent, const char *thumb_key, const char *filename,
                                    int32_t width, int32_t height, int32_t thumb_size) {
    lv_obj_t *holder;
    lv_obj_t *thumb;
    lv_obj_t *badge;
    int32_t inset = ps_ui_m3_scale_px(4);
    (void)thumb_size;
    if (!parent || width <= 0 || height <= 0)
        return NULL;
    holder = lv_obj_create(parent);
    if (!holder)
        return NULL;
    lv_obj_set_size(holder, width, height);
    lv_obj_set_scrollable(holder, false);
    lv_obj_set_clickable(holder, false);
    lv_obj_set_event_bubble(holder, true);
    ps_ui_transparent(holder);
    lv_obj_set_flex_flow(holder, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(holder, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);

    thumb = ps_ui_thumb_image_box(holder, thumb_key, width, 0);
    if (thumb)
        lv_obj_set_flex_grow(thumb, 1);
    badge = ps_print_type_badge(holder, filename);
    if (badge && thumb) {
        lv_obj_set_floating(badge, true);
        lv_obj_align(badge, LV_ALIGN_TOP_LEFT, inset, inset);
    } else if (badge) {
        ps_ui_m3_num(badge, LV_STYLE_MARGIN_TOP, inset, 0);
        ps_ui_m3_num(badge, LV_STYLE_MARGIN_LEFT, inset, 0);
    }
    if (!thumb) {
        /* Let the badge and caption take their measured heights before sizing the cube. */
        ps_ui_m3_style_apply_bg(holder, PS_UI_M3_ROLE_SURFACE_CONTAINER_HIGH);
        lv_obj_t *fallback = ps_ui_thumb_box(holder, NULL, width, 0);
        if (fallback)
            lv_obj_set_flex_grow(fallback, 1);
    }
    return holder;
}

lv_obj_t *ps_print_badged_thumb(lv_obj_t *parent, const char *thumb_key, const char *filename,
                                int32_t size) {
    return ps_print_badged_thumb_box(parent, thumb_key, filename, size, size, size);
}
