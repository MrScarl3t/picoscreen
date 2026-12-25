#include "ps_ui_test_harness.h"

static uint16_t *s_fb;
static const char *s_render_dir;

void test_ui_fill_live(ps_ui_model *model, bool printing, bool full_caps) {
    ps_mock_fill(model, printing, full_caps);
    model->link_state = PS_LINK_LIVE;
    const char *capture = getenv("PS_UI_CAPTURE_THEME");
    if (capture) {
        model->theme = strcmp(capture, "light") == 0 ? PS_UI_M3_MODE_LIGHT : PS_UI_M3_MODE_DARK;
        model->animations = false;
        if (getenv("PS_UI_CAPTURE_124"))
            model->screen_diagonal_tenths = 35;
    }
}

void test_ui_dump_ppm(const char *tag, int32_t w, int32_t h) {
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

bool display_create(int32_t w, int32_t h) {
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

int test_ui_distinct_colors(int32_t w, int32_t h) {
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

static void dominant_rgb(int32_t w, int32_t h, uint8_t *r, uint8_t *g, uint8_t *b) {
    uint16_t keys[64] = {0};
    int counts[64] = {0};
    int used = 0;
    int best = 0;
    for (int32_t y = 0; y < h; y += 5) {
        for (int32_t x = 0; x < w; x += 7) {
            uint16_t v = s_fb[(size_t)y * (size_t)w + (size_t)x];
            int found = -1;
            for (int i = 0; i < used; i++) {
                if (keys[i] == v) {
                    found = i;
                    break;
                }
            }
            if (found < 0 && used < 64) {
                found = used;
                keys[used++] = v;
            }
            if (found >= 0 && ++counts[found] > counts[best])
                best = found;
        }
    }
    uint16_t v = used > 0 ? keys[best] : 0;
    *r = (uint8_t)((v >> 11) << 3);
    *g = (uint8_t)(((v >> 5) & 0x3F) << 2);
    *b = (uint8_t)((v & 0x1F) << 3);
}

bool dominant_is_light(int32_t w, int32_t h) {
    uint8_t r = 0, g = 0, b = 0;
    dominant_rgb(w, h, &r, &g, &b);
    return r > 170 && g > 170 && b > 170;
}
int saturated_pixels_in(lv_obj_t *obj) {
    if (!obj || !s_fb)
        return 0;
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    int32_t w = lv_display_get_horizontal_resolution(NULL);
    int32_t h = lv_display_get_vertical_resolution(NULL);
    int count = 0;
    for (int32_t y = area.y1; y <= area.y2; y++) {
        if (y < 0 || y >= h)
            continue;
        for (int32_t x = area.x1; x <= area.x2; x++) {
            if (x < 0 || x >= w)
                continue;
            uint16_t v = s_fb[(size_t)y * (size_t)w + (size_t)x];
            int r = (v >> 11) * 255 / 31;
            int g = ((v >> 5) & 0x3F) * 255 / 63;
            int b = (v & 0x1F) * 255 / 31;
            int max = r > g ? (r > b ? r : b) : (g > b ? g : b);
            int min = r < g ? (r < b ? r : b) : (g < b ? g : b);
            if (max >= 100 && max - min >= 50)
                count++;
        }
    }
    return count;
}
void test_ui_advance_ms(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i += 10) {
        lv_tick_inc(10);
        lv_timer_handler();
    }
}

uint32_t test_ui_region_hash(lv_obj_t *obj) {
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
    int32_t w = lv_display_get_horizontal_resolution(NULL);
    int32_t h = lv_display_get_vertical_resolution(NULL);
    if (area.x1 < 0 || area.y1 < 0 || area.x2 >= w || area.y2 >= h) {
        PS_CHECK(false);
        return 0;
    }
    uint32_t hash = 2166136261u;
    for (int32_t y = area.y1; y <= area.y2; ++y)
        for (int32_t x = area.x1; x <= area.x2; ++x)
            hash = (hash ^ s_fb[(size_t)y * (size_t)w + (size_t)x]) * 16777619u;
    return hash;
}

void test_ui_harness_init(void) {
    s_render_dir = getenv("PS_UI_RENDER_DIR");
}

void test_ui_harness_destroy(void) {
    free(s_fb);
    s_fb = NULL;
}

bool test_ui_render_enabled(void) {
    return s_render_dir != NULL;
}
