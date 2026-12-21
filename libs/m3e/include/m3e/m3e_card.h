/*
 * Purpose: Material 3 card surface with header/body/footer slots and elevation variants.
 * Ownership: returned card and slots belong to the caller's LVGL tree.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: LVGL objects owned by the parent tree.
 * Related: m3e_tokens.
 */
#ifndef M3E_CARD_H
#define M3E_CARD_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { M3E_CARD_STANDARD = 0, M3E_CARD_ELEVATED, M3E_CARD_OUTLINED } m3e_card_variant_t;

/* Reserve extent for descendants drawing shadows outside this container. */
void m3e_allow_child_shadows(lv_obj_t *obj, int32_t ext_px);

lv_obj_t *m3e_card_create(lv_obj_t *parent, m3e_card_variant_t variant);
lv_obj_t *m3e_card_header(lv_obj_t *card);
lv_obj_t *m3e_card_body(lv_obj_t *card);
lv_obj_t *m3e_card_footer(lv_obj_t *card);
lv_obj_t *m3e_card_set_title(lv_obj_t *card, const char *title);

#ifdef __cplusplus
}
#endif

#endif /* M3E_CARD_H */
