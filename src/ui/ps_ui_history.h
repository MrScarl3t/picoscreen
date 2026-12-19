/* Purpose: Own and publish the UI temperature history ring. */
#ifndef PS_UI_HISTORY_H
#define PS_UI_HISTORY_H
#include "ui/ps_ui_types.h"
void ps_ui_history_push(const ps_ui_model *model);
size_t ps_ui_temp_history(ps_temp_sample_t *out, size_t max);
void ps_ui_temp_history_reset(void);
bool ps_ui_history_take_reset_pending(void);
#endif
