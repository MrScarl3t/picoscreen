/*
 * Purpose: Declares the Material 3 theme mode enum without pulling LVGL or widget headers.
 * Ownership: Pure value enum; no state or allocated objects.
 * Threading: Safe across threads as an immutable enum definition.
 * Lifetime: Compile-time type definition only.
 * Related: ui/ps_ui_types.h, ui/ps_ui_m3.h
 */
#ifndef PS_UI_MODE_H
#define PS_UI_MODE_H

typedef enum { PS_UI_M3_MODE_LIGHT = 0, PS_UI_M3_MODE_DARK } ps_ui_m3_mode_t;

#endif /* PS_UI_MODE_H */
