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
/* Optional PPM dump for side-by-side visual review: PS_UI_RENDER_DIR=<dir>. */
static const char *s_render_dir;

static void dump_ppm(const char *tag, int32_t w, int32_t h) {
    if (!s_render_dir || !s_fb)
        return;
    char path[512];
    snprintf(path, sizeof(path), "%s/%s-%dx%d.ppm", s_render_dir, tag, (int)w, (int)h);
    FILE *f = fopen(path, "wb");
    if (!f)
        return;
    fprintf(f, "P6\n%d %d\n255\n", (int)w, (int)h);
    for (int32_t y = 0; y < h; y++) {
        for (int32_t x = 0; x < w; x++) {
            uint16_t v = s_fb[(size_t)y * (size_t)w + (size_t)x];
            uint8_t rgb[3] = {(uint8_t)((v >> 11) << 3), (uint8_t)(((v >> 5) & 0x3F) << 2),
                              (uint8_t)((v & 0x1F) << 3)};
            fwrite(rgb, 1, sizeof(rgb), f);
        }
    }
    fclose(f);
}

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

static void render_view(int32_t screen, bool printing, bool modal, m3e_mode_t theme,
                        const char *tag) {
    ps_ui_model model;
    ps_mock_fill(&model, printing, true);
    model.theme = theme;
    model.active_screen = screen;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(screen);
    if (modal)
        ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 215);
    lv_refr_now(lv_display_get_default());
    dump_ppm(tag, lv_display_get_horizontal_resolution(NULL),
             lv_display_get_vertical_resolution(NULL));
    PS_CHECK(distinct_colors(lv_display_get_horizontal_resolution(NULL),
                             lv_display_get_vertical_resolution(NULL)) >= 3);
}

int main(void) {
    static const size_case sizes[] = {
        {800, 480}, {532, 300}, {480, 320}, {480, 800}, {720, 720}, {1024, 600},
    };
    lv_init();
    s_render_dir = getenv("PS_UI_RENDER_DIR");
    ps_ui_init();
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        PS_CHECK(display_create(sizes[i].w, sizes[i].h));
        render_view(0, false, false, M3E_MODE_DARK, "home");
        render_view(0, false, true, M3E_MODE_DARK, "temp-modal");
        render_view(0, false, false, M3E_MODE_LIGHT, "home-light");
        render_view(PS_SCREEN_ID_print, false, false, M3E_MODE_DARK, "print-files");
        render_view(PS_SCREEN_ID_print, true, false, M3E_MODE_DARK, "print-active");
        render_view(PS_SCREEN_ID_console, false, false, M3E_MODE_DARK, "console");
        render_view(PS_SCREEN_ID_system, false, false, M3E_MODE_DARK, "system");
#if PS_TIER_ID >= 3
        render_view(PS_SCREEN_ID_spools, false, false, M3E_MODE_DARK, "spools");
#endif
    }
    free(s_fb);
    return ps_test_report("ui");
}
