/*
 * Purpose: Monochrome vector-style navigation icons drawn with LVGL primitives.
 * Ownership: Creates children of the caller's parent; no module state.
 * Threading: Single UI thread only.
 * Lifetime: Returned objects belong to the LVGL tree.
 * Related: m3e_nav.c, m3e_tokens.h
 */
#ifndef M3E_ICON_H
#define M3E_ICON_H

#include <stdint.h>

#include "m3e/m3e_tokens.h"

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum m3e_icon_id {
    M3E_ICON_NONE = 0,
    M3E_ICON_HOME,
    M3E_ICON_SPOOL,
    M3E_ICON_PRINT,
    M3E_ICON_TERMINAL,
    M3E_ICON_GEAR,
    M3E_ICON_CODE,
    M3E_ICON_PULSE,
    M3E_ICON_INFO,
    M3E_ICON_LOCK,
    M3E_ICON_CHAMBER
} m3e_icon_id_t;

/* Draws a monochrome icon at `size` px using the given role colour. */
lv_obj_t *m3e_icon_create(lv_obj_t *parent, m3e_icon_id_t id, int32_t size, m3e_role_t role);

#ifdef __cplusplus
}
#endif

#endif /* M3E_ICON_H */
