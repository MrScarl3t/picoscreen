/* Purpose: Private Print folder path helpers and mutations. */
/* Ownership: Owns the retained current path; returned strings are borrowed. */
/* Threading: Single UI thread only. */
/* Lifetime: Current path persists across screen builds. */
/* Related: ui/screens/ps_print_folders.c. */
#ifndef PS_PRINT_FOLDER_STATE_H
#define PS_PRINT_FOLDER_STATE_H
#include "ui/screens/ps_print_folders.h"
const char *ps_print_file_path(const ps_ui_file *file);
void ps_print_folder_set_depth(int depth);
bool ps_print_folder_enter(const char *name);
#endif
