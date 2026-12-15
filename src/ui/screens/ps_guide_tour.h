/*
 * Purpose: Reopenable 4-slide Tips & Tricks walkthrough overlay API.
 * Ownership: Module owns the overlay modal on ps_ui_layer(); callers open/query/close.
 * Threading: Single UI thread only; navigation callbacks rebuild body children.
 * Lifetime: LVGL-owned tree; root delete resets static pointers and slide index.
 * Related: ps_guide_tour.c, ps_system_utility.c, ps_wizard.c, ps_modals.c
 */
#ifndef PS_GUIDE_TOUR_H
#define PS_GUIDE_TOUR_H

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

bool ps_guide_tour_active(void);
bool ps_guide_tour_open(lv_obj_t *parent);
void ps_guide_tour_close(void);
int32_t ps_guide_tour_slide(void);
void ps_guide_tour_show_slide(int32_t index);

#endif /* PS_GUIDE_TOUR_H */
