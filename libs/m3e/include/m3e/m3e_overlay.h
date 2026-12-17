/*
 * Purpose: translucent Material 3 overlay scrims and caption pills for media tiles.
 * Ownership: created objects are children of the caller's LVGL parent tree.
 * Thread/reentrancy: single UI thread only; LVGL object helpers are not reentrant.
 * Allocation/lifetime: LVGL-owned dynamic objects; no module heap state.
 * Related: m3e_tokens.h; consumed by Home library previews and Print file tiles.
 */
#ifndef M3E_OVERLAY_H
#define M3E_OVERLAY_H

#include "lvgl.h"
#include "m3e/m3e_tokens.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Creates a non-clickable translucent container (event-bubbling, rounded corners).
 * Defaults to flex column, token-scaled padding, and no border. */
lv_obj_t *m3e_overlay_create(lv_obj_t *parent, m3e_role_t bg_role, m3e_shape_t shape,
                             lv_opa_t opacity);

/* Capsule/rounded pill using high-emphasis surface container at ~80% opacity. */
lv_obj_t *m3e_overlay_pill_create(lv_obj_t *parent);

/* Bottom scrim using high-emphasis surface container at ~80% opacity. */
lv_obj_t *m3e_overlay_scrim_create(lv_obj_t *parent);

#ifdef __cplusplus
}
#endif

#endif /* M3E_OVERLAY_H */
