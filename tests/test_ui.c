/*
 * Purpose: Headless smoke test rendering every view at all five breakpoints.
 * Ownership: Test owns the display and framebuffer; no files are written.
 * Threading: Single-threaded; LVGL initialised once.
 * Lifetime: Malloc per size, freed after each size.
 * Related: ui/ps_ui.h, sim/ps_mock.c, layout/ps_breakpoint.h
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"

#include "config/ps_policy.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_tokens.h"

#include "ps_mock.h"
#include "ps_test_util.h"
#include "test_ui_internal.h"
#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/ps_usb_banner.h"
#include "ui/screens/ps_calibration.h"
#include "ui/screens/ps_console_autocomplete.h"
#include "ui/screens/ps_guide_tour.h"
#include "ui/screens/ps_home_graph.h"
#include "ui/screens/ps_modal_camera.h"
#include "ui/screens/ps_modal_color.h"
#include "ui/screens/ps_modal_dryer.h"
#include "ui/screens/ps_modal_exclude.h"
#include "ui/screens/ps_modal_file.h"
#include "ui/screens/ps_modal_mmu_path.h"
#include "ui/screens/ps_modal_stats.h"
#include "ui/screens/ps_modal_temp_internal.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_badge.h"
#include "ui/screens/ps_print_folders.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_spools_pick.h"
#include "ui/screens/ps_spools_remaining.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_wizard.h"
#include "ui/screens/ps_wizard_int.h"

typedef struct size_case {
    int32_t w;
    int32_t h;
} size_case;

static uint16_t *s_fb;

typedef enum {
    FAIL_DELETE_NONE,
    FAIL_DELETE_TEMP,
    FAIL_DELETE_GRAPH,
    FAIL_DELETE_THUMB,
} delete_failure_site;

static delete_failure_site s_fail_delete;
static lv_obj_t *s_fault_parent;
static unsigned s_delete_failures;

lv_event_dsc_t *__real_lv_obj_add_event_cb(lv_obj_t *obj, lv_event_cb_t event_cb,
                                           lv_event_code_t filter, void *user_data);

lv_event_dsc_t *__wrap_lv_obj_add_event_cb(lv_obj_t *obj, lv_event_cb_t event_cb,
                                           lv_event_code_t filter, void *user_data) {
    if (filter == LV_EVENT_DELETE && user_data) {
        bool match =
            (s_fail_delete == FAIL_DELETE_TEMP && event_cb == ps_temp_free) ||
            (s_fail_delete == FAIL_DELETE_GRAPH && lv_obj_get_parent(obj) == s_fault_parent) ||
            (s_fail_delete == FAIL_DELETE_THUMB && lv_obj_check_type(obj, &lv_image_class));
        if (match) {
            s_fail_delete = FAIL_DELETE_NONE;
            s_delete_failures++;
            return NULL;
        }
    }
    return __real_lv_obj_add_event_cb(obj, event_cb, filter, user_data);
}

/* Optional PPM dump for side-by-side visual review: PS_UI_RENDER_DIR=<dir>. */
static const char *s_render_dir;

void test_ui_fill_live(ps_ui_model *model, bool printing, bool full_caps) {
    ps_mock_fill(model, printing, full_caps);
    model->link_state = PS_LINK_LIVE;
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

static bool dominant_is_light(int32_t w, int32_t h) {
    uint8_t r = 0, g = 0, b = 0;
    dominant_rgb(w, h, &r, &g, &b);
    return r > 170 && g > 170 && b > 170;
}

static lv_obj_t *find_vertical_scrollable(lv_obj_t *obj) {
    if (!obj)
        return NULL;
    if (lv_obj_is_scrollable(obj) && lv_obj_get_child_count(obj) > 0 &&
        (lv_obj_get_scroll_dir(obj) & LV_DIR_VER) != 0)
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_vertical_scrollable(lv_obj_get_child(obj, (int32_t)i));
        if (found)
            return found;
    }
    return NULL;
}

static int saturated_pixels_in(lv_obj_t *obj) {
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

static lv_obj_t *find_rainbow_button(lv_obj_t *obj) {
    if (!obj)
        return NULL;
    if (lv_obj_get_child_count(obj) == 1) {
        lv_obj_t *pill = lv_obj_get_child(obj, 0);
        if (pill && lv_obj_get_child_count(pill) == 7)
            return obj;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_rainbow_button(lv_obj_get_child(obj, (int32_t)i));
        if (found)
            return found;
    }
    return NULL;
}

static lv_obj_t *rainbow_pill(lv_obj_t *content) {
    lv_obj_t *button = find_rainbow_button(content);
    if (!button || lv_obj_get_child_count(button) != 1)
        return NULL;
    lv_obj_t *pill = lv_obj_get_child(button, 0);
    return pill && lv_obj_get_child_count(pill) == 7 ? pill : NULL;
}

static void collect_sliders(lv_obj_t *obj, lv_obj_t **out, int *count, int max) {
    if (!obj || *count >= max)
        return;
    if (lv_obj_check_type(obj, &lv_slider_class)) {
        out[(*count)++] = obj;
        return;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        collect_sliders(lv_obj_get_child(obj, (int32_t)i), out, count, max);
}

lv_obj_t *test_ui_find_label_text(lv_obj_t *obj, const char *text, bool prefix) {
    if (!obj)
        return NULL;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char *label = lv_label_get_text(obj);
        if (label) {
            bool match =
                prefix ? strncmp(label, text, strlen(text)) == 0 : strcmp(label, text) == 0;
            if (match)
                return obj;
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = test_ui_find_label_text(lv_obj_get_child(obj, (int32_t)i), text, prefix);
        if (found)
            return found;
    }
    return NULL;
}

int test_ui_count_label_text(lv_obj_t *obj, const char *text, bool prefix) {
    int count = 0;
    if (!obj)
        return 0;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char *label = lv_label_get_text(obj);
        if (label) {
            bool match =
                prefix ? strncmp(label, text, strlen(text)) == 0 : strcmp(label, text) == 0;
            if (match)
                count++;
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        count += test_ui_count_label_text(lv_obj_get_child(obj, (int32_t)i), text, prefix);
    return count;
}

#if PS_TIER_ID >= 3
bool float_near(float actual, float expected, float tolerance) {
    float diff = actual - expected;
    if (diff < 0.0f)
        diff = -diff;
    return diff <= tolerance;
}
#endif

lv_obj_t *test_ui_find_textarea(lv_obj_t *obj) {
    if (!obj)
        return NULL;
    if (lv_obj_check_type(obj, &lv_textarea_class))
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = test_ui_find_textarea(lv_obj_get_child(obj, (int32_t)i));
        if (found)
            return found;
    }
    return NULL;
}

lv_obj_t *find_card_by_title(lv_obj_t *root, const char *title) {
    lv_obj_t *label = test_ui_find_label_text(root, title, false);
    return label ? lv_obj_get_parent(label) : NULL;
}

bool effectively_visible(lv_obj_t *obj) {
    while (obj) {
        if (lv_obj_is_hidden(obj))
            return false;
        obj = lv_obj_get_parent(obj);
    }
    return true;
}

void test_ui_click_label_button(lv_obj_t *root, const char *label_text) {
    lv_obj_t *label = test_ui_find_label_text(root, label_text, false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
}

int count_buttons(lv_obj_t *obj) {
    int count = 0;
    if (!obj)
        return 0;
    if (lv_obj_check_type(obj, &lv_button_class))
        count++;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        count += count_buttons(lv_obj_get_child(obj, (int32_t)i));
    return count;
}

static lv_obj_t *find_square_obj(lv_obj_t *obj, int32_t min_size) {
    int32_t w;
    int32_t h;
    if (!obj)
        return NULL;
    w = lv_obj_get_width(obj);
    h = lv_obj_get_height(obj);
    if (w >= min_size && h >= min_size && w - h <= 2 && h - w <= 2)
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_square_obj(lv_obj_get_child(obj, (int32_t)i), min_size);
        if (found)
            return found;
    }
    return NULL;
}

/* Media cards always own exactly three m3e card slots (header/body/footer). */
lv_obj_t *tile_card_for_label(lv_obj_t *root, const char *name) {
    lv_obj_t *obj = test_ui_find_label_text(root, name, false);
    while (obj) {
        lv_obj_t *parent = lv_obj_get_parent(obj);
        if (!parent)
            return NULL;
        if (lv_obj_get_child_count(parent) == 3)
            return parent;
        obj = parent;
    }
    return NULL;
}

typedef struct file_intent_capture {
    int calls;
    ps_intent_kind kind;
    bool confirmed;
    bool bed_mesh;
    bool level;
    bool purge;
    char text[PS_UI_PATH_MAX];
    char dest[PS_UI_PATH_MAX];
} file_intent_capture;

static ps_err_t sink_capture_file_intent(const ps_command_intent *intent, void *user_data) {
    file_intent_capture *cap = user_data;
    if (!cap || !intent)
        return PS_OK;
    cap->calls++;
    cap->kind = intent->kind;
    cap->confirmed = intent->confirmed;
    cap->bed_mesh = false;
    cap->level = false;
    cap->purge = false;
    cap->text[0] = '\0';
    cap->dest[0] = '\0';
    if (intent->kind == PS_INTENT_PRINT_START || intent->kind == PS_INTENT_QUEUE_ADD) {
        snprintf(cap->text, sizeof(cap->text), "%s", intent->data.print_start.filename);
        cap->bed_mesh = intent->data.print_start.bed_mesh;
        cap->level = intent->data.print_start.level;
        cap->purge = intent->data.print_start.purge;
    } else if (intent->kind == PS_INTENT_FILE_DELETE) {
        snprintf(cap->text, sizeof(cap->text), "%s", intent->data.file_delete.path);
    } else if (intent->kind == PS_INTENT_FILE_COPY) {
        snprintf(cap->text, sizeof(cap->text), "%s", intent->data.file_copy.source);
        snprintf(cap->dest, sizeof(cap->dest), "%s", intent->data.file_copy.dest);
    }
    return PS_OK;
}

ps_err_t sink_capture_gcode(const ps_command_intent *intent, void *user_data) {
    gcode_capture *capture = user_data;
    if (!capture)
        return PS_OK;
    capture->calls++;
    capture->kind = intent ? intent->kind : PS_INTENT_NONE;
    capture->text[0] = '\0';
    if (intent && intent->kind == PS_INTENT_GCODE)
        snprintf(capture->text, sizeof(capture->text), "%s", intent->data.gcode.text);
    return PS_OK;
}

static void render_dev_view(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.dev_mode = true;
    model.active_screen = PS_SCREEN_ID_dev;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_dev);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("dev", w, h);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_dev);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
}

static void render_view(int32_t screen, bool printing, bool modal, m3e_mode_t theme,
                        const char *tag) {
    ps_ui_model model;
    test_ui_fill_live(&model, printing, true);
    model.theme = theme;
    model.active_screen = screen;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(screen);
    if (modal)
        ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 215);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm(tag, lv_display_get_horizontal_resolution(NULL),
                     lv_display_get_vertical_resolution(NULL));
    PS_CHECK(test_ui_distinct_colors(lv_display_get_horizontal_resolution(NULL),
                                     lv_display_get_vertical_resolution(NULL)) >= 3);
    if (theme == M3E_MODE_LIGHT) {
        PS_CHECK(dominant_is_light(lv_display_get_horizontal_resolution(NULL),
                                   lv_display_get_vertical_resolution(NULL)));
    }
}

