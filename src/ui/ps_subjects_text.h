/* Purpose: Derive compact subject text from a UI model. */
/* Ownership: Returns borrowed model strings or static literals. */
/* Threading: Call from the UI thread while the model is stable. */
/* Lifetime: Model strings remain valid while the caller's model is unchanged. */
/* Related: ps_subjects.c and ps_ui_types.h. */
#ifndef PS_SUBJECTS_TEXT_H
#define PS_SUBJECTS_TEXT_H
#include "ui/ps_ui_types.h"
const char *ps_subjects_link_text(const ps_ui_model *model);
const char *ps_subjects_alert_text(const ps_ui_model *model);
const char *ps_subjects_console_text(const ps_ui_model *model);
#endif
