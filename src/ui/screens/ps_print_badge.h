/*
 * Purpose: Renders M3 file-type pill badges and badged thumbnail holders for tiles.
 * Ownership: Creates children of the caller's parent; widgets are LVGL-owned.
 * Thread/reentrancy: Single UI thread only.
 * Allocation/lifetime: Borrowed LVGL objects; no module state or retained refs.
 * Related: ui/screens/ps_print_badge.c, ui/screens/ps_print_titles.h
 */
#ifndef PS_PRINT_BADGE_H
#define PS_PRINT_BADGE_H

#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_types.h"
#include "ui/screens/ps_print_titles.h"

#include "lvgl.h"

/* Role pair used for a file-type badge (opaque container + contrasting text). */
void ps_print_badge_roles(ps_print_file_type type, ps_ui_m3_role_t *bg, ps_ui_m3_role_t *fg);
/* Non-clickable, event-bubbling pill label for the file's type ("GCODE", "3MF", "TXT", "N/A"). */
lv_obj_t *ps_print_type_badge(lv_obj_t *parent, const char *filename);
/* Square full-bleed thumbnail with a compact file-type badge overlaid top-left. */
lv_obj_t *ps_print_badged_thumb(lv_obj_t *parent, const char *thumb_key, const char *filename,
                                int32_t size);
/* Rectangular thumbnail with a top-left badge. Append a caption as the last child. */
lv_obj_t *ps_print_badged_thumb_box(lv_obj_t *parent, const char *thumb_key, const char *filename,
                                    int32_t width, int32_t height, int32_t thumb_size);

#endif /* PS_PRINT_BADGE_H */