#if PS_TIER_ID >= 3
static void render_wave2_views(int32_t w, int32_t h) {
    if (!s_render_dir ||
        !((w == 800 && h == 480) || (w == 532 && h == 300) || (w == 480 && h == 320)))
        return;
    int32_t original_scale = m3e_tokens_scale_pct();
    if (w == 800) {
        m3e_tokens_set_scale_pct(124);
        ps_ui_refresh_screen();
    }
    test_ui_render_system_pages(w, h);
    ps_wizard_open();
    lv_refr_now(NULL);
    test_ui_dump_ppm("wizard-wave2", w, h);
    ps_wizard_close();
    if (w == 800) {
        static const struct {
            int32_t screen;
            const char *tag;
        } views[] = {{PS_SCREEN_ID_system, "system-124"},
                     {PS_SCREEN_ID_print, "print-files-124"},
                     {PS_SCREEN_ID_spools, "spools-124"},
                     {PS_SCREEN_ID_console, "console-124"}};
        for (size_t i = 0; i < sizeof(views) / sizeof(views[0]); ++i) {
            ps_ui_show_screen(views[i].screen);
            lv_refr_now(NULL);
            test_ui_dump_ppm(views[i].tag, w, h);
        }
    }
    m3e_tokens_set_scale_pct(original_scale);
}
#endif

static ps_err_t sink_result(const ps_command_intent *intent, void *user_data) {
    (void)intent;
    return *(const ps_err_t *)user_data;
}

static void toast_delete_cb(lv_event_t *e) {
    bool *deleted = lv_event_get_user_data(e);
    if (deleted)
        *deleted = true;
}

static const char *toast_text(lv_obj_t *toast) {
    lv_obj_t *label = toast ? lv_obj_get_child(toast, 1) : NULL;
    return label ? lv_label_get_text(label) : "";
}

void test_ui_advance_ms(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i += 10) {
        lv_tick_inc(10);
        lv_timer_handler();
    }
}

