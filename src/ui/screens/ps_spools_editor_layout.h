/*
 * Purpose: Layout and material controls shared by the spool editor modules.
 * Ownership: Editor dialog owns all created LVGL widgets.
 * Threading: Single UI thread, one editor at a time.
 * Lifetime: Material selection state is cleared when its row is deleted.
 * Related: ps_spools_editor.c, ps_spools_color_grid.h.
 */
#ifndef PS_SPOOLS_EDITOR_LAYOUT_H
#define PS_SPOOLS_EDITOR_LAYOUT_H

#include "ui/screens/ps_spools_color_grid.h"
#include "ui/widgets/ps_ui_widgets.h"

void ps_spools_editor_prepare(lv_obj_t *dialog);
void ps_spools_editor_build_group(lv_obj_t *, const char *, lv_event_cb_t, lv_obj_t **);
void ps_spools_editor_style_footer(lv_obj_t *, ps_ui_m3_role_t);
void ps_spools_editor_color_grid(lv_obj_t *, uint32_t, ps_spool_color_pick_cb);
void ps_spools_editor_summary(lv_obj_t *, uint32_t, const char *, const char *, const char *,
                              unsigned, float);
void ps_spools_editor_custom_open(const char *, void (*)(const char *));
void ps_spools_editor_materials_build(lv_obj_t *parent, const char *material, bool connected,
                                      lv_event_cb_t pick, void (*changed)(const char *));
void ps_spools_editor_materials_select(const char *material);

#endif
