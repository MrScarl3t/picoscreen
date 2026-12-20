/* Purpose: Compare incoming UI model collections with the current model. */
/* Ownership: The caller retains the model and all nested collections. */
/* Threading: Pure read-only comparison, safe when model access is serialized. */
/* Lifetime: No state is retained after either comparison returns. */
/* Related: ps_ui_types.h and ps_ui.c observer updates. */
#ifndef PS_UI_COMPARE_H
#define PS_UI_COMPARE_H
#include "ui/ps_ui_types.h"
bool ps_ui_usb_differ(const ps_ui_model *model);
bool ps_ui_files_differ(const ps_ui_model *model);
#endif
