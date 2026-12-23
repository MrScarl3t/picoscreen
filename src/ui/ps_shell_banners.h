/* Purpose: Manages shell banners and connection notifications. */
/* Ownership: The shell owns banners. The top layer owns the connection Snackbar. */
/* Threading: Single UI thread only. */
/* Lifetime: The waiting Snackbar owns its warning timer. */
/* Related: ui/ps_shell.h. */
#ifndef PS_SHELL_BANNERS_H
#define PS_SHELL_BANNERS_H
#include "ui/ps_ui.h"
void ps_shell_banners_build(lv_obj_t *content, bool narrow);
void ps_shell_banners_update(const ps_ui_model *model);
#endif