static void check_command_feedback_toast(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    lv_obj_t *banner = lv_obj_get_child(ps_shell_content(), 1);
    lv_obj_t *layer = ps_ui_layer();
    PS_CHECK(banner != NULL);
    PS_CHECK(layer == lv_layer_top());
    PS_CHECK(lv_obj_is_hidden(banner));
    PS_CHECK(strcmp(lv_label_get_text(banner), "") == 0);

    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    ps_err_t result = PS_OK;
    ps_ui_intent_set_sink(sink_result, &result);

    PS_CHECK(ps_ui_intent_submit(ps_intent_home(PS_HOME_ALL)) == PS_OK);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *first = lv_obj_get_child(layer, 0);
    PS_CHECK(first != NULL);
    PS_CHECK(strcmp(toast_text(first), "Command sent to Moonraker") == 0);
    PS_CHECK(lv_obj_is_hidden(banner));
    PS_CHECK(strcmp(lv_label_get_text(banner), "") == 0);

    bool first_deleted = false;
    lv_obj_add_event_cb(first, toast_delete_cb, LV_EVENT_DELETE, &first_deleted);
    result = PS_ERR_IO;
    PS_CHECK(ps_ui_intent_submit(ps_intent_home(PS_HOME_ALL)) == PS_ERR_IO);
    PS_CHECK(first_deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *second = lv_obj_get_child(layer, 0);
    PS_CHECK(second != NULL);
    PS_CHECK(strcmp(toast_text(second), "Not connected to Moonraker") == 0);
    PS_CHECK(lv_obj_is_hidden(banner));
    PS_CHECK(strcmp(lv_label_get_text(banner), "") == 0);

    lv_obj_clean(layer);
    ps_toast(layer, "First notice");
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *first_plain = lv_obj_get_child(layer, 0);
    PS_CHECK(first_plain != NULL);
    PS_CHECK(strcmp(toast_text(first_plain), "First notice") == 0);
    bool plain_deleted = false;
    lv_obj_add_event_cb(first_plain, toast_delete_cb, LV_EVENT_DELETE, &plain_deleted);
    ps_toast(layer, "Second notice");
    PS_CHECK(plain_deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(strcmp(toast_text(lv_obj_get_child(layer, 0)), "Second notice") == 0);

    lv_obj_clean(layer);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

static void check_temp_apply_toast(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    ps_err_t result = PS_OK;
    ps_ui_intent_set_sink(sink_result, &result);

    ps_modal_temp(layer, ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 205);
    PS_CHECK(ps_temp_open_dialog != NULL);
    temp_state *st = lv_obj_get_user_data(ps_temp_open_dialog);
    PS_CHECK(st != NULL && st->apply != NULL);
    lv_obj_send_event(st->apply, LV_EVENT_CLICKED, NULL);
    PS_CHECK(ps_temp_open_dialog == NULL);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    lv_obj_t *toast = lv_obj_get_child(layer, 0);
    PS_CHECK(toast != NULL);
    PS_CHECK(strcmp(toast_text(toast), "Command sent to Moonraker") == 0);

    bool deleted = false;
    lv_obj_add_event_cb(toast, toast_delete_cb, LV_EVENT_DELETE, &deleted);
    PS_CHECK(lv_obj_get_style_opa(toast, 0) == LV_OPA_TRANSP);
    test_ui_advance_ms(70);
    PS_CHECK(lv_obj_get_style_opa(toast, 0) > LV_OPA_TRANSP);
    PS_CHECK(lv_obj_get_style_opa(toast, 0) < LV_OPA_COVER);
    test_ui_advance_ms(70);
    PS_CHECK(!deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    test_ui_advance_ms(2800);
    PS_CHECK(deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

static void check_temp_stepper(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    gcode_capture commands = {0};
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &commands);

    const int steps[] = {1, 5, 10};
    const char *signs[] = {"-", "+"};
    const int max = (int)PS_INTENT_MAX_TOOLHEAD_C;
    const int initial[] = {100, 1, max - 1};
    for (size_t i = 0; i < sizeof(initial) / sizeof(initial[0]); i++) {
        ps_modal_temp(layer, ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, initial[i]);
        lv_obj_t *dialog = ps_temp_open_dialog;
        PS_CHECK(dialog != NULL);
        if (!dialog)
            break;
        temp_state *st = lv_obj_get_user_data(dialog);
        lv_obj_t *minus = test_ui_find_label_text(dialog, signs[0], false);
        lv_obj_t *plus = test_ui_find_label_text(dialog, signs[1], false);
        lv_obj_t *cancel = test_ui_find_label_text(dialog, "Cancel", false);
        PS_CHECK(st && minus && plus && cancel);
        if (!st || !minus || !plus || !cancel)
            break;
        lv_obj_t *buttons[] = {lv_obj_get_parent(minus), lv_obj_get_parent(plus)};

        if (i == 0) {
            int target = initial[i];
            for (size_t j = 0; j < sizeof(steps) / sizeof(steps[0]); j++) {
                lv_obj_send_event(st->step_pills[j], LV_EVENT_CLICKED, NULL);
                for (int k = 0; k < 2; k++) {
                    int delta = k == 0 ? -steps[j] : steps[j];
                    lv_obj_send_event(buttons[k], LV_EVENT_PRESSED, NULL);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    lv_obj_send_event(buttons[k], LV_EVENT_RELEASED, NULL);
                    test_ui_advance_ms(90);
                    PS_CHECK(st->target[st->active] == target);

                    lv_obj_send_event(buttons[k], LV_EVENT_PRESSED, NULL);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    test_ui_advance_ms(90);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    test_ui_advance_ms(90);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    lv_obj_send_event(buttons[k], LV_EVENT_PRESS_LOST, NULL);
                    test_ui_advance_ms(90);
                    PS_CHECK(st->target[st->active] == target);
                }
            }
        } else {
            int bound = i == 1 ? 0 : max;
            lv_obj_send_event(buttons[i - 1], LV_EVENT_PRESSED, NULL);
            PS_CHECK(st->target[st->active] == bound);
            test_ui_advance_ms(90);
            PS_CHECK(st->target[st->active] == bound);
        }

        lv_obj_send_event(lv_obj_get_parent(cancel), LV_EVENT_CLICKED, NULL);
        PS_CHECK(ps_temp_open_dialog == NULL);
        test_ui_advance_ms(500);
        PS_CHECK(commands.calls == 0);
    }

    lv_obj_clean(layer);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

void capture_setting(ps_ui_setting_kind kind, int32_t value, void *user) {
    setting_capture *capture = user;
    capture->calls++;
    capture->kind = kind;
    capture->value = value;
}

static void check_setting_observer(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.rotation = 0;
    model.backlight = 80;
    model.auto_sleep = 600;
    model.motion_level = 1;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    setting_capture capture = {0};
    ps_ui_set_setting_observer(capture_setting, &capture);

    ps_ui_notify_setting(PS_UI_SETTING_BACKLIGHT, 150);
    PS_CHECK(capture.calls == 1 && capture.kind == PS_UI_SETTING_BACKLIGHT && capture.value == 100);
    PS_CHECK(ps_ui_model_get()->backlight == 100);
    ps_ui_notify_setting(PS_UI_SETTING_BACKLIGHT, -5);
    PS_CHECK(capture.calls == 2 && capture.value == 0);
    PS_CHECK(ps_ui_model_get()->backlight == 0);

    ps_ui_notify_setting(PS_UI_SETTING_AUTO_SLEEP, 9999);
    PS_CHECK(capture.calls == 3 && capture.kind == PS_UI_SETTING_AUTO_SLEEP &&
             capture.value == 3600);
    PS_CHECK(ps_ui_model_get()->auto_sleep == 3600);

    ps_ui_notify_setting(PS_UI_SETTING_MOTION_LEVEL, 7);
    PS_CHECK(capture.calls == 4 && capture.kind == PS_UI_SETTING_MOTION_LEVEL &&
             capture.value == 2);
    PS_CHECK(ps_ui_model_get()->motion_level == 2);
    ps_ui_notify_setting(PS_UI_SETTING_MOTION_LEVEL, 1);
    PS_CHECK(ps_ui_model_get()->motion_level == 1);

    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, 45);
    PS_CHECK(capture.calls == 5);
    PS_CHECK(ps_ui_model_get()->rotation == 0);
    ps_ui_notify_setting(PS_UI_SETTING_ROTATION, 90);
    PS_CHECK(capture.calls == 6 && capture.kind == PS_UI_SETTING_ROTATION && capture.value == 90);
    PS_CHECK(ps_ui_model_get()->rotation == 90);

    ps_ui_rebuild();
    lv_refr_now(lv_display_get_default());
    ps_ui_refresh_screen();
    lv_refr_now(lv_display_get_default());
    PS_CHECK(test_ui_distinct_colors(lv_display_get_horizontal_resolution(NULL),
                                     lv_display_get_vertical_resolution(NULL)) >= 3);
    ps_ui_set_setting_observer(NULL, NULL);
}

typedef struct font_probe {
    const lv_font_t *want;
    int labels;
    int matches;
} font_probe;

static lv_obj_tree_walk_res_t font_probe_cb(lv_obj_t *obj, void *user) {
    font_probe *probe = user;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        probe->labels++;
        if (lv_obj_get_style_text_font(obj, LV_PART_MAIN) == probe->want)
            probe->matches++;
    }
    return LV_OBJ_TREE_WALK_NEXT;
}

static int count_labels_with_font(lv_obj_t *root, const lv_font_t *font, int *labels) {
    font_probe probe = {font, 0, 0};
    lv_obj_tree_walk(root, font_probe_cb, &probe);
    if (labels)
        *labels = probe.labels;
    return probe.matches;
}

static void check_font_switch(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.font = 1;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    int labels = 0;
    PS_CHECK(count_labels_with_font(lv_screen_active(), &lv_font_unscii_16, &labels) == 0);
    PS_CHECK(labels > 0);

    ps_ui_notify_setting(PS_UI_SETTING_FONT, 2);
    PS_CHECK(ps_ui_model_get()->font == 2);
    model.font = 2;
    ps_ui_set_model(&model);
    const lv_font_t *mono_font = m3e_font_resolve(&lv_font_montserrat_14);
    PS_CHECK(mono_font != &lv_font_montserrat_14);
    int mono = count_labels_with_font(lv_screen_active(), mono_font, &labels);
    /* The only enabled mono face is 16 px. Preserve smaller captions and
     * larger headings at their resolved size. */
    PS_CHECK(labels > 0 && mono > 0 && mono < labels);

    model.font = 1;
    ps_ui_set_model(&model);
    mono = count_labels_with_font(lv_screen_active(), mono_font, &labels);
    PS_CHECK(labels > 0 && mono == 0);
}

void capture_action(ps_ui_action action, int32_t arg, void *user) {
    action_capture *capture = user;
    capture->calls++;
    capture->action = action;
    capture->arg = arg;
}

static void check_wizard_render(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = 0;
    if (ps_wizard_active())
        ps_wizard_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    PS_CHECK(!ps_wizard_active());
    PS_CHECK(ps_wizard_open());
    PS_CHECK(ps_wizard_active());
    PS_CHECK(ps_wizard_step() == 1);
    PS_CHECK(lv_obj_get_child_count(lv_layer_top()) > 0);
    ps_wizard_show_step(4);
    lv_obj_t *theme_label = test_ui_find_label_text(ps_ui_layer(), "Day (Light)", false);
    PS_CHECK(theme_label != NULL);
    if (theme_label)
        lv_obj_send_event(lv_obj_get_parent(theme_label), LV_EVENT_CLICKED, NULL);
    ps_wizard_close();
    lv_timer_handler();
    PS_CHECK(!ps_wizard_active());
    PS_CHECK(ps_wizard_open());
    for (int32_t step = 1; step <= 5; step++) {
        if (step > 1) {
            ps_wizard_show_step(step);
            PS_CHECK(ps_wizard_step() == step);
        }
        lv_refr_now(lv_display_get_default());
        char tag[32];
        snprintf(tag, sizeof(tag), "wizard-step%d", (int)step);
        test_ui_dump_ppm(tag, w, h);
        PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    }
    ps_wizard_close();
    PS_CHECK(!ps_wizard_active());
    PS_CHECK(lv_obj_get_child_count(lv_layer_top()) == 0);
}

typedef struct theme_capture {
    int calls;
    m3e_mode_t mode;
    uint32_t seed;
} theme_capture;

static void capture_theme(m3e_mode_t mode, uint32_t seed, void *user) {
    theme_capture *capture = user;
    capture->calls++;
    capture->mode = mode;
    capture->seed = seed;
}

static void check_theme_toggle_light(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    ps_modal_temp(ps_ui_layer(), ps_ui_ctx_get(), "Toolhead", PS_HEATER_TOOLHEAD, 205);
    PS_CHECK(ps_temp_open_dialog != NULL);
    ps_ui_theme_toggle();
    lv_obj_update_layout(ps_ui_layer());
    PS_CHECK(ps_ui_model_get()->theme == M3E_MODE_LIGHT);
    PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(lv_screen_active(), LV_PART_MAIN),
                         m3e_color(M3E_ROLE_SURFACE)));
    if (ps_temp_open_dialog) {
        lv_color_t bg = lv_obj_get_style_bg_color(ps_temp_open_dialog, LV_PART_MAIN);
        PS_CHECK(lv_color_eq(bg, m3e_color(M3E_ROLE_SURFACE_CONTAINER)));
    }
    lv_obj_clean(ps_ui_layer());
    lv_refr_now(lv_display_get_default());
    int32_t w = lv_display_get_horizontal_resolution(NULL);
    int32_t h = lv_display_get_vertical_resolution(NULL);
    PS_CHECK(dominant_is_light(w, h));
    ps_system_section_set(PS_SYS_COUNT);
}

static void check_color_modal(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());

    lv_obj_t *rainbow = find_rainbow_button(ps_shell_content());
    PS_CHECK(rainbow != NULL);
    if (!rainbow)
        return;
    lv_obj_send_event(rainbow, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    PS_CHECK(lv_obj_get_child_count(ps_ui_layer()) == 1);

    lv_obj_t *sliders[3] = {NULL, NULL, NULL};
    int slider_count = 0;
    collect_sliders(ps_ui_layer(), sliders, &slider_count, 3);
    PS_CHECK(slider_count == 3);
    if (slider_count == 3) {
        m3e_slider_set_value(sliders[0], 120);
        m3e_slider_set_value(sliders[1], 100);
        m3e_slider_set_value(sliders[2], 50);
        for (int i = 0; i < 3; i++)
            lv_obj_send_event(sliders[i], LV_EVENT_VALUE_CHANGED, NULL);
    }
    lv_obj_t *hex = test_ui_find_label_text(ps_ui_layer(), "#", true);
    PS_CHECK(hex != NULL && strcmp(lv_label_get_text(hex), "#00FF00") == 0);

    theme_capture tc = {0};
    action_capture ac = {0};
    ps_ui_set_theme_observer(capture_theme, &tc);
    ps_ui_set_action_observer(capture_action, &ac);
    lv_obj_t *apply = test_ui_find_label_text(ps_ui_layer(), "Apply", false);
    PS_CHECK(apply != NULL && lv_obj_get_parent(apply) != NULL);
    if (apply)
        lv_obj_send_event(lv_obj_get_parent(apply), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(30);
    uint32_t expected = 255u << 8;
    PS_CHECK(tc.calls == 1 && tc.seed == expected && tc.mode == M3E_MODE_DARK);
    PS_CHECK(ps_ui_model_get()->seed == expected);
    PS_CHECK(m3e_tokens_seed() == expected);
    PS_CHECK(ac.calls == 1 && ac.action == PS_UI_ACTION_SAVE_CONFIG && ac.arg == 0);
    PS_CHECK(lv_obj_get_child_count(ps_ui_layer()) == 0);

    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *rainbow2 = find_rainbow_button(ps_shell_content());
    PS_CHECK(rainbow2 != NULL);
    if (rainbow2) {
        lv_obj_send_event(rainbow2, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
        lv_obj_t *cancel = test_ui_find_label_text(ps_ui_layer(), "Cancel", false);
        PS_CHECK(cancel != NULL && lv_obj_get_parent(cancel) != NULL);
        if (cancel)
            lv_obj_send_event(lv_obj_get_parent(cancel), LV_EVENT_CLICKED, NULL);
        test_ui_advance_ms(30);
        PS_CHECK(ps_ui_model_get()->seed == expected);
        PS_CHECK(tc.calls == 1 && ac.calls == 1);
        PS_CHECK(lv_obj_get_child_count(ps_ui_layer()) == 0);
    }
    ps_ui_set_theme_observer(NULL, NULL);
    ps_ui_set_action_observer(NULL, NULL);
    ps_system_section_set(PS_SYS_COUNT);
}

static void check_rainbow_visible(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    lv_obj_t *pill = rainbow_pill(ps_shell_content());
    PS_CHECK(pill != NULL);
    if (pill)
        PS_CHECK(saturated_pixels_in(pill) >= 5);

    ps_ui_theme_toggle();
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    lv_obj_t *light_pill = rainbow_pill(ps_shell_content());
    PS_CHECK(light_pill != NULL);
    if (light_pill)
        PS_CHECK(saturated_pixels_in(light_pill) >= 5);

    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(4);
    lv_obj_update_layout(ps_ui_layer());
    lv_refr_now(lv_display_get_default());
    lv_obj_t *wizard_pill = rainbow_pill(ps_ui_layer());
    PS_CHECK(wizard_pill != NULL);
    if (wizard_pill) {
        lv_obj_scroll_to_view(wizard_pill, LV_ANIM_OFF);
        lv_obj_update_layout(ps_ui_layer());
        lv_refr_now(lv_display_get_default());
        PS_CHECK(saturated_pixels_in(wizard_pill) >= 5);
    }
    ps_wizard_close();
    lv_obj_clean(ps_ui_layer());
    ps_system_section_set(PS_SYS_COUNT);
}

static void check_scroll_preservation(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_t *content = ps_shell_content();
    lv_obj_update_layout(content);
    lv_obj_t *page = lv_obj_get_child(content, 2);
    lv_obj_t *scroll = find_vertical_scrollable(page);
    PS_CHECK(scroll != NULL);
    if (!scroll) {
        ps_system_section_set(PS_SYS_COUNT);
        return;
    }
    lv_obj_update_layout(scroll);
    PS_CHECK(lv_obj_get_scroll_bottom(scroll) > 40);
    lv_obj_scroll_to_y(scroll, 90, LV_ANIM_OFF);
    lv_obj_update_layout(scroll);
    int32_t before = lv_obj_get_scroll_y(scroll);
    PS_CHECK(before > 0);
    ps_ui_refresh_screen();
    lv_obj_update_layout(content);
    lv_obj_t *page2 = lv_obj_get_child(content, 2);
    lv_obj_t *scroll2 = find_vertical_scrollable(page2);
    PS_CHECK(scroll2 != NULL);
    if (scroll2) {
        int32_t after = lv_obj_get_scroll_y(scroll2);
        PS_CHECK(after > 0);
        PS_CHECK(after == before);
    }
    ps_ui_show_screen(PS_SCREEN_ID_home);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(content);
    lv_obj_t *page3 = lv_obj_get_child(content, 2);
    lv_obj_t *scroll3 = find_vertical_scrollable(page3);
    PS_CHECK(scroll3 != NULL);
    if (scroll3)
        PS_CHECK(lv_obj_get_scroll_y(scroll3) == before);
#if !PS_OEM_LOCK_DEV
    model = *ps_ui_model_get();
    model.dev_mode = true;
    ps_ui_set_model(&model);
    PS_CHECK(ps_ui_screen_eligible(PS_SCREEN_ID_dev));
    ps_ui_show_screen(PS_SCREEN_ID_dev);
    content = ps_shell_content();
    lv_obj_update_layout(content);
    lv_obj_t *dev_scroll = find_vertical_scrollable(lv_obj_get_child(content, 2));
    if (dev_scroll)
        lv_obj_scroll_to_y(dev_scroll, 10, LV_ANIM_OFF);
    model = *ps_ui_model_get();
    model.dev_mode = false;
    ps_ui_set_model(&model);
    PS_CHECK(!ps_ui_screen_eligible(PS_SCREEN_ID_dev));
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    content = ps_shell_content();
    lv_obj_update_layout(content);
    scroll3 = find_vertical_scrollable(lv_obj_get_child(content, 2));
    PS_CHECK(scroll3 != NULL);
    if (scroll3)
        PS_CHECK(lv_obj_get_scroll_y(scroll3) == before);
#endif
    PS_CHECK(ps_system_section_current() == PS_SYS_DISPLAY);
    ps_system_section_set(PS_SYS_COUNT);
}

static void check_nav_return_stack(void) {
    ps_ui_model model;
    lv_obj_t *back;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_home, 0);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_system, PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_ui_nav_depth() == 0);

    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), PS_SYS_RELIABILITY);
    test_ui_advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_RELIABILITY);
    PS_CHECK(ps_ui_nav_depth() == 1);
    back = test_ui_find_label_text(ps_shell_content(), LV_SYMBOL_LEFT "  Back", false);
    PS_CHECK(back != NULL);
    if (back)
        lv_obj_send_event(lv_obj_get_parent(back), LV_EVENT_CLICKED, NULL);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_home);
    PS_CHECK(ps_ui_nav_depth() == 0);

    /* Empty stack keeps direct System subpage Back behavior. */
    ps_system_section_set(PS_SYS_RELIABILITY);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    back = test_ui_find_label_text(ps_shell_content(), LV_SYMBOL_LEFT "  Back", false);
    PS_CHECK(back != NULL);
    if (back)
        lv_obj_send_event(lv_obj_get_parent(back), LV_EVENT_CLICKED, NULL);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_SAFETY);

    /* Overflow drops oldest frames and retains the newest eight. */
    ps_ui_nav_reset();
    for (int32_t i = 0; i < 12; i++)
        ps_ui_nav_push(PS_SCREEN_ID_home, i);
    PS_CHECK(ps_ui_nav_depth() == 8);
    PS_CHECK(ps_ui_nav_back());
    PS_CHECK(ps_ui_screen_subtab(PS_SCREEN_ID_home) == 11);
    ps_ui_nav_reset();

