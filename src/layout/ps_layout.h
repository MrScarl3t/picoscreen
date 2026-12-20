/*
 * Purpose: Owns the layout.toml model: tile order, visibility, rotation and guards.
 * Ownership: Callers own ps_layout storage; tiles are fixed arrays, no heap.
 * Threading: Mutable instances must be owned by the UI/config thread.
 * Lifetime: Guard programs are embedded; file I/O is bounded and atomic.
 * Related: ui/widgets.def, layout/ps_hw_guard.h, config/layout.toml
 */
#ifndef PS_LAYOUT_H
#define PS_LAYOUT_H

#include <stdbool.h>
#include <stdint.h>

#include "layout/ps_hw_guard.h"

#define PS_LAYOUT_MAX_TILES 12
#define PS_LAYOUT_ID_MAX 24
#define PS_LAYOUT_GUARD_MAX 80

#define PS_LAYOUT_DEFAULT_PATH "config/layout.toml"

typedef struct ps_layout_tile {
    char id[PS_LAYOUT_ID_MAX];
    bool visible;
    bool known;
    char guard_text[PS_LAYOUT_GUARD_MAX];
    ps_guard guard;
} ps_layout_tile;

typedef struct ps_layout {
    int32_t rotation;
    uint8_t count;
    bool valid;
    ps_layout_tile tiles[PS_LAYOUT_MAX_TILES];
} ps_layout;

/* Registry-generated default order with all tiles visible. */
void ps_layout_default(ps_layout *layout);

/* Resolves the physical diagonal in tenths of an inch; 0 auto-detects from resolution. */
int32_t ps_layout_screen_diagonal_tenths(int32_t configured_tenths, int32_t width_px,
                                         int32_t height_px);
/* Returns UI scale percent (78..130) relative to the 532x300 @ 3.5" reference (~174.5 PPI). */
int32_t ps_layout_scale_pct(int32_t width_px, int32_t height_px, int32_t diagonal_tenths);
/* Computes PPI and clamped scale percent together; zero/negative sizes yield 0 PPI, 100%. */
void ps_layout_physical_metrics(int32_t width_px, int32_t height_px, int32_t diagonal_tenths,
                                float *ppi_out, int32_t *scale_pct_out);

/* Parses the bounded TOML subset; unknown widget ids are kept but marked unknown. */
bool ps_layout_parse(ps_layout *layout, const char *text);

/* Loads a file. A missing or invalid file falls back to defaults and returns false. */
bool ps_layout_load(ps_layout *layout, const char *path);

/* True when the tile is known, visible and its guard passes. */
bool ps_layout_tile_active(const ps_layout_tile *tile, const ps_guard_ctx *ctx);

bool ps_layout_move(ps_layout *layout, uint8_t from, uint8_t to);
bool ps_layout_swap(ps_layout *layout, uint8_t a, uint8_t b);
bool ps_layout_set_visible(ps_layout *layout, const char *id, bool visible);
const ps_layout_tile *ps_layout_find(const ps_layout *layout, const char *id);

/* Writes to `<path>.tmp`, fsyncs, then renames over `path`. */
bool ps_layout_write_atomic(const ps_layout *layout, const char *path);

/* True when `id` exists in the compile-time widget registry. */
bool ps_widget_known(const char *id);

#endif /* PS_LAYOUT_H */
