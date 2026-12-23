/*
 * Purpose: Declares the fixed-height console G-code suggestion row bound to the textarea.
 * Ownership: Row is an LVGL child of parent; module keeps transient row/textarea pointers.
 * Threading: Single UI thread only.
 * Lifetime: Row persists; chip children are rebuilt on match changes and row delete resets state.
 * Related: ui/screens/ps_console.c, ui/ps_ui_util.h
 */
#ifndef PS_CONSOLE_AUTOCOMPLETE_H
#define PS_CONSOLE_AUTOCOMPLETE_H

#include "lvgl.h"

/* Creates a permanently reserved, horizontally scrollable suggestion row. */
/* If supplied, quick and the suggestions share one row in the parent layout. */
lv_obj_t *ps_console_autocomplete_create(lv_obj_t *parent, lv_obj_t *textarea, lv_obj_t *quick);

/* Clears module-static widget/text state when the console screen is torn down. */
void ps_console_autocomplete_reset(void);

#endif /* PS_CONSOLE_AUTOCOMPLETE_H */