#if PS_TIER_ID >= 3
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 1);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_system, PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *mmu = test_ui_find_label_text(ps_shell_content(), "MMU", false);
    PS_CHECK(mmu != NULL);
    if (mmu)
        lv_obj_send_event(lv_obj_get_parent(mmu), LV_EVENT_CLICKED, NULL);
    test_ui_advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_MMU);
    PS_CHECK(ps_ui_nav_depth() == 1);
    back = test_ui_find_label_text(ps_shell_content(), LV_SYMBOL_LEFT "  Back", false);
    PS_CHECK(back != NULL);
    if (back)
        lv_obj_send_event(lv_obj_get_parent(back), LV_EVENT_CLICKED, NULL);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_spools);
    PS_CHECK(ps_ui_screen_subtab(PS_SCREEN_ID_spools) == 1);
    PS_CHECK(ps_ui_nav_depth() == 0);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 0);
#endif
    ps_ui_set_screen_subtab(PS_SCREEN_ID_home, 0);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
}

#if PS_TIER_ID >= 3
static void check_spools_mmu(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *button;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.caps.flags |= PS_CAP_MMU | PS_CAP_AFC;
    model.toolheads = 2;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-spools-mmu", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Toolheads", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Path", false) != NULL);

    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_mmu_path_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Path status", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-mmu-path", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    button = test_ui_find_label_text(layer, "Close", false);
    PS_CHECK(button != NULL);
    if (button)
        lv_obj_send_event(lv_obj_get_parent(button), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    ps_spool_editor_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Spool editor", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m16-spool-editor", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    button = test_ui_find_label_text(layer, "Cancel", false);
    PS_CHECK(button != NULL);
    if (button)
        lv_obj_send_event(lv_obj_get_parent(button), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}
#endif

#if PS_TIER_ID >= 3
#endif

static void mock_flat_files(ps_ui_model *model, uint8_t count) {
    model->file_count = count;
    for (uint8_t i = 0; i < count; i++) {
        snprintf(model->files[i].name, sizeof(model->files[i].name), "print_%u.gcode",
                 (unsigned)(i + 1));
        snprintf(model->files[i].path, sizeof(model->files[i].path), "print_%u.gcode",
                 (unsigned)(i + 1));
        snprintf(model->files[i].filament_type, sizeof(model->files[i].filament_type), "PLA");
        model->files[i].size = 100000u + (uint64_t)i * 1000u;
        model->files[i].modified = 1700000000 + (int64_t)i * 100;
        model->files[i].minutes = 30u + (uint32_t)i;
        model->files[i].grams = 20.0f + (float)i;
    }
}

static lv_obj_t *find_named_file_card(lv_obj_t *content, const char *name,
                                      uint32_t expected_children) {
    lv_obj_t *label = test_ui_find_label_text(content, name, true);
    lv_obj_t *obj = label;
    if (!label)
        return NULL;
    while (obj) {
        lv_obj_t *parent = lv_obj_get_parent(obj);
        if (parent && lv_obj_get_child_count(parent) == expected_children)
            return obj;
        obj = parent;
    }
    return NULL;
}

static int file_card_rows(lv_obj_t *content, const char *const *names, uint32_t count,
                          int32_t *card_width, int32_t *container_width) {
    int32_t ys[PS_UI_FILES_MAX];
    int rows = 0;
    int32_t first_width = 0;
    lv_area_t area;
    lv_obj_get_coords(content, &area);
    int32_t width = area.x2 - area.x1 + 1;
    for (uint32_t i = 0; i < count && i < PS_UI_FILES_MAX; i++) {
        lv_obj_t *card = find_named_file_card(content, names[i], count);
        PS_CHECK(card != NULL);
        if (!card)
            continue;
        lv_obj_get_coords(card, &area);
        int32_t card_w = area.x2 - area.x1 + 1;
        if (i == 0)
            first_width = card_w;
        else
            PS_CHECK(near_int(card_w, first_width, 3));
        bool seen = false;
        for (int r = 0; r < rows; r++) {
            int32_t diff = ys[r] - area.y1;
            if (diff < 0)
                diff = -diff;
            if (diff <= 2) {
                seen = true;
                break;
            }
        }
        if (!seen && rows < PS_UI_FILES_MAX)
            ys[rows++] = area.y1;
    }
    if (card_width)
        *card_width = first_width;
    if (container_width)
        *container_width = width > 0 ? width : 1;
    return rows;
}

static void check_print_header_row(lv_obj_t *content) {
    lv_obj_t *files = test_ui_find_label_text(content, "Files", false);
    lv_obj_t *sort = test_ui_find_label_text(content, "Sort", true);
    lv_obj_t *search = test_ui_find_label_text(content, "Search", false);
    PS_CHECK(files != NULL);
    PS_CHECK(sort != NULL);
    PS_CHECK(search != NULL);
    if (files && sort && search) {
        lv_area_t a;
        lv_area_t b;
        lv_area_t c;
        lv_obj_get_coords(lv_obj_get_parent(files), &a);
        lv_obj_get_coords(lv_obj_get_parent(sort), &b);
        lv_obj_get_coords(lv_obj_get_parent(search), &c);
        int32_t ay = (a.y1 + a.y2) / 2;
        int32_t by = (b.y1 + b.y2) / 2;
        int32_t cy = (c.y1 + c.y2) / 2;
        int32_t ab = ay > by ? ay - by : by - ay;
        int32_t ac = ay > cy ? ay - cy : cy - ay;
        PS_CHECK(ab <= 6);
        PS_CHECK(ac <= 6);
        const char *sort_text = lv_label_get_text(sort);
        PS_CHECK(sort_text != NULL && strcmp(sort_text, "Sort " LV_SYMBOL_DOWN) == 0);
        lv_obj_t *sort_btn = lv_obj_get_parent(sort);
        lv_area_t lb;
        lv_area_t bb;
        lv_obj_get_coords(sort, &lb);
        lv_obj_get_coords(sort_btn, &bb);
        int32_t lw = lb.x2 - lb.x1 + 1;
        int32_t lh = lb.y2 - lb.y1 + 1;
        int32_t bh = bb.y2 - bb.y1 + 1;
        const lv_font_t *font = lv_obj_get_style_text_font(sort, LV_PART_MAIN);
        lv_point_t ts = {0, 0};
        lv_text_get_size(&ts, sort_text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        PS_CHECK(ts.x > 0 && ts.y > 0);
        PS_CHECK(ts.x <= lw && ts.y <= lh + 2);
        PS_CHECK(lh <= ts.y + 2 && lh < bh);
        PS_CHECK(lb.x1 >= bb.x1 && lb.x2 <= bb.x2 && lb.y1 >= bb.y1 && lb.y2 <= bb.y2);
    }
    PS_CHECK(test_ui_find_label_text(content, "List", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "2x2", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "4x2", false) == NULL);
}

static lv_obj_t *build_print_files_view(const ps_ui_model *model, int32_t w, int32_t h,
                                        const char *tag) {
    lv_obj_t *content;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    lv_refr_now(lv_display_get_default());
    if (tag)
        test_ui_dump_ppm(tag, w, h);
    return content;
}

static void check_print_header_sort_layout(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    mock_flat_files(&model, 9);
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_print_folders_sync(&model);
    lv_obj_t *content = build_print_files_view(&model, w, h, "print-files-scrollbar");
    check_print_header_row(content);
    lv_obj_t *card = find_named_file_card(content, "print 1", model.file_count);
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_t *grid = lv_obj_get_parent(card);
        lv_area_t horizontal;
        lv_area_t vertical;
        lv_obj_get_scrollbar_area(grid, &horizontal, &vertical);
        PS_CHECK(vertical.x1 <= vertical.x2);
        for (uint32_t i = 0; i < lv_obj_get_child_count(grid); i++) {
            lv_area_t tile;
            lv_obj_get_coords(lv_obj_get_child(grid, i), &tile);
            PS_CHECK(tile.x2 < vertical.x1);
        }
    }
}

static void check_m21_print_gating_density(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model off;
    ps_ui_model empty_queue;
    ps_ui_model layout_model;
    lv_obj_t *content;
    int32_t card_w = 0;
    int32_t container_w = 1;
    int rows;
    int pct_auto = 0;
    int pct_2x2 = 0;
    int pct_4x2 = 0;
    ps_print_grid grid;
    ps_print_geometry geo;
    static const char *const names5[] = {"print 1", "print 2", "print 3", "print 4", "print 5"};

    test_ui_fill_live(&model, false, true);
    mock_flat_files(&model, 5);
    model.file_layout = PS_PRINT_LAYOUT_AUTO;
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_print_folders_sync(&model);
    content = build_print_files_view(&model, w, h, NULL);
    check_print_header_row(content);
    PS_CHECK(test_ui_find_label_text(content, "Queue & History", false) != NULL);
    PS_CHECK(test_ui_count_label_text(content, "+ Queue", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Print", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Delete", false) == 0);
    PS_CHECK(test_ui_find_label_text(content, "print_1.gcode", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "print 1", false) != NULL);

    grid = ps_print_current_grid();
    PS_CHECK(!grid.list && grid.cols == 3 && grid.rows == 2);
    rows = file_card_rows(content, names5, 5, &card_w, &container_w);
    PS_CHECK(rows == 2);
    pct_auto = card_w * 100 / container_w;
    PS_CHECK(pct_auto >= 26 && pct_auto <= 38);

    /* Active search shows the query in the pill plus a quick-clear button. */
    ps_print_set_query("box");
    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "box", false) != NULL);
    lv_obj_t *clear_label = test_ui_find_label_text(content, LV_SYMBOL_CLOSE, false);
    PS_CHECK(clear_label != NULL);
    if (clear_label)
        lv_obj_send_event(lv_obj_get_parent(clear_label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(ps_print_query()[0] == '\0');
    PS_CHECK(test_ui_find_label_text(content, "Search", false) != NULL);

    off = model;
    off.caps.flags &= ~PS_CAP_JOB_QUEUE;
    off.modules &= ~(1u << PS_MODULE_JOB_QUEUE);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    content = build_print_files_view(&off, w, h, NULL);
    check_print_header_row(content);
    PS_CHECK(!ps_ui_queue_available(ps_ui_model_get()));
    PS_CHECK(test_ui_find_label_text(content, "History", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "Queue & History", false) == NULL);
    PS_CHECK(test_ui_count_label_text(content, "+ Queue", false) == 0);
    ps_print_show_tab(PS_PRINT_TAB_QUEUE);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "Start Next", false) == NULL);

    empty_queue = model;
    empty_queue.queue_count = 0;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_QUEUE);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &empty_queue);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    lv_obj_t *start = test_ui_find_label_text(content, "Start Next", false);
    PS_CHECK(start != NULL);
    if (start)
        PS_CHECK(lv_obj_has_state(lv_obj_get_parent(start), LV_STATE_DISABLED));

    /* Explicit list layout keeps full-width rows. */
    layout_model = model;
    layout_model.file_layout = PS_PRINT_LAYOUT_LIST;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_print_folders_sync(&layout_model);
    content = build_print_files_view(&layout_model, w, h, "m21-print-list");
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    grid = ps_print_current_grid();
    PS_CHECK(grid.list && grid.cols == 1);
    rows = file_card_rows(content, names5, 5, &card_w, &container_w);
    PS_CHECK(rows == 5);
    PS_CHECK(card_w * 100 / container_w >= 85);

    /* Explicit 2x2 layout. */
    layout_model.file_layout = PS_PRINT_LAYOUT_2X2;
    ps_print_folders_sync(&layout_model);
    content = build_print_files_view(&layout_model, w, h, "m21-print-2x2");
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    grid = ps_print_current_grid();
    PS_CHECK(!grid.list && grid.cols == 2 && grid.rows == 2);
    rows = file_card_rows(content, names5, 5, &card_w, &container_w);
    PS_CHECK(rows == 3);
    pct_2x2 = card_w * 100 / container_w;
    PS_CHECK(pct_2x2 >= 38 && pct_2x2 <= 53);

    /* Explicit 4x2 layout. */
    layout_model.file_layout = PS_PRINT_LAYOUT_4X2;
    ps_print_folders_sync(&layout_model);
    content = build_print_files_view(&layout_model, w, h, "m21-print-4x2");
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    grid = ps_print_current_grid();
    PS_CHECK(!grid.list && grid.cols == 4 && grid.rows == 2);
    rows = file_card_rows(content, names5, 5, &card_w, &container_w);
    PS_CHECK(rows == 2);
    pct_4x2 = card_w * 100 / container_w;
    PS_CHECK(pct_4x2 >= 17 && pct_4x2 <= 29);
    PS_CHECK(pct_4x2 < pct_2x2);

    /* Auto-fit grid picks columns/rows from the display dimensions. */
    grid = ps_print_grid_resolve(800, 480, PS_PRINT_LAYOUT_AUTO);
    PS_CHECK(!grid.list && grid.cols == 3 && grid.rows == 2);
    grid = ps_print_grid_resolve(480, 800, PS_PRINT_LAYOUT_AUTO);
    PS_CHECK(!grid.list && grid.cols == 2 && grid.rows == 3);
    grid = ps_print_grid_resolve(532, 300, PS_PRINT_LAYOUT_AUTO);
    PS_CHECK(!grid.list && grid.cols == 3 && grid.rows == 2);

    grid = ps_print_grid_resolve(532, 300, PS_PRINT_LAYOUT_AUTO);
    geo = ps_print_grid_geometry(&grid, 438, 212, true);
    PS_CHECK(geo.tile_w == (438 - geo.gap * 2) / 3);
    PS_CHECK(geo.tile_h == (212 - geo.gap) / 2);
    PS_CHECK(geo.tile_w * 3 + geo.gap * 2 <= 438);
    PS_CHECK(geo.tile_h * 2 + geo.gap <= 212);
    PS_CHECK(geo.thumb_w * 100 >= geo.tile_w * 92);
    PS_CHECK(geo.thumb_w * 100 <= geo.tile_w * 96);
    PS_CHECK(geo.thumb_h * 100 >= geo.tile_h * 92);
    PS_CHECK(geo.thumb_h * 100 <= geo.tile_h * 96);

    /* Restore default auto layout and clean Print state for following checks. */
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    model.file_layout = PS_PRINT_LAYOUT_AUTO;
    ps_print_folders_sync(&model);
    content = build_print_files_view(&model, w, h, NULL);
    PS_CHECK(ps_print_current_grid().cols == 3);
    (void)content;
    lv_obj_clean(lv_layer_top());
}

