/*
 * Purpose: First-party symbol-only fallback fonts for LV_SYMBOL_* glyphs.
 * Ownership: Owns immutable fallback font descriptors and extracted glyph data.
 * Threading: Read-only static data; safe for concurrent glyph lookups.
 * Lifetime: Static lifetime; callers only borrow const font pointers.
 * Related: ui/ps_ui_m3.c, scripts/gen-symbol-fallback.py, third_party/lvgl
 */
#ifndef PS_UI_SYMBOL_FONTS_H
#define PS_UI_SYMBOL_FONTS_H

#include "lvgl.h"

extern const lv_font_t ps_symbol_font_10;
extern const lv_font_t ps_symbol_font_12;
extern const lv_font_t ps_symbol_font_14;
extern const lv_font_t ps_symbol_font_16;
extern const lv_font_t ps_symbol_font_18;
extern const lv_font_t ps_symbol_font_20;
extern const lv_font_t ps_symbol_font_22;
extern const lv_font_t ps_symbol_font_24;
extern const lv_font_t ps_symbol_font_28;
extern const lv_font_t ps_symbol_font_30;
extern const lv_font_t ps_symbol_font_34;
extern const lv_font_t ps_symbol_font_36;

#endif
