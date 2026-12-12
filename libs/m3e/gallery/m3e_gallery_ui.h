/*
 * Purpose: deterministic component gallery pages shared by the SDL preview and PNG dumper.
 * Ownership: builds widgets under the caller-supplied screen; no retained state.
 * Thread/reentrancy: single LVGL UI thread only.
 * Allocation/lifetime: all widgets belong to the root screen and die with it.
 * Related: m3e.h, m3e_gallery_sdl.c, m3e_dump.c.
 */
#ifndef M3E_GALLERY_UI_H
#define M3E_GALLERY_UI_H

#include "lvgl.h"

#include "m3e/m3e_tokens.h"

int m3e_gallery_page_count(void);
const char *m3e_gallery_page_name(int page);
void m3e_gallery_build(lv_obj_t *root, int page, m3e_mode_t mode);

#endif /* M3E_GALLERY_UI_H */
