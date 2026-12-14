/*
 * Purpose: adaptive Material 3 navigation rail (wide) / bottom bar (compact) with selectable items.
 * Ownership: nav owns its item copy and buttons; caller owns the item label strings.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: one state block allocated at create and freed on widget delete.
 * Related: m3e_tokens.
 */
#ifndef M3E_NAV_H
#define M3E_NAV_H

#include "lvgl.h"
#include "m3e/m3e_icon.h"

#ifdef __cplusplus
extern "C" {
#endif

#define M3E_NAV_MAX_ITEMS 6

typedef enum { M3E_NAV_RAIL = 0, M3E_NAV_BAR } m3e_nav_layout_t;

typedef struct {
    const char *symbol;
    const char *label;
    /* Appended after label so existing positional initializers keep compiling. */
    m3e_icon_id_t icon;
} m3e_nav_item_t;

lv_obj_t *m3e_nav_create(lv_obj_t *parent, const m3e_nav_item_t *items, size_t count);
void m3e_nav_set_layout(lv_obj_t *nav, m3e_nav_layout_t layout);
m3e_nav_layout_t m3e_nav_layout(const lv_obj_t *nav);
void m3e_nav_set_adaptive(lv_obj_t *nav, bool adaptive);
void m3e_nav_set_selected(lv_obj_t *nav, int32_t index);
int32_t m3e_nav_selected(const lv_obj_t *nav);
void m3e_nav_refresh(lv_obj_t *nav);
void m3e_nav_set_change_cb(lv_obj_t *nav, lv_event_cb_t cb);
/* Overrides an item's icon/label foreground role in selected and unselected
 * states; pass M3E_ROLE_COUNT to restore the default selected/unselected role. */
void m3e_nav_set_item_fg_role(lv_obj_t *nav, size_t index, m3e_role_t role);

/* Hides item labels and enlarges the symbol for a 44 px icon-only rail. */
void m3e_nav_set_icon_only(lv_obj_t *nav, bool icon_only);

/* Compact rail: 40 px icon-first items. labels_visible=false keeps a 20 px
 * symbol only; true stacks a 10 px single-line label under it. Selected items
 * use a primary-container fill, a 1 px primary border and a 12 px radius. */
void m3e_nav_set_compact(lv_obj_t *nav, bool labels_visible);

#ifdef __cplusplus
}
#endif

#endif /* M3E_NAV_H */