static void check_print_layout_control_table(void) {
    ps_ui_model model;
    const char *labels[] = {"File Browser Layout", "Auto", "List", "2x2", "4x2"};
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.file_layout = PS_PRINT_LAYOUT_2X2;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *content = ps_shell_content();
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
        PS_CHECK(test_ui_find_label_text(content, labels[i], false) != NULL);
    lv_obj_t *chip = test_ui_find_label_text(content, "2x2", false);
    if (chip)
        PS_CHECK(lv_obj_has_state(lv_obj_get_parent(chip), LV_STATE_CHECKED));
    test_ui_click_label_button(content, "Auto");
    lv_obj_update_layout(content);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
}

int segment_disabled_state(lv_obj_t *root, const char *text) {
    lv_obj_t *label = test_ui_find_label_text(root, text, false);
    lv_obj_t *chip = label ? lv_obj_get_parent(label) : NULL;
    lv_obj_t *bar = chip ? lv_obj_get_parent(chip) : NULL;
    if (!chip || !bar)
        return -1;
    return lv_obj_has_state(chip, LV_STATE_DISABLED) && lv_obj_has_state(bar, LV_STATE_DISABLED);
}

static lv_obj_t *slider_under_label(lv_obj_t *root, const char *label_prefix) {
    lv_obj_t *label = test_ui_find_label_text(root, label_prefix, true);
    lv_obj_t *sliders[2] = {0};
    int count = 0;
    if (label)
        collect_sliders(lv_obj_get_parent(label), sliders, &count, 2);
    return count == 1 ? sliders[0] : NULL;
}

static void check_display_policy_locks(void) {
    const char *text = "[policy]\nallow_theme_edit = false\n"
                       "allow_terminal = false\n"
                       "lock_settings = display_rotate, backlight\n";
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    PS_CHECK(ps_policy_parse(text, strlen(text)) == PS_OK);
    PS_CHECK(!ps_ui_screen_eligible(PS_SCREEN_ID_console));
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *content = ps_shell_content();

    PS_CHECK(segment_disabled_state(content, "Dark") == 1);
    PS_CHECK(segment_disabled_state(content, "Essential") == 1);
    PS_CHECK(segment_disabled_state(content, "Geometric") == 1);
    PS_CHECK(segment_disabled_state(content, "90°") == 1);
    lv_obj_t *backlight = slider_under_label(content, "Backlight (");
    PS_CHECK(backlight && lv_obj_has_state(backlight, LV_STATE_DISABLED));
    lv_obj_t *seed = find_rainbow_button(content);
    PS_CHECK(seed && lv_obj_has_state(seed, LV_STATE_DISABLED));
    PS_CHECK(segment_disabled_state(content, "2x2") == 0);
    PS_CHECK(segment_disabled_state(content, "Black screen") == 0);
    lv_obj_t *cal = test_ui_find_label_text(content, "Calibrate touch", false);
    PS_CHECK(cal && !lv_obj_has_state(lv_obj_get_parent(cal), LV_STATE_DISABLED));
    PS_CHECK(test_ui_find_label_text(content, "Locked controls are managed by OEM policy.",
                                     false) != NULL);

    ps_policy_reset();
    PS_CHECK(ps_ui_screen_eligible(PS_SCREEN_ID_console));
    PS_CHECK(!ps_ui_screen_eligible(PS_SCREEN_ID_COUNT));
#if PS_TIER_ID >= 3
    model.caps.flags &= ~(PS_CAP_MMU | PS_CAP_SPOOLMAN);
    ps_ui_set_model(&model);
    PS_CHECK(ps_ui_screen_eligible(PS_SCREEN_ID_spools));
#else
    PS_CHECK(ps_ui_screen_eligible(PS_SCREEN_ID_print));
#endif
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(segment_disabled_state(content, "Dark") == 0);
    PS_CHECK(segment_disabled_state(content, "90°") == 0);
    backlight = slider_under_label(content, "Backlight (");
    PS_CHECK(backlight && !lv_obj_has_state(backlight, LV_STATE_DISABLED));
    PS_CHECK(test_ui_find_label_text(content, "Locked controls are managed by OEM policy.",
                                     false) == NULL);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
}

