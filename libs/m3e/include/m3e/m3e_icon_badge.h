/*
 * Purpose: non-interactive Material 3 tonal icon badge (circle/squircle) for tiles.
 * Ownership: creates children of the caller's parent; no module state.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: LVGL objects owned by the parent tree.
 * Related: m3e_tokens, m3e_icon, m3e_card.
 */
#ifndef M3E_ICON_BADGE_H
#define M3E_ICON_BADGE_H

#include <stdint.h>

#include "m3e/m3e_icon.h"
#include "m3e/m3e_tokens.h"

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { M3E_BADGE_CIRCLE = 0, M3E_BADGE_SQUIRCLE } m3e_badge_shape_t;

/* Empty primary-container badge; add caller-owned content inside it. */
lv_obj_t *m3e_icon_badge_create(lv_obj_t *parent, int32_t size);

/* Badge with a centred LV_SYMBOL_* / font glyph in on-primary-container. */
lv_obj_t *m3e_icon_badge_glyph(lv_obj_t *parent, const char *symbol, int32_t size);

/* Badge with a monochrome vector icon sized to fit the badge. */
lv_obj_t *m3e_icon_badge_icon(lv_obj_t *parent, m3e_icon_id_t icon, int32_t size);

/* Solid filament-colour swatch (0xRRGGBB) used instead of a tonal badge. */
lv_obj_t *m3e_icon_badge_swatch(lv_obj_t *parent, uint32_t rgb, int32_t size);

/* Overrides the default 44 % squircle; badges are never clickable. */
void m3e_icon_badge_set_shape(lv_obj_t *badge, m3e_badge_shape_t shape);

#ifdef __cplusplus
}
#endif

#endif /* M3E_ICON_BADGE_H */
