/*
 * Purpose: Material 3 Expressive motion policy and spring path callbacks for LVGL animations.
 * Ownership: module holds only the current mode; animations are owned by their widgets.
 * Thread/reentrancy: not thread-safe; single UI/event-loop thread only.
 * Allocation/lifetime: no heap; callbacks are static and deterministic.
 * Related: m3e_button (hold-to-wobble), m3e_modal, m3e_tokens.
 */
#ifndef M3E_MOTION_H
#define M3E_MOTION_H

#include <stdint.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { M3E_MOTION_OFF = 0, M3E_MOTION_ESSENTIAL, M3E_MOTION_EXPRESSIVE } m3e_motion_mode_t;

typedef enum { M3E_SPRING_SPATIAL = 0, M3E_SPRING_EFFECTS } m3e_spring_kind_t;

void m3e_motion_set_mode(m3e_motion_mode_t mode);
m3e_motion_mode_t m3e_motion_mode(void);
/* Global speed multiplier percent (default 100, clamped 50..200). */
void m3e_motion_set_speed(uint32_t percent);
int32_t m3e_motion_get_speed(void);

/* Spring solver as an lv_anim_path_cb_t, adjusted by the current motion mode. */
lv_anim_path_cb_t m3e_motion_path(m3e_spring_kind_t spring);

/* Mode-scaled duration; returns 0 when motion is off. */
uint32_t m3e_motion_duration(m3e_spring_kind_t spring, uint32_t base_ms);

/* Press-and-hold wobble; safe to call repeatedly. */
void m3e_motion_wobble_start(lv_obj_t *obj);
void m3e_motion_wobble_stop(lv_obj_t *obj);

#ifdef __cplusplus
}
#endif

#endif /* M3E_MOTION_H */
