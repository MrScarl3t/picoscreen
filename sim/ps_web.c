/* Browser display and pointer bridge for the native PicoScreen mock UI. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <emscripten.h>
#include <emscripten/html5.h>

#include "lvgl.h"
#include "ps_mock.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"

static const uint8_t s_benchy_png[] = {
#include "ps_web_benchy.inc"
};

enum { WEB_WIDTH = 800, WEB_HEIGHT = 480 };

static ps_ui_model s_model;
static uint16_t s_pixels[WEB_WIDTH * WEB_HEIGHT];
static lv_point_t s_pointer;
static bool s_pressed;
static lv_indev_t *s_input;

static void fill_mock(bool printing) {
    ps_mock_fill(&s_model, printing, true);
    s_model.link_state = PS_LINK_LIVE;
    s_model.link_stale = false;
    s_model.motion_level = 2;
    s_model.first_run_complete = true;
    s_model.snap.printer.host[0] = '\0';
    s_model.snap.printer.port = 0;
    memcpy(s_model.snap.printer.name, "PicoScreen Demo", sizeof("PicoScreen Demo"));
    memcpy(s_model.snap.filename, "3DBenchy.gcode", sizeof("3DBenchy.gcode"));
    memcpy(s_model.current_thumbnail, "3DBenchy.gcode", sizeof("3DBenchy.gcode"));
    memcpy(s_model.files[1].name, "3DBenchy.gcode", sizeof("3DBenchy.gcode"));
    memcpy(s_model.files[1].path, "3DBenchy.gcode", sizeof("3DBenchy.gcode"));
    memcpy(s_model.files[1].thumbnail, "3DBenchy.gcode", sizeof("3DBenchy.gcode"));
    if (printing) {
        s_model.snap.progress = 0;
        s_model.snap.print_duration_s = 0;
        s_model.snap.estimated_total_s = 0;
        s_model.layer = 0;
        s_model.layers = 0;
        s_model.eta_s = 0;
    }
}

EM_JS(void, web_draw, (const uint16_t *pixels, int width, int height), {
    if (!Module.webDisplay) {
        const canvas = document.getElementById("native-canvas");
        canvas.width = width;
        canvas.height = height;
        const context = canvas.getContext("2d", {alpha : false});
        Module.webDisplay = {context, image : context.createImageData(width, height)};
    }
    const {context, image} = Module.webDisplay;
    const offset = pixels >> 1;
    const rgba = image.data;
    for (let i = 0; i < width * height; i++) {
        const pixel = HEAPU16[offset + i];
        const r = pixel >> 11;
        const g = (pixel >> 5) & 63;
        const b = pixel & 31;
        rgba[i * 4] = (r << 3) | (r >> 2);
        rgba[i * 4 + 1] = (g << 2) | (g >> 4);
        rgba[i * 4 + 2] = (b << 3) | (b >> 2);
        rgba[i * 4 + 3] = 255;
    }
    context.putImageData(image, 0, 0);
})

EMSCRIPTEN_KEEPALIVE void ps_web_pointer(int x, int y, int pressed) {
    s_pointer.x = x;
    s_pointer.y = y;
    s_pressed = pressed != 0;
    if (s_input)
        lv_indev_read(s_input);
}

EMSCRIPTEN_KEEPALIVE void ps_web_set_printing(int printing) {
    const ps_ui_model *current = ps_ui_ctx_get()->model;
    m3e_mode_t theme = current->theme;
    uint32_t seed = current->seed;
    int32_t language = current->language;
    fill_mock(printing != 0);
    s_model.theme = theme;
    s_model.seed = seed;
    s_model.language = language;
    ps_ui_set_model(&s_model);
    ps_ui_show_screen(printing ? PS_SCREEN_ID_print : PS_SCREEN_ID_home);
}

EMSCRIPTEN_KEEPALIVE void ps_web_set_theme(int dark) {
    const ps_ui_model *current = ps_ui_ctx_get()->model;
    if (!current)
        return;
    m3e_mode_t mode = dark ? M3E_MODE_DARK : M3E_MODE_LIGHT;
    if (current->theme == mode)
        return;
    if (current != &s_model)
        s_model = *current;
    s_model.theme = mode;
    ps_ui_set_model(&s_model);
}

EMSCRIPTEN_KEEPALIVE void ps_web_print_progress(int layer, int layers) {
    if (s_model.snap.state != PS_PRINT_PRINTING || layer < 0 || layers < 1 || layer > layers ||
        layers > UINT16_MAX)
        return;
    const ps_ui_model *current = ps_ui_ctx_get()->model;
    s_model = *current;
    s_model.layer = layer;
    s_model.layers = layers;
    s_model.snap.progress = (float)layer / (float)layers;
    s_model.snap.estimated_total_s = 3600;
    s_model.snap.print_duration_s = (uint32_t)(3600u * (uint32_t)layer / (uint32_t)layers);
    s_model.eta_s = 3600u - s_model.snap.print_duration_s;
    if (layer == layers)
        s_model.snap.state = PS_PRINT_COMPLETE;
    ps_ui_set_model(&s_model);
}

static void display_flush(lv_display_t *display, const lv_area_t *area, uint8_t *map) {
    (void)area;
    if (lv_display_flush_is_last(display))
        web_draw((const uint16_t *)map, WEB_WIDTH, WEB_HEIGHT);
    lv_display_flush_ready(display);
}

static void pointer_read(lv_indev_t *device, lv_indev_data_t *data) {
    (void)device;
    data->point = s_pointer;
    data->state = s_pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static uint32_t tick(void) {
    return (uint32_t)emscripten_get_now();
}

static void frame(void) {
    lv_timer_handler();
}

int main(void) {
    lv_init();
    lv_tick_set_cb(tick);
    lv_display_t *display = lv_display_create(WEB_WIDTH, WEB_HEIGHT);
    if (!display)
        return 1;
    lv_display_set_color_format(display, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display, s_pixels, NULL, sizeof(s_pixels),
                           LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(display, display_flush);

    s_input = lv_indev_create();
    if (!s_input)
        return 1;
    lv_indev_set_type(s_input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(s_input, pointer_read);

    fill_mock(false);
    ps_ui_init();
    if (ps_thumb_cache_put_png(ps_ui_thumb_cache(), "3DBenchy.gcode", s_benchy_png,
                               sizeof(s_benchy_png)) != PS_OK)
        return 1;
    ps_ui_build(lv_screen_active(), &s_model);
    lv_refr_now(display);
    emscripten_set_main_loop(frame, 0, false);
    return 0;
}
