/*
 * Purpose: Material 3 date and date range picker.
 * Ownership: Caller owns state, context, locale strings, and callback data.
 * Threading: Run all operations on the LVGL thread.
 * Lifetime: Keep borrowed data alive while bound. Parent deletion clears root.
 * Related: m3_tpl_button, m3_type, m3_motion.
 */
#ifndef M3_TPL_DATE_PICKER_H
#define M3_TPL_DATE_PICKER_H
#include "m3_core.h"

typedef struct {
    int year, month, day;
} m3_picker_date_t;

typedef enum { M3_PICKER_MONTH, M3_PICKER_YEAR, M3_PICKER_INPUT } m3_picker_view_t;
typedef enum { M3_PICKER_MDY, M3_PICKER_DMY, M3_PICKER_YMD } m3_picker_order_t;

typedef struct {
    const char *months[12], *weekdays[7]; /* Weekdays indexed from Sunday. */
    const char *single_title, *range_title, *calendar, *input, *apply, *invalid;
    unsigned first_weekday;
    m3_picker_order_t order;
} m3_picker_locale_t;

typedef struct {
    m3_picker_date_t start, end, today;
    const m3_picker_locale_t *locale;
    bool (*blocked)(m3_picker_date_t date, void *user);
    void (*changed)(m3_picker_date_t start, m3_picker_date_t end, void *user);
    void *user;
    m3_picker_view_t view;
    bool range, rtl;
} m3_tpl_date_picker_cfg_t;

typedef struct {
    lv_obj_t *face, *label, *band;
    m3_ripple_t ripple;
} m3_picker_day_t;

typedef struct {
    lv_obj_t *root, *header, *title, *headline, *toggle, *panels[3];
    lv_obj_t *previous, *next, *month, *weekdays[7], *years[12];
    lv_obj_t *previous_icon, *next_icon, *month_icon;
    lv_obj_t *fields[2], *keys[12], *apply, *error;
    lv_timer_t *clock;
    lv_event_dsc_t *size_event;
    const m3_context_t *ctx;
    m3_tpl_date_picker_cfg_t cfg;
    m3_picker_day_t days[42];
    m3_picker_date_t cursor, animated;
    m3_spring_t panel_motion, day_motion;
    uint32_t last_tick;
    char digits[2][9];
    unsigned field;
    bool ticking, invalid, relayouting;
} m3_tpl_date_picker_state_t;

lv_obj_t *m3_tpl_date_picker_create(lv_obj_t *parent, const m3_context_t *ctx,
                                    m3_tpl_date_picker_state_t *state,
                                    const m3_tpl_date_picker_cfg_t *cfg);
void m3_tpl_date_picker_sync(m3_tpl_date_picker_state_t *state,
                             const m3_tpl_date_picker_cfg_t *cfg);
void m3_tpl_date_picker_destroy(m3_tpl_date_picker_state_t *state);
void m3_tpl_date_picker_demo(lv_obj_t *stage, const m3_context_t *ctx);

int m3_picker_month_days(int year, int month);
bool m3_tpl_date_picker_select(m3_tpl_date_picker_state_t *state, m3_picker_date_t date);
bool m3_tpl_date_picker_submit(m3_tpl_date_picker_state_t *state, const char *start,
                               const char *end);
bool m3_tpl_date_picker_move(m3_tpl_date_picker_state_t *state, int32_t days);
#endif
