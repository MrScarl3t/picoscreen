/* Purpose: Own and publish the UI temperature history ring. */
/* Ownership: This module owns ring storage and copies pushed samples. */
/* Threading: All operations require serialization by the UI thread. */
/* Lifetime: Borrowed samples remain valid until the next mutation. */
/* Related: ps_ui_history.c and ps_ui_types.h. */
#ifndef PS_UI_HISTORY_H
#define PS_UI_HISTORY_H
#include "ui/ps_ui_types.h"
void ps_ui_history_push(const ps_ui_model *model);
/* Samples are ordered oldest first and borrowed until the next history mutation. */
const ps_temp_sample_t *ps_ui_history_at(size_t index);
size_t ps_ui_history_count(void);
size_t ps_ui_temp_history(ps_temp_sample_t *out, size_t max);
void ps_ui_temp_history_reset(void);
bool ps_ui_history_take_reset_pending(void);
#endif
