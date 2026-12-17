/*
 * Purpose: Implements auto-fit File Browser grid resolution and thumbnail sizing.
 * Ownership: Stateless value helpers; no widgets or retained state.
 * Thread/reentrancy: Single UI thread for image sizing (reads default display).
 * Allocation/lifetime: No heap; fixed stack locals only.
 * Related: ui/screens/ps_print_layout.h, libs/m3e/m3e_tokens.h
 */
#include "ui/screens/ps_print_layout.h"

#include "m3e/m3e_tokens.h"

static ps_print_grid make_grid(uint8_t cols, uint8_t rows, bool list) {
    ps_print_grid grid;
    grid.cols = cols;
    grid.rows = rows;
    grid.list = list;
    return grid;
}

static ps_print_grid auto_grid(int32_t width, int32_t height) {
    if (width <= 0)
        width = 800;
    if (height <= 0)
        height = 480;
    if (height > width)
        return make_grid(2, 3, false);
    if (width <= 600 && height <= 360)
        return make_grid(2, 2, false);
    if (width >= 1000)
        return make_grid(4, 2, false);
    if (width >= 700)
        return make_grid(3, 2, false);
    return make_grid(2, 2, false);
}

ps_print_grid ps_print_grid_resolve(int32_t width, int32_t height, uint8_t file_layout) {
    switch (file_layout) {
    case PS_PRINT_LAYOUT_LIST:
        return make_grid(1, 1, true);
    case PS_PRINT_LAYOUT_2X2:
        return make_grid(2, 2, false);
    case PS_PRINT_LAYOUT_4X2:
        return make_grid(4, 2, false);
    case PS_PRINT_LAYOUT_AUTO:
    default:
        return auto_grid(width, height);
    }
}

void ps_print_grid_tile_pct(const ps_print_grid *grid, int32_t *width_pct, int32_t *height_pct) {
    int32_t w_pct = 48;
    int32_t h_pct = 48;
    if (grid && grid->list) {
        w_pct = 100;
        h_pct = 0;
    } else if (grid) {
        if (grid->cols >= 4)
            w_pct = 23;
        else if (grid->cols == 3)
            w_pct = 31;
        else
            w_pct = 48;
        if (grid->rows >= 3)
            h_pct = 31;
        else if (grid->rows == 2)
            h_pct = 48;
        else
            h_pct = 100;
    }
    if (width_pct)
        *width_pct = w_pct;
    if (height_pct)
        *height_pct = h_pct;
}

int32_t ps_print_grid_image_size(const ps_print_grid *grid, bool compact) {
    lv_display_t *disp = lv_display_get_default();
    int32_t w = disp ? lv_display_get_horizontal_resolution(disp) : 800;
    int32_t h = disp ? lv_display_get_vertical_resolution(disp) : 480;
    bool narrow = w <= 480 && h <= 320;
    bool bottom = h > w;
    int32_t side = narrow ? 44 : 74;
    int32_t edge = narrow ? 6 : 10;
    int32_t gap = m3e_space(1);
    int32_t cols = (grid && grid->cols > 0) ? grid->cols : 2;
    int32_t rows = (grid && grid->rows > 0) ? grid->rows : 2;
    int32_t content_w = w - (bottom ? 0 : side) - edge * 2;
    int32_t content_h = h - (bottom ? 60 : 0) - edge * 2 - (compact ? 88 : 96);
    int32_t tile_w;
    int32_t tile_h;
    int32_t footer;
    int32_t size;
    if (cols > 4)
        cols = 4;
    if (rows > 3)
        rows = 3;
    if (content_h < 80)
        content_h = 80;
    if (content_w < 80)
        content_w = 80;
    tile_w = (content_w - gap * (cols - 1)) / cols;
    tile_h = (content_h - gap * (rows - 1)) / rows;
    footer = cols >= 4 ? 11 : (compact ? 22 : 26);
    size = tile_h - gap * 2 - footer - m3e_space(2);
    if (size > tile_w - gap * 4)
        size = tile_w - gap * 4;
    if (size > 160)
        size = 160;
    if (size < 32)
        size = 32;
    return (size / 4) * 4;
}
