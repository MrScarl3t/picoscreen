/*
 * Purpose: Material 3 ring and linear progress indicators.
 * Ownership: returned widgets belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: LVGL-owned objects; no module state.
 * Related: m3e_tokens.
 */
#ifndef M3E_PROGRESS_H
#define M3E_PROGRESS_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

lv_obj_t *m3e_ring_create(lv_obj_t *parent, int32_t size);
void m3e_ring_set_value(lv_obj_t *ring, int32_t percent);
void m3e_ring_bind_value(lv_obj_t *ring, lv_subject_t *subject);
int32_t m3e_ring_value(const lv_obj_t *ring);

lv_obj_t *m3e_bar_create(lv_obj_t *parent);
void m3e_bar_set_value(lv_obj_t *bar, int32_t percent);
int32_t m3e_bar_value(const lv_obj_t *bar);

lv_obj_t *m3e_wavy_progress_create(lv_obj_t *parent, int32_t percent);
void m3e_wavy_progress_bind_value(lv_obj_t *obj, lv_subject_t *subject);
void m3e_wavy_progress_set_value(lv_obj_t *obj, int32_t percent);
void m3e_wavy_progress_set_paused(lv_obj_t *obj, bool paused);

#ifdef __cplusplus
}
#endif

#endif /* M3E_PROGRESS_H */
