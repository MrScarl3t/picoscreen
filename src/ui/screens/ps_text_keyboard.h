/* Purpose: Shared compact alphanumeric touch keyboard for modal text entry.
 * Ownership: Creates widgets under caller's parent; keyboard state is module-static.
 * Threading: Single UI thread only; callbacks append to the bound textarea.
 * Lifetime: Widgets are LVGL-owned; key strings are static literals.
 * Related: ui/screens/ps_text_keyboard.c, ps_system_network.c, ps_system_printers.c
 */
#ifndef PS_TEXT_KEYBOARD_H
#define PS_TEXT_KEYBOARD_H

#include "lvgl.h"

lv_obj_t *ps_text_keyboard(lv_obj_t *parent, lv_obj_t *textarea);

/* Adds a button that opens the shared keyboard inside host on demand. */
lv_obj_t *ps_text_keyboard_toggle_button(lv_obj_t *parent, lv_obj_t *host, lv_obj_t *textarea);

#endif /* PS_TEXT_KEYBOARD_H */
