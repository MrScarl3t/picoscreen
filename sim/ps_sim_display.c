#include "ps_sim_display.h"
#include "ps_mock.h"
#include "ps_sim_cli.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_png.h"
#include "ui/screens/ps_modals.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIM_DEFAULT_W 800
#define SIM_DEFAULT_H 480

bool ps_sim_dirty;
uint16_t *ps_sim_fb;
int32_t ps_sim_width = SIM_DEFAULT_W;
int32_t ps_sim_height = SIM_DEFAULT_H;
static lv_display_t *ps_sim_display;
ps_ui_model ps_sim_model;

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    (void)area;
    (void)px_map;
    ps_sim_dirty = true;
    lv_display_flush_ready(disp);
}

bool ps_sim_display_create(int32_t w, int32_t h) {
    if (w <= 0 || h <= 0)
        return false;
    if (ps_sim_display) {
        lv_display_delete(ps_sim_display);
        ps_sim_display = NULL;
    }
    free(ps_sim_fb);
    ps_sim_fb = NULL;
    ps_sim_fb = malloc((size_t)w * (size_t)h * sizeof(uint16_t));
    if (!ps_sim_fb)
        return false;
    ps_sim_width = w;
    ps_sim_height = h;
    ps_sim_display = lv_display_create(w, h);
    if (!ps_sim_display) {
        free(ps_sim_fb);
        ps_sim_fb = NULL;
        return false;
    }
    lv_display_set_buffers(ps_sim_display, ps_sim_fb, NULL, (uint32_t)((size_t)w * h * 2),
                           LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_color_format(ps_sim_display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_flush_cb(ps_sim_display, flush_cb);
    return true;
}

int ps_sim_run_snapshot(int argc, char **argv) {
    if (argc != 6) {
        fprintf(stderr, "usage: %s --snapshot <view> <WxH> <dark|light> <out.png>\n", argv[0]);
        return 2;
    }
    const char *view = argv[2];
    int32_t w = 0, h = 0;
    if (!ps_sim_parse_size(argv[3], &w, &h)) {
        fprintf(stderr, "invalid size '%s' (expected WxH)\n", argv[3]);
        return 2;
    }
    if (strcmp(argv[4], "dark") != 0 && strcmp(argv[4], "light") != 0) {
        fprintf(stderr, "theme must be 'dark' or 'light'\n");
        return 2;
    }
    bool light = strcmp(argv[4], "light") == 0;
    bool printing = false, temp_modal = false;
    int32_t tab = 0;
    int screen = ps_sim_view_index(view, &printing, &temp_modal, &tab);
    if (screen < 0) {
        fprintf(stderr, "unknown or unavailable view '%s'\n", view);
        return 2;
    }

    lv_init();
    if (!ps_sim_display_create(w, h)) {
        lv_deinit();
        ps_sim_display = NULL;
        free(ps_sim_fb);
        ps_sim_fb = NULL;
        return 1;
    }
    ps_mock_fill(&ps_sim_model, printing, true);
    ps_sim_model.link_state = PS_LINK_LIVE;
    ps_sim_model.control_enabled = true;
    ps_sim_model.theme = light ? PS_UI_M3_MODE_LIGHT : PS_UI_M3_MODE_DARK;
    ps_sim_model.active_screen = screen;
    ps_ui_init();
    ps_console_show_tab(tab);
    ps_ui_build(lv_screen_active(), &ps_sim_model);
    ps_ui_show_screen(screen);
    if (temp_modal)
        ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 215);
    lv_refr_now(ps_sim_display);

    int rc = ps_ui_png_write_rgb565(argv[5], ps_sim_fb, ps_sim_width, ps_sim_height);
    if (rc != 0)
        fprintf(stderr, "failed to write %s\n", argv[5]);
    lv_deinit();
    ps_sim_display = NULL;
    free(ps_sim_fb);
    ps_sim_fb = NULL;
    return rc == 0 ? 0 : 1;
}
