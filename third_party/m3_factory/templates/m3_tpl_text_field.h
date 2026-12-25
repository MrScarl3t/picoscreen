/*
 * Purpose: Single-line Material 3 filled and outlined text entry.
 * Ownership: Caller owns state and context; the field owns its editable text.
 * Threading: Create, update and destroy on the LVGL thread.
 * Lifetime: Keep state, context and borrowed configuration strings alive until deletion.
 * Related: m3_theme, m3_type, m3_motion and m3_ripple.
 */
#ifndef M3_TPL_TEXT_FIELD_H
#define M3_TPL_TEXT_FIELD_H

#include "m3_core.h"

typedef enum { M3_TEXT_FIELD_FILLED, M3_TEXT_FIELD_OUTLINED } m3_text_field_variant_t;

typedef struct {
    m3_text_field_variant_t variant;
    const char *label, *supporting, *prefix, *suffix;
    /* A non-null value replaces the text on sync. Null preserves local edits. */
    const char *text;
    const void *leading_icon, *trailing_icon;
    void (*changed)(const char *text, void *user);
    void *user;
    bool error, disabled, read_only;
} m3_tpl_text_field_cfg_t;

typedef struct {
    lv_obj_t *root, *face, *plate, *row, *leading, *trailing, *prefix, *suffix;
    lv_obj_t *viewport, *value, *selection, *caret, *label, *floating, *supporting;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_text_field_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t spatial, effects;
    char *text;
    uint32_t length, anchor, cursor, last_tick;
    int32_t field_height, scroll_x;
    bool focused, dragging, ticking;
} m3_tpl_text_field_state_t;

lv_obj_t *m3_tpl_text_field_create(lv_obj_t *parent, const m3_context_t *ctx,
                                   m3_tpl_text_field_state_t *state,
                                   const m3_tpl_text_field_cfg_t *cfg);
void m3_tpl_text_field_sync(m3_tpl_text_field_state_t *state, const m3_tpl_text_field_cfg_t *cfg);
void m3_tpl_text_field_destroy(m3_tpl_text_field_state_t *state);
void m3_tpl_text_field_demo(lv_obj_t *stage, const m3_context_t *ctx);

/* Offsets are UTF-8 byte indices. Selection endpoints snap to character boundaries. */
void m3_tpl_text_field_select(m3_tpl_text_field_state_t *state, uint32_t anchor, uint32_t cursor);
bool m3_tpl_text_field_replace_selection(m3_tpl_text_field_state_t *state, const char *text);
const char *m3_tpl_text_field_get_text(const m3_tpl_text_field_state_t *state);

#endif
