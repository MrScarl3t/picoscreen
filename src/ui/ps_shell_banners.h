/* Purpose: Constructs the shell status and transient banners. */
/* Ownership: Banner objects are owned by the shell content. */
/* Threading: Single UI thread only. */
/* Lifetime: Rebuilt with the shell. */
/* Related: ui/ps_shell.h. */
#ifndef PS_SHELL_BANNERS_H
#define PS_SHELL_BANNERS_H
#include "lvgl.h"
void ps_shell_banners_build(lv_obj_t *content, bool narrow);
#endif
