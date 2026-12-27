/*
 * Purpose: adaptive Material 3 navigation rail (wide) / bottom bar (compact) with selectable items.
 * Ownership: nav owns its item copy and template; caller owns the item strings.
 * Thread/reentrancy: single UI thread only; callbacks are not reentrant.
 * Allocation/lifetime: the template and its state are freed on widget delete.
 * Related: ui/ps_ui_m3.h, ui/ps_shell.c
 */
#ifndef PS_UI_NAV_H
#define PS_UI_NAV_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ui/ps_ui_m3.h"
#include "ui/widgets/ps_ui_card.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PS_UI_M3_NAV_MAX_ITEMS 6

typedef enum { PS_UI_M3_NAV_RAIL = 0, PS_UI_M3_NAV_BAR } ps_ui_m3_nav_layout_t;

typedef struct {
    const char *symbol;
    const char *label;
    /* Appended after label so existing positional initializers keep compiling. */
    ps_ui_m3_icon_id_t icon;
} ps_ui_m3_nav_item_t;

lv_obj_t *ps_ui_m3_nav_create(lv_obj_t *parent, const ps_ui_m3_nav_item_t *items, size_t count);
void ps_ui_m3_nav_set_layout(lv_obj_t *nav, ps_ui_m3_nav_layout_t layout);
ps_ui_m3_nav_layout_t ps_ui_m3_nav_layout(const lv_obj_t *nav);
void ps_ui_m3_nav_set_adaptive(lv_obj_t *nav, bool adaptive);
void ps_ui_m3_nav_set_selected(lv_obj_t *nav, int32_t index);
int32_t ps_ui_m3_nav_selected(const lv_obj_t *nav);
void ps_ui_m3_nav_refresh(lv_obj_t *nav);
void ps_ui_m3_nav_set_change_cb(lv_obj_t *nav, lv_event_cb_t cb);
/* Overrides an item's icon/label foreground role in selected and unselected
 * states; pass PS_UI_M3_ROLE_COUNT to restore the default selected/unselected role. */
void ps_ui_m3_nav_set_item_fg_role(lv_obj_t *nav, size_t index, ps_ui_m3_role_t role);

/* Filters destinations by their original item index without changing selection IDs. */
void ps_ui_m3_nav_set_visible_mask(lv_obj_t *nav, uint32_t mask);
/* Returns the current icon container for a visible destination or NULL. */
lv_obj_t *ps_ui_m3_nav_item_icon_anchor(const lv_obj_t *nav, size_t index);

/* Hides item labels and uses 44 dp icon-only rail rows. */
void ps_ui_m3_nav_set_icon_only(lv_obj_t *nav, bool icon_only);

/* Compact rail toggle: true uses 40 dp items with labels hidden by default.
 * Use ps_ui_m3_nav_set_labels_visible() to show labels inside compact mode. */
void ps_ui_m3_nav_set_compact(lv_obj_t *nav, bool compact);

/* Shows or hides item labels independently of compact sizing. */
void ps_ui_m3_nav_set_labels_visible(lv_obj_t *nav, bool visible);

#ifdef __cplusplus
}
#endif

#endif /* PS_UI_NAV_H */
