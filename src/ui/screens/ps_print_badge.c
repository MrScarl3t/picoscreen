/*
 * Purpose: Implements M3 file-type pill badges and overlay thumbnail holders.
 * Ownership: Creates LVGL children under the caller's parent.
 * Thread/reentrancy: Single UI thread only.
 * Allocation/lifetime: Widgets are owned by the parent tree; no heap state.
 * Related: ui/screens/ps_print_badge.h, ui/ps_ui_util.h, libs/m3e/m3e_tokens.h
 */
#include "ui/screens/ps_print_badge.h"

#include "m3e/m3e_tokens.h"
#include "ui/ps_ui_util.h"

void ps_print_badge_roles(ps_print_file_type type, m3e_role_t *bg, m3e_role_t *fg) {
    m3e_role_t background = M3E_ROLE_ERROR_CONTAINER;
    m3e_role_t foreground = M3E_ROLE_ON_ERROR_CONTAINER;
    switch (type) {
    case PS_PRINT_FILE_GCODE:
        background = M3E_ROLE_PRIMARY_CONTAINER;
        foreground = M3E_ROLE_ON_PRIMARY_CONTAINER;
        break;
    case PS_PRINT_FILE_3MF:
        background = M3E_ROLE_SECONDARY_CONTAINER;
        foreground = M3E_ROLE_ON_SECONDARY_CONTAINER;
        break;
    case PS_PRINT_FILE_TEXT:
        background = M3E_ROLE_SURFACE_HIGH;
        foreground = M3E_ROLE_ON_SURFACE;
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
    m3e_role_t bg = M3E_ROLE_ERROR_CONTAINER;
    m3e_role_t fg = M3E_ROLE_ON_ERROR_CONTAINER;
    lv_obj_t *badge;
    if (!parent)
        return NULL;
    type = ps_print_file_type_of(filename);
    ps_print_badge_roles(type, &bg, &fg);
    badge = ps_ui_chip(parent, ps_print_file_type_label(type), bg, fg);
    if (!badge)
        return NULL;
    ps_ui_text_font(badge, &lv_font_montserrat_10);
    ps_ui_pad(badge, m3e_space(1), 0, 0);
    lv_obj_set_clickable(badge, false);
    lv_obj_set_event_bubble(badge, true);
    return badge;
}

lv_obj_t *ps_print_badged_thumb_box(lv_obj_t *parent, const char *thumb_key, const char *filename,
                                    int32_t width, int32_t height, int32_t thumb_size) {
    lv_obj_t *holder;
    lv_obj_t *thumb;
    lv_obj_t *badge;
    int32_t inset = m3e_scale_px(4);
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
    thumb = ps_ui_thumb_box(holder, thumb_key, width, height);
    if (thumb)
        lv_obj_align(thumb, LV_ALIGN_CENTER, 0, 0);
    badge = ps_print_type_badge(holder, filename);
    if (badge) {
        lv_obj_set_floating(badge, true);
        lv_obj_align(badge, LV_ALIGN_TOP_LEFT, inset, inset);
    }
    return holder;
}

lv_obj_t *ps_print_badged_thumb(lv_obj_t *parent, const char *thumb_key, const char *filename,
                                int32_t size) {
    return ps_print_badged_thumb_box(parent, thumb_key, filename, size, size, size);
}
