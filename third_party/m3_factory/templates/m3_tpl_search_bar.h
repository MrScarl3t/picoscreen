/* Purpose: Render and operate a Material 3 search bar.
 * Ownership: The caller owns state, context, and configuration strings.
 * Threading: Create, synchronize, and handle input on the LVGL thread.
 * Lifetime: Keep state and borrowed data alive until destruction or parent deletion.
 * Related: m3_core.h, Material 3 Search.
 */
#ifndef M3_TPL_SEARCH_BAR_H
#define M3_TPL_SEARCH_BAR_H

#include "m3_core.h"

typedef enum {
    M3_SEARCH_BAR_COLLAPSED,
    M3_SEARCH_BAR_DOCKED,
    M3_SEARCH_BAR_FULL_SCREEN
} m3_search_bar_variant_t;

enum { M3_SEARCH_BAR_QUERY_CAPACITY = 256 };

typedef struct {
    m3_search_bar_variant_t variant;
    /* Presentation to open when the collapsed search field is activated. */
    m3_search_bar_variant_t expanded_variant;
    const char *placeholder;
    const char *avatar;
    const char *empty_text;
    const char *const *suggestions;
    size_t suggestion_count;
    void (*back)(void *user);
    void (*submit)(const char *query, void *user);
    void (*trailing)(void *user);
    void *user;
} m3_tpl_search_bar_cfg_t;

typedef struct {
    lv_obj_t *root, *header, *leading, *input, *trailing, *text, *caret;
    lv_obj_t *leading_icon, *trailing_icon;
    lv_obj_t *avatar, *avatar_text, *results;
    lv_event_dsc_t *leading_events, *input_events, *trailing_events;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_search_bar_cfg_t cfg;
    m3_spring_t expansion, full_screen;
    m3_ripple_t ripple;
    char query[M3_SEARCH_BAR_QUERY_CAPACITY];
    size_t cursor, result_rows;
    uint32_t last_tick;
    int32_t panel_height;
    bool focused;
} m3_tpl_search_bar_state_t;

/* A full-screen bar fills the content height of its mounting parent. */
lv_obj_t *m3_tpl_search_bar_create(lv_obj_t *parent, const m3_context_t *ctx,
                                   m3_tpl_search_bar_state_t *state,
                                   const m3_tpl_search_bar_cfg_t *cfg);
void m3_tpl_search_bar_sync(m3_tpl_search_bar_state_t *state, const m3_tpl_search_bar_cfg_t *cfg);
void m3_tpl_search_bar_destroy(m3_tpl_search_bar_state_t *state);
void m3_tpl_search_bar_demo(lv_obj_t *stage, const m3_context_t *ctx);

/* Copies a single-line UTF-8 query into state and updates the suggestions. */
void m3_tpl_search_bar_set_query(m3_tpl_search_bar_state_t *state, const char *query);

#endif
