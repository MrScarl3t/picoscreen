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
    if (width >= 1000)
        return make_grid(4, 2, false);
    if (width >= 500 && height >= 280)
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

static ps_print_geometry grid_geometry(int32_t viewport_w, int32_t viewport_h, int32_t cols,
                                       int32_t rows, bool compact) {
    ps_print_geometry geo;
    int32_t gap = m3e_space(1);
    int32_t pad = compact ? m3e_scale_px(2) : m3e_space(1);
    int32_t inner_w;
    int32_t inner_h;
    geo.gap = gap;
    geo.pad = pad;
    geo.tile_w = (viewport_w - gap * (cols - 1)) / cols;
    geo.tile_h = (viewport_h - gap * (rows - 1)) / rows;
    if (geo.tile_w < 1)
        geo.tile_w = 1;
    if (geo.tile_h < 1)
        geo.tile_h = 1;
    geo.footer_h = 0;
    /* Full-bleed media tile: card padding plus the 1 px hairline border on both sides. */
    inner_w = geo.tile_w - pad * 2 - 2;
    if (inner_w < 1)
        inner_w = 1;
    inner_h = geo.tile_h - pad * 2 - 2;
    if (inner_h < 1)
        inner_h = 1;
    geo.thumb_w = inner_w;
    geo.thumb_h = inner_h;
    geo.thumb_size = inner_w < inner_h ? inner_w : inner_h;
    return geo;
}

ps_print_geometry ps_print_grid_geometry(const ps_print_grid *grid, int32_t viewport_w,
                                         int32_t viewport_h, bool compact) {
    int32_t cols = (grid && grid->cols > 0) ? grid->cols : 2;
    int32_t rows = (grid && grid->rows > 0) ? grid->rows : 2;
    if (grid && grid->list) {
        ps_print_geometry geo;
        int32_t thumb = m3e_scale_px(compact ? 52 : 64);
        geo.gap = m3e_space(1);
        geo.pad = m3e_space(1);
        geo.tile_w = viewport_w > 0 ? viewport_w : 300;
        geo.tile_h = thumb + m3e_space(4);
        geo.thumb_size = thumb;
        geo.thumb_w = thumb;
        geo.thumb_h = thumb;
        geo.footer_h = 0;
        return geo;
    }
    if (cols > 4)
        cols = 4;
    if (rows > 3)
        rows = 3;
    if (viewport_w <= 0 || viewport_h <= 0) {
        lv_display_t *disp = lv_display_get_default();
        int32_t w = disp ? lv_display_get_horizontal_resolution(disp) : 800;
        int32_t h = disp ? lv_display_get_vertical_resolution(disp) : 480;
        bool narrow = m3e_panel_dp(w) <= 480 && m3e_panel_dp(h) <= 320;
        bool bottom = h > w;
        int32_t side = m3e_scale_px(narrow ? 44 : 74);
        int32_t edge = m3e_scale_px(narrow ? 6 : 10);
        if (viewport_w <= 0)
            viewport_w = w - (bottom ? 0 : side) - edge * 2;
        if (viewport_h <= 0)
            viewport_h =
                h - (bottom ? m3e_scale_px(60) : 0) - edge * 2 - m3e_scale_px(compact ? 88 : 96);
    }
    return grid_geometry(viewport_w, viewport_h, cols, rows, compact);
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
    ps_print_geometry geo = ps_print_grid_geometry(grid, 0, 0, compact);
    return geo.thumb_size;
}
