/*
 * Purpose: First-party card, vector icon, tonal badge, overlay, and snackbar widgets.
 * Ownership: Returned LVGL objects belong to the caller's parent tree; snackbar owns its state.
 * Threading: Single UI thread only; widget helpers are not reentrant.
 * Allocation/lifetime: LVGL-owned widgets; snackbar state and timer freed on delete.
 * Related: ui/ps_ui_m3.h, ui/widgets/ps_ui_card.c, core/ps_ui_palette.h
 */
#ifndef PS_UI_CARD_H
#define PS_UI_CARD_H

#include <stdint.h>

#include "lvgl.h"
#include "ui/ps_ui_m3.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    PS_UI_M3_CARD_STANDARD = 0,
    PS_UI_M3_CARD_ELEVATED,
    PS_UI_M3_CARD_OUTLINED
} ps_ui_m3_card_variant_t;

/* Reserve extent for descendants drawing shadows outside this container. */
void ps_ui_m3_allow_child_shadows(lv_obj_t *obj, int32_t ext_px);

lv_obj_t *ps_ui_m3_card_create(lv_obj_t *parent, ps_ui_m3_card_variant_t variant);
lv_obj_t *ps_ui_m3_card_header(lv_obj_t *card);
lv_obj_t *ps_ui_m3_card_body(lv_obj_t *card);
lv_obj_t *ps_ui_m3_card_footer(lv_obj_t *card);
lv_obj_t *ps_ui_m3_card_set_title(lv_obj_t *card, const char *title);

typedef enum ps_ui_m3_icon_id {
    PS_UI_M3_ICON_NONE = 0,
    PS_UI_M3_ICON_HOME,
    PS_UI_M3_ICON_SPOOL,
    PS_UI_M3_ICON_PRINT,
    PS_UI_M3_ICON_TERMINAL,
    PS_UI_M3_ICON_GEAR,
    PS_UI_M3_ICON_CODE,
    PS_UI_M3_ICON_PULSE,
    PS_UI_M3_ICON_INFO,
    PS_UI_M3_ICON_LOCK,
    PS_UI_M3_ICON_CHAMBER
} ps_ui_m3_icon_id_t;

/* Draws a monochrome icon at `size` px using the given role colour. */
lv_obj_t *ps_ui_m3_icon_create(lv_obj_t *parent, ps_ui_m3_icon_id_t id, int32_t size,
                               ps_ui_m3_color_role_t role);

typedef enum { PS_UI_M3_BADGE_CIRCLE = 0, PS_UI_M3_BADGE_SQUIRCLE } ps_ui_m3_badge_shape_t;

/* Empty primary-container badge; add caller-owned content inside it. */
lv_obj_t *ps_ui_m3_icon_badge_create(lv_obj_t *parent, int32_t size);

/* Badge with a centred LV_SYMBOL_* / font glyph in on-primary-container. */
lv_obj_t *ps_ui_m3_icon_badge_glyph(lv_obj_t *parent, const char *symbol, int32_t size);

/* Badge with a monochrome vector icon sized to fit the badge. */
lv_obj_t *ps_ui_m3_icon_badge_icon(lv_obj_t *parent, ps_ui_m3_icon_id_t icon, int32_t size);

/* Solid filament-colour swatch used instead of a tonal badge. */
lv_obj_t *ps_ui_m3_icon_badge_swatch(lv_obj_t *parent, uint32_t rgb, int32_t size);

/* Overrides the default 44 % squircle; badges are never clickable. */
void ps_ui_m3_icon_badge_set_shape(lv_obj_t *badge, ps_ui_m3_badge_shape_t shape);

/* Creates a non-clickable translucent container (event-bubbling, rounded corners).
 * Defaults to flex column, token-scaled padding, and no border. */
lv_obj_t *ps_ui_m3_overlay_create(lv_obj_t *parent, ps_ui_m3_color_role_t bg_role,
                                  ps_ui_m3_shape_t shape, lv_opa_t opacity);

/* Capsule/rounded pill using high-emphasis surface container at ~80% opacity. */
lv_obj_t *ps_ui_m3_overlay_pill_create(lv_obj_t *parent);

/* Bottom scrim using high-emphasis surface container at ~80% opacity. */
lv_obj_t *ps_ui_m3_overlay_scrim_create(lv_obj_t *parent);

#ifndef PS_UI_CARD_CONFIRM_CB_DEFINED
#define PS_UI_CARD_CONFIRM_CB_DEFINED
typedef void (*ps_ui_m3_confirm_cb_t)(void *user_data);
#endif

/* Zero duration waits for action or deletion. A NULL label omits the action.
 * The action callback runs after dismissal. */
lv_obj_t *ps_ui_m3_snackbar_create(lv_obj_t *parent, const char *text, uint32_t duration_ms,
                                   const char *action_label, ps_ui_m3_confirm_cb_t action,
                                   void *user_data);
lv_obj_t *ps_ui_m3_toast_create(lv_obj_t *parent, const char *text, uint32_t duration_ms);

#ifdef __cplusplus
}
#endif

#endif /* PS_UI_CARD_H */
