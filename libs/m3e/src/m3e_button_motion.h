/*
 * Purpose: Share motion-policy-aware corner transitions with the button factory.
 * Ownership: m3e_motion owns the descriptors.
 * Thread/reentrancy: Single LVGL thread only.
 * Allocation/lifetime: Static transition descriptors.
 * Related: m3e_button.c, m3e_motion.c.
 */
#ifndef M3E_BUTTON_MOTION_H
#define M3E_BUTTON_MOTION_H

#include "lvgl.h"

const lv_style_transition_dsc_t *m3e__button_radius_transition(bool pressing);

#endif
