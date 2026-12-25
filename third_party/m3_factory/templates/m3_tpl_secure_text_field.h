/*
 * Purpose: Single-line secure input with an explicit visibility control.
 * Ownership: The caller owns state and config strings. The field stores its own input.
 * Threading: Call all APIs on the LVGL thread.
 * Lifetime: Keep state and context alive until the root is deleted.
 * Related: m3_core.h for density, type, colors, focus, ripple, and motion.
 */
#ifndef M3_TPL_SECURE_TEXT_FIELD_H
#define M3_TPL_SECURE_TEXT_FIELD_H

#include "m3_core.h"

#include <stddef.h>

enum { M3_SECURE_TEXT_FIELD_MAX_BYTES = 255 };

typedef struct {
    const char *label;
    const char *supporting_text;
    bool error, disabled, read_only;
} m3_tpl_secure_text_field_cfg_t;

typedef struct {
    lv_obj_t *root, *face, *caption, *hint, *viewport, *label, *visible_label, *cursor, *target,
        *icon, *supporting;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_secure_text_field_cfg_t cfg;
    m3_ripple_t ripple;
    m3_spring_t visibility;
    uint32_t last_tick;
    int32_t offset;
    size_t length, caret;
    bool revealed, focused;
    char text[M3_SECURE_TEXT_FIELD_MAX_BYTES + 1];
    char mask[M3_SECURE_TEXT_FIELD_MAX_BYTES * 3 + 1];
} m3_tpl_secure_text_field_state_t;

lv_obj_t *m3_tpl_secure_text_field_create(lv_obj_t *parent, const m3_context_t *ctx,
                                          m3_tpl_secure_text_field_state_t *state,
                                          const m3_tpl_secure_text_field_cfg_t *cfg);
void m3_tpl_secure_text_field_sync(m3_tpl_secure_text_field_state_t *state,
                                   const m3_tpl_secure_text_field_cfg_t *cfg);
void m3_tpl_secure_text_field_destroy(m3_tpl_secure_text_field_state_t *state);
void m3_tpl_secure_text_field_demo(lv_obj_t *stage, const m3_context_t *ctx);

/* Insert printable UTF-8 at the caret. Invalid or oversized input is rejected as a unit. */
bool m3_tpl_secure_text_field_insert(m3_tpl_secure_text_field_state_t *state, const char *text);
bool m3_tpl_secure_text_field_backspace(m3_tpl_secure_text_field_state_t *state);
void m3_tpl_secure_text_field_set_caret(m3_tpl_secure_text_field_state_t *state,
                                        size_t codepoint_index);
void m3_tpl_secure_text_field_toggle(m3_tpl_secure_text_field_state_t *state);

#endif