static void check_print_titles_and_badges(int32_t w, int32_t h) {
    static const char *const raws[] = {"base+miffy+box_PLA_0.16mm_2h35m.gcode", "model.3mf",
                                       "notes.txt", "blob.bin"};
    static const char *const titles[] = {"base miffy box", "model", "notes", "blob"};
    static const char *const text_exts[] = {".txt", ".cfg",  ".log",  ".md",
                                            ".ini", ".json", ".yaml", ".yml"};
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *layer;
    lv_obj_t *card;
    lv_obj_t *badge;
    char out[96];
    char ext_name[32];
    file_intent_capture cap;
    m3e_role_t bg = M3E_ROLE_COUNT;
    m3e_role_t fg = M3E_ROLE_COUNT;

    ps_print_smart_title("base+miffy+box_PLA_0.16mm_2h35m.gcode", out, sizeof(out));
    PS_CHECK(strcmp(out, "base miffy box") == 0);
    ps_print_smart_title("Benchy_PETG_0.2MM_18m41s.GCODE", out, sizeof(out));
    PS_CHECK(strcmp(out, "Benchy") == 0);
    ps_print_smart_title("file.name_v2+final.gco", out, sizeof(out));
    PS_CHECK(strcmp(out, "file.name v2 final") == 0);
    ps_print_smart_title("My_Model.3mf", out, sizeof(out));
    PS_CHECK(strcmp(out, "My Model") == 0);
    ps_print_smart_title("PLA_0.2mm_35m.gcode", out, sizeof(out));
    PS_CHECK(strcmp(out, "PLA_0.2mm_35m.gcode") == 0);
    ps_print_smart_title("", out, sizeof(out));
    PS_CHECK(out[0] == '\0');
    ps_print_smart_title(NULL, out, sizeof(out));
    PS_CHECK(out[0] == '\0');

    PS_CHECK(ps_print_file_type_of("x.gcode") == PS_PRINT_FILE_GCODE);
    PS_CHECK(ps_print_file_type_of("x.GCO") == PS_PRINT_FILE_GCODE);
    PS_CHECK(ps_print_file_type_of("x.g") == PS_PRINT_FILE_GCODE);
    PS_CHECK(ps_print_file_type_of("x.3mf") == PS_PRINT_FILE_3MF);
    PS_CHECK(ps_print_file_type_of("x.3MF") == PS_PRINT_FILE_3MF);
    for (size_t i = 0; i < sizeof(text_exts) / sizeof(text_exts[0]); i++) {
        snprintf(ext_name, sizeof(ext_name), "note%s", text_exts[i]);
        PS_CHECK(ps_print_file_type_of(ext_name) == PS_PRINT_FILE_TEXT);
    }
    PS_CHECK(ps_print_file_type_of("blob.bin") == PS_PRINT_FILE_UNKNOWN);
    PS_CHECK(ps_print_file_type_of("noext") == PS_PRINT_FILE_UNKNOWN);
    PS_CHECK(ps_print_file_type_of(NULL) == PS_PRINT_FILE_UNKNOWN);
    PS_CHECK(strcmp(ps_print_file_type_label(PS_PRINT_FILE_GCODE), "GCODE") == 0);
    PS_CHECK(strcmp(ps_print_file_type_label(PS_PRINT_FILE_3MF), "3MF") == 0);
    PS_CHECK(strcmp(ps_print_file_type_label(PS_PRINT_FILE_TEXT), "TXT") == 0);
    PS_CHECK(strcmp(ps_print_file_type_label(PS_PRINT_FILE_UNKNOWN), "N/A") == 0);

    ps_print_badge_roles(PS_PRINT_FILE_GCODE, &bg, &fg);
    PS_CHECK(bg == M3E_ROLE_PRIMARY_CONTAINER && fg == M3E_ROLE_ON_PRIMARY_CONTAINER);
    ps_print_badge_roles(PS_PRINT_FILE_3MF, &bg, &fg);
    PS_CHECK(bg == M3E_ROLE_SECONDARY_CONTAINER && fg == M3E_ROLE_ON_SECONDARY_CONTAINER);
    ps_print_badge_roles(PS_PRINT_FILE_TEXT, &bg, &fg);
    PS_CHECK(bg == M3E_ROLE_SURFACE_HIGH && fg == M3E_ROLE_ON_SURFACE);
    ps_print_badge_roles(PS_PRINT_FILE_UNKNOWN, &bg, &fg);
    PS_CHECK(bg == M3E_ROLE_ERROR_CONTAINER && fg == M3E_ROLE_ON_ERROR_CONTAINER);

    test_ui_fill_live(&model, false, true);
    model.control_enabled = true;
    model.link_state = PS_LINK_LIVE;
    model.active_screen = PS_SCREEN_ID_print;
    model.file_layout = PS_PRINT_LAYOUT_AUTO;
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    model.file_count = 4;
    for (uint8_t i = 0; i < model.file_count; i++) {
        memset(&model.files[i], 0, sizeof(model.files[i]));
        snprintf(model.files[i].name, sizeof(model.files[i].name), "%s", raws[i]);
        snprintf(model.files[i].path, sizeof(model.files[i].path), "%s", raws[i]);
        snprintf(model.files[i].filament_type, sizeof(model.files[i].filament_type), "PLA");
        model.files[i].minutes = 30u;
        model.files[i].grams = 20.0f;
        model.files[i].size = 100000u;
    }
    ps_print_folders_sync(&model);
    ps_ui_intent_set_control(true);
    memset(&cap, 0, sizeof(cap));
    ps_ui_intent_set_sink(sink_capture_file_intent, &cap);
    content = build_print_files_view(&model, w, h, "smart-badges");
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    for (size_t i = 0; i < sizeof(titles) / sizeof(titles[0]); i++) {
        PS_CHECK(test_ui_find_label_text(content, titles[i], false) != NULL);
    }
    PS_CHECK(test_ui_find_label_text(content, "base+miffy+box_PLA_0.16mm_2h35m.gcode", false) ==
             NULL);
    PS_CHECK(test_ui_count_label_text(content, "GCODE", false) >= 1);
    PS_CHECK(test_ui_find_label_text(content, "3MF", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "TXT", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "N/A", false) != NULL);

    badge = test_ui_find_label_text(content, "GCODE", false);
    PS_CHECK(badge != NULL);
    if (badge) {
        PS_CHECK(!lv_obj_is_clickable(badge));
        PS_CHECK(lv_obj_is_event_bubble(badge));
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             m3e_color(M3E_ROLE_PRIMARY_CONTAINER)));
    }
    badge = test_ui_find_label_text(content, "3MF", false);
    if (badge)
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             m3e_color(M3E_ROLE_SECONDARY_CONTAINER)));
    badge = test_ui_find_label_text(content, "TXT", false);
    if (badge)
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             m3e_color(M3E_ROLE_SURFACE_HIGH)));
    badge = test_ui_find_label_text(content, "N/A", false);
    if (badge)
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             m3e_color(M3E_ROLE_ERROR_CONTAINER)));

    card = tile_card_for_label(content, "base miffy box");
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
        layer = ps_ui_layer();
        PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, "base+miffy+box_PLA_0.16mm_2h35m.gcode", false) !=
                 NULL);
        test_ui_click_label_button(layer, "Cancel");
        lv_obj_update_layout(layer);
        PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    }

    card = tile_card_for_label(content, "blob");
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
        layer = ps_ui_layer();
        PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, "blob.bin", false) != NULL);
        PS_CHECK(test_ui_find_label_text(layer, "Unsupported file type", false) != NULL);
        lv_obj_t *print_label = test_ui_find_label_text(layer, "Print", false);
        PS_CHECK(print_label != NULL &&
                 lv_obj_has_state(lv_obj_get_parent(print_label), LV_STATE_DISABLED));
        lv_obj_t *queue_label = test_ui_find_label_text(layer, "+ Queue", false);
        PS_CHECK(queue_label != NULL &&
                 lv_obj_has_state(lv_obj_get_parent(queue_label), LV_STATE_DISABLED));
        lv_obj_t *delete_label = test_ui_find_label_text(layer, "Delete", false);
        PS_CHECK(delete_label != NULL &&
                 !lv_obj_has_state(lv_obj_get_parent(delete_label), LV_STATE_DISABLED));
        lv_obj_t *mesh_label = test_ui_find_label_text(layer, "Bed Mesh", false);
        if (mesh_label)
            PS_CHECK(lv_obj_has_state(lv_obj_get_parent(mesh_label), LV_STATE_DISABLED));
        if (print_label)
            lv_obj_send_event(lv_obj_get_parent(print_label), LV_EVENT_CLICKED, NULL);
        if (queue_label)
            lv_obj_send_event(lv_obj_get_parent(queue_label), LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(layer);
        PS_CHECK(cap.calls == 0);
        test_ui_click_label_button(layer, "Cancel");
        lv_obj_update_layout(layer);
        PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    }
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    lv_obj_clean(lv_layer_top());
}

