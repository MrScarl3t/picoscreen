/* Purpose: Publish tuning and mesh subjects for the UI model.
 * Ownership: Subjects remain owned by the UI subjects module.
 * Threading: Called from the UI thread only.
 * Lifetime: Borrows model data during each call; retains mesh comparison state.
 * Related: ui/ps_subjects.c, ui/ps_ui_types.h.
 */
#ifndef PS_SUBJECTS_DETAIL_H
#define PS_SUBJECTS_DETAIL_H
#include "ui/ps_ui_types.h"
void ps_subjects_publish_tune(const ps_ui_model *model);
void ps_subjects_publish_mesh(const ps_ui_model *model);
#endif
