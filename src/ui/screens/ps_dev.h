/*
 * Purpose: Declares the Developer Mode screen factory and About-version unlock tap handler.
 * Ownership: Screen widgets belong to the shell content tree; module owns only static tap state.
 * Threading: Single UI thread; taps defer rebuilds with lv_async_call.
 * Lifetime: Widgets are LVGL-owned; static tap state resets on unlock or disable.
 * Related: ui/screens/ps_dev.c, ui/screens/ps_dev_cards.c, ui/ps_system_pages_info.c
 */
#ifndef PS_DEV_H
#define PS_DEV_H

#include "ui/ps_ui.h"

/* Builds the Developer Mode & Resource Optimizer screen under the shell content parent. */
lv_obj_t *ps_screen_dev(lv_obj_t *parent, const ps_ui_ctx *ctx);
/* About-page version button: five taps within two seconds unlock Developer Mode. */
void ps_dev_version_tap(void);

#endif /* PS_DEV_H */