static void check_m21_file_action_popups(int32_t w, int32_t h) {
    static const char *const meta_expected =
        "30m \xE2\x80\xA2 20 g \xE2\x80\xA2 PLA \xE2\x80\xA2 97 KB";
    ps_ui_model model;
    ps_ui_model queue_off;
    ps_ui_model usb_model;
    ps_ui_model non_gcode;
    file_intent_capture cap;
    lv_obj_t *content;
    lv_obj_t *layer;

    memset(&cap, 0, sizeof(cap));
    test_ui_fill_live(&model, false, true);
    mock_flat_files(&model, 5);
    model.control_enabled = true;
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_print_folders_sync(&model);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_file_intent, &cap);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "print_1.gcode", false) == NULL);
    PS_CHECK(test_ui_find_label_text(content, "print 1", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "GCODE", false) != NULL);
    PS_CHECK(test_ui_count_label_text(content, "Print", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "+ Queue", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Delete", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Del", false) == 0);

    lv_obj_t *first_card = tile_card_for_label(content, "print 1");
    PS_CHECK(first_card != NULL);
    if (first_card) {
        lv_obj_t *tiles = lv_obj_get_parent(first_card);
        PS_CHECK(count_buttons(first_card) == 0);
        PS_CHECK(tiles != NULL && count_buttons(tiles) == 0);
    }

    /* File popup metadata, gating and Print confirmation flow. */
    lv_obj_t *card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
    }
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, meta_expected, false) != NULL);
    lv_obj_t *print_label = test_ui_find_label_text(layer, "Print", false);
    PS_CHECK(print_label != NULL);
    if (print_label)
        PS_CHECK(!lv_obj_has_state(lv_obj_get_parent(print_label), LV_STATE_DISABLED));
    lv_obj_t *delete_label = test_ui_find_label_text(layer, "Delete", false);
    PS_CHECK(delete_label != NULL);
    if (delete_label)
        PS_CHECK(!lv_obj_has_state(lv_obj_get_parent(delete_label), LV_STATE_DISABLED));
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-file-popup", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Print");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    PS_CHECK(cap.calls == 0);
    test_ui_click_label_button(layer, "Confirm");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
    PS_CHECK(strcmp(cap.text, "print_1.gcode") == 0);
    PS_CHECK(cap.bed_mesh && cap.level && !cap.purge);
    PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) == NULL);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* Queue action submits and closes. */
    card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card)
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "+ Queue", false) != NULL);
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "+ Queue");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_QUEUE_ADD);
    PS_CHECK(strcmp(cap.text, "print_1.gcode") == 0);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* Delete closes the action popup before opening the confirmation. */
    card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card)
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Delete");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Delete file?", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Delete print_1.gcode? This cannot be undone.",
                                     false) != NULL);
    PS_CHECK(cap.calls == 0);
    test_ui_click_label_button(layer, "Delete");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_FILE_DELETE && cap.confirmed);
    PS_CHECK(strcmp(cap.text, "gcodes/print_1.gcode") == 0);
    lv_obj_clean(ps_ui_layer());

    /* Queue-unavailable model hides + Queue in the popup. */
    queue_off = model;
    queue_off.caps.flags &= ~PS_CAP_JOB_QUEUE;
    queue_off.modules &= ~(1u << PS_MODULE_JOB_QUEUE);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &queue_off);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card)
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "+ Queue", false) == NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Print", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Delete", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Cancel", false) != NULL);
    test_ui_click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "File Actions", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* USB rows have no inline actions and open the tailored popup. */
    test_ui_fill_live(&usb_model, false, true);
    usb_model.control_enabled = true;
    usb_model.active_screen = PS_SCREEN_ID_print;
    mock_usb_files(&usb_model);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &usb_model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_USB);
    PS_CHECK(test_ui_find_label_text(content, "USB_Benchy.gcode", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "USB_Cube.gcode", false) != NULL);
    PS_CHECK(test_ui_count_label_text(content, "Print", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "+ Queue", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Delete", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "Copy to Internal", false) == 0);
    lv_obj_t *usb_card = tile_card_for_label(content, "USB_Benchy.gcode");
    PS_CHECK(usb_card != NULL);
    if (usb_card) {
        PS_CHECK(count_buttons(usb_card) == 0);
        lv_obj_send_event(usb_card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
    }
    layer = ps_ui_layer();
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "USB_Benchy.gcode", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer,
                                     "22m \xE2\x80\xA2 42 g \xE2\x80\xA2 PLA \xE2\x80\xA2 468 KB",
                                     false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Print", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Copy to Internal", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Cancel", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "Eject USB", false) == NULL);
    PS_CHECK(find_square_obj(layer, ps_modal_file_preview_size()) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-usb-popup", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);

    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Print");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "Start print?", false) != NULL);
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) == NULL);
    test_ui_click_label_button(layer, "Confirm");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
    PS_CHECK(strcmp(cap.text, "usb/USB_Benchy.gcode") == 0);
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    usb_card = tile_card_for_label(content, "USB_Benchy.gcode");
    PS_CHECK(usb_card != NULL);
    if (usb_card)
        lv_obj_send_event(usb_card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    memset(&cap, 0, sizeof(cap));
    test_ui_click_label_button(layer, "Copy to Internal");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_FILE_COPY);
    PS_CHECK(strcmp(cap.text, "usb/USB_Benchy.gcode") == 0);
    PS_CHECK(strcmp(cap.dest, "gcodes/USB_Benchy.gcode") == 0);
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* Non-gcode USB file disables both Print and Copy. */
    non_gcode = usb_model;
    snprintf(non_gcode.usb_files[0].name, sizeof(non_gcode.usb_files[0].name), "%s", "notes.txt");
    snprintf(non_gcode.usb_files[0].path, sizeof(non_gcode.usb_files[0].path), "%s",
             "usb/notes.txt");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &non_gcode);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    usb_card = tile_card_for_label(content, "notes.txt");
    PS_CHECK(usb_card != NULL);
    if (usb_card)
        lv_obj_send_event(usb_card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    print_label = test_ui_find_label_text(layer, "Print", false);
    PS_CHECK(print_label && lv_obj_has_state(lv_obj_get_parent(print_label), LV_STATE_DISABLED));
    lv_obj_t *copy_label = test_ui_find_label_text(layer, "Copy to Internal", false);
    PS_CHECK(copy_label && lv_obj_has_state(lv_obj_get_parent(copy_label), LV_STATE_DISABLED));
    test_ui_click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(test_ui_find_label_text(layer, "USB File", false) == NULL);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    lv_obj_clean(lv_layer_top());
}

#if PS_THUMB_SLOTS > 0
/* Valid 4x4 solid RGB PNG: seeds the shared thumbnail cache without filesystem I/O. */
static const uint8_t THUMB_PNG[] = {
    0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A, 0x00, 0x00, 0x00, 0x0D, 0x49, 0x48, 0x44,
    0x52, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x04, 0x08, 0x02, 0x00, 0x00, 0x00, 0x26,
    0x93, 0x09, 0x29, 0x00, 0x00, 0x00, 0x10, 0x49, 0x44, 0x41, 0x54, 0x78, 0xDA, 0x63, 0x38,
    0xA1, 0xA1, 0x01, 0x47, 0x0C, 0xC4, 0x71, 0x00, 0xD1, 0x43, 0x11, 0x81, 0xA0, 0xD3, 0x6E,
    0x64, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4E, 0x44, 0xAE, 0x42, 0x60, 0x82,
};

static int count_image_objects(lv_obj_t *obj) {
    int count = 0;
    if (!obj)
        return 0;
    if (lv_obj_check_type(obj, &lv_image_class))
        count++;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        count += count_image_objects(lv_obj_get_child(obj, (int32_t)i));
    return count;
}

static void check_thumb_tiles_lvgl_heap(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_thumb_cache *cache = ps_ui_thumb_cache();
    lv_obj_t *content;
    lv_mem_monitor_t before;
    lv_mem_monitor_t after;
    uint32_t used_before;
    uint32_t used_after;
    char key[48];
    char name[32];
    test_ui_fill_live(&model, false, true);
    mock_flat_files(&model, 12);
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    for (uint8_t i = 0; i < model.file_count; i++) {
        snprintf(key, sizeof(key), ".thumbs/print_%u.png", (unsigned)(i + 1));
        snprintf(model.files[i].thumbnail, sizeof(model.files[i].thumbnail), "%s", key);
        PS_CHECK(ps_thumb_cache_put_png(cache, key, THUMB_PNG, sizeof(THUMB_PNG)) == PS_OK);
    }
    ps_print_folders_sync(&model);
    lv_obj_clean(lv_layer_top());
    lv_mem_monitor(&before);
    used_before = (uint32_t)(before.total_size - before.free_size);
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("thumb-tiles-12", w, h);
    content = ps_shell_content();
    for (uint8_t i = 0; i < model.file_count; i++) {
        snprintf(name, sizeof(name), "print %u", (unsigned)(i + 1));
        PS_CHECK(test_ui_find_label_text(content, name, false) != NULL);
    }
    PS_CHECK(count_image_objects(content) == model.file_count);
    lv_mem_monitor(&after);
    used_after = (uint32_t)(after.total_size - after.free_size);
    fprintf(stderr, "MEM thumbs used=%u before=%u total=%u max=%u frag=%u\n", (unsigned)used_after,
            (unsigned)used_before, (unsigned)after.total_size, (unsigned)after.max_used,
            (unsigned)after.frag_pct);
    /* Per-widget pixel copies must live off LVGL's 256 KiB builtin pool. */
    PS_CHECK(used_after <= 220u * 1024u);
    PS_CHECK(used_after < used_before + 96u * 1024u);
    lv_obj_clean(lv_layer_top());
    ps_thumb_cache_clear(cache);
}

#endif

static void check_printer_history_reset(void) {
    ps_ui_model model = *ps_ui_model_get();
    ps_temp_sample_t samples[2];
    model.snap.hotend.current_c = 210;
    ps_ui_set_model(&model);
    PS_CHECK(ps_ui_temp_history(samples, 2) > 0);
    ps_ui_temp_history_reset();
    PS_CHECK(ps_ui_temp_history(samples, 2) == 0);
    model.snap.hotend.current_c = 35;
    ps_ui_set_model(&model);
    PS_CHECK(ps_ui_temp_history(samples, 2) == 1);
    PS_CHECK(samples[0].hotend_c == 35);
}

static unsigned timer_count(void) {
    unsigned count = 0;
    for (lv_timer_t *timer = lv_timer_get_next(NULL); timer; timer = lv_timer_get_next(timer))
        count++;
    return count;
}

static void check_delete_registration_failure(void) {
    ps_ui_model model;
    lv_obj_clean(ps_ui_layer());
    test_ui_fill_live(&model, false, true);
    ps_ui_ctx ctx = {.model = &model};
    const delete_failure_site sites[] = {
        FAIL_DELETE_TEMP,
        FAIL_DELETE_GRAPH,
#if PS_THUMB_SLOTS > 0
        FAIL_DELETE_THUMB,
#endif
    };
#if PS_THUMB_SLOTS > 0
    const char *thumb_key = "fault-test.png";
    ps_thumb_cache *cache = ps_ui_thumb_cache();
    ps_thumb_cache_clear(cache);
    PS_CHECK(ps_thumb_cache_put_png(cache, thumb_key, THUMB_PNG, sizeof(THUMB_PNG)) == PS_OK);
#endif
    test_ui_advance_ms(1100);
    for (size_t i = 0; i < sizeof(sites) / sizeof(sites[0]); i++) {
        lv_mem_monitor_t before = {0};
        lv_mem_monitor(&before);
        size_t settled_free = 0;
        for (int attempt = 0; attempt < 3; attempt++) {
            unsigned timers_before = timer_count();
            unsigned failures_before = s_delete_failures;
            lv_obj_t *parent = lv_obj_create(lv_screen_active());
            lv_obj_set_size(parent, 320, 240);
            s_fault_parent = parent;
            s_fail_delete = sites[i];

            if (sites[i] == FAIL_DELETE_TEMP) {
                ps_modal_temp(parent, &ctx, "Toolhead", PS_HEATER_TOOLHEAD, 100);
                PS_CHECK(ps_temp_open_dialog == NULL);
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
            } else if (sites[i] == FAIL_DELETE_GRAPH) {
                lv_obj_t *card = ps_home_graph_card(parent, &ctx);
                PS_CHECK(card != NULL && lv_obj_get_user_data(card) == NULL);
#if PS_THUMB_SLOTS > 0
            } else {
                lv_obj_t *fallback = ps_ui_thumb_box(parent, thumb_key, 64, 64);
                PS_CHECK(fallback != NULL && count_image_objects(parent) == 0);
                for (size_t j = 0; j < PS_THUMB_SLOTS; j++)
                    PS_CHECK(cache->slots[j].pins == 0);
#endif
            }

            PS_CHECK(s_delete_failures == failures_before + 1);
            s_fail_delete = FAIL_DELETE_NONE;
            s_fault_parent = NULL;
            PS_CHECK(timer_count() == timers_before);
            lv_obj_delete(parent);
            ps_home_graph_set_paused(true);
            ps_home_graph_set_paused(false);
            test_ui_advance_ms(1100);
            PS_CHECK(timer_count() == timers_before);
            lv_mem_monitor_t after;
            lv_mem_monitor(&after);
            PS_CHECK(after.used_cnt == before.used_cnt);
            /* Block sizes can shift on first use even with no extra live blocks. */
            if (attempt == 0)
                settled_free = after.free_size;
            PS_CHECK(after.free_size == settled_free);
        }
    }
#if PS_THUMB_SLOTS > 0
    ps_thumb_cache_clear(cache);
#endif
}

static void read_nav_tap(lv_indev_t *indev, lv_indev_data_t *data) {
    *data = *(const lv_indev_data_t *)lv_indev_get_user_data(indev);
}

/* Exercise the 90 ms QA press through LVGL with the display already awake.
 * The Spools tab shifts the Print target between build tiers. */
static void check_print_tap(void) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.dev_mode = true;
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_refr_now(NULL);
    lv_obj_t *label = test_ui_find_label_text(lv_screen_active(), "Print", false);
    PS_CHECK(label != NULL);
    if (!label)
        return;
    lv_area_t target;
    lv_obj_get_coords(lv_obj_get_parent(label), &target);
    lv_indev_data_t tap = {.state = LV_INDEV_STATE_PRESSED};
    tap.point.x = (target.x1 + target.x2) / 2;
    tap.point.y = (target.y1 + target.y2) / 2;
    lv_indev_t *pointer = lv_indev_create();
    lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
    lv_indev_set_mode(pointer, LV_INDEV_MODE_EVENT);
    lv_indev_set_user_data(pointer, &tap);
    lv_indev_set_read_cb(pointer, read_nav_tap);
    lv_indev_read(pointer);
    test_ui_advance_ms(90);
    tap.state = LV_INDEV_STATE_RELEASED;
    lv_indev_read(pointer);
    lv_indev_delete(pointer);
    test_ui_advance_ms(20);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_print);
}

