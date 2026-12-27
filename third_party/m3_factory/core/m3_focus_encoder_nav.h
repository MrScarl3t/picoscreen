/* Purpose: Share LVGL focus traversal between keypad and rotary encoder inputs.
 * Ownership: Caller owns the input devices, group and focus targets.
 * Threading: Call on the LVGL display thread.
 * Lifetime: Bindings follow LVGL device and group lifetimes.
 * Related: m3_focus_encoder_nav.c and docs/focus_encoder_nav.md.
 */
#ifndef M3_FOCUS_ENCODER_NAV_H
#define M3_FOCUS_ENCODER_NAV_H

#include <lvgl/lvgl.h>
#include <stdbool.h>

/* Bind a keypad or encoder to group. Pass NULL group to detach the device.
 * Return false for a NULL device or any other input type. */
bool m3_focus_encoder_nav_bind(lv_indev_t *indev, lv_group_t *group);

/* Move one eligible target in group order for a component-specific navigation key.
 * A NULL group or a group in edit mode leaves focus alone. */
void m3_focus_encoder_nav_step(lv_group_t *group, bool forward);

#endif
