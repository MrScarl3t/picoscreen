/*
 * Purpose: Resolves File Browser layout modes into auto-fit grid geometry.
 * Ownership: Pure geometry helpers; callers own any rendered widgets.
 * Thread/reentrancy: Reentrant except image sizing reads the default LVGL display.
 * Allocation/lifetime: No allocation; returns small value structs.
 * Related: ui/screens/ps_print_files.c, ui/screens/ps_print_folders.c
 */
#ifndef PS_PRINT_LAYOUT_H
#define PS_PRINT_LAYOUT_H

#include <stdbool.h>
#include <stdint.h>

/* Persisted setting values: 0=auto, 1=list, 2=2x2, 3=4x2. */
enum {
    PS_PRINT_LAYOUT_AUTO = 0,
    PS_PRINT_LAYOUT_LIST = 1,
    PS_PRINT_LAYOUT_2X2 = 2,
    PS_PRINT_LAYOUT_4X2 = 3
};

typedef struct ps_print_grid {
    uint8_t cols;
    uint8_t rows;
    bool list;
} ps_print_grid;

typedef struct ps_print_geometry {
    int32_t tile_w;
    int32_t tile_h;
    int32_t thumb_size;
    int32_t thumb_w;
    int32_t thumb_h;
    int32_t footer_h;
    int32_t gap;
    int32_t pad;
} ps_print_geometry;

/* Chooses concrete columns/rows for width x height and the layout setting. */
ps_print_grid ps_print_grid_resolve(int32_t width, int32_t height, uint8_t file_layout);
/* Exact pixel tile and thumbnail geometry for a content viewport of viewport_w x viewport_h. */
ps_print_geometry ps_print_grid_geometry(const ps_print_grid *grid, int32_t viewport_w,
                                         int32_t viewport_h, bool compact);
/* Legacy fractional card size percentages; pixel layout uses ps_print_grid_geometry. */
void ps_print_grid_tile_pct(const ps_print_grid *grid, int32_t *width_pct, int32_t *height_pct);
/* Thumbnail edge that fits the active grid cell without clipping titles. */
int32_t ps_print_grid_image_size(const ps_print_grid *grid, bool compact);

#endif /* PS_PRINT_LAYOUT_H */
