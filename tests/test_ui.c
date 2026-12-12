/*
 * Purpose: Headless smoke test rendering every view at all five breakpoints.
 * Ownership: Test owns the display and framebuffer; no files are written.
 * Threading: Single-threaded; LVGL initialised once.
 * Lifetime: Malloc per size, freed after each size.
 * Related: ui/ps_ui.h, sim/ps_mock.c, layout/ps_breakpoint.h
 */
#include <stdio.h>
#include <stdlib.h>

#include "lvgl.h"

#include "ps_mock.h"
#include "ps_test_util.h"
#include "ui/ps_ui.h"
#include "ui/screens/ps_modals.h"

typedef struct size_case {
    int32_t w;
    int32_t h;
} size_case;

static uint16_t *s_fb;

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    (void)area;
    (void)px_map;
    lv_display_flush_ready(disp);
}

static bool display_create(int32_t w, int32_t h) {
    lv_display_t *old = lv_display_get_default();
    if (old)
        lv_display_delete(old);
    free(s_fb);
    s_fb = malloc((size_t)w * (size_t)h * sizeof(uint16_t));
    if (!s_fb)
        return false;
    lv_display_t *disp = lv_display_create(w, h);
    lv_display_set_buffers(disp, s_fb, NULL, (uint32_t)((size_t)w * h * 2),
                           LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(disp, flush_cb);
    return true;
}

static int distinct_colors(int32_t w, int32_t h) {
    uint16_t seen[8] = {0};
    int count = 0;
    for (int32_t y = 0; y < h; y += 13) {
        for (int32_t x = 0; x < w; x += 17) {
            uint16_t v = s_fb[(size_t)y * (size_t)w + (size_t)x];
            bool found = false;
            for (int i = 0; i < count; i++)
                found = found || seen[i] == v;
            if (!found && count < 8)
                seen[count++] = v;
        }
    }
    return count;
}

static void render_view(int32_t screen, bool printing, bool modal, m3e_mode_t theme) {
    ps_ui_model model;
    ps_mock_fill(&model, printing, true);
    model.theme = theme;
    model.active_screen = screen;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(screen);
    if (modal)
        ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", 215);
    lv_refr_now(lv_display_get_default());
    PS_CHECK(distinct_colors(lv_display_get_horizontal_resolution(NULL),
                             lv_display_get_vertical_resolution(NULL)) >= 3);
}

int main(void) {
    static const size_case sizes[] = {
        {800, 480}, {532, 300}, {480, 320}, {480, 800}, {720, 720}, {1024, 600},
    };
    lv_init();
    ps_ui_init();
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        PS_CHECK(display_create(sizes[i].w, sizes[i].h));
        render_view(0, false, false, M3E_MODE_DARK);
        render_view(0, false, true, M3E_MODE_DARK);
        render_view(0, false, false, M3E_MODE_LIGHT);
        render_view(1, false, false, M3E_MODE_DARK);
        render_view(1, true, false, M3E_MODE_DARK);
        render_view(2, false, false, M3E_MODE_DARK);
        render_view(3, false, false, M3E_MODE_DARK);
    }
    free(s_fb);
    return ps_test_report("ui");
}
