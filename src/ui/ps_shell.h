/*
 * Purpose: Builds the adaptive chrome: nav rail/bar, persistent E-STOP, and banners.
 * Ownership: Module owns chrome objects under the caller's screen.
 * Threading: Single UI thread; callbacks fire in the LVGL event loop.
 * Lifetime: Objects live until the screen is rebuilt; no heap outside LVGL.
 * Related: ui/ps_ui.c, ui/screens.def, libs/m3e/m3e_nav.h
 */
#ifndef PS_SHELL_H
#define PS_SHELL_H

#include <stdbool.h>
#include <stdint.h>

#include "layout/ps_breakpoint.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_ui_types.h"

#include "lvgl.h"

typedef void (*ps_shell_nav_cb)(int32_t index);

void ps_shell_build(lv_obj_t *parent, const ps_ui_model *model, ps_breakpoint bp,
                    ps_shell_nav_cb on_nav);
lv_obj_t *ps_shell_content(void);
void ps_shell_set_selected(int32_t index);
void ps_shell_banner(const char *text, bool error);
void ps_shell_status_banner(const char *text);
int32_t ps_shell_screen_count(void);

#endif /* PS_SHELL_H */