static void check_unclipped(lv_obj_t *obj, lv_obj_t *through) {
    lv_area_t bounds;
    lv_obj_get_coords(obj, &bounds);
    for (lv_obj_t *p = lv_obj_get_parent(obj); p; p = lv_obj_get_parent(p)) {
        lv_area_t outer;
        lv_obj_get_coords(p, &outer);
        PS_CHECK(bounds.x1 >= outer.x1 && bounds.x2 <= outer.x2);
        PS_CHECK(bounds.y1 >= outer.y1 && bounds.y2 <= outer.y2);
        if (p == through)
            break;
    }
}

static void check_history_and_motion(int32_t w, int32_t h) {
    static const char *const statuses[] = {"cancelled", "completed", "failed", "error",
                                           "interrupted"};
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_print;
    model.history_count = sizeof(statuses) / sizeof(statuses[0]);
    for (uint8_t i = 0; i < model.history_count; ++i) {
        ps_ui_history_item *item = &model.history[i];
        snprintf(item->status, sizeof(item->status), "%s", statuses[i]);
        snprintf(item->name, sizeof(item->name), "long-print-name-0.12mm-%u.gcode", (unsigned)i);
    }
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    ps_print_show_tab(PS_PRINT_TAB_QUEUE);
    lv_refr_now(NULL);
    test_ui_dump_ppm("queue-history", w, h);
    lv_obj_t *position = test_ui_find_label_text(ps_shell_content(), "1", false);
    PS_CHECK(position != NULL);
    if (position)
        check_unclipped(position, NULL);
    for (uint8_t i = 0; i < model.history_count; ++i) {
        lv_obj_t *chip = test_ui_find_label_text(ps_shell_content(), statuses[i], false);
        PS_CHECK(chip != NULL);
        if (!chip)
            continue;
        lv_obj_t *card = lv_obj_get_parent(lv_obj_get_parent(chip));
        check_unclipped(chip, card);
        PS_CHECK(lv_obj_get_height(card) <= lv_obj_get_height(lv_obj_get_parent(card)));
        lv_obj_scroll_to_view(card, LV_ANIM_OFF);
        lv_obj_update_layout(chip);
        check_unclipped(card, NULL);
    }
    ps_print_show_tab(PS_PRINT_TAB_FILES);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    ps_modal_motion(ps_ui_layer(), ps_ui_ctx_get());
    lv_refr_now(NULL);
    test_ui_dump_ppm("move-home", w, h);
    static const char *const controls[] = {"1 mm", "Home X", "Extrude 10", "Retract 10",
                                           "Motors off"};
    for (size_t i = 0; i < sizeof(controls) / sizeof(controls[0]); ++i) {
        lv_obj_t *label = test_ui_find_label_text(ps_ui_layer(), controls[i], false);
        PS_CHECK(label != NULL);
        if (label)
            check_unclipped(lv_obj_get_parent(label), NULL);
    }
    lv_obj_clean(ps_ui_layer());
}

static void check_shared_styles_reinit(void) {
    for (unsigned cycle = 0; cycle < 2; cycle++) {
        lv_init();
        lv_display_t *display = lv_display_create(64, 64);
        PS_CHECK(display != NULL);
        if (display) {
            lv_obj_t *box = lv_obj_create(lv_display_get_screen_active(display));
            lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
            lv_obj_set_style_pad_all(box, 12, 0);
            ps_ui_transparent(box);
            PS_CHECK(lv_obj_get_style_bg_opa(box, LV_PART_MAIN) == LV_OPA_TRANSP);
            PS_CHECK(lv_obj_get_style_pad_left(box, LV_PART_MAIN) == 0);

            lv_obj_t *label = lv_label_create(box);
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
            ps_ui_single_line(label);
            PS_CHECK(lv_obj_get_style_text_align(label, LV_PART_MAIN) == LV_TEXT_ALIGN_LEFT);
            ps_ui_fit(label);
            PS_CHECK(lv_label_get_long_mode(label) == LV_LABEL_LONG_DOT);
            lv_display_delete(display);
        }
        lv_deinit();
    }
}

int main(void) {
    static const size_case sizes[] = {
        {800, 480}, {532, 300}, {480, 320}, {480, 800}, {720, 720}, {1024, 600},
    };
    check_shared_styles_reinit();
    lv_init();
    s_render_dir = getenv("PS_UI_RENDER_DIR");
    ps_ui_init();
    if (getenv("PS_ONLY_MESH")) {
        display_create(800, 480);
        check_m17_mesh(800, 480);
        return ps_test_report("ui");
    }
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        PS_CHECK(display_create(sizes[i].w, sizes[i].h));
        check_history_and_motion(sizes[i].w, sizes[i].h);
        render_view(0, false, false, M3E_MODE_DARK, "home");
        render_view(0, false, true, M3E_MODE_DARK, "temp-modal");
        render_view(0, false, false, M3E_MODE_LIGHT, "home-light");
        render_view(PS_SCREEN_ID_print, false, false, M3E_MODE_DARK, "print-files");
        render_view(PS_SCREEN_ID_print, true, false, M3E_MODE_DARK, "print-active");
        render_view(PS_SCREEN_ID_console, false, false, M3E_MODE_DARK, "console");
        render_view(PS_SCREEN_ID_system, false, false, M3E_MODE_DARK, "system");
#if PS_TIER_ID >= 3
        render_wave2_views(sizes[i].w, sizes[i].h);
        render_view(PS_SCREEN_ID_spools, false, false, M3E_MODE_DARK, "spools");
#endif
        if ((sizes[i].w == 800 && sizes[i].h == 480) || (sizes[i].w == 532 && sizes[i].h == 300)) {
            lv_mem_monitor_t mon;
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM start %u/%u max=%u frag=%u\n",
                    (unsigned)(mon.total_size - mon.free_size), (unsigned)mon.total_size,
                    (unsigned)mon.max_used, (unsigned)mon.frag_pct);
            check_m22_home_typography(sizes[i].w, sizes[i].h);
            check_wizard_render(sizes[i].w, sizes[i].h);
            check_print_header_sort_layout(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM wizard %u\n", (unsigned)(mon.total_size - mon.free_size));
            render_dev_view(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM dev %u\n", (unsigned)(mon.total_size - mon.free_size));
            check_lock_overlay(sizes[i].w, sizes[i].h);
            check_aod_overlay(sizes[i].w, sizes[i].h);
            check_fault_overlay(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM overlays %u\n", (unsigned)(mon.total_size - mon.free_size));
            check_home_overview_modes(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM overview %u\n", (unsigned)(mon.total_size - mon.free_size));
            check_m17_mesh(sizes[i].w, sizes[i].h);
            lv_mem_monitor(&mon);
            fprintf(stderr, "MEM mesh %u\n", (unsigned)(mon.total_size - mon.free_size));
            check_m17_keyboard(sizes[i].w, sizes[i].h);
            if (sizes[i].w == 800 && sizes[i].h == 480) {
#if PS_THUMB_SLOTS > 0
                check_thumb_tiles_lvgl_heap(sizes[i].w, sizes[i].h);
#endif
            }
        }
        if (sizes[i].w == 532 && sizes[i].h == 300) {
            check_print_tap();
            check_theme_toggle_light();
            check_color_modal();
            check_rainbow_visible();
            check_scroll_preservation();
            check_nav_return_stack();
            check_print_folders(sizes[i].w, sizes[i].h);
#if PS_THUMB_SLOTS > 0
            check_thumb_tiles_lvgl_heap(sizes[i].w, sizes[i].h);
#endif
            check_stats_modal(sizes[i].w, sizes[i].h);
            check_exclude_modal(sizes[i].w, sizes[i].h);
            check_alerts_modal(sizes[i].w, sizes[i].h);
            check_m17_tune(sizes[i].w, sizes[i].h);
            check_m17_autocomplete(sizes[i].w, sizes[i].h);
            check_m17_console_tabs();
            check_tab_memory_and_retap();
            check_m21_macros_tab(sizes[i].w, sizes[i].h);
            check_m21_calibrate_cfg(sizes[i].w, sizes[i].h);
            check_m21_guide_tour(sizes[i].w, sizes[i].h);
            check_m21_wizard_finish_tour();
            check_m21_wizard_job_notice(sizes[i].w, sizes[i].h);
            check_m21_print_gating_density(sizes[i].w, sizes[i].h);
            check_print_layout_control_table();
            check_display_policy_locks();
            check_print_titles_and_badges(sizes[i].w, sizes[i].h);
            check_m21_file_action_popups(sizes[i].w, sizes[i].h);
#if PS_TIER_ID >= 3
            check_m21_spools_pick(sizes[i].w, sizes[i].h);
            check_m21_spools_remaining(sizes[i].w, sizes[i].h);
            check_m21_system_updates(sizes[i].w, sizes[i].h);
#endif
            check_m18_calibration(sizes[i].w, sizes[i].h);
            check_m19_camera(sizes[i].w, sizes[i].h);
            check_m19_dryer(sizes[i].w, sizes[i].h);
            check_m19_usb(sizes[i].w, sizes[i].h);
            check_m19_chamber(sizes[i].w, sizes[i].h);
#if PS_TIER_ID >= 3
            check_spools_mmu(sizes[i].w, sizes[i].h);
#endif
        }
    }
    check_command_feedback_toast();
    check_temp_apply_toast();
    check_temp_stepper();
    check_printer_history_reset();
    check_delete_registration_failure();
    check_setting_observer();
    check_extended_settings();
    check_font_switch();
    check_dev_settings();
    check_cfg_preview();
    check_cfg_io();
    check_network_keyboard_rebuild();
    check_cfg_reset();
    check_status_banner();
    check_overlay_cleanup();
    check_m17_autocomplete_direct();
    PS_CHECK(display_create(800, 480));
    m3e_tokens_set_scale_pct(100);
    ps_policy_reset();
    check_estop_offline_modal();
    check_concurrent_intent_confirms();
    check_wizard_estop_caption();
    check_home_alerts_tile_800x480();
    check_screen_size_controls_800x480();
    check_wizard_screen_size_800x480();
    ps_policy_reset();
    ps_ui_set_setting_observer(NULL, NULL);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    m3e_tokens_set_scale_pct(100);
    free(s_fb);
    return ps_test_report("ui");
}
