/* Purpose: Internal configuration callback state for the UI facade. */
/* Ownership: ps_ui.c owns callback slots and does not free user contexts. */
/* Threading: Registration and callback dispatch run on the UI thread. */
/* Lifetime: User contexts must outlive registration or be cleared first. */
/* Related: ps_ui.h and ps_ui_config.c. */
#ifndef PS_UI_CONFIG_INTERNAL_H
#define PS_UI_CONFIG_INTERNAL_H
#include "ui/ps_ui.h"
extern ps_ui_cfg_preview_cb s_cfg_preview_cb;
extern void *s_cfg_preview_user;
extern ps_ui_cfg_get_cb s_cfg_get_cb;
extern ps_ui_cfg_set_cb s_cfg_set_cb;
extern void *s_cfg_io_user;
extern ps_ui_cfg_reset_cb s_cfg_reset_cb;
extern void *s_cfg_reset_user;
#endif
