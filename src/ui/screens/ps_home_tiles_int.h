/*
 * Purpose: Shared Home tile identifiers, widget handles and binding interface.
 * Ownership: Home grid creates the widgets and owns their layout.
 * Threading: Single UI thread only.
 * Lifetime: Label observers are owned by their LVGL widgets.
 * Related: ps_home_tiles.c, ps_home_tiles_bind.c.
 */
#ifndef PS_HOME_TILES_INT_H
#define PS_HOME_TILES_INT_H

#include "core/ps_intent.h"
#include "ui/ps_ui_util.h"

enum {
    PS_TILE_LIGHT = 0,
    PS_TILE_FANS,
    PS_TILE_COLORS,
    PS_TILE_ALERTS,
    PS_TILE_TOOLHEAD,
    PS_TILE_BED,
    PS_TILE_CHAMBER,
    PS_TILE_COOLDOWN,
    PS_TILE_COUNT
};

typedef struct {
    ps_card_parts card;
    lv_obj_t *caption;
    lv_obj_t *value;
    lv_obj_t *sub;
} ps_tile;

static inline bool motors_tile(const ps_ui_model *m, int id) {
    return id == PS_TILE_CHAMBER && m && (m->caps.flags & PS_CAP_CHAMBER) == 0u;
}

static inline bool heaters_targeted(const ps_ui_model *m) {
    return m->snap.hotend.target_c > 0.0f || m->snap.bed.target_c > 0.0f ||
           m->snap.chamber.target_c > 0.0f;
}

static inline const ps_heater_state *heater_state(const ps_ui_model *m, int heat) {
    return heat == PS_HEATER_BED       ? &m->snap.bed
           : heat == PS_HEATER_CHAMBER ? &m->snap.chamber
                                       : &m->snap.hotend;
}

void ps_home_tile_bind(ps_tile tile, int id, const ps_ui_model *model);

#endif
