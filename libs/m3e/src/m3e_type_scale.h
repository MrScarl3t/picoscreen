/*
 * Purpose: maps m3e text roles and base Montserrat sizes through the type scale.
 * Ownership: module-owned static font table; callers borrow const lv_font_t pointers.
 * Thread/reentrancy: not thread-safe; call from the single UI thread after lv_init().
 * Allocation/lifetime: static storage only; font pointers live for the process.
 * Related: m3e_tokens.c, m3e_font_resolve, m3e_text_style.
 */
#ifndef M3E_TYPE_SCALE_H
#define M3E_TYPE_SCALE_H

#include "lvgl.h"
#include "m3e/m3e_tokens.h"

int32_t m3e__font_base_px(const lv_font_t *font);
const lv_font_t *m3e__font_nearest(int32_t px);
const lv_font_t *m3e__font_for_scaled_base(int32_t base_px, int32_t scale_pct);
const lv_font_t *m3e__font_for_text_role(m3e_text_role_t role, int32_t scale_pct);

#endif /* M3E_TYPE_SCALE_H */
