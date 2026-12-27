/* Purpose: Read a layout scope's direction for configs with an explicit RTL flag.
 * Ownership: Callers own the direction policy and LVGL owns the scope object.
 * Threading: Read object styles on the LVGL thread.
 * Lifetime: The scope must be live for the duration of the call.
 * Related: docs/rtl_layout.md and tests/test_rtl_layout.c.
 */
#ifndef M3_RTL_LAYOUT_H
#define M3_RTL_LAYOUT_H

#include <lvgl/lvgl.h>
#include <stdbool.h>

/* Set LTR or RTL on the layout scope. AUTO is reserved for text detection. */
static inline bool m3_rtl_layout_is_rtl(const lv_obj_t *scope) {
    return lv_obj_get_style_base_dir(scope, LV_PART_MAIN) == LV_BASE_DIR_RTL;
}

#endif
