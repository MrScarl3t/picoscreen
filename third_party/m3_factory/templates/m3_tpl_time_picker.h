/* Purpose: Material 3 dial and text-entry time picker.
 * Ownership: Caller owns configuration, state, and context. LVGL owns the widget tree.
 * Threading: Create, sync, interact, and destroy on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_core.h provides roles, density, typography, and interaction helpers.
 */
#ifndef M3_TPL_TIME_PICKER_H
#define M3_TPL_TIME_PICKER_H

#include "m3_core.h"

typedef enum { M3_TIME_PICKER_DIAL, M3_TIME_PICKER_INPUT } m3_time_picker_mode_t;
typedef enum { M3_TIME_PICKER_HOUR, M3_TIME_PICKER_MINUTE } m3_time_picker_field_t;

typedef struct {
    m3_time_picker_mode_t mode;
    m3_time_picker_field_t field;
    unsigned hour, minute; /* Hours use 0 to 23 in either display format. */
    bool is_24_hour, landscape;
    void (*change)(void *user, unsigned hour, unsigned minute);
    void *user;
} m3_tpl_time_picker_cfg_t;

typedef struct {
    lv_obj_t *root, *dial, *period, *separator, *keypad;
    lv_obj_t *numbers[24];
    struct {
        lv_obj_t *box, *label;
        m3_ripple_t ripple;
    } controls[17];
    lv_timer_t *clock;
    lv_event_dsc_t *size_event, *parent_size_event;
    const m3_context_t *ctx;
    m3_tpl_time_picker_cfg_t cfg;
    m3_spring_t hand, radius, field_effect, period_effect;
    uint32_t last_tick;
    char draft[3];
    bool ready, running, dragging, editing, relayouting;
} m3_tpl_time_picker_state_t;

lv_obj_t *m3_tpl_time_picker_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_time_picker_state_t *state,
                                    const m3_tpl_time_picker_cfg_t *cfg);
void m3_tpl_time_picker_sync(m3_tpl_time_picker_state_t *state,
                             const m3_tpl_time_picker_cfg_t *cfg);
void m3_tpl_time_picker_destroy(m3_tpl_time_picker_state_t *state);
void m3_tpl_time_picker_demo(lv_obj_t *stage, const m3_context_t *ctx);

/* Apply one or two ASCII digits per field, using the current period in 12-hour mode. */
bool m3_tpl_time_picker_set_text(m3_tpl_time_picker_state_t *state, const char *hour,
                                 const char *minute);
/* Select clockwise degrees from twelve. The inner ring is used for 24-hour hours. */
void m3_tpl_time_picker_select_angle(m3_tpl_time_picker_state_t *state, float degrees,
                                     bool inner_ring);

#endif
