/*
 * Purpose: Shared file-modal preview, filename and metadata header for Print/USB popups.
 * Ownership: Builds children under the caller's parent; returned row is LVGL-owned.
 * Threading: Single UI thread only; no module state.
 * Lifetime: Borrowed LVGL objects; preview uses ps_ui_thumb/ps_ui_cube transparently.
 * Related: ui/screens/ps_modal_print.c, ps_modal_usb.c, ps_print_actions.c
 */
#ifndef PS_MODAL_FILE_H
#define PS_MODAL_FILE_H

#include <stdint.h>

#include "ui/ps_ui_types.h"

#include "lvgl.h"

/* Responsive popup preview edge: 88 px compact, up to 120 px on tall displays. */
int32_t ps_modal_file_preview_size(void);
/* Builds a transparent preview with full wrapped filename and full metadata. */
lv_obj_t *ps_modal_file_head_create(lv_obj_t *parent, const ps_ui_file *file,
                                    const char *display_name, int32_t preview_size);

#endif /* PS_MODAL_FILE_H */
