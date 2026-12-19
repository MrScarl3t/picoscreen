/* Purpose: Derive compact subject text from a UI model. */
#ifndef PS_SUBJECTS_TEXT_H
#define PS_SUBJECTS_TEXT_H
#include "ui/ps_ui_types.h"
const char *ps_subjects_link_text(const ps_ui_model *model);
const char *ps_subjects_alert_text(const ps_ui_model *model);
const char *ps_subjects_console_text(const ps_ui_model *model);
#endif
