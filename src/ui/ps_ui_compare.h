/* Purpose: Compare incoming UI model collections with the current model. */
#ifndef PS_UI_COMPARE_H
#define PS_UI_COMPARE_H
#include "ui/ps_ui_types.h"
bool ps_ui_usb_differ(const ps_ui_model *model);
bool ps_ui_files_differ(const ps_ui_model *model);
#endif
