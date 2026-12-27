/* Purpose: Material 3 filled and outlined wrapped multiline text entry.
 * Ownership: Caller owns state and context. The field owns its editable text.
 * Threading: Create, sync and destroy on the LVGL thread only.
 * Lifetime: Keep state, context and callback data alive until the root is deleted.
 * Related: m3_tpl_text_field.h, m3_core.h and tests/test_multiline_text_field.c.
 */
#ifndef M3_TPL_MULTILINE_TEXT_FIELD_H
#define M3_TPL_MULTILINE_TEXT_FIELD_H

#include "m3_core.h"

typedef enum {
    M3_MULTILINE_TEXT_FIELD_FILLED,
    M3_MULTILINE_TEXT_FIELD_OUTLINED,
} m3_multiline_text_field_variant_t;

typedef struct {
    m3_multiline_text_field_variant_t variant;
    const char *label, *supporting;
    /* A non-null value replaces the text on sync. Null preserves local edits. */
    const char *text;
    void (*changed)(const char *text, void *user);
    void *user;
    uint8_t visible_lines; /* Zero uses three lines. */
    bool error, disabled, read_only;
} m3_tpl_multiline_text_field_cfg_t;

typedef struct {
    lv_obj_t *root, *face, *plate, *viewport, *value, *caret, *label, *hint, *supporting;
    lv_timer_t *clock;
    const m3_context_t *ctx;
    m3_tpl_multiline_text_field_cfg_t cfg;
    char *text;
    uint32_t length, anchor, cursor, last_tick;
    int32_t scroll_y, column_x;
    m3_spring_t effects;
    m3_ripple_t ripple;
    bool focused, dragging, moving_vertically, ticking;
} m3_tpl_multiline_text_field_state_t;

lv_obj_t *m3_tpl_multiline_text_field_create(lv_obj_t *parent, const m3_context_t *ctx,
                                             m3_tpl_multiline_text_field_state_t *state,
                                             const m3_tpl_multiline_text_field_cfg_t *cfg);
void m3_tpl_multiline_text_field_sync(m3_tpl_multiline_text_field_state_t *state,
                                      const m3_tpl_multiline_text_field_cfg_t *cfg);
void m3_tpl_multiline_text_field_destroy(m3_tpl_multiline_text_field_state_t *state);
void m3_tpl_multiline_text_field_demo(lv_obj_t *stage, const m3_context_t *ctx);

/* Text must be UTF-8. Byte offsets snap to character boundaries. */
void m3_tpl_multiline_text_field_select(m3_tpl_multiline_text_field_state_t *state, uint32_t anchor,
                                        uint32_t cursor);
bool m3_tpl_multiline_text_field_replace_selection(m3_tpl_multiline_text_field_state_t *state,
                                                   const char *text);
/* The returned text is valid until the field is edited, synced with new text or deleted. */
const char *m3_tpl_multiline_text_field_get_text(const m3_tpl_multiline_text_field_state_t *state);

#endif
