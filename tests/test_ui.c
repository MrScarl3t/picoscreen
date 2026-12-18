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

static void fill_live(ps_ui_model *model, bool printing, bool full_caps) {
    ps_mock_fill(model, printing, full_caps);
    model->link_state = PS_LINK_LIVE;
}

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

static lv_obj_t *find_label_text(lv_obj_t *obj, const char *text, bool prefix) {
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
        lv_obj_t *found = find_label_text(lv_obj_get_child(obj, (int32_t)i), text, prefix);
        if (found)
            return found;
    }
    return NULL;
}

static int count_label_text(lv_obj_t *obj, const char *text, bool prefix) {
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
        count += count_label_text(lv_obj_get_child(obj, (int32_t)i), text, prefix);
    return count;
}

#if PS_TIER_ID >= 3
static bool float_near(float actual, float expected, float tolerance) {
    float diff = actual - expected;
    if (diff < 0.0f)
        diff = -diff;
    return diff <= tolerance;
}
#endif

static lv_obj_t *find_textarea(lv_obj_t *obj) {
    if (!obj)
        return NULL;
    if (lv_obj_check_type(obj, &lv_textarea_class))
        return obj;
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++) {
        lv_obj_t *found = find_textarea(lv_obj_get_child(obj, (int32_t)i));
        if (found)
            return found;
    }
    return NULL;
}

static lv_obj_t *find_card_by_title(lv_obj_t *root, const char *title) {
    lv_obj_t *label = find_label_text(root, title, false);
    return label ? lv_obj_get_parent(label) : NULL;
}

static bool effectively_visible(lv_obj_t *obj) {
    while (obj) {
        if (lv_obj_is_hidden(obj))
            return false;
        obj = lv_obj_get_parent(obj);
    }
    return true;
}

static void click_label_button(lv_obj_t *root, const char *label_text) {
    lv_obj_t *label = find_label_text(root, label_text, false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
}

static int count_buttons(lv_obj_t *obj) {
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
static lv_obj_t *tile_card_for_label(lv_obj_t *root, const char *name) {
    lv_obj_t *obj = find_label_text(root, name, false);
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

typedef struct gcode_capture {
    int calls;
    ps_intent_kind kind;
    char text[PS_GCODE_MAX];
} gcode_capture;

static ps_err_t sink_capture_gcode(const ps_command_intent *intent, void *user_data) {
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
    fill_live(&model, false, true);
    model.dev_mode = true;
    model.active_screen = PS_SCREEN_ID_dev;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_dev);
    lv_refr_now(lv_display_get_default());
    dump_ppm("dev", w, h);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_dev);
    PS_CHECK(distinct_colors(w, h) >= 3);
}

static void render_view(int32_t screen, bool printing, bool modal, m3e_mode_t theme,
                        const char *tag) {
    ps_ui_model model;
    fill_live(&model, printing, true);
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
    if (theme == M3E_MODE_LIGHT) {
        PS_CHECK(dominant_is_light(lv_display_get_horizontal_resolution(NULL),
                                   lv_display_get_vertical_resolution(NULL)));
    }
}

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

static void advance_ms(uint32_t ms) {
    for (uint32_t i = 0; i < ms; i += 10) {
        lv_tick_inc(10);
        lv_timer_handler();
    }
}

static void check_command_feedback_toast(void) {
    ps_ui_model model;
    fill_live(&model, false, true);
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
    fill_live(&model, false, true);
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
    advance_ms(140);
    PS_CHECK(!deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    advance_ms(2800);
    PS_CHECK(deleted);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

static void check_temp_stepper(void) {
    ps_ui_model model;
    fill_live(&model, false, true);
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
        lv_obj_t *minus = find_label_text(dialog, signs[0], false);
        lv_obj_t *plus = find_label_text(dialog, signs[1], false);
        lv_obj_t *cancel = find_label_text(dialog, "Cancel", false);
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
                    advance_ms(90);
                    PS_CHECK(st->target[st->active] == target);

                    lv_obj_send_event(buttons[k], LV_EVENT_PRESSED, NULL);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    advance_ms(90);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    advance_ms(90);
                    target += delta;
                    PS_CHECK(st->target[st->active] == target);
                    lv_obj_send_event(buttons[k], LV_EVENT_PRESS_LOST, NULL);
                    advance_ms(90);
                    PS_CHECK(st->target[st->active] == target);
                }
            }
        } else {
            int bound = i == 1 ? 0 : max;
            lv_obj_send_event(buttons[i - 1], LV_EVENT_PRESSED, NULL);
            PS_CHECK(st->target[st->active] == bound);
            advance_ms(90);
            PS_CHECK(st->target[st->active] == bound);
        }

        lv_obj_send_event(lv_obj_get_parent(cancel), LV_EVENT_CLICKED, NULL);
        PS_CHECK(ps_temp_open_dialog == NULL);
        advance_ms(500);
        PS_CHECK(commands.calls == 0);
    }

    lv_obj_clean(layer);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
}

typedef struct setting_capture {
    int calls;
    ps_ui_setting_kind kind;
    int32_t value;
} setting_capture;

static void capture_setting(ps_ui_setting_kind kind, int32_t value, void *user) {
    setting_capture *capture = user;
    capture->calls++;
    capture->kind = kind;
    capture->value = value;
}

static void check_setting_observer(void) {
    ps_ui_model model;
    fill_live(&model, false, true);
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
    PS_CHECK(distinct_colors(lv_display_get_horizontal_resolution(NULL),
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
    fill_live(&model, false, true);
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
    PS_CHECK(labels > 0 && mono == labels);

    model.font = 1;
    ps_ui_set_model(&model);
    mono = count_labels_with_font(lv_screen_active(), mono_font, &labels);
    PS_CHECK(labels > 0 && mono == 0);
}

typedef struct setting_case {
    ps_ui_setting_kind kind;
    int32_t input;
    int32_t expected;
} setting_case;

typedef struct action_capture {
    int calls;
    ps_ui_action action;
    int32_t arg;
} action_capture;

static void capture_action(ps_ui_action action, int32_t arg, void *user) {
    action_capture *capture = user;
    capture->calls++;
    capture->action = action;
    capture->arg = arg;
}

static void check_extended_settings(void) {
    ps_ui_model model;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    setting_capture capture = {0};
    ps_ui_set_setting_observer(capture_setting, &capture);
    static const setting_case cases[] = {
        {PS_UI_SETTING_FONT, 9, 4},
        {PS_UI_SETTING_FONT, -1, 0},
        {PS_UI_SETTING_MOTION_SPEED, 10, 50},
        {PS_UI_SETTING_MOTION_SPEED, 300, 200},
        {PS_UI_SETTING_SLEEP_DURING_PRINT, 5, 1},
        {PS_UI_SETTING_AMBIENT_MODE, 9, 2},
        {PS_UI_SETTING_AMBIENT_BRIGHTNESS, 150, 100},
        {PS_UI_SETTING_AMBIENT_BRIGHTNESS, -1, 10},
        {PS_UI_SETTING_AMBIENT_CONTENT, 7, 1},
        {PS_UI_SETTING_AMBIENT_PIXEL_SHIFT, 4, 1},
        {PS_UI_SETTING_ESTOP_MODE, 9, 2},
        {PS_UI_SETTING_TOUCH_LOCK_HOLD_MS, 50, 100},
        {PS_UI_SETTING_TOUCH_LOCK_HOLD_MS, 9999, 5000},
        {PS_UI_SETTING_FAULT_ATTENTION, 9, 3},
        {PS_UI_SETTING_LOG_LEVEL, 9, 4},
        {PS_UI_SETTING_LANGUAGE, 9, 4},
        {PS_UI_SETTING_AUTO_RECONNECT, 4, 1},
        {PS_UI_SETTING_FIRST_RUN_COMPLETE, 5, 1},
        {PS_UI_SETTING_RETRY_DELAY, 0, 1},
        {PS_UI_SETTING_RETRY_DELAY, 999, 120},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ps_ui_notify_setting(cases[i].kind, cases[i].input);
        PS_CHECK(capture.calls == (int)i + 1);
        PS_CHECK(capture.kind == cases[i].kind && capture.value == cases[i].expected);
    }
    const ps_ui_model *m = ps_ui_model_get();
    PS_CHECK(m->font == 0);
    PS_CHECK(m->motion_speed == 200);
    PS_CHECK(m->sleep_during_print);
    PS_CHECK(m->ambient_mode == 2);
    PS_CHECK(m->ambient_brightness == 10);
    PS_CHECK(m->ambient_content == 1);
    PS_CHECK(m->ambient_pixel_shift);
    PS_CHECK(m->estop_mode == 2);
    PS_CHECK(m->touch_lock_hold_ms == 5000);
    PS_CHECK(m->fault_attention == 3);
    PS_CHECK(m->log_level == 4);
    PS_CHECK(m->language == 4);
    PS_CHECK(m->auto_reconnect);
    PS_CHECK(m->first_run_complete);
    PS_CHECK(m->network_timeout == 120);
    ps_ui_set_setting_observer(NULL, NULL);

    ps_ui_events_record("Unit test", "Event detail");
    ps_ui_notify_setting(PS_UI_SETTING_ACK_EVENTS, 0);
    {
        ps_ui_event events[PS_UI_EVENTS_MAX];
        size_t count = ps_ui_events_snapshot(events, PS_UI_EVENTS_MAX);
        PS_CHECK(count > 0 && events[0].acknowledged);
        PS_CHECK(strcmp(events[0].title, "Unit test") == 0);
    }
    ps_ui_notify_setting(PS_UI_SETTING_MARK_SERVICED, 0);
    PS_CHECK(ps_ui_model_get()->maint_carbon_h == 0);
    ps_ui_notify_setting(PS_UI_SETTING_MARK_SERVICED, 1);
    PS_CHECK(ps_ui_model_get()->maint_nozzle_h == 0);
    ps_ui_notify_setting(PS_UI_SETTING_MARK_SERVICED, 2);
    PS_CHECK(ps_ui_model_get()->maint_lube_h == 0);

    action_capture action = {0};
    PS_CHECK(!ps_ui_request_action(PS_UI_ACTION_OPEN_SETUP_WIZARD, 7));
    ps_ui_set_action_observer(capture_action, &action);
    PS_CHECK(ps_ui_request_action(PS_UI_ACTION_OPEN_SETUP_WIZARD, 7));
    PS_CHECK(action.calls == 1 && action.action == PS_UI_ACTION_OPEN_SETUP_WIZARD &&
             action.arg == 7);
    PS_CHECK(ps_ui_request_action(PS_UI_ACTION_RESET_SETTINGS, 0));
    PS_CHECK(action.calls == 2 && action.action == PS_UI_ACTION_RESET_SETTINGS && action.arg == 0);
    ps_ui_set_action_observer(NULL, NULL);
    PS_CHECK(!ps_ui_request_action(PS_UI_ACTION_RECONNECT, 0));
}

static size_t cfg_preview_test_text(char *out, size_t cap, void *user) {
    static const char text[] = "dev: false\n";
    size_t length = sizeof(text) - 1;
    size_t copy;
    (void)user;
    if (out == NULL || cap == 0) {
        return 0;
    }
    copy = length < cap ? length : cap;
    memcpy(out, text, copy);
    return length;
}

static size_t cfg_preview_test_fail(char *out, size_t cap, void *user) {
    (void)out;
    (void)cap;
    (void)user;
    return 0;
}

static void check_cfg_preview(void) {
    char out[64];
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 0);
    ps_ui_set_cfg_preview_provider(cfg_preview_test_text, NULL);
    memset(out, 'x', sizeof(out));
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 11);
    PS_CHECK(strcmp(out, "dev: false\n") == 0);
    out[0] = 'x';
    PS_CHECK(ps_ui_cfg_preview(out, 4) == 0);
    PS_CHECK(out[0] == '\0');
    PS_CHECK(ps_ui_cfg_preview(NULL, sizeof(out)) == 0);
    ps_ui_set_cfg_preview_provider(cfg_preview_test_fail, NULL);
    out[0] = 'x';
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 0);
    PS_CHECK(out[0] == '\0');
    ps_ui_set_cfg_preview_provider(NULL, NULL);
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 0);
}

typedef struct cfg_io_capture {
    int sets;
    char key[32];
    char value[32];
} cfg_io_capture;

static bool cfg_io_test_get(const char *key, char *out, size_t cap, void *user) {
    (void)user;
    if (strcmp(key, "theme.mode") != 0 || !out || cap == 0)
        return false;
    snprintf(out, cap, "light");
    return true;
}

static bool cfg_io_test_set(const char *key, const char *value, void *user) {
    cfg_io_capture *capture = user;
    capture->sets++;
    snprintf(capture->key, sizeof(capture->key), "%s", key ? key : "");
    snprintf(capture->value, sizeof(capture->value), "%s", value ? value : "");
    return true;
}

static void check_cfg_io(void) {
    char out[16];
    cfg_io_capture capture = {0};
    PS_CHECK(!ps_ui_cfg_get("theme.mode", out, sizeof(out)));
    PS_CHECK(!ps_ui_cfg_set("theme.mode", "dark"));
    ps_ui_set_cfg_io(cfg_io_test_get, cfg_io_test_set, &capture);
    PS_CHECK(ps_ui_cfg_get("theme.mode", out, sizeof(out)));
    PS_CHECK(strcmp(out, "light") == 0);
    PS_CHECK(!ps_ui_cfg_get("missing.key", out, sizeof(out)));
    PS_CHECK(!ps_ui_cfg_get("theme.mode", out, 0));
    PS_CHECK(ps_ui_cfg_set("theme.mode", "dark"));
    PS_CHECK(capture.sets == 1 && strcmp(capture.key, "theme.mode") == 0 &&
             strcmp(capture.value, "dark") == 0);
    ps_ui_set_cfg_io(NULL, NULL, NULL);
    PS_CHECK(!ps_ui_cfg_get("theme.mode", out, sizeof(out)));
    PS_CHECK(!ps_ui_cfg_set("theme.mode", "dark"));
}

static void check_dev_settings(void) {
    ps_ui_model model;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);

    setting_capture capture = {0};
    ps_ui_set_setting_observer(capture_setting, &capture);
    static const setting_case cases[] = {
        {PS_UI_SETTING_DEV_MODE, 5, 1},
        {PS_UI_SETTING_DEV_MODE, 0, 0},
        {PS_UI_SETTING_PROFILE, 9, 3},
        {PS_UI_SETTING_PROFILE, 1, 1},
        {PS_UI_SETTING_SHOW_GRAPH, 0, 0},
        {PS_UI_SETTING_SHOW_GRAPH, 2, 1},
        {PS_UI_SETTING_OVERVIEW_MODE, 9, 3},
        {PS_UI_SETTING_OVERVIEW_MODE, 2, 2},
        {PS_UI_SETTING_GRAPH_HISTORY_PTS, 1, 10},
        {PS_UI_SETTING_GRAPH_HISTORY_PTS, 999, 600},
        {PS_UI_SETTING_GRAPH_HISTORY_PTS, 45, 45},
        {PS_UI_SETTING_THUMBNAILS, 0, 0},
        {PS_UI_SETTING_THUMBNAILS, 3, 1},
        {PS_UI_SETTING_ANIMATIONS, 0, 0},
        {PS_UI_SETTING_ANIMATIONS, 1, 1},
        {PS_UI_SETTING_POLL_RATE_HZ, 0, 1},
        {PS_UI_SETTING_POLL_RATE_HZ, 99, 30},
        {PS_UI_SETTING_POLL_RATE_HZ, 7, 7},
        {PS_UI_SETTING_CHANGED_ONLY, 0, 0},
        {PS_UI_SETTING_CHANGED_ONLY, 1, 1},
        {PS_UI_SETTING_CONSOLE_LIMIT, -5, 0},
        {PS_UI_SETTING_CONSOLE_LIMIT, 5000, 1000},
        {PS_UI_SETTING_CONSOLE_LIMIT, 250, 250},
        {PS_UI_SETTING_DEBUG_OVERLAY, 0, 0},
        {PS_UI_SETTING_DEBUG_OVERLAY, 2, 1},
        {PS_UI_SETTING_TOUCH_TARGETS, 0, 0},
        {PS_UI_SETTING_TOUCH_TARGETS, 1, 1},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ps_ui_notify_setting(cases[i].kind, cases[i].input);
        PS_CHECK(capture.calls == (int)i + 1);
        PS_CHECK(capture.kind == cases[i].kind && capture.value == cases[i].expected);
    }
    const ps_ui_model *m = ps_ui_model_get();
    PS_CHECK(!m->dev_mode);
    PS_CHECK(m->profile == 1);
    PS_CHECK(m->show_graph);
    PS_CHECK(m->overview_mode == 2);
    PS_CHECK(m->graph_history_pts == 45);
    PS_CHECK(m->thumbnails);
    PS_CHECK(m->animations);
    PS_CHECK(m->poll_rate_hz == 7);
    PS_CHECK(m->changed_only);
    PS_CHECK(m->console_limit == 250);
    PS_CHECK(m->debug_overlay);
    PS_CHECK(m->touch_targets);
    ps_ui_set_setting_observer(NULL, NULL);

    ps_ui_show_screen(PS_SCREEN_ID_dev);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
}

static void check_wizard_render(int32_t w, int32_t h) {
    ps_ui_model model;
    fill_live(&model, false, true);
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
    for (int32_t step = 1; step <= 5; step++) {
        if (step > 1) {
            ps_wizard_show_step(step);
            PS_CHECK(ps_wizard_step() == step);
        }
        lv_refr_now(lv_display_get_default());
        char tag[32];
        snprintf(tag, sizeof(tag), "wizard-step%d", (int)step);
        dump_ppm(tag, w, h);
        PS_CHECK(distinct_colors(w, h) >= 3);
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
    fill_live(&model, false, true);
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
    fill_live(&model, false, true);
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
    lv_obj_t *hex = find_label_text(ps_ui_layer(), "#", true);
    PS_CHECK(hex != NULL && strcmp(lv_label_get_text(hex), "#00FF00") == 0);

    theme_capture tc = {0};
    action_capture ac = {0};
    ps_ui_set_theme_observer(capture_theme, &tc);
    ps_ui_set_action_observer(capture_action, &ac);
    lv_obj_t *apply = find_label_text(ps_ui_layer(), "Apply", false);
    PS_CHECK(apply != NULL && lv_obj_get_parent(apply) != NULL);
    if (apply)
        lv_obj_send_event(lv_obj_get_parent(apply), LV_EVENT_CLICKED, NULL);
    advance_ms(30);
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
        lv_obj_t *cancel = find_label_text(ps_ui_layer(), "Cancel", false);
        PS_CHECK(cancel != NULL && lv_obj_get_parent(cancel) != NULL);
        if (cancel)
            lv_obj_send_event(lv_obj_get_parent(cancel), LV_EVENT_CLICKED, NULL);
        advance_ms(30);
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
    fill_live(&model, false, true);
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
    fill_live(&model, false, true);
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
    PS_CHECK(ps_system_section_current() == PS_SYS_DISPLAY);
    ps_system_section_set(PS_SYS_COUNT);
}

static void check_nav_return_stack(void) {
    ps_ui_model model;
    lv_obj_t *back;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_home, 0);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_system, PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_ui_nav_depth() == 0);

    ps_system_open_section(ps_ui_layer(), ps_ui_ctx_get(), PS_SYS_RELIABILITY);
    advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_RELIABILITY);
    PS_CHECK(ps_ui_nav_depth() == 1);
    back = find_label_text(ps_shell_content(), LV_SYMBOL_LEFT "  Back", false);
    PS_CHECK(back != NULL);
    if (back)
        lv_obj_send_event(lv_obj_get_parent(back), LV_EVENT_CLICKED, NULL);
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_home);
    PS_CHECK(ps_ui_nav_depth() == 0);

    /* Empty stack keeps direct System subpage Back behavior. */
    ps_system_section_set(PS_SYS_RELIABILITY);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    back = find_label_text(ps_shell_content(), LV_SYMBOL_LEFT "  Back", false);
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
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, 1);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_system, PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *mmu = find_label_text(ps_shell_content(), "MMU", false);
    PS_CHECK(mmu != NULL);
    if (mmu)
        lv_obj_send_event(lv_obj_get_parent(mmu), LV_EVENT_CLICKED, NULL);
    advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_MMU);
    PS_CHECK(ps_ui_nav_depth() == 1);
    back = find_label_text(ps_shell_content(), LV_SYMBOL_LEFT "  Back", false);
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

typedef struct cfg_reset_capture {
    int calls;
    char key[32];
} cfg_reset_capture;

static bool cfg_reset_test(const char *key, void *user) {
    cfg_reset_capture *capture = user;
    capture->calls++;
    snprintf(capture->key, sizeof(capture->key), "%s", key ? key : "");
    return strcmp(key ? key : "", "theme.mode") == 0;
}

static void check_cfg_reset(void) {
    cfg_reset_capture capture = {0};
    PS_CHECK(!ps_ui_cfg_reset("theme.mode"));
    ps_ui_set_cfg_reset_provider(cfg_reset_test, &capture);
    PS_CHECK(ps_ui_cfg_reset("theme.mode"));
    PS_CHECK(capture.calls == 1 && strcmp(capture.key, "theme.mode") == 0);
    PS_CHECK(!ps_ui_cfg_reset("missing.key"));
    PS_CHECK(capture.calls == 2 && strcmp(capture.key, "missing.key") == 0);
    PS_CHECK(!ps_ui_cfg_reset(NULL));
    PS_CHECK(capture.calls == 2);
    ps_ui_set_cfg_reset_provider(NULL, NULL);
    PS_CHECK(!ps_ui_cfg_reset("theme.mode"));
}

static void check_lock_overlay(int32_t w, int32_t h) {
    ps_ui_model model;
    fill_live(&model, false, true);
    model.active_screen = 0;
    model.touch_lock_hold_ms = 2000;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);

    PS_CHECK(ps_ui_intent_submit(ps_intent_screen_lock(true)) == PS_OK);
    PS_CHECK(ps_overlays_locked());
    lv_obj_t *layer = ps_ui_layer();
    PS_CHECK(find_label_text(layer, "TOUCHSCREEN LOCKED", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m15-lock", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    lv_obj_t *lock_label = find_label_text(layer, "LOCK", false);
    PS_CHECK(lock_label != NULL);
    if (!lock_label) {
        lv_obj_clean(lv_layer_top());
        return;
    }
    lv_obj_t *button = lv_obj_get_parent(lock_label);
    lv_obj_send_event(button, LV_EVENT_PRESSED, NULL);
    advance_ms(900);
    lv_obj_send_event(button, LV_EVENT_RELEASED, NULL);
    advance_ms(1600);
    PS_CHECK(ps_overlays_locked());

    lv_obj_send_event(button, LV_EVENT_PRESSED, NULL);
    advance_ms(2050);
    PS_CHECK(!ps_overlays_locked());
    PS_CHECK(find_label_text(layer, "TOUCHSCREEN LOCKED", false) == NULL);
    PS_CHECK(find_label_text(layer, "Touchscreen Unlocked", false) != NULL);
    advance_ms(3200);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}

static void check_aod_overlay(int32_t w, int32_t h) {
    ps_ui_model model;
    fill_live(&model, true, true);
    model.active_screen = 0;
    model.snap.progress = 0.68f;
    model.eta_s = 2040;
    model.ambient_pixel_shift = true;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);

    ps_overlays_set_ambient(PS_AMBIENT_OVERLAY_AOD);
    PS_CHECK(ps_overlays_ambient_aod());
    lv_obj_t *layer = ps_ui_layer();
    PS_CHECK(find_label_text(layer, "Estimated time left", false) != NULL);
    PS_CHECK(find_label_text(layer, "68% complete", false) != NULL);
    PS_CHECK(find_label_text(layer, "Tool 205°C • Bed 60°C", false) != NULL);
    PS_CHECK(find_label_text(layer, "34m", false) != NULL);
    lv_obj_update_layout(layer);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m15-aod", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    advance_ms(1100);
    PS_CHECK(ps_overlays_ambient_aod());
    ps_overlays_set_ambient(PS_AMBIENT_OVERLAY_NONE);
    PS_CHECK(!ps_overlays_ambient_aod());
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}

static void check_fault_overlay(int32_t w, int32_t h) {
    ps_ui_model model;
    fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    lv_obj_t *layer = ps_ui_layer();

    ps_overlays_raise_fault("Emergency stop — restart required");
    PS_CHECK(ps_overlays_fault_active());
    lv_obj_t *lbl = find_label_text(layer, "Emergency stop", true);
    PS_CHECK(lbl != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m15-fault", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    if (lbl)
        lv_obj_send_event(lv_obj_get_parent(lbl), LV_EVENT_CLICKED, NULL);
    PS_CHECK(!ps_overlays_fault_active());
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());

    fill_live(&model, false, true);
    model.active_screen = 0;
    model.klippy_shutdown = true;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    PS_CHECK(ps_overlays_fault_active());
    lbl = find_label_text(layer, "Firmware shutdown", true);
    PS_CHECK(lbl != NULL);
    if (lbl)
        lv_obj_send_event(lv_obj_get_parent(lbl), LV_EVENT_CLICKED, NULL);
    PS_CHECK(!ps_overlays_fault_active());
    ps_ui_set_model(&model);
    PS_CHECK(!ps_overlays_fault_active());
    model.klippy_shutdown = false;
    ps_ui_set_model(&model);
    model.klippy_shutdown = true;
    ps_ui_set_model(&model);
    PS_CHECK(ps_overlays_fault_active());
    if (ps_overlays_fault_active()) {
        lbl = find_label_text(layer, "Firmware shutdown", true);
        if (lbl)
            lv_obj_send_event(lv_obj_get_parent(lbl), LV_EVENT_CLICKED, NULL);
    }
    PS_CHECK(!ps_overlays_fault_active());
    lv_obj_clean(lv_layer_top());

    fill_live(&model, true, true);
    model.active_screen = 0;
    model.snap.state = PS_PRINT_ERROR;
    model.alert_count = 0;
    snprintf(model.snap.message, sizeof(model.snap.message), "Filament runout detected");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    PS_CHECK(ps_overlays_fault_active());
    PS_CHECK(find_label_text(layer, "Filament runout", true) != NULL);
    model.fault_attention = 2;
    ps_ui_set_model(&model);
    advance_ms(1000);
    if (ps_overlays_fault_active()) {
        lbl = find_label_text(layer, "Filament runout", true);
        if (lbl)
            lv_obj_send_event(lv_obj_get_parent(lbl), LV_EVENT_CLICKED, NULL);
    }
    PS_CHECK(!ps_overlays_fault_active());
    lv_obj_clean(lv_layer_top());
}

static void check_status_banner(void) {
    ps_ui_model model;
    fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    lv_obj_t *content = ps_shell_content();
    lv_obj_t *status = lv_obj_get_child(content, 0);
    lv_obj_t *transient = lv_obj_get_child(content, 1);
    PS_CHECK(status != NULL && transient != NULL);
    if (!status || !transient)
        return;
    PS_CHECK(lv_obj_is_hidden(status));
    PS_CHECK(strcmp(lv_label_get_text(status), "") == 0);
    ps_shell_banner("Transient", true);
    PS_CHECK(!lv_obj_is_hidden(transient));
    ps_shell_banner(NULL, false);
    PS_CHECK(lv_obj_is_hidden(transient));

    model.link_state = PS_LINK_DISCONNECTED;
    ps_ui_set_model(&model);
    PS_CHECK(!lv_obj_is_hidden(status));
    PS_CHECK(strncmp(lv_label_get_text(status), "Moonraker disconnected",
                     strlen("Moonraker disconnected")) == 0);
    ps_shell_banner("Transient", true);
    PS_CHECK(!lv_obj_is_hidden(status));
    PS_CHECK(strncmp(lv_label_get_text(status), "Moonraker disconnected",
                     strlen("Moonraker disconnected")) == 0);
    ps_shell_banner("", false);
    PS_CHECK(!lv_obj_is_hidden(status));

    model.link_state = PS_LINK_STALE;
    ps_ui_set_model(&model);
    PS_CHECK(strncmp(lv_label_get_text(status), "Moonraker connection stale",
                     strlen("Moonraker connection stale")) == 0);
    model.link_state = PS_LINK_CONNECTING;
    ps_ui_set_model(&model);
    PS_CHECK(strncmp(lv_label_get_text(status), "Moonraker disconnected",
                     strlen("Moonraker disconnected")) == 0);
    model.link_state = PS_LINK_LIVE;
    ps_ui_set_model(&model);
    PS_CHECK(lv_obj_is_hidden(status));

    model.klippy_shutdown = true;
    ps_ui_set_model(&model);
    PS_CHECK(!lv_obj_is_hidden(status));
    PS_CHECK(strncmp(lv_label_get_text(status), "Klipper shutdown", strlen("Klipper shutdown")) ==
             0);
    PS_CHECK(ps_overlays_fault_active());
    lv_obj_clean(lv_layer_top());
    PS_CHECK(!ps_overlays_fault_active());
}

typedef struct estop_intent_capture {
    int calls;
    ps_intent_kind kind;
} estop_intent_capture;

static ps_err_t sink_capture_estop(const ps_command_intent *intent, void *user_data) {
    estop_intent_capture *capture = user_data;
    if (!capture)
        return PS_OK;
    capture->calls++;
    capture->kind = intent ? intent->kind : PS_INTENT_NONE;
    return PS_OK;
}

static void check_estop_offline_modal(void) {
    ps_ui_model model;
    estop_intent_capture capture = {0};
    fill_live(&model, false, true);
    model.active_screen = 0;
    model.estop_mode = PS_ESTOP_HARD;
    model.link_state = PS_LINK_DISCONNECTED;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    lv_obj_update_layout(ps_shell_content());

    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_estop, &capture);
    click_label_button(lv_screen_active(), "E-STOP");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "E-STOP Not Sent", false) != NULL);
    lv_obj_t *body = find_label_text(layer, "Printer offline", true);
    PS_CHECK(body != NULL);
    if (body) {
        const char *text = lv_label_get_text(body);
        PS_CHECK(strstr(text, "E-STOP not sent") != NULL);
        PS_CHECK(strstr(text, "physical power switch") != NULL);
    }
    PS_CHECK(capture.calls == 0);
    PS_CHECK(!ps_overlays_fault_active());

    lv_obj_t *close = find_label_text(layer, "Close", false);
    PS_CHECK(close != NULL);
    if (close)
        lv_obj_send_event(lv_obj_get_parent(close), LV_EVENT_CLICKED, NULL);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    model.link_state = PS_LINK_LIVE;
    ps_ui_set_model(&model);
    lv_obj_clean(lv_layer_top());
}

static void check_wizard_estop_caption(void) {
    static const char caption[] = "Software UI - E-STOP does not replace a physical power switch.";
    ps_ui_model model;
    fill_live(&model, false, true);
    model.active_screen = 0;
    if (ps_wizard_active())
        ps_wizard_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    PS_CHECK(ps_wizard_open());
    lv_obj_t *layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    lv_obj_t *note = find_label_text(layer, caption, false);
    PS_CHECK(note != NULL);
    if (note) {
        PS_CHECK(strcmp(lv_label_get_text(note), caption) == 0);
        PS_CHECK(lv_label_get_long_mode(note) == LV_LABEL_LONG_CLIP);
    }
    ps_wizard_close();
    PS_CHECK(!ps_wizard_active());
    lv_obj_clean(lv_layer_top());
}

static void check_overlay_cleanup(void) {
    ps_ui_model model;
    fill_live(&model, false, true);
    model.active_screen = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(0);
    ps_overlays_set_locked(true);
    ps_overlays_set_ambient(PS_AMBIENT_OVERLAY_AOD);
    ps_overlays_raise_fault("Test fault");
    PS_CHECK(ps_overlays_locked());
    PS_CHECK(ps_overlays_ambient_aod());
    PS_CHECK(ps_overlays_fault_active());
    lv_obj_clean(lv_layer_top());
    PS_CHECK(!ps_overlays_locked());
    PS_CHECK(!ps_overlays_ambient_aod());
    PS_CHECK(!ps_overlays_fault_active());
    ps_ui_build(lv_screen_active(), &model);
    lv_refr_now(lv_display_get_default());
    PS_CHECK(lv_obj_get_child_count(ps_ui_layer()) == 0);
}

static void check_home_overview_modes(int32_t w, int32_t h) {
    static const char *const tags[] = {"none", "status", "actions", "system"};
    for (int mode = 0; mode <= 3; mode++) {
        ps_ui_model model;
        fill_live(&model, false, true);
        model.show_graph = false;
        model.overview_mode = mode;
        model.active_screen = PS_SCREEN_ID_home;
        lv_obj_clean(lv_layer_top());
        ps_ui_build(lv_screen_active(), &model);
        ps_ui_show_screen(PS_SCREEN_ID_home);
        lv_obj_update_layout(ps_shell_content());
        lv_refr_now(lv_display_get_default());
        char tag[48];
        snprintf(tag, sizeof(tag), "m16-home-overview-%s", tags[mode]);
        dump_ppm(tag, w, h);
        PS_CHECK(distinct_colors(w, h) >= 3);
        lv_obj_t *content = ps_shell_content();
        PS_CHECK(find_label_text(content, "Move / Home", false) != NULL);
        if (mode == 1) {
            PS_CHECK(find_label_text(content, "Ready", false) != NULL);
            PS_CHECK(find_label_text(content, "Kalico", false) != NULL);
        } else if (mode == 2) {
            PS_CHECK(find_label_text(content, "Quick actions", false) != NULL);
            PS_CHECK(find_label_text(content, "Lock screen", false) != NULL);
        } else if (mode == 3) {
            PS_CHECK(find_label_text(content, "Host status", false) != NULL);
            PS_CHECK(find_label_text(content, "Host health", false) != NULL);
        }
    }
}

static void mock_folder_files(ps_ui_model *model) {
    static const char *const paths[] = {"calibration/cube.gcode", "calibration/test.gcode",
                                        "root.gcode", "sub/deep/part.gcode"};
    static const char *const names[] = {"cube.gcode", "test.gcode", "root.gcode", "part.gcode"};
    model->file_count = 4;
    for (uint8_t i = 0; i < model->file_count; i++) {
        snprintf(model->files[i].name, sizeof(model->files[i].name), "%s", names[i]);
        snprintf(model->files[i].path, sizeof(model->files[i].path), "%s", paths[i]);
        snprintf(model->files[i].filament_type, sizeof(model->files[i].filament_type), "PLA");
        model->files[i].size = 100000u + (uint64_t)i * 1000u;
        model->files[i].modified = 1700000000 + (int64_t)i * 100;
        model->files[i].minutes = 30u + (uint32_t)i;
        model->files[i].grams = 20.0f + (float)i;
    }
}

static void check_print_folders(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model stale;
    fill_live(&model, false, true);
    mock_folder_files(&model);
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_print_folders_sync(&model);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    dump_ppm("m16-folders-root", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    PS_CHECK(strcmp(ps_print_folder_current(), "") == 0);
    lv_obj_t *content = ps_shell_content();
    PS_CHECK(find_label_text(content, "Root", false) == NULL);
    PS_CHECK(find_label_text(content, "calibration", false) != NULL);
    PS_CHECK(find_label_text(content, "sub", false) != NULL);
    PS_CHECK(find_label_text(content, "Folder \xE2\x80\xA2 2 files", false) != NULL);
    PS_CHECK(find_label_text(content, "root", false) != NULL);
    PS_CHECK(find_label_text(content, "root.gcode", false) == NULL);
    PS_CHECK(find_label_text(content, "cube", false) == NULL);

    lv_obj_t *cal = find_label_text(content, "calibration", false);
    PS_CHECK(cal != NULL);
    if (cal) {
        lv_obj_t *card = lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(cal)));
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(strcmp(ps_print_folder_current(), "calibration") == 0);
    lv_obj_t *after = ps_shell_content();
    PS_CHECK(find_label_text(after, "Root", false) == NULL);
    lv_obj_t *crumb = find_label_text(after, LV_SYMBOL_LEFT " calibration", false);
    PS_CHECK(crumb != NULL);
    PS_CHECK(find_label_text(after, "cube", false) != NULL);
    PS_CHECK(find_label_text(after, "test", false) != NULL);
    PS_CHECK(find_label_text(after, "cube.gcode", false) == NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m16-folders-calibration", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    if (crumb)
        lv_obj_send_event(lv_obj_get_parent(crumb), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(strcmp(ps_print_folder_current(), "") == 0);
    PS_CHECK(find_label_text(ps_shell_content(), LV_SYMBOL_LEFT " calibration", false) == NULL);

    stale = model;
    stale.file_count = 1;
    snprintf(stale.files[0].name, sizeof(stale.files[0].name), "%s", "root.gcode");
    snprintf(stale.files[0].path, sizeof(stale.files[0].path), "%s", "root.gcode");
    ps_print_folders_sync(&stale);
    PS_CHECK(strcmp(ps_print_folder_current(), "") == 0);
    lv_obj_clean(lv_layer_top());
}

static void check_stats_modal(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *close;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_print;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_stats(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Print statistics", false) != NULL);
    PS_CHECK(find_label_text(layer, "3", false) != NULL);
    PS_CHECK(find_label_text(layer, "67%", false) != NULL);
    PS_CHECK(find_label_text(layer, "2h 00m", false) != NULL);
    PS_CHECK(find_label_text(layer, "204.0 g", false) != NULL);
    PS_CHECK(find_label_text(layer, "0h 40m", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m16-stats-modal", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    close = find_label_text(layer, "Close", false);
    PS_CHECK(close != NULL);
    if (close)
        lv_obj_send_event(lv_obj_get_parent(close), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    model.history_count = 0;
    ps_ui_set_model(&model);
    lv_obj_clean(layer);
    ps_modal_stats(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "No print history yet", false) != NULL);
    lv_obj_clean(lv_layer_top());
}

static void check_exclude_modal(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *label;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_print;
    model.object_count = 3;
    snprintf(model.objects[0], sizeof(model.objects[0]), "%s", "Benchy");
    snprintf(model.objects[1], sizeof(model.objects[1]), "%s", "Cube");
    snprintf(model.objects[2], sizeof(model.objects[2]), "%s", "Lid");
    model.excluded_count = 1;
    snprintf(model.excluded[0], sizeof(model.excluded[0]), "%s", "Cube");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_exclude(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Exclude Object (2D Build Plate Map)", false) != NULL);
    PS_CHECK(find_label_text(layer, "2D BUILD PLATE MAP", false) != NULL);
    PS_CHECK(find_label_text(layer, "Excluded", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m16-exclude-modal", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    label = find_label_text(layer, "Benchy", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Exclude object?", false) != NULL);
    label = find_label_text(layer, "Cancel", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    label = find_label_text(layer, "Close", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}

static void check_alerts_modal(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *ack;
    ps_ui_event events[PS_UI_EVENTS_MAX];
    size_t count;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    ps_ui_events_record("M16 alert event", "Recorded fixture detail");
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_alerts(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "System Alerts & Notifications", false) != NULL);
    PS_CHECK(find_label_text(layer, "RECENT EVENTS", false) != NULL);
    PS_CHECK(find_label_text(layer, "M16 alert event", false) != NULL);
    ack = find_label_text(layer, "Acknowledge", false);
    PS_CHECK(ack != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m16-alerts-modal", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    if (ack)
        lv_obj_send_event(lv_obj_get_parent(ack), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "System Alerts & Notifications", false) == NULL);
    count = ps_ui_events_snapshot(events, PS_UI_EVENTS_MAX);
    PS_CHECK(count > 0 && events[0].acknowledged);
    /* Acknowledge may leave an informational toast on layer_top. */
    lv_obj_clean(lv_layer_top());
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
}

#if PS_TIER_ID >= 3
static void check_spools_mmu(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    lv_obj_t *button;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.caps.flags |= PS_CAP_MMU | PS_CAP_AFC;
    model.toolheads = 2;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    dump_ppm("m16-spools-mmu", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    PS_CHECK(find_label_text(ps_shell_content(), "Toolheads", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "Path", false) != NULL);

    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_mmu_path_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Path status", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m16-mmu-path", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    button = find_label_text(layer, "Close", false);
    PS_CHECK(button != NULL);
    if (button)
        lv_obj_send_event(lv_obj_get_parent(button), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    ps_spool_editor_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Spool editor", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m16-spool-editor", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    button = find_label_text(layer, "Cancel", false);
    PS_CHECK(button != NULL);
    if (button)
        lv_obj_send_event(lv_obj_get_parent(button), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}
#endif

static void check_m17_tune(int32_t w, int32_t h) {
    ps_ui_model model;
    gcode_capture capture = {0};
    lv_obj_t *content;
    lv_obj_t *card;
    fill_live(&model, false, true);
    model.firmware = PS_FIRMWARE_KALICO;
    model.caps.flags |= PS_CAP_MPC;
    model.snap.pressure_advance_valid = true;
    model.snap.pressure_advance = 0.04f;
    model.snap.max_accel_valid = true;
    model.snap.max_accel = 5000.0f;
    model.snap.max_velocity_valid = true;
    model.snap.max_velocity = 300.0f;
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(1);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    dump_ppm("m17-tune", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_pa), "0.04") == 0);
    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_accel), "5000") == 0);
    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_velocity), "300.0") == 0);
    content = ps_shell_content();
    PS_CHECK(find_label_text(content, "0.04", false) != NULL);
    PS_CHECK(find_label_text(content, "5000", false) != NULL);
    PS_CHECK(find_label_text(content, "300.0", false) != NULL);
    PS_CHECK(find_label_text(content, "Kalico MPC filament feedforward", false) != NULL);
    PS_CHECK(find_label_text(content, "PLA (1.80)", false) != NULL);
    PS_CHECK(find_label_text(content, "PETG (2.20)", false) != NULL);
    PS_CHECK(find_label_text(content, "ABS/ASA (2.40)", false) != NULL);

    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &capture);

    card = find_card_by_title(content, "Pressure advance");
    PS_CHECK(card != NULL);
    if (card) {
        lv_area_t card_area;
        lv_area_t val_area;
        lv_obj_t *val_label = find_label_text(card, "0.04", false);
        lv_obj_update_layout(card);
        lv_obj_get_coords(card, &card_area);
        if (val_label) {
            lv_obj_get_coords(val_label, &val_area);
            PS_CHECK(val_area.y1 >= card_area.y1 && val_area.y2 <= card_area.y2);
        }
        click_label_button(card, "-");
        PS_CHECK(capture.calls == 1);
        PS_CHECK(strcmp(capture.text, "SET_PRESSURE_ADVANCE ADVANCE=0.03") == 0);
        click_label_button(card, "+");
        PS_CHECK(capture.calls == 2);
        PS_CHECK(strcmp(capture.text, "SET_PRESSURE_ADVANCE ADVANCE=0.05") == 0);
    }
    card = find_card_by_title(content, "Max accel");
    PS_CHECK(card != NULL);
    if (card) {
        click_label_button(card, "-");
        PS_CHECK(capture.calls == 3);
        PS_CHECK(strcmp(capture.text, "SET_VELOCITY_LIMIT ACCEL=4900") == 0);
        click_label_button(card, "+");
        PS_CHECK(capture.calls == 4);
        PS_CHECK(strcmp(capture.text, "SET_VELOCITY_LIMIT ACCEL=5100") == 0);
    }
    card = find_card_by_title(content, "Max velocity");
    PS_CHECK(card != NULL);
    if (card) {
        click_label_button(card, "-");
        PS_CHECK(capture.calls == 5);
        PS_CHECK(strcmp(capture.text, "SET_VELOCITY_LIMIT VELOCITY=290.0") == 0);
        click_label_button(card, "+");
        PS_CHECK(capture.calls == 6);
        PS_CHECK(strcmp(capture.text, "SET_VELOCITY_LIMIT VELOCITY=310.0") == 0);
    }
    card = find_card_by_title(content, "Kalico MPC filament feedforward");
    PS_CHECK(card != NULL);
    if (card) {
        click_label_button(card, "PETG (2.20)");
        PS_CHECK(capture.calls == 7);
        PS_CHECK(strcmp(capture.text, "MPC_SET HEATER=extruder FILAMENT_HEAT_CAPACITY=2.20") == 0);
    }

    model.firmware = PS_FIRMWARE_KLIPPER;
    model.caps.flags &= ~(uint32_t)PS_CAP_MPC;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(find_label_text(ps_shell_content(), "Kalico MPC filament feedforward", false) == NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "PID", false) != NULL);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
}

static void check_m17_autocomplete(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *input;
    lv_obj_t *chip_label;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    input = find_textarea(ps_shell_content());
    PS_CHECK(input != NULL);
    if (!input)
        return;
    lv_textarea_set_text(input, "M1");
    lv_obj_send_event(input, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    dump_ppm("m17-autocomplete", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    PS_CHECK(find_label_text(ps_shell_content(), "M104", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "M190", false) != NULL);
    chip_label = find_label_text(ps_shell_content(), "M104", false);
    if (chip_label)
        lv_obj_send_event(lv_obj_get_parent(chip_label), LV_EVENT_CLICKED, NULL);
    PS_CHECK(strcmp(lv_textarea_get_text(input), "M104") == 0);
    lv_obj_clean(lv_layer_top());
}

static void check_m17_autocomplete_direct(void) {
    lv_obj_t *host;
    lv_obj_t *textarea;
    lv_obj_t *row;
    lv_obj_t *label;
    host = lv_obj_create(lv_layer_top());
    lv_obj_set_size(host, 420, 120);
    textarea = lv_textarea_create(host);
    lv_obj_set_size(textarea, 320, 40);
    row = ps_console_autocomplete_create(host, textarea);
    PS_CHECK(row != NULL);
    PS_CHECK(!lv_obj_is_hidden(row));
    PS_CHECK(lv_obj_get_child_count(row) == 0);

    lv_textarea_set_text(textarea, "G2");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(!lv_obj_is_hidden(row));
    PS_CHECK(lv_obj_get_child_count(row) > 0);
    label = find_label_text(row, "G28", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    PS_CHECK(strcmp(lv_textarea_get_text(textarea), "G28") == 0);
    PS_CHECK(lv_obj_get_child_count(row) == 0);

    lv_textarea_set_text(textarea, "M1");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(lv_obj_get_child_count(row) > 0);
    PS_CHECK(find_label_text(row, "M104", false) != NULL);
    lv_textarea_set_text(textarea, "");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(lv_obj_get_child_count(row) == 0);

    lv_textarea_set_text(textarea, "g28");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(lv_obj_get_child_count(row) == 0);
    lv_textarea_set_text(textarea, "G28 ");
    lv_obj_send_event(textarea, LV_EVENT_VALUE_CHANGED, NULL);
    PS_CHECK(lv_obj_get_child_count(row) == 0);
    lv_obj_delete(host);
}

static void check_m17_mesh(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model empty;
    gcode_capture capture = {0};
    lv_obj_t *content;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(2);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    dump_ppm("m17-mesh", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_mesh_profile), "default") == 0);
    content = ps_shell_content();
    PS_CHECK(find_label_text(content, "default", false) != NULL);
    PS_CHECK(find_label_text(content, "Moonraker bed mesh", false) != NULL);
    PS_CHECK(find_label_text(content, "No probed mesh yet", false) == NULL);
    PS_CHECK(find_label_text(content, "Load", false) != NULL);
    PS_CHECK(find_label_text(content, "Clear", false) != NULL);
    PS_CHECK(find_label_text(content, "Probe", false) != NULL);

    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &capture);
    click_label_button(content, "Load");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(capture.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(capture.text, "BED_MESH_PROFILE LOAD=\"default\"") == 0);
    click_label_button(content, "Clear");
    PS_CHECK(capture.calls == 2);
    PS_CHECK(capture.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(capture.text, "BED_MESH_CLEAR") == 0);
    {
        lv_mem_monitor_t mon;
        lv_mem_monitor(&mon);
        fprintf(stderr, "MEM mesh before probe used=%u total=%u max=%u frag=%u\n",
                (unsigned)(mon.total_size - mon.free_size), (unsigned)mon.total_size,
                (unsigned)mon.max_used, (unsigned)mon.frag_pct);
    }
    click_label_button(content, "Probe");
    click_label_button(ps_ui_layer(), "Confirm");
    PS_CHECK(capture.calls == 3);
    PS_CHECK(capture.kind == PS_INTENT_BED_MESH_CALIBRATE);

    empty = model;
    empty.snap.mesh_valid = false;
    empty.snap.mesh_rows = 0;
    empty.snap.mesh_cols = 0;
    lv_obj_clean(lv_layer_top());
    fprintf(stderr, "mesh empty build\n");
    ps_ui_build(lv_screen_active(), &empty);
    fprintf(stderr, "mesh empty build done\n");
    ps_ui_show_screen(PS_SCREEN_ID_console);
    fprintf(stderr, "mesh empty show done\n");
    lv_obj_update_layout(ps_shell_content());
    fprintf(stderr, "mesh empty layout\n");
    lv_refr_now(lv_display_get_default());
    fprintf(stderr, "mesh empty refr\n");
    dump_ppm("m17-mesh-empty", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    PS_CHECK(strcmp(lv_subject_get_string(ps_subj_mesh_profile), "None") == 0);
    content = ps_shell_content();
    PS_CHECK(find_label_text(content, "No probed mesh yet", false) != NULL);
    PS_CHECK(find_label_text(content, "None", false) != NULL);
    PS_CHECK(find_label_text(content, "Load", false) != NULL);
    PS_CHECK(find_label_text(content, "Clear", false) != NULL);
    PS_CHECK(find_label_text(content, "Probe", false) != NULL);

    ps_ui_set_model(&model);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
}

static void check_m17_keyboard(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *input;
    lv_obj_t *toggle;
    lv_obj_t *label;
    lv_obj_t *pad = NULL;
    lv_area_t pad_before;
    lv_area_t pad_after;
    lv_area_t input_before;
    lv_area_t input_after;
    int32_t sw;
    int32_t sh;
    fill_live(&model, false, true);
    fprintf(stderr, "kb start\n");
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(0);
    fprintf(stderr, "kb tab0\n");
    lv_obj_clean(lv_layer_top());
    fprintf(stderr, "kb clean\n");
    ps_ui_build(lv_screen_active(), &model);
    fprintf(stderr, "kb build\n");
    ps_ui_show_screen(PS_SCREEN_ID_console);
    fprintf(stderr, "kb show\n");
    lv_obj_update_layout(ps_shell_content());
    fprintf(stderr, "kb layout1\n");
    content = ps_shell_content();
    input = find_textarea(content);
    PS_CHECK(input != NULL);
    if (!input)
        return;
    toggle = find_label_text(content, LV_SYMBOL_KEYBOARD, false);
    PS_CHECK(toggle != NULL);
    if (!toggle)
        return;
    lv_obj_send_event(lv_obj_get_parent(toggle), LV_EVENT_CLICKED, NULL);
    fprintf(stderr, "kb toggled\n");
    lv_obj_update_layout(content);
    fprintf(stderr, "kb layout2\n");
    PS_CHECK(effectively_visible(input));
    label = find_label_text(content, "Shift", false);
    PS_CHECK(label != NULL);
    if (label) {
        pad = lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(label)));
        lv_obj_get_coords(pad, &pad_before);
        lv_obj_get_coords(input, &input_before);
        sw = lv_display_get_horizontal_resolution(NULL);
        sh = lv_display_get_vertical_resolution(NULL);
        PS_CHECK(pad_before.x1 >= 0 && pad_before.x2 < sw);
        PS_CHECK(pad_before.y1 >= input_before.y2);
        PS_CHECK(pad_before.y2 < sh);
    }
    label = find_label_text(content, "PicoScreen M6b UI connected", true);
    PS_CHECK(label != NULL && !effectively_visible(label));

    click_label_button(content, "Shift");
    fprintf(stderr, "kb shift\n");
    click_label_button(content, "B");
    click_label_button(content, "E");
    click_label_button(content, "D");
    PS_CHECK(strcmp(lv_textarea_get_text(input), "BED") == 0);
    click_label_button(content, "123#");
    click_label_button(content, "_");
    PS_CHECK(strcmp(lv_textarea_get_text(input), "BED_") == 0);
    fprintf(stderr, "kb keys\n");
    lv_obj_update_layout(content);
    fprintf(stderr, "kb layout3\n");
    PS_CHECK(find_label_text(content, "BED_MESH_CALIBRATE", false) != NULL);
    if (pad) {
        lv_obj_get_coords(pad, &pad_after);
        lv_obj_get_coords(input, &input_after);
        PS_CHECK(pad_before.y1 == pad_after.y1);
        PS_CHECK(input_before.y1 == input_after.y1);
        PS_CHECK(input_before.y2 == input_after.y2);
    }
    lv_refr_now(lv_display_get_default());
    fprintf(stderr, "kb refr\n");
    dump_ppm("m17-keyboard", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    lv_obj_clean(lv_layer_top());
}

static int checked_tab_count(lv_obj_t *content) {
    static const char *const NAMES[] = {"Terminal", "Tune", "Calibrate", "Macros"};
    lv_obj_t *bar = NULL;
    int count = 0;
    for (int i = 0; i < 4; i++) {
        lv_obj_t *label = find_label_text(content, NAMES[i], false);
        lv_obj_t *chip = label ? lv_obj_get_parent(label) : NULL;
        if (!chip)
            continue;
        if (!bar)
            bar = lv_obj_get_parent(chip);
        if (lv_obj_has_state(chip, LV_STATE_CHECKED))
            count++;
    }
    (void)bar;
    return count;
}

static void check_m17_console_tabs(void) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *label;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(checked_tab_count(content) == 1);
    label = find_label_text(content, "STATUS", false);
    PS_CHECK(label != NULL && effectively_visible(label));

    click_label_button(content, "Tune");
    lv_obj_update_layout(content);
    PS_CHECK(checked_tab_count(content) == 1);
    PS_CHECK(lv_obj_has_state(lv_obj_get_parent(find_label_text(content, "Tune", false)),
                              LV_STATE_CHECKED));
    PS_CHECK(!lv_obj_has_state(lv_obj_get_parent(find_label_text(content, "Terminal", false)),
                               LV_STATE_CHECKED));
    label = find_label_text(content, "STATUS", false);
    PS_CHECK(label == NULL);
    click_label_button(content, "Macros");
    lv_obj_update_layout(content);
    PS_CHECK(checked_tab_count(content) == 1);
    click_label_button(content, "Terminal");
    lv_obj_update_layout(content);
    PS_CHECK(checked_tab_count(content) == 1);

    click_label_button(content, "Calibrate");
    lv_obj_update_layout(content);
    click_label_button(content, "Input Shaper");
    lv_obj_update_layout(content);
    label = find_label_text(content, "SHAPER_CALIBRATE X", false);
    PS_CHECK(label != NULL && effectively_visible(label));

    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    label = find_label_text(content, "SHAPER_CALIBRATE X", false);
    PS_CHECK(label != NULL && effectively_visible(label));

    click_label_button(content, "Tune");
    lv_obj_update_layout(content);
    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    label = find_label_text(content, "Speed factor", false);
    PS_CHECK(label != NULL && effectively_visible(label));

    ps_console_show_tab(0);
    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    label = find_label_text(content, "Speed factor", false);
    PS_CHECK(label == NULL);
    lv_obj_clean(lv_layer_top());
}

static void check_tab_memory_and_retap(void) {
    ps_ui_model model;
    fill_live(&model, false, true);
    mock_folder_files(&model);
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_print_folders_sync(&model);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_console, 1);
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *cal = find_label_text(ps_shell_content(), "calibration", false);
    PS_CHECK(cal != NULL);
    if (cal) {
        lv_obj_t *card = lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(cal)));
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_shell_content());
    }
    PS_CHECK(strcmp(ps_print_folder_current(), "calibration") == 0);

    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_screen_subtab(PS_SCREEN_ID_console) == 1);
    PS_CHECK(checked_tab_count(ps_shell_content()) == 1);
    lv_obj_t *tune = find_label_text(ps_shell_content(), "Tune", false);
    PS_CHECK(tune != NULL && lv_obj_has_state(lv_obj_get_parent(tune), LV_STATE_CHECKED));
    ps_ui_show_screen(PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_DISPLAY);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_FILES);
    PS_CHECK(strcmp(ps_print_folder_current(), "calibration") == 0);

    ps_ui_tab_root(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_FILES);
    PS_CHECK(strcmp(ps_print_folder_current(), "") == 0);
    PS_CHECK(find_label_text(ps_shell_content(), "calibration", false) != NULL);

    /* Console sub-tab double-tap within 450 ms jumps back to Terminal. */
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *tune_chip = find_label_text(ps_shell_content(), "Tune", false);
    PS_CHECK(tune_chip != NULL);
    if (tune_chip) {
        lv_obj_t *chip = lv_obj_get_parent(tune_chip);
        lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
        lv_obj_send_event(chip, LV_EVENT_CLICKED, NULL);
    }
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_screen_subtab(PS_SCREEN_ID_console) == 0);
    PS_CHECK(checked_tab_count(ps_shell_content()) == 1);
    lv_obj_t *term = find_label_text(ps_shell_content(), "Terminal", false);
    PS_CHECK(term != NULL && lv_obj_has_state(lv_obj_get_parent(term), LV_STATE_CHECKED));
    lv_obj_t *status = find_label_text(ps_shell_content(), "STATUS", false);
    PS_CHECK(status != NULL && effectively_visible(status));

    /* Sidebar re-tap on System jumps from Display subpage to the hub. */
    ps_system_section_set(PS_SYS_DISPLAY);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *shell_root = lv_obj_get_parent(ps_shell_content());
    lv_obj_t *sys_label = find_label_text(shell_root, "System", false);
    PS_CHECK(sys_label != NULL);
    if (sys_label)
        lv_obj_send_event(lv_obj_get_parent(sys_label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_ui_model_get()->active_screen == PS_SCREEN_ID_system);
    PS_CHECK(ps_system_section_current() == PS_SYS_COUNT);
    PS_CHECK(find_label_text(ps_shell_content(), "System Settings", false) != NULL);

    ps_ui_set_screen_subtab(PS_SCREEN_ID_console, 0);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, 0);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_home, 0);
    lv_obj_clean(lv_layer_top());
}

static void check_m21_macros_tab(int32_t w, int32_t h) {
    ps_ui_model model;
    gcode_capture capture = {0};
    lv_obj_t *content;
    lv_obj_t *label;
    fill_live(&model, false, true);
    model.caps.object_count = 2;
    snprintf(model.caps.objects[0], sizeof(model.caps.objects[0]), "%s", "gcode_macro USER_MACRO");
    snprintf(model.caps.objects[1], sizeof(model.caps.objects[1]), "%s", "gcode_macro _INTERNAL");
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(3);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(checked_tab_count(content) == 1);
    label = find_label_text(content, "USER_MACRO", false);
    PS_CHECK(label != NULL && effectively_visible(label));
    PS_CHECK(find_label_text(content, "_INTERNAL", false) == NULL);
    label = find_label_text(content, "STATUS", false);
    PS_CHECK(label == NULL || !effectively_visible(label));
    lv_refr_now(lv_display_get_default());
    dump_ppm("m21-macros", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    click_label_button(content, "Internal macros: Off");
    lv_obj_update_layout(content);
    label = find_label_text(content, "_INTERNAL", false);
    PS_CHECK(label != NULL && effectively_visible(label));
    ps_ui_intent_set_control(true);
    ps_ui_intent_set_sink(sink_capture_gcode, &capture);
    click_label_button(content, "USER_MACRO");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(strcmp(capture.text, "USER_MACRO") == 0);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
}

static void fill_calibration(ps_ui_model *model) {
    ps_calibration *cal = &model->cal;
    memset(cal, 0, sizeof(*cal));
    cal->seen = true;
    cal->bed_mesh_present = true;
    cal->mesh_min_valid = true;
    cal->mesh_max_valid = true;
    cal->mesh_count_valid = true;
    cal->mesh_min_x = 10.0f;
    cal->mesh_min_y = 10.0f;
    cal->mesh_max_x = 246.0f;
    cal->mesh_max_y = 246.0f;
    cal->probe_count_x = 7;
    cal->probe_count_y = 7;
    snprintf(cal->mesh_algorithm, sizeof(cal->mesh_algorithm), "%s", "bicubic");
    cal->input_shaper_present = true;
    cal->shaper_x_valid = true;
    cal->shaper_y_valid = true;
    snprintf(cal->shaper_type_x, sizeof(cal->shaper_type_x), "%s", "mzv");
    snprintf(cal->shaper_type_y, sizeof(cal->shaper_type_y), "%s", "mzv");
    cal->shaper_freq_x = 54.6f;
    cal->shaper_freq_y = 47.0f;
    cal->probe_present = true;
    cal->probe_z_valid = true;
    snprintf(cal->probe_section, sizeof(cal->probe_section), "%s", "load_cell_probe");
    cal->probe_z_offset = 0.0f;
    cal->extruder_present = true;
    snprintf(cal->extruder_control, sizeof(cal->extruder_control), "%s", "mpc");
    cal->bed_present = true;
    snprintf(cal->bed_control, sizeof(cal->bed_control), "%s", "pid");
    cal->bed_pid_valid = true;
    cal->pid_kp = 18.742f;
    cal->pid_ki = 0.289f;
    cal->pid_kd = 304.317f;
}

static void check_m21_calibrate_cfg(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model empty;
    lv_obj_t *content;
    fill_live(&model, false, true);
    fill_calibration(&model);
    model.active_screen = PS_SCREEN_ID_console;
    ps_console_show_tab(2);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    click_label_button(content, "Bed Mesh");
    lv_obj_update_layout(content);
    PS_CHECK(find_label_text(content, "Mesh 10.0,10.0 to 246.0,246.0 mm", true) != NULL);
    click_label_button(content, "Input Shaper");
    lv_obj_update_layout(content);
    PS_CHECK(find_label_text(content, "mzv @ 54.6 Hz", true) != NULL);
    PS_CHECK(find_label_text(content, "mzv @ 47.0 Hz", true) != NULL);
    click_label_button(content, "Probe & Sheets");
    lv_obj_update_layout(content);
    PS_CHECK(find_label_text(content, "Z-offset +0.000 mm", true) != NULL);
    click_label_button(content, "PID / MPC & Level");
    lv_obj_update_layout(content);
    PS_CHECK(find_label_text(content, "printer.cfg control: mpc", false) != NULL);
    PS_CHECK(find_label_text(content, "printer.cfg: pid", true) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m21-calibrate", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    empty = model;
    memset(&empty.cal, 0, sizeof(empty.cal));
    click_label_button(content, "Input Shaper");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &empty);
    ps_ui_show_screen(PS_SCREEN_ID_console);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    click_label_button(content, "Input Shaper");
    lv_obj_update_layout(content);
    PS_CHECK(find_label_text(content, "Not calibrated in printer.cfg", true) != NULL);
    ps_console_show_tab(0);
    lv_obj_clean(lv_layer_top());
}

typedef struct cal_cfg_capture {
    int attempts;
    int sets;
    int fail_at;
    char keys[8][32];
    char values[8][32];
} cal_cfg_capture;

static bool cal_cfg_set(const char *key, const char *value, void *user) {
    cal_cfg_capture *capture = user;
    if (!capture)
        return false;
    capture->attempts++;
    if (capture->fail_at > 0 && capture->attempts == capture->fail_at)
        return false;
    if (capture->sets < 8) {
        snprintf(capture->keys[capture->sets], sizeof(capture->keys[0]), "%s", key ? key : "");
        snprintf(capture->values[capture->sets], sizeof(capture->values[0]), "%s",
                 value ? value : "");
    }
    capture->sets++;
    return true;
}

static bool near_int(int32_t actual, int32_t expected, int32_t tolerance) {
    int32_t diff = actual - expected;
    if (diff < 0)
        diff = -diff;
    return diff <= tolerance;
}

static void cal_logical_target(int32_t index, int32_t w, int32_t h, int32_t *lx, int32_t *ly) {
    static const int32_t pct_x[5] = {15, 85, 85, 15, 50};
    static const int32_t pct_y[5] = {15, 15, 85, 85, 50};
    *lx = (w - 1) * pct_x[index] / 100;
    *ly = (h - 1) * pct_y[index] / 100;
}

static void cal_physical(int32_t rotation, int32_t lx, int32_t ly, int32_t w, int32_t h,
                         int32_t *px, int32_t *py, int32_t *pw, int32_t *ph) {
    if (rotation == 90) {
        *px = h - 1 - ly;
        *py = lx;
        *pw = h;
        *ph = w;
    } else if (rotation == 180) {
        *px = w - 1 - lx;
        *py = h - 1 - ly;
        *pw = w;
        *ph = h;
    } else if (rotation == 270) {
        *px = ly;
        *py = w - 1 - lx;
        *pw = h;
        *ph = w;
    } else {
        *px = lx;
        *py = ly;
        *pw = w;
        *ph = h;
    }
}

static int32_t cal_raw_axis(int32_t origin, int32_t value, int32_t extent) {
    double scaled = (double)value * 4096.0 / (double)(extent - 1);
    return origin + (int32_t)(scaled + 0.5);
}

static void cal_feed_all(int32_t rotation, int32_t w, int32_t h) {
    for (int32_t i = 0; i < 5; i++) {
        int32_t lx, ly, px, py, pw, ph;
        cal_logical_target(i, w, h, &lx, &ly);
        cal_physical(rotation, lx, ly, w, h, &px, &py, &pw, &ph);
        int32_t rx = cal_raw_axis(127, px, pw);
        int32_t ry = cal_raw_axis(91, py, ph);
        ps_calibration_feed(rx, ry, true);
        if (i < 4) {
            ps_calibration_feed(rx, ry, true);
            ps_calibration_feed(rx, ry, false);
        }
    }
}

static void check_cal_cfg_values(const cal_cfg_capture *cfg) {
    PS_CHECK(cfg->attempts == 4 && cfg->sets == 4);
    PS_CHECK(strcmp(cfg->keys[0], "touch.min_x") == 0);
    PS_CHECK(strcmp(cfg->keys[1], "touch.max_x") == 0);
    PS_CHECK(strcmp(cfg->keys[2], "touch.min_y") == 0);
    PS_CHECK(strcmp(cfg->keys[3], "touch.max_y") == 0);
    PS_CHECK(near_int(atoi(cfg->values[0]), 127, 4));
    PS_CHECK(near_int(atoi(cfg->values[1]), 4223, 4));
    PS_CHECK(near_int(atoi(cfg->values[2]), 91, 4));
    PS_CHECK(near_int(atoi(cfg->values[3]), 4187, 4));
}

static void check_m18_calibration(int32_t w, int32_t h) {
    ps_ui_model model;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.rotation = 0;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());

    lv_obj_t *content = ps_shell_content();
    lv_obj_t *label = find_label_text(content, "Calibrate touch", false);
    PS_CHECK(label != NULL);
    if (label)
        lv_obj_send_event(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    PS_CHECK(ps_calibration_active());
    lv_obj_t *layer = ps_ui_layer();
    PS_CHECK(find_label_text(layer, "Touch calibration 1/5", false) != NULL);
    PS_CHECK(find_label_text(layer, "Tap the target", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m18-calibration", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    lv_obj_t *cancel = find_label_text(layer, "Cancel", false);
    PS_CHECK(cancel != NULL);
    if (cancel)
        lv_obj_send_event(lv_obj_get_parent(cancel), LV_EVENT_CLICKED, NULL);
    PS_CHECK(!ps_calibration_active());

    cal_cfg_capture cfg;
    action_capture action;
    memset(&cfg, 0, sizeof(cfg));
    memset(&action, 0, sizeof(action));
    ps_ui_set_cfg_io(NULL, cal_cfg_set, &cfg);
    ps_ui_set_action_observer(capture_action, &action);

    ps_calibration_open();
    PS_CHECK(ps_calibration_active());
    for (int i = 0; i < 5; i++) {
        ps_calibration_feed(500, 500, true);
        ps_calibration_feed(500, 500, false);
    }
    PS_CHECK(ps_calibration_active());
    PS_CHECK(cfg.attempts == 0 && action.calls == 0);
    PS_CHECK(find_label_text(layer, "Touch calibration 1/5", false) != NULL);
    PS_CHECK(find_label_text(layer, "Touch calibration invalid; try again", false) != NULL);
    ps_calibration_close();
    PS_CHECK(!ps_calibration_active());
    lv_obj_clean(lv_layer_top());

    memset(&cfg, 0, sizeof(cfg));
    memset(&action, 0, sizeof(action));
    ps_calibration_open();
    PS_CHECK(ps_calibration_active());
    cal_feed_all(0, w, h);
    PS_CHECK(!ps_calibration_active());
    check_cal_cfg_values(&cfg);
    PS_CHECK(action.calls == 1 && action.action == PS_UI_ACTION_SAVE_CONFIG);
    PS_CHECK(find_label_text(layer, "Touch calibration saved", false) != NULL);

    lv_obj_clean(lv_layer_top());
    model.rotation = 90;
    ps_ui_set_model(&model);
    memset(&cfg, 0, sizeof(cfg));
    memset(&action, 0, sizeof(action));
    ps_calibration_open();
    cal_feed_all(90, w, h);
    PS_CHECK(!ps_calibration_active());
    check_cal_cfg_values(&cfg);
    PS_CHECK(action.calls == 1 && action.action == PS_UI_ACTION_SAVE_CONFIG);

    lv_obj_clean(lv_layer_top());
    model.rotation = 0;
    ps_ui_set_model(&model);
    memset(&cfg, 0, sizeof(cfg));
    cfg.fail_at = 2;
    memset(&action, 0, sizeof(action));
    ps_calibration_open();
    cal_feed_all(0, w, h);
    PS_CHECK(!ps_calibration_active());
    PS_CHECK(cfg.attempts == 2 && cfg.sets == 1);
    PS_CHECK(action.calls == 0);
    PS_CHECK(find_label_text(layer, "Could not save touch calibration", false) != NULL);

    ps_ui_set_cfg_io(NULL, NULL, NULL);
    ps_ui_set_action_observer(NULL, NULL);
    lv_obj_clean(lv_layer_top());
    PS_CHECK(!ps_calibration_active());
    ps_system_section_set(PS_SYS_COUNT);
}

static void check_m19_camera(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.caps.flags &= ~PS_CAP_CAMERA;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_camera_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(find_label_text(layer, "No camera stream configured", false) != NULL);
    PS_CHECK(find_label_text(layer, "Camera", false) == NULL);
    lv_obj_clean(layer);

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.modules &= ~(1u << PS_MODULE_CAMERA);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_camera_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 1);
    PS_CHECK(find_label_text(layer, "Camera disabled", false) != NULL);
    PS_CHECK(find_label_text(layer, "Camera", false) == NULL);
    lv_obj_clean(layer);

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_camera_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Camera", false) != NULL);
    PS_CHECK(find_label_text(layer, "Toolhead", false) != NULL);
    PS_CHECK(find_label_text(layer, "Overview", false) != NULL);
    PS_CHECK(find_label_text(layer, "No live stream configured", false) != NULL);
    PS_CHECK(find_label_text(layer, "Timelapse: On", false) != NULL);
    PS_CHECK(find_label_text(layer, "Zoom 1x", false) != NULL);
    PS_CHECK(find_label_text(layer, "Rotate: Off", false) != NULL);
    PS_CHECK(find_label_text(layer, "Flip: Off", false) != NULL);
    PS_CHECK(find_label_text(layer, "Mirror: Off", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m19-camera", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    click_label_button(layer, "Overview");
    click_label_button(layer, "Toolhead");
    click_label_button(layer, "Timelapse: On");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Timelapse: Off", false) != NULL);
    click_label_button(layer, "Capture frame");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Enable timelapse first", false) != NULL);
    PS_CHECK(find_label_text(layer, "Frames captured: 0", false) != NULL);
    PS_CHECK(find_label_text(layer, "Captured frame", true) == NULL);

    click_label_button(layer, "Timelapse: Off");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Timelapse: On", false) != NULL);
    click_label_button(layer, "Capture frame");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Captured frame 1", true) != NULL);
    click_label_button(layer, "Capture frame");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Captured frame 2", true) != NULL);
    click_label_button(layer, "Reset frames");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Frames captured: 0", false) != NULL);
    PS_CHECK(find_label_text(layer, "Captured frame", true) == NULL);

    click_label_button(layer, "Zoom 1x");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Zoom 2x", false) != NULL);
    click_label_button(layer, "Zoom 2x");
    click_label_button(layer, "Zoom 4x");
    click_label_button(layer, "Zoom 8x");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Zoom 1x", false) != NULL);
    click_label_button(layer, "Rotate: Off");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Rotate: On", false) != NULL);
    click_label_button(layer, "Flip: Off");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Flip: On", false) != NULL);
    click_label_button(layer, "Mirror: Off");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Mirror: On", false) != NULL);
    click_label_button(layer, "Refresh");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "No live stream configured - refresh 1", false) != NULL);
    PS_CHECK(find_label_text(layer, "Refresh requested", false) != NULL);

    click_label_button(layer, "Close");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Camera", false) == NULL);
    lv_obj_clean(layer);

    ps_modal_camera_open(layer, ps_ui_ctx_get());
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Timelapse: On", false) != NULL);
    PS_CHECK(find_label_text(layer, "Zoom 1x", false) != NULL);
    PS_CHECK(find_label_text(layer, "Rotate: Off", false) != NULL);
    PS_CHECK(find_label_text(layer, "Frames captured: 0", false) != NULL);
    lv_obj_clean(layer);

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    layer = ps_ui_layer();
    lv_obj_t *cam_label = find_label_text(ps_shell_content(), "Camera", false);
    PS_CHECK(cam_label != NULL);
    if (cam_label)
        lv_obj_send_event(lv_obj_get_parent(cam_label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Camera", false) != NULL);
    PS_CHECK(find_label_text(layer, "No live stream configured", false) != NULL);
    lv_obj_clean(lv_layer_top());
}

#if PS_TIER_ID >= 3
static void check_spools_toolbar_label_inside(lv_obj_t *content, const char *text) {
    lv_obj_t *label = find_label_text(content, text, false);
    PS_CHECK(label != NULL);
    if (!label)
        return;
    lv_obj_t *widget = lv_obj_get_parent(label);
    lv_area_t widget_area;
    lv_area_t label_area;
    lv_area_t content_area;
    lv_obj_get_coords(widget, &widget_area);
    lv_obj_get_coords(label, &label_area);
    lv_obj_get_coords(content, &content_area);
    PS_CHECK(widget_area.x1 >= content_area.x1);
    PS_CHECK(widget_area.x2 <= content_area.x2);
    PS_CHECK(widget_area.y1 >= content_area.y1);
    PS_CHECK(widget_area.y2 <= content_area.y2);
    PS_CHECK(label_area.x2 <= content_area.x2);
    PS_CHECK(lv_obj_get_width(label) > 0 && lv_obj_get_height(label) > 0);
}

static void check_m19_spools_toolbar(int32_t w, int32_t h) {
    ps_ui_model toolbar;
    ps_ui_model saved = *ps_ui_model_get();
    gcode_capture cap;
    lv_obj_t *layer;
    static const char *const toolbar_labels[] = {
        "Toolheads", "Spoolman", "Auto-Fit", "List", "2x2",
        "4x2",       "S1 (T0)",  "Dryer",    "Path", "MMU",
    };
    static const char *const drying_labels[] = {"Drying 55C", "Path", "MMU", "S1 (T0)"};

    fill_live(&toolbar, false, true);
    toolbar.active_screen = PS_SCREEN_ID_spools;
    toolbar.caps.flags |= PS_CAP_DRYER | PS_CAP_MMU | PS_CAP_AFC;
    toolbar.toolheads = 2;
    memset(&toolbar.spools, 0, sizeof(toolbar.spools));
    toolbar.spools.enabled = true;
    toolbar.spools.available = true;
    toolbar.spools.active_id = 1;
    toolbar.spools.lane_count = 2;
    for (uint8_t i = 0; i < toolbar.spools.lane_count; i++) {
        ps_tool_lane *lane = &toolbar.spools.lanes[i];
        lane->index = i;
        lane->spool_id = (int32_t)i + 1;
        snprintf(lane->material, sizeof(lane->material), "%s", i == 0 ? "PLA" : "PETG");
        lane->color_rgb = i == 0 ? 0x2563EBu : 0xF59E0Bu;
        lane->remaining_pct = 75.0f;
        lane->present = true;
    }
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &toolbar);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    dump_ppm("m19-spools-toolbar", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    for (size_t i = 0; i < sizeof(toolbar_labels) / sizeof(toolbar_labels[0]); i++)
        check_spools_toolbar_label_inside(ps_shell_content(), toolbar_labels[i]);

    ps_ui_intent_set_control(true);
    memset(&cap, 0, sizeof(cap));
    ps_ui_intent_set_sink(sink_capture_gcode, &cap);
    click_label_button(ps_shell_content(), "Dryer");
    layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    click_label_button(layer, "PETG/TPU 55C 6h");
    click_label_button(layer, "Start");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_GCODE);
    advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    for (size_t i = 0; i < sizeof(drying_labels) / sizeof(drying_labels[0]); i++)
        check_spools_toolbar_label_inside(ps_shell_content(), drying_labels[i]);

    click_label_button(ps_shell_content(), "Drying 55C");
    lv_obj_update_layout(layer);
    click_label_button(layer, "Stop dryer");
    lv_obj_update_layout(layer);
    advance_ms(20);
    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());

    ps_ui_build(lv_screen_active(), &saved);
    ps_ui_show_screen(saved.active_screen);
}
#endif

static void check_m19_dryer(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model off;
    gcode_capture cap;
    lv_obj_t *layer;

    ps_modal_dryer_reset();
    fill_live(&model, false, true);
    model.caps.flags |= PS_CAP_DRYER;
    model.active_screen = PS_SCREEN_ID_home;

    off = model;
    off.caps.flags &= ~PS_CAP_DRYER;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_dryer_open(layer);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "No filament dryer configured", false) != NULL);
    PS_CHECK(find_label_text(layer, "Filament Dryer", false) == NULL);
    lv_obj_clean(layer);

    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_intent_set_control(true);
    memset(&cap, 0, sizeof(cap));
    ps_ui_intent_set_sink(sink_capture_gcode, &cap);
    ps_modal_dryer_open(layer);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Filament Dryer", false) != NULL);
    PS_CHECK(find_label_text(layer, "PLA 45C 4h", false) != NULL);
    PS_CHECK(find_label_text(layer, "PETG/TPU 55C 6h", false) != NULL);
    PS_CHECK(find_label_text(layer, "ABS/ASA 65C 6h", false) != NULL);
    PS_CHECK(find_label_text(layer, "PA/PC 75C 8h", false) != NULL);
    PS_CHECK(find_label_text(layer, "Start", false) != NULL);
    PS_CHECK(find_label_text(layer, "Cancel", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m19-dryer", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    click_label_button(layer, "PETG/TPU 55C 6h");
    click_label_button(layer, "Start");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(cap.text, "DRYER_START TEMP=55 DURATION=360") == 0);
    PS_CHECK(find_label_text(layer, "Filament Dryer started: PETG/TPU (55C - 6h)", false) != NULL);
    PS_CHECK(find_label_text(layer, "Filament Dryer", false) == NULL);
    PS_CHECK(ps_modal_dryer_is_drying());
    PS_CHECK(ps_modal_dryer_temp_c() == 55);
    advance_ms(20);

    ps_modal_dryer_open(layer);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Filament Dryer", false) != NULL);
    PS_CHECK(find_label_text(layer, "Drying PETG/TPU", false) != NULL);
    PS_CHECK(find_label_text(layer, "Stop dryer", false) != NULL);
    PS_CHECK(find_label_text(layer, "PLA 45C 4h", false) == NULL);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Filament Dryer", false) == NULL);
    PS_CHECK(ps_modal_dryer_is_drying());

    ps_modal_dryer_open(layer);
    lv_obj_update_layout(layer);
    click_label_button(layer, "Stop dryer");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 2 && cap.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(cap.text, "DRYER_STOP") == 0);
    PS_CHECK(find_label_text(layer, "Filament Dryer stopped", false) != NULL);
    PS_CHECK(!ps_modal_dryer_is_drying());
    PS_CHECK(ps_modal_dryer_temp_c() == 0);
    PS_CHECK(find_label_text(layer, "Filament Dryer", false) == NULL);
    advance_ms(20);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());

#if PS_TIER_ID >= 3
    check_m19_spools_toolbar(w, h);
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    lv_refr_now(lv_display_get_default());
    dump_ppm("m19-dryer-spools", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    PS_CHECK(find_label_text(ps_shell_content(), "Dryer", false) != NULL);

    ps_ui_intent_set_control(true);
    memset(&cap, 0, sizeof(cap));
    ps_ui_intent_set_sink(sink_capture_gcode, &cap);
    click_label_button(ps_shell_content(), "Dryer");
    layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Filament Dryer", false) != NULL);
    click_label_button(layer, "Start");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_GCODE);
    PS_CHECK(strcmp(cap.text, "DRYER_START TEMP=45 DURATION=240") == 0);
    PS_CHECK(find_label_text(layer, "Filament Dryer started: PLA (45C - 4h)", false) != NULL);
    advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(find_label_text(ps_shell_content(), "Drying 45C", false) != NULL);

    click_label_button(ps_shell_content(), "Drying 45C");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Stop dryer", false) != NULL);
    click_label_button(layer, "Stop dryer");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 2 && strcmp(cap.text, "DRYER_STOP") == 0);
    advance_ms(20);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(find_label_text(ps_shell_content(), "Dryer", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "Drying 45C", false) == NULL);

    ps_ui_intent_set_sink(NULL, NULL);
    ps_ui_intent_set_control(false);
    ps_modal_dryer_reset();
    lv_obj_clean(lv_layer_top());

    off = model;
    off.caps.flags &= ~PS_CAP_DRYER;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(find_label_text(ps_shell_content(), "Dryer", false) == NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "Drying 45C", false) == NULL);
    lv_obj_clean(lv_layer_top());
#endif
    ps_modal_dryer_reset();
}

static void mock_usb_files(ps_ui_model *model) {
    static const char *const names[] = {"USB_Benchy.gcode", "USB_Cube.gcode"};
    static const char *const paths[] = {"usb/USB_Benchy.gcode", "usb/USB_Cube.gcode"};
    model->usb_present = true;
    snprintf(model->usb_mount, sizeof(model->usb_mount), "%s", "/media/usb0");
    model->usb_file_count = 2;
    for (uint8_t i = 0; i < model->usb_file_count; i++) {
        snprintf(model->usb_files[i].name, sizeof(model->usb_files[i].name), "%s", names[i]);
        snprintf(model->usb_files[i].path, sizeof(model->usb_files[i].path), "%s", paths[i]);
        snprintf(model->usb_files[i].filament_type, sizeof(model->usb_files[i].filament_type), "%s",
                 "PLA");
        model->usb_files[i].size = 480000u + (uint64_t)i * 1000u;
        model->usb_files[i].modified = 1700000000 + (int64_t)i * 100;
        model->usb_files[i].minutes = 22u + (uint32_t)i;
        model->usb_files[i].grams = 42.0f + (float)i;
    }
}

static void check_quick_action_geometry(lv_obj_t *content, lv_obj_t *banner_box,
                                        lv_obj_t *quick_card, const char *text) {
    lv_obj_t *label = find_label_text(content, text, false);
    PS_CHECK(label != NULL);
    if (!label)
        return;
    lv_obj_t *button = lv_obj_get_parent(label);
    lv_area_t label_area;
    lv_area_t button_area;
    lv_area_t card_area;
    lv_area_t banner_area;
    lv_area_t content_area;
    lv_obj_get_coords(label, &label_area);
    lv_obj_get_coords(button, &button_area);
    lv_obj_get_coords(quick_card, &card_area);
    lv_obj_get_coords(banner_box, &banner_area);
    lv_obj_get_coords(content, &content_area);
    PS_CHECK(!lv_obj_is_hidden(label) && !lv_obj_is_hidden(button));
    PS_CHECK(lv_obj_get_width(label) > 0 && lv_obj_get_height(label) > 0);
    PS_CHECK(lv_obj_get_width(button) > 0 && lv_obj_get_height(button) > 0);
    PS_CHECK(button_area.x1 >= card_area.x1 && button_area.x2 <= card_area.x2);
    PS_CHECK(button_area.y1 >= card_area.y1 && button_area.y2 <= card_area.y2);
    PS_CHECK(label_area.x1 >= button_area.x1 && label_area.x2 <= button_area.x2);
    PS_CHECK(label_area.y1 >= button_area.y1 && label_area.y2 <= button_area.y2);
    PS_CHECK(label_area.x1 >= card_area.x1 && label_area.x2 <= card_area.x2);
    PS_CHECK(label_area.y1 >= card_area.y1 && label_area.y2 <= card_area.y2);
    PS_CHECK(button_area.y1 >= banner_area.y2);
    PS_CHECK(label_area.y1 >= banner_area.y2);
    PS_CHECK(button_area.x1 >= content_area.x1 && button_area.x2 <= content_area.x2);
    PS_CHECK(label_area.x1 >= content_area.x1 && label_area.x2 <= content_area.x2);
}

static void check_m19_usb(int32_t w, int32_t h) {
    static const char *const banner_text = "USB drive connected - tap to view files";
    ps_ui_model model;
    ps_ui_model empty;
    ps_ui_model off;
    lv_obj_t *layer;

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_print;
    mock_usb_files(&model);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    ps_usb_banner_reset();
    lv_obj_clean(lv_layer_top());
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(find_label_text(ps_shell_content(), "USB", false) != NULL);

    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_USB);
    PS_CHECK(find_label_text(ps_shell_content(), "USB drive", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "/media/usb0", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "USB_Benchy.gcode", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "USB_Cube.gcode", false) != NULL);
    PS_CHECK(count_label_text(ps_shell_content(), "Print", false) == 0);
    PS_CHECK(count_label_text(ps_shell_content(), "Copy to Internal", false) == 0);
    PS_CHECK(count_buttons(tile_card_for_label(ps_shell_content(), "USB_Benchy.gcode")) == 0);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m19-usb", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    empty = model;
    empty.usb_file_count = 0;
    ps_ui_set_model(&empty);
    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(find_label_text(ps_shell_content(), "No files on USB drive", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m19-usb-empty", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    off = model;
    off.usb_present = false;
    ps_ui_set_model(&off);
    ps_print_show_tab(PS_PRINT_TAB_USB);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_FILES);
    PS_CHECK(find_label_text(ps_shell_content(), "USB", false) == NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "Files", false) != NULL);

    lv_obj_clean(lv_layer_top());
    ps_usb_banner_reset();
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    layer = ps_ui_layer();
    PS_CHECK(find_label_text(ps_shell_content(), banner_text, false) == NULL);
    ps_ui_set_model(&model);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *content = ps_shell_content();
    PS_CHECK(find_label_text(layer, banner_text, false) == NULL);
    PS_CHECK(find_label_text(content, banner_text, false) != NULL);
    lv_obj_t *banner = find_label_text(content, banner_text, false);
    if (banner)
        lv_obj_send_event(lv_obj_get_parent(banner), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(ps_print_tab() == PS_PRINT_TAB_USB);
    PS_CHECK(find_label_text(ps_shell_content(), "USB drive", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), banner_text, false) == NULL);

    ps_usb_banner_reset();
    ps_ui_set_model(&off);
    ps_ui_set_model(&model);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    banner = find_label_text(content, banner_text, false);
    PS_CHECK(banner != NULL);
    lv_obj_clean(layer);
    lv_obj_update_layout(content);
    PS_CHECK(find_label_text(content, banner_text, false) != NULL);
    advance_ms(5100);
    PS_CHECK(find_label_text(content, banner_text, false) == NULL);

    ps_usb_banner_reset();
    ps_print_show_tab(PS_PRINT_TAB_FILES);
    lv_obj_clean(lv_layer_top());
    fill_live(&model, false, true);
    model.caps.flags |= PS_CAP_CAMERA;
    model.modules |= (1u << PS_MODULE_CAMERA);
    model.active_screen = PS_SCREEN_ID_home;
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    mock_usb_files(&model);
    ps_ui_set_model(&model);
    content = ps_shell_content();
    lv_obj_update_layout(content);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m19-usb-home", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    lv_obj_t *home_banner = find_label_text(content, banner_text, false);
    lv_obj_t *move = find_label_text(content, "Move / Home", false);
    lv_obj_t *preheat = find_label_text(content, "Preheat", false);
    lv_obj_t *camera = find_label_text(content, "Camera", false);
    PS_CHECK(home_banner != NULL);
    PS_CHECK(move != NULL);
    PS_CHECK(preheat != NULL);
    PS_CHECK(camera != NULL);
    PS_CHECK(find_label_text(ps_ui_layer(), banner_text, false) == NULL);
    if (home_banner && move && preheat && camera) {
        lv_obj_t *banner_box = lv_obj_get_parent(home_banner);
        lv_obj_t *quick_card =
            lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(lv_obj_get_parent(move))));
        lv_area_t banner_area;
        lv_area_t card_area;
        lv_obj_get_coords(banner_box, &banner_area);
        lv_obj_get_coords(quick_card, &card_area);
        PS_CHECK(banner_area.y2 <= card_area.y1);
        PS_CHECK(banner_area.x2 < card_area.x1 || card_area.x2 < banner_area.x1 ||
                 banner_area.y2 < card_area.y1 || card_area.y2 < banner_area.y1);
        PS_CHECK(lv_obj_get_width(home_banner) > 0 && lv_obj_get_height(home_banner) > 0);
        check_quick_action_geometry(content, banner_box, quick_card, "Move / Home");
        check_quick_action_geometry(content, banner_box, quick_card, "Preheat");
        check_quick_action_geometry(content, banner_box, quick_card, "Camera");
    }
    lv_obj_clean(ps_ui_layer());
    lv_obj_update_layout(content);
    PS_CHECK(find_label_text(content, banner_text, false) != NULL);
    advance_ms(5100);
    PS_CHECK(find_label_text(content, banner_text, false) == NULL);

    ps_usb_banner_reset();
    lv_obj_clean(lv_layer_top());
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
}

static void check_m19_chamber(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model off;
    lv_obj_t *layer;

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(find_label_text(ps_shell_content(), "CHAMBER", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "38\xC2\xB0", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m19-chamber", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_temp(layer, ps_ui_ctx_get(), "Chamber", PS_HEATER_CHAMBER, 40);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Chm", false) != NULL);
    PS_CHECK(find_label_text(layer, "T0", false) != NULL);
    PS_CHECK(find_label_text(layer, "Bed", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m19-chamber-modal", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(ps_temp_open_dialog == NULL);

    off = model;
    off.caps.flags &= ~PS_CAP_CHAMBER;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    PS_CHECK(find_label_text(ps_shell_content(), "CHAMBER", false) == NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "MOTORS", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "TOOLHEAD", false) != NULL);
    PS_CHECK(find_label_text(ps_shell_content(), "BED", false) != NULL);

    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_modal_temp(layer, ps_ui_ctx_get(), "Chamber", PS_HEATER_CHAMBER, 40);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Chm", false) == NULL);
    PS_CHECK(find_label_text(layer, "T0", false) != NULL);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(ps_temp_open_dialog == NULL);

    lv_obj_clean(lv_layer_top());
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
}

static void check_m21_guide_tour(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *layer;
    static const char *const titles[] = {"Quick Controls & Graph", "Smart Navigation",
                                         "Power Shortcuts", "Safety & Sleep"};

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    if (ps_wizard_active())
        ps_wizard_close();
    if (ps_guide_tour_active())
        ps_guide_tour_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);

    PS_CHECK(!ps_guide_tour_active());
    PS_CHECK(ps_guide_tour_open(layer));
    PS_CHECK(ps_guide_tour_active());
    PS_CHECK(ps_guide_tour_slide() == 0);
    for (int32_t i = 0; i < 4; i++) {
        char progress[16];
        char tag[48];
        ps_guide_tour_show_slide(i);
        PS_CHECK(ps_guide_tour_slide() == i);
        lv_obj_update_layout(layer);
        snprintf(progress, sizeof(progress), "%d/4", (int)i + 1);
        PS_CHECK(find_label_text(layer, "Tips & Tricks", false) != NULL);
        PS_CHECK(find_label_text(layer, progress, false) != NULL);
        PS_CHECK(find_label_text(layer, titles[i], false) != NULL);
        lv_refr_now(lv_display_get_default());
        snprintf(tag, sizeof(tag), "m21-guide-tour-%d", (int)i + 1);
        dump_ppm(tag, w, h);
        PS_CHECK(distinct_colors(w, h) >= 3);
    }
    ps_guide_tour_show_slide(99);
    PS_CHECK(ps_guide_tour_slide() == 3);
    ps_guide_tour_show_slide(-4);
    PS_CHECK(ps_guide_tour_slide() == 0);
    ps_guide_tour_close();
    lv_obj_update_layout(layer);
    PS_CHECK(!ps_guide_tour_active());
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
}

static void check_m21_wizard_finish_tour(void) {
    ps_ui_model model;
    lv_obj_t *layer;

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    if (ps_wizard_active())
        ps_wizard_close();
    if (ps_guide_tour_active())
        ps_guide_tour_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    layer = ps_ui_layer();
    lv_obj_clean(layer);

    ps_wizard_guide_reset();
    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(5);
    PS_CHECK(ps_wizard_step() == 5);
    PS_CHECK(ps_wizard_guide_enabled());
    lv_obj_update_layout(layer);
    lv_obj_t *finish = find_label_text(layer, LV_SYMBOL_OK " Finish & Save", false);
    PS_CHECK(finish != NULL);
    if (finish)
        lv_obj_send_event(lv_obj_get_parent(finish), LV_EVENT_CLICKED, NULL);
    advance_ms(20);
    PS_CHECK(!ps_wizard_active());
    PS_CHECK(ps_guide_tour_active());
    PS_CHECK(ps_guide_tour_slide() == 0);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "1/4", false) != NULL);
    PS_CHECK(find_label_text(layer, "Quick Controls & Graph", false) != NULL);
    ps_guide_tour_close();
    lv_obj_update_layout(layer);
    PS_CHECK(!ps_guide_tour_active());
    lv_obj_clean(lv_layer_top());
}

static void check_m21_wizard_job_notice(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model off;
    lv_obj_t *layer;
    lv_obj_t *notice;

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    if (ps_wizard_active())
        ps_wizard_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);

    off = model;
    off.caps.flags &= ~PS_CAP_JOB_QUEUE;
    off.modules &= ~(1u << PS_MODULE_JOB_QUEUE);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &off);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(5);
    layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    notice = find_label_text(layer, "Job Queue disabled in moonraker.conf", true);
    PS_CHECK(notice != NULL && effectively_visible(notice));
    if (notice) {
        lv_area_t label_area;
        lv_area_t layer_area;
        lv_obj_get_coords(notice, &label_area);
        lv_obj_get_coords(layer, &layer_area);
        PS_CHECK(label_area.x1 >= layer_area.x1 && label_area.x2 <= layer_area.x2);
        PS_CHECK(label_area.y1 >= layer_area.y1 && label_area.y2 <= layer_area.y2);
        PS_CHECK(lv_obj_get_width(notice) > 0 && lv_obj_get_height(notice) > 0);
    }
    lv_refr_now(lv_display_get_default());
    dump_ppm("m21-wizard-job-notice", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    ps_wizard_close();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(5);
    lv_obj_update_layout(ps_ui_layer());
    PS_CHECK(find_label_text(ps_ui_layer(), "Job Queue disabled in moonraker.conf", true) == NULL);
    ps_wizard_close();
    lv_obj_clean(lv_layer_top());
}

#if PS_TIER_ID >= 3
typedef struct spool_pick_capture {
    int calls;
    uint32_t id;
    char name[PS_SPOOL_NAME_MAX];
} spool_pick_capture;

static void spool_pick_test_cb(const ps_spool *spool, void *user) {
    spool_pick_capture *capture = user;
    if (!capture)
        return;
    capture->calls++;
    capture->id = spool ? spool->id : 0;
    snprintf(capture->name, sizeof(capture->name), "%s", spool ? spool->name : "");
}

static void check_m21_spools_pick(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_ui_model offline;
    ps_ui_model empty;
    spool_pick_capture capture = {0};
    lv_obj_t *layer;
    lv_obj_t *title;
    lv_obj_t *row;
    lv_obj_t *swatch;

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.spools.enabled = true;
    model.spools.available = true;
    PS_CHECK(model.spools.spool_count >= 2);
    if (model.spools.spool_count >= 2) {
        model.spools.spools[1].remaining_g = 0.0f;
        model.spools.spools[1].remaining_pct = 42.0f;
    }
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spools_pick_open(layer, ps_ui_ctx_get(), spool_pick_test_cb, &capture);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Quick-Pick from Spoolman", false) != NULL);
    title = find_label_text(layer, "#1 Galaxy Black", false);
    PS_CHECK(title != NULL);
    PS_CHECK(find_label_text(layer, "742 g", false) != NULL);
    PS_CHECK(find_label_text(layer, "42%", false) != NULL);
    row = title ? lv_obj_get_parent(title) : NULL;
    PS_CHECK(row != NULL && lv_obj_get_child_count(row) >= 4);
    swatch = row ? lv_obj_get_child(row, 0) : NULL;
    PS_CHECK(swatch != NULL);
    if (swatch) {
        PS_CHECK(lv_obj_get_width(swatch) == 20 && lv_obj_get_height(swatch) == 20);
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(swatch, LV_PART_MAIN),
                             lv_color_make(0x1C, 0x1C, 0x1E)));
    }
    lv_refr_now(lv_display_get_default());
    dump_ppm("m21-spools-pick", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    if (row)
        lv_obj_send_event(row, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(layer);
    PS_CHECK(capture.calls == 1);
    PS_CHECK(capture.id == 1);
    PS_CHECK(strcmp(capture.name, "Galaxy Black") == 0);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    offline = model;
    offline.spools.available = false;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &offline);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spools_pick_open(layer, ps_ui_ctx_get(), spool_pick_test_cb, &capture);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Spoolman offline", false) != NULL);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    empty = offline;
    empty.spools.enabled = true;
    empty.spools.available = true;
    empty.spools.spool_count = 0;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &empty);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spools_pick_open(layer, ps_ui_ctx_get(), spool_pick_test_cb, &capture);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "No spools in Spoolman", false) != NULL);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);

    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    lv_obj_clean(lv_layer_top());
}

static void check_m21_spools_remaining(int32_t w, int32_t h) {
    ps_ui_model model;
    ps_spool_host_slot slot;
    ps_spool spool;
    float grams = -1.0f;
    float total = -1.0f;
    float g_per_m;
    lv_obj_t *layer;
    lv_obj_t *caption;
    lv_obj_t *row;
    lv_obj_t *minus;
    lv_obj_t *plus;
    lv_obj_t *g_button;
    lv_obj_t *m_button;
    lv_obj_t *input;

    g_per_m = ps_spools_remaining_grams_per_m("PLA");
    PS_CHECK(float_near(g_per_m, 100.0f * 0.0240528f * 1.24f, 0.001f));
    PS_CHECK(float_near(g_per_m, 2.9825f, 0.01f));
    PS_CHECK(float_near(ps_spools_remaining_grams_per_m(NULL), g_per_m, 0.001f));

    memset(&slot, 0, sizeof(slot));
    memset(&spool, 0, sizeof(spool));
    slot.total_g = 1000.0f;
    spool.remaining_g = 742.0f;
    spool.remaining_pct = 74.2f;
    ps_spools_remaining_derive(&slot, &spool, &grams, &total);
    PS_CHECK(float_near(grams, 742.0f, 0.01f));
    PS_CHECK(float_near(total, 1000.0f, 0.1f));
    spool.remaining_g = 0.0f;
    spool.remaining_pct = 35.0f;
    ps_spools_remaining_derive(&slot, &spool, &grams, &total);
    PS_CHECK(float_near(grams, 350.0f, 0.01f));
    PS_CHECK(float_near(total, 1000.0f, 0.01f));

    ps_spools_remaining_set_values(742.0f, 1000.0f);
    PS_CHECK(ps_spools_remaining_pct() == 74);
    ps_spools_remaining_set_values(2000.0f, 1000.0f);
    PS_CHECK(ps_spools_remaining_pct() == 100);
    ps_spools_remaining_set_values(-5.0f, 1000.0f);
    PS_CHECK(ps_spools_remaining_pct() == 0);
    ps_spools_remaining_set_values(500.0f, 0.0f);
    PS_CHECK(ps_spools_remaining_total_g() > 999.0f);
    PS_CHECK(ps_spools_remaining_pct() == 50);

    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.toolheads = 1;
    model.spools.lane_count = 0;
    model.spools.enabled = true;
    model.spools.available = true;
    model.spools.spool_count = 1;
    memset(&model.spools.spools[0], 0, sizeof(model.spools.spools[0]));
    model.spools.spools[0].id = 1;
    snprintf(model.spools.spools[0].name, sizeof(model.spools.spools[0].name), "%s", "Test PLA");
    snprintf(model.spools.spools[0].material, sizeof(model.spools.spools[0].material), "%s", "PLA");
    model.spools.spools[0].color_rgb = 0x1E88E5u;
    model.spools.spools[0].remaining_g = 742.0f;
    model.spools.spools[0].remaining_pct = 74.2f;
    model.spools.active_id = 1;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    ps_spools_host_reset();
    ps_spools_host_sync(&model.spools, model.toolheads, true);
    layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_spool_editor_open_slot(layer, ps_ui_ctx_get(), 0);
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Spool editor", false) != NULL);

    caption = find_label_text(layer, "REMAINING", false);
    PS_CHECK(caption != NULL);
    row = caption ? lv_obj_get_parent(caption) : NULL;
    PS_CHECK(row != NULL);
    minus = find_label_text(row, "-", false);
    plus = find_label_text(row, "+", false);
    g_button = find_label_text(row, "g", false);
    m_button = find_label_text(row, "m", false);
    input = find_textarea(row);
    PS_CHECK(minus != NULL && plus != NULL);
    PS_CHECK(g_button != NULL && m_button != NULL);
    PS_CHECK(input != NULL);
    if (!row || !minus || !plus || !g_button || !m_button || !input)
        return;
    PS_CHECK(strcmp(lv_textarea_get_text(input), "742") == 0);

    lv_obj_send_event(lv_obj_get_parent(plus), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 752.0f, 0.01f));
    PS_CHECK(strcmp(lv_textarea_get_text(input), "752") == 0);
    lv_obj_send_event(lv_obj_get_parent(minus), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 742.0f, 0.01f));
    PS_CHECK(strcmp(lv_textarea_get_text(input), "742") == 0);

    lv_obj_send_event(lv_obj_get_parent(m_button), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 742.0f, 0.01f));
    PS_CHECK(lv_obj_has_state(lv_obj_get_parent(m_button), LV_STATE_CHECKED));
    PS_CHECK(strcmp(lv_textarea_get_text(input), "742") != 0);
    PS_CHECK(float_near(strtof(lv_textarea_get_text(input), NULL), 742.0f / g_per_m, 0.11f));
    lv_obj_send_event(lv_obj_get_parent(plus), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 742.0f + g_per_m, 0.01f));
    PS_CHECK(float_near(strtof(lv_textarea_get_text(input), NULL), 742.0f / g_per_m + 1.0f, 0.11f));
    lv_obj_send_event(lv_obj_get_parent(minus), LV_EVENT_CLICKED, NULL);
    PS_CHECK(float_near(ps_spools_remaining_grams(), 742.0f, 0.01f));

    lv_refr_now(lv_display_get_default());
    dump_ppm("m21-spools-remaining", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(lv_obj_get_child_count(layer) == 0);
    lv_obj_clean(lv_layer_top());
    ps_spools_host_reset();
}

static void seed_update_component(ps_update_component *component, const char *name,
                                  const char *current, const char *remote, ps_update_state state) {
    memset(component, 0, sizeof(*component));
    snprintf(component->name, sizeof(component->name), "%s", name);
    snprintf(component->current, sizeof(component->current), "%s", current);
    snprintf(component->remote, sizeof(component->remote), "%s", remote);
    component->state = state;
    component->commits_behind = state == PS_UPDATE_AVAILABLE ? 4u : 0u;
}

static int check_update_button_labels(lv_obj_t *obj, const char *text) {
    int count = 0;
    if (!obj)
        return 0;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char *label_text = lv_label_get_text(obj);
        if (label_text && strcmp(label_text, text) == 0) {
            lv_obj_t *button = lv_obj_get_parent(obj);
            const lv_font_t *font = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
            lv_point_t size = {0, 0};
            lv_area_t la;
            lv_area_t ba;
            PS_CHECK(button != NULL);
            PS_CHECK(font != NULL);
            if (button && font) {
                lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                lv_obj_get_coords(obj, &la);
                lv_obj_get_coords(button, &ba);
                int32_t lw = la.x2 - la.x1 + 1;
                int32_t lh = la.y2 - la.y1 + 1;
                int32_t bw = ba.x2 - ba.x1 + 1;
                int32_t bh = ba.y2 - ba.y1 + 1;
                int32_t line_h = lv_font_get_line_height(font);
                PS_CHECK(size.x > 0 && size.y > 0);
                PS_CHECK(lw >= size.x);
                PS_CHECK(bw >= size.x);
                PS_CHECK(lh <= line_h + 2);
                PS_CHECK(lh <= size.y + 2);
                PS_CHECK(bh >= line_h);
                PS_CHECK(la.x1 >= ba.x1 && la.x2 <= ba.x2);
                PS_CHECK(la.y1 >= ba.y1 && la.y2 <= ba.y2);
            }
            count++;
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        count += check_update_button_labels(lv_obj_get_child(obj, (int32_t)i), text);
    return count;
}

static void check_m21_system_updates(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *layer;

    fill_live(&model, false, true);
    memset(&model.updates, 0, sizeof(model.updates));
    model.updates.enabled = true;
    model.updates.available = true;
    model.updates.count = 5;
    seed_update_component(&model.updates.components[0], "klipper", "v0.12.0", "v0.13.0",
                          PS_UPDATE_AVAILABLE);
    seed_update_component(&model.updates.components[1], "moonraker", "v0.9.1", "v0.9.2",
                          PS_UPDATE_AVAILABLE);
    seed_update_component(&model.updates.components[2], "system", "2026.11.2", "2026.11.2",
                          PS_UPDATE_UP_TO_DATE);
    seed_update_component(&model.updates.components[3], "fluidd", "v1.30.0", "v1.30.0",
                          PS_UPDATE_UP_TO_DATE);
    seed_update_component(&model.updates.components[4], "klipperscreen", "v0.1.0", "v0.1.0",
                          PS_UPDATE_UP_TO_DATE);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_UPDATES);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();

    PS_CHECK(find_label_text(content, "Updates Available", false) != NULL);
    PS_CHECK(find_label_text(content, "Up to Date", false) != NULL);
    PS_CHECK(find_label_text(content, "Update All", false) != NULL);
    PS_CHECK(count_label_text(content, "Update", false) == 2);
    PS_CHECK(count_label_text(content, "Up to date", false) == 3);
    PS_CHECK(find_label_text(content, "klipper", false) != NULL);
    PS_CHECK(find_label_text(content, "v0.12.0 -> v0.13.0", false) != NULL);
    PS_CHECK(find_label_text(content, "moonraker", false) != NULL);
    PS_CHECK(find_label_text(content, "system", false) != NULL);
    PS_CHECK(find_label_text(content, "klipperscreen", false) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m21-updates", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    click_label_button(content, "Update All");
    layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Update all components?", false) != NULL);
    PS_CHECK(find_label_text(layer, "Sends update commands for 2 available components.", true) !=
             NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m21-updates-confirm", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Update all components?", false) == NULL);

    /* Regression: .141 800x480 at ~125% dp scale keeps update buttons single-line. */
    m3e_tokens_set_scale_pct(125);
    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(check_update_button_labels(content, "Update All") == 1);
    PS_CHECK(check_update_button_labels(content, "Update") == 2);
    PS_CHECK(check_update_button_labels(content, "Refresh") == 1);
    m3e_tokens_set_scale_pct(100);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
}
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
    lv_obj_t *label = find_label_text(content, name, true);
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
    lv_obj_t *files = find_label_text(content, "Files", false);
    lv_obj_t *sort = find_label_text(content, "Sort", true);
    lv_obj_t *search = find_label_text(content, "Search", false);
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
    PS_CHECK(find_label_text(content, "List", false) == NULL);
    PS_CHECK(find_label_text(content, "2x2", false) == NULL);
    PS_CHECK(find_label_text(content, "4x2", false) == NULL);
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
        dump_ppm(tag, w, h);
    return content;
}

static void check_print_header_sort_layout(int32_t w, int32_t h) {
    ps_ui_model model;
    fill_live(&model, false, true);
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

    fill_live(&model, false, true);
    mock_flat_files(&model, 5);
    model.file_layout = PS_PRINT_LAYOUT_AUTO;
    model.active_screen = PS_SCREEN_ID_print;
    ps_print_set_query("");
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_print_folders_sync(&model);
    content = build_print_files_view(&model, w, h, NULL);
    check_print_header_row(content);
    PS_CHECK(find_label_text(content, "Queue & History", false) != NULL);
    PS_CHECK(count_label_text(content, "+ Queue", false) == 0);
    PS_CHECK(count_label_text(content, "Print", false) == 0);
    PS_CHECK(count_label_text(content, "Delete", false) == 0);
    PS_CHECK(find_label_text(content, "print_1.gcode", false) == NULL);
    PS_CHECK(find_label_text(content, "print 1", false) != NULL);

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
    PS_CHECK(find_label_text(content, "box", false) != NULL);
    lv_obj_t *clear_label = find_label_text(content, LV_SYMBOL_CLOSE, false);
    PS_CHECK(clear_label != NULL);
    if (clear_label)
        lv_obj_send_event(lv_obj_get_parent(clear_label), LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(ps_print_query()[0] == '\0');
    PS_CHECK(find_label_text(content, "Search", false) != NULL);

    off = model;
    off.caps.flags &= ~PS_CAP_JOB_QUEUE;
    off.modules &= ~(1u << PS_MODULE_JOB_QUEUE);
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    content = build_print_files_view(&off, w, h, NULL);
    check_print_header_row(content);
    PS_CHECK(!ps_ui_queue_available(ps_ui_model_get()));
    PS_CHECK(find_label_text(content, "History", false) != NULL);
    PS_CHECK(find_label_text(content, "Queue & History", false) == NULL);
    PS_CHECK(count_label_text(content, "+ Queue", false) == 0);
    ps_print_show_tab(PS_PRINT_TAB_QUEUE);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(find_label_text(content, "Start Next", false) == NULL);

    empty_queue = model;
    empty_queue.queue_count = 0;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_QUEUE);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &empty_queue);
    ps_ui_show_screen(PS_SCREEN_ID_print);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    lv_obj_t *start = find_label_text(content, "Start Next", false);
    PS_CHECK(start != NULL);
    if (start)
        PS_CHECK(lv_obj_has_state(lv_obj_get_parent(start), LV_STATE_DISABLED));

    /* Explicit list layout keeps full-width rows. */
    layout_model = model;
    layout_model.file_layout = PS_PRINT_LAYOUT_LIST;
    ps_ui_set_screen_subtab(PS_SCREEN_ID_print, PS_PRINT_TAB_FILES);
    ps_print_folders_sync(&layout_model);
    content = build_print_files_view(&layout_model, w, h, "m21-print-list");
    PS_CHECK(distinct_colors(w, h) >= 3);
    grid = ps_print_current_grid();
    PS_CHECK(grid.list && grid.cols == 1);
    rows = file_card_rows(content, names5, 5, &card_w, &container_w);
    PS_CHECK(rows == 5);
    PS_CHECK(card_w * 100 / container_w >= 85);

    /* Explicit 2x2 layout. */
    layout_model.file_layout = PS_PRINT_LAYOUT_2X2;
    ps_print_folders_sync(&layout_model);
    content = build_print_files_view(&layout_model, w, h, "m21-print-2x2");
    PS_CHECK(distinct_colors(w, h) >= 3);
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
    PS_CHECK(distinct_colors(w, h) >= 3);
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
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.file_layout = PS_PRINT_LAYOUT_2X2;
    ps_system_section_set(PS_SYS_DISPLAY);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    lv_obj_t *content = ps_shell_content();
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
        PS_CHECK(find_label_text(content, labels[i], false) != NULL);
    lv_obj_t *chip = find_label_text(content, "2x2", false);
    if (chip)
        PS_CHECK(lv_obj_has_state(lv_obj_get_parent(chip), LV_STATE_CHECKED));
    click_label_button(content, "Auto");
    lv_obj_update_layout(content);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
}

static int segment_disabled_state(lv_obj_t *root, const char *text) {
    lv_obj_t *label = find_label_text(root, text, false);
    lv_obj_t *chip = label ? lv_obj_get_parent(label) : NULL;
    lv_obj_t *bar = chip ? lv_obj_get_parent(chip) : NULL;
    if (!chip || !bar)
        return -1;
    return lv_obj_has_state(chip, LV_STATE_DISABLED) && lv_obj_has_state(bar, LV_STATE_DISABLED);
}

static lv_obj_t *slider_under_label(lv_obj_t *root, const char *label_prefix) {
    lv_obj_t *label = find_label_text(root, label_prefix, true);
    lv_obj_t *sliders[2] = {0};
    int count = 0;
    if (label)
        collect_sliders(lv_obj_get_parent(label), sliders, &count, 2);
    return count == 1 ? sliders[0] : NULL;
}

static void check_display_policy_locks(void) {
    const char *text = "[policy]\nallow_theme_edit = false\n"
                       "lock_settings = display_rotate, backlight\n";
    ps_ui_model model;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    ps_system_section_set(PS_SYS_DISPLAY);
    PS_CHECK(ps_policy_parse(text, strlen(text)) == PS_OK);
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
    lv_obj_t *cal = find_label_text(content, "Calibrate touch", false);
    PS_CHECK(cal && !lv_obj_has_state(lv_obj_get_parent(cal), LV_STATE_DISABLED));
    PS_CHECK(find_label_text(content, "Locked controls are managed by OEM policy.", false) != NULL);

    ps_policy_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(segment_disabled_state(content, "Dark") == 0);
    PS_CHECK(segment_disabled_state(content, "90°") == 0);
    backlight = slider_under_label(content, "Backlight (");
    PS_CHECK(backlight && !lv_obj_has_state(backlight, LV_STATE_DISABLED));
    PS_CHECK(find_label_text(content, "Locked controls are managed by OEM policy.", false) == NULL);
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

    fill_live(&model, false, true);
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
    PS_CHECK(distinct_colors(w, h) >= 3);
    for (size_t i = 0; i < sizeof(titles) / sizeof(titles[0]); i++) {
        PS_CHECK(find_label_text(content, titles[i], false) != NULL);
    }
    PS_CHECK(find_label_text(content, "base+miffy+box_PLA_0.16mm_2h35m.gcode", false) == NULL);
    PS_CHECK(count_label_text(content, "GCODE", false) >= 1);
    PS_CHECK(find_label_text(content, "3MF", false) != NULL);
    PS_CHECK(find_label_text(content, "TXT", false) != NULL);
    PS_CHECK(find_label_text(content, "N/A", false) != NULL);

    badge = find_label_text(content, "GCODE", false);
    PS_CHECK(badge != NULL);
    if (badge) {
        PS_CHECK(!lv_obj_is_clickable(badge));
        PS_CHECK(lv_obj_is_event_bubble(badge));
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             m3e_color(M3E_ROLE_PRIMARY_CONTAINER)));
    }
    badge = find_label_text(content, "3MF", false);
    if (badge)
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             m3e_color(M3E_ROLE_SECONDARY_CONTAINER)));
    badge = find_label_text(content, "TXT", false);
    if (badge)
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             m3e_color(M3E_ROLE_SURFACE_HIGH)));
    badge = find_label_text(content, "N/A", false);
    if (badge)
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(badge, LV_PART_MAIN),
                             m3e_color(M3E_ROLE_ERROR_CONTAINER)));

    card = tile_card_for_label(content, "base miffy box");
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
        layer = ps_ui_layer();
        PS_CHECK(find_label_text(layer, "File Actions", false) != NULL);
        PS_CHECK(find_label_text(layer, "base+miffy+box_PLA_0.16mm_2h35m.gcode", false) != NULL);
        click_label_button(layer, "Cancel");
        lv_obj_update_layout(layer);
        PS_CHECK(find_label_text(layer, "File Actions", false) == NULL);
    }

    card = tile_card_for_label(content, "blob");
    PS_CHECK(card != NULL);
    if (card) {
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
        layer = ps_ui_layer();
        PS_CHECK(find_label_text(layer, "File Actions", false) != NULL);
        PS_CHECK(find_label_text(layer, "blob.bin", false) != NULL);
        PS_CHECK(find_label_text(layer, "Unsupported file type", false) != NULL);
        lv_obj_t *print_label = find_label_text(layer, "Print", false);
        PS_CHECK(print_label != NULL &&
                 lv_obj_has_state(lv_obj_get_parent(print_label), LV_STATE_DISABLED));
        lv_obj_t *queue_label = find_label_text(layer, "+ Queue", false);
        PS_CHECK(queue_label != NULL &&
                 lv_obj_has_state(lv_obj_get_parent(queue_label), LV_STATE_DISABLED));
        lv_obj_t *delete_label = find_label_text(layer, "Delete", false);
        PS_CHECK(delete_label != NULL &&
                 !lv_obj_has_state(lv_obj_get_parent(delete_label), LV_STATE_DISABLED));
        lv_obj_t *mesh_label = find_label_text(layer, "Bed Mesh", false);
        if (mesh_label)
            PS_CHECK(lv_obj_has_state(lv_obj_get_parent(mesh_label), LV_STATE_DISABLED));
        if (print_label)
            lv_obj_send_event(lv_obj_get_parent(print_label), LV_EVENT_CLICKED, NULL);
        if (queue_label)
            lv_obj_send_event(lv_obj_get_parent(queue_label), LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(layer);
        PS_CHECK(cap.calls == 0);
        click_label_button(layer, "Cancel");
        lv_obj_update_layout(layer);
        PS_CHECK(find_label_text(layer, "File Actions", false) == NULL);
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
    fill_live(&model, false, true);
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
    PS_CHECK(find_label_text(content, "print_1.gcode", false) == NULL);
    PS_CHECK(find_label_text(content, "print 1", false) != NULL);
    PS_CHECK(find_label_text(content, "GCODE", false) != NULL);
    PS_CHECK(count_label_text(content, "Print", false) == 0);
    PS_CHECK(count_label_text(content, "+ Queue", false) == 0);
    PS_CHECK(count_label_text(content, "Delete", false) == 0);
    PS_CHECK(count_label_text(content, "Del", false) == 0);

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
    PS_CHECK(find_label_text(layer, meta_expected, false) != NULL);
    lv_obj_t *print_label = find_label_text(layer, "Print", false);
    PS_CHECK(print_label != NULL);
    if (print_label)
        PS_CHECK(!lv_obj_has_state(lv_obj_get_parent(print_label), LV_STATE_DISABLED));
    lv_obj_t *delete_label = find_label_text(layer, "Delete", false);
    PS_CHECK(delete_label != NULL);
    if (delete_label)
        PS_CHECK(!lv_obj_has_state(lv_obj_get_parent(delete_label), LV_STATE_DISABLED));
    lv_refr_now(lv_display_get_default());
    dump_ppm("m21-file-popup", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    memset(&cap, 0, sizeof(cap));
    click_label_button(layer, "Print");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Start print?", false) != NULL);
    PS_CHECK(cap.calls == 0);
    click_label_button(layer, "Confirm");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
    PS_CHECK(strcmp(cap.text, "print_1.gcode") == 0);
    PS_CHECK(cap.bed_mesh && cap.level && !cap.purge);
    PS_CHECK(find_label_text(layer, "Start print?", false) == NULL);
    PS_CHECK(find_label_text(layer, "File Actions", false) != NULL);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "File Actions", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* Queue action submits and closes. */
    card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card)
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    PS_CHECK(find_label_text(layer, "+ Queue", false) != NULL);
    memset(&cap, 0, sizeof(cap));
    click_label_button(layer, "+ Queue");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_QUEUE_ADD);
    PS_CHECK(strcmp(cap.text, "print_1.gcode") == 0);
    PS_CHECK(find_label_text(layer, "File Actions", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* Delete closes the action popup before opening the confirmation. */
    card = tile_card_for_label(content, "print 1");
    PS_CHECK(card != NULL);
    if (card)
        lv_obj_send_event(card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    memset(&cap, 0, sizeof(cap));
    click_label_button(layer, "Delete");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "File Actions", false) == NULL);
    PS_CHECK(find_label_text(layer, "Delete file?", false) != NULL);
    PS_CHECK(find_label_text(layer, "Delete print_1.gcode? This cannot be undone.", false) != NULL);
    PS_CHECK(cap.calls == 0);
    click_label_button(layer, "Delete");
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
    PS_CHECK(find_label_text(layer, "File Actions", false) != NULL);
    PS_CHECK(find_label_text(layer, "+ Queue", false) == NULL);
    PS_CHECK(find_label_text(layer, "Print", false) != NULL);
    PS_CHECK(find_label_text(layer, "Delete", false) != NULL);
    PS_CHECK(find_label_text(layer, "Cancel", false) != NULL);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "File Actions", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    /* USB rows have no inline actions and open the tailored popup. */
    fill_live(&usb_model, false, true);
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
    PS_CHECK(find_label_text(content, "USB_Benchy.gcode", false) != NULL);
    PS_CHECK(find_label_text(content, "USB_Cube.gcode", false) != NULL);
    PS_CHECK(count_label_text(content, "Print", false) == 0);
    PS_CHECK(count_label_text(content, "+ Queue", false) == 0);
    PS_CHECK(count_label_text(content, "Delete", false) == 0);
    PS_CHECK(count_label_text(content, "Copy to Internal", false) == 0);
    lv_obj_t *usb_card = tile_card_for_label(content, "USB_Benchy.gcode");
    PS_CHECK(usb_card != NULL);
    if (usb_card) {
        PS_CHECK(count_buttons(usb_card) == 0);
        lv_obj_send_event(usb_card, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(ps_ui_layer());
    }
    layer = ps_ui_layer();
    PS_CHECK(find_label_text(layer, "USB File", false) != NULL);
    PS_CHECK(find_label_text(layer, "USB_Benchy.gcode", false) != NULL);
    PS_CHECK(find_label_text(layer, "22m \xE2\x80\xA2 42 g \xE2\x80\xA2 PLA \xE2\x80\xA2 468 KB",
                             false) != NULL);
    PS_CHECK(find_label_text(layer, "Print", false) != NULL);
    PS_CHECK(find_label_text(layer, "Copy to Internal", false) != NULL);
    PS_CHECK(find_label_text(layer, "Cancel", false) != NULL);
    PS_CHECK(find_label_text(layer, "Eject USB", false) == NULL);
    PS_CHECK(find_square_obj(layer, ps_modal_file_preview_size()) != NULL);
    lv_refr_now(lv_display_get_default());
    dump_ppm("m21-usb-popup", w, h);
    PS_CHECK(distinct_colors(w, h) >= 3);

    memset(&cap, 0, sizeof(cap));
    click_label_button(layer, "Print");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "Start print?", false) != NULL);
    click_label_button(layer, "Confirm");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_PRINT_START);
    PS_CHECK(strcmp(cap.text, "usb/USB_Benchy.gcode") == 0);
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "USB File", false) == NULL);
    lv_obj_clean(ps_ui_layer());

    usb_card = tile_card_for_label(content, "USB_Benchy.gcode");
    PS_CHECK(usb_card != NULL);
    if (usb_card)
        lv_obj_send_event(usb_card, LV_EVENT_CLICKED, NULL);
    lv_obj_update_layout(ps_ui_layer());
    layer = ps_ui_layer();
    memset(&cap, 0, sizeof(cap));
    click_label_button(layer, "Copy to Internal");
    lv_obj_update_layout(layer);
    PS_CHECK(cap.calls == 1 && cap.kind == PS_INTENT_FILE_COPY);
    PS_CHECK(strcmp(cap.text, "usb/USB_Benchy.gcode") == 0);
    PS_CHECK(strcmp(cap.dest, "gcodes/USB_Benchy.gcode") == 0);
    PS_CHECK(find_label_text(layer, "USB File", false) == NULL);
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
    print_label = find_label_text(layer, "Print", false);
    PS_CHECK(print_label && lv_obj_has_state(lv_obj_get_parent(print_label), LV_STATE_DISABLED));
    lv_obj_t *copy_label = find_label_text(layer, "Copy to Internal", false);
    PS_CHECK(copy_label && lv_obj_has_state(lv_obj_get_parent(copy_label), LV_STATE_DISABLED));
    click_label_button(layer, "Cancel");
    lv_obj_update_layout(layer);
    PS_CHECK(find_label_text(layer, "USB File", false) == NULL);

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
    fill_live(&model, false, true);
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
    dump_ppm("thumb-tiles-12", w, h);
    content = ps_shell_content();
    for (uint8_t i = 0; i < model.file_count; i++) {
        snprintf(name, sizeof(name), "print %u", (unsigned)(i + 1));
        PS_CHECK(find_label_text(content, name, false) != NULL);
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

static bool hcenter_near(lv_obj_t *obj, lv_obj_t *reference, int32_t tolerance_px) {
    lv_area_t a;
    lv_area_t b;
    int32_t diff;
    if (!obj || !reference)
        return false;
    lv_obj_get_coords(obj, &a);
    lv_obj_get_coords(reference, &b);
    diff = (a.x1 + a.x2) - (b.x1 + b.x2);
    if (diff < 0)
        diff = -diff;
    return diff <= tolerance_px * 2;
}

static void check_home_alerts_tile_800x480(void) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *caption;
    lv_obj_t *body;
    lv_obj_t *value;
    lv_obj_t *sub;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.show_graph = true;
    model.alert_count = 0;
    model.alerts[0][0] = '\0';
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(find_label_text(content, "Move / Home", false) != NULL);
    PS_CHECK(find_label_text(content, "Preheat", false) != NULL);
    caption = find_label_text(content, "ALERTS", false);
    PS_CHECK(caption != NULL);
    body = caption ? lv_obj_get_parent(caption) : NULL;
    value = body ? find_label_text(body, "OK", false) : NULL;
    sub = body ? find_label_text(body, "No alerts", false) : NULL;
    PS_CHECK(value != NULL);
    PS_CHECK(sub != NULL);
    if (body && value && sub) {
        PS_CHECK(hcenter_near(value, body, 2));
        PS_CHECK(hcenter_near(sub, body, 2));
    }

    model.alert_count = 2;
    snprintf(model.alerts[0], sizeof(model.alerts[0]), "Nevermore Carbon filter due");
    snprintf(model.alerts[1], sizeof(model.alerts[1]), "Nozzle inspection due");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    caption = find_label_text(content, "ALERTS", false);
    PS_CHECK(caption != NULL);
    body = caption ? lv_obj_get_parent(caption) : NULL;
    value = body ? find_label_text(body, "2 Active", false) : NULL;
    sub = body ? find_label_text(body, "Nevermore", true) : NULL;
    PS_CHECK(value != NULL);
    PS_CHECK(sub != NULL);
    if (value)
        PS_CHECK(strcmp(lv_label_get_text(value), "2 Active") == 0);
    if (body && value && sub) {
        PS_CHECK(hcenter_near(value, body, 2));
        PS_CHECK(hcenter_near(sub, body, 2));
    }
    lv_obj_clean(lv_layer_top());
}

static void check_m22_home_typography(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *content;
    lv_obj_t *title;
    lv_obj_t *cooldown;
    lv_point_t text_size = {0};
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.show_graph = true;
    snprintf(model.snap.filename, sizeof(model.snap.filename),
             "base+miffy+box_PLA_0.16mm_2h35m.gcode");
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    title = find_label_text(content, "base miffy box", false);
    PS_CHECK(title != NULL);
    PS_CHECK(find_label_text(content, "base+miffy+box_PLA_0.16mm_2h35m.gcode", false) == NULL);
    cooldown = find_label_text(content, "COOLDOWN", false);
    PS_CHECK(cooldown != NULL);
    if (cooldown) {
        const lv_font_t *font = lv_obj_get_style_text_font(cooldown, LV_PART_MAIN);
        lv_text_get_size(&text_size, "COOLDOWN", font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        PS_CHECK(lv_obj_get_content_width(cooldown) >= text_size.x);
    }
    (void)w;
    (void)h;
    lv_obj_clean(lv_layer_top());
}

static void check_screen_size_controls_800x480(void) {
    static const char *const labels[] = {"Screen Size", "Auto", "3.5\"", "4.3\"", "5.0\"", "7.0\""};
    static const char *const policy_text = "[policy]\nlock_settings = display.screen_diagonal_in\n";
    ps_ui_model model;
    setting_capture capture = {0};
    lv_obj_t *content;
    int calls_before;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_system;
    model.screen_diagonal_tenths = 0;
    /* Two panels can share a framebuffer resolution but differ in physical size. */
    ps_ui_set_panel_diagonal(58);
    ps_ui_build(lv_screen_active(), &model);
    PS_CHECK(m3e_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 58));
    model.screen_diagonal_tenths = 43;
    ps_ui_set_model(&model);
    PS_CHECK(m3e_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 43));
    ps_ui_set_panel_diagonal(0);
    model.screen_diagonal_tenths = 0;
    ps_system_section_set(PS_SYS_DISPLAY);
    ps_policy_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
        PS_CHECK(find_label_text(content, labels[i], false) != NULL);

    ps_ui_set_setting_observer(capture_setting, &capture);
    click_label_button(content, "4.3\"");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(capture.kind == PS_UI_SETTING_SCREEN_DIAGONAL);
    PS_CHECK(capture.value == 43);
    PS_CHECK(ps_ui_model_get()->screen_diagonal_tenths == 43);
    PS_CHECK(m3e_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 43));
    PS_CHECK(m3e_tokens_scale_pct() >= 120);
    advance_ms(20);

    PS_CHECK(ps_policy_parse(policy_text, strlen(policy_text)) == PS_OK);
    ps_system_section_set(PS_SYS_DISPLAY);
    ps_ui_rebuild();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(segment_disabled_state(content, "4.3\"") == 1);
    PS_CHECK(segment_disabled_state(content, "5.0\"") == 1);
    calls_before = capture.calls;
    click_label_button(content, "5.0\"");
    PS_CHECK(capture.calls == calls_before);
    PS_CHECK(ps_ui_model_get()->screen_diagonal_tenths == 43);
    PS_CHECK(m3e_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 43));
    ps_policy_reset();
    ps_ui_set_setting_observer(NULL, NULL);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    m3e_tokens_set_scale_pct(100);
}

static void check_wizard_screen_size_800x480(void) {
    static const char *const labels[] = {"Screen Size", "Auto", "3.5\"", "4.3\"", "5.0\"", "7.0\""};
    ps_ui_model model;
    setting_capture capture = {0};
    lv_obj_t *layer;
    fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_home;
    model.screen_diagonal_tenths = 0;
    if (ps_wizard_active())
        ps_wizard_close();
    ps_policy_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    PS_CHECK(ps_wizard_open());
    ps_wizard_show_step(2);
    PS_CHECK(ps_wizard_step() == 2);
    layer = ps_ui_layer();
    lv_obj_update_layout(layer);
    for (size_t i = 0; i < sizeof(labels) / sizeof(labels[0]); i++)
        PS_CHECK(find_label_text(layer, labels[i], false) != NULL);

    ps_ui_set_setting_observer(capture_setting, &capture);
    click_label_button(layer, "3.5\"");
    PS_CHECK(capture.calls == 1);
    PS_CHECK(capture.kind == PS_UI_SETTING_SCREEN_DIAGONAL);
    PS_CHECK(capture.value == 35);
    PS_CHECK(ps_ui_model_get()->screen_diagonal_tenths == 35);
    PS_CHECK(m3e_tokens_scale_pct() == ps_layout_scale_pct(800, 480, 35));
    advance_ms(20);
    ps_ui_set_setting_observer(NULL, NULL);
    ps_wizard_close();
    PS_CHECK(!ps_wizard_active());
    lv_obj_clean(lv_layer_top());
    ps_policy_reset();
    ps_system_section_set(PS_SYS_COUNT);
    m3e_tokens_set_scale_pct(100);
}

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
    fill_live(&model, false, true);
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
    advance_ms(1100);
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
            advance_ms(1100);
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
    fill_live(&model, false, true);
    model.dev_mode = true;
    model.active_screen = PS_SCREEN_ID_home;
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_home);
    lv_refr_now(NULL);
    lv_obj_t *label = find_label_text(lv_screen_active(), "Print", false);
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
    advance_ms(90);
    tap.state = LV_INDEV_STATE_RELEASED;
    lv_indev_read(pointer);
    lv_indev_delete(pointer);
    advance_ms(20);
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
    fill_live(&model, false, true);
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
    dump_ppm("queue-history", w, h);
    lv_obj_t *position = find_label_text(ps_shell_content(), "1", false);
    PS_CHECK(position != NULL);
    if (position)
        check_unclipped(position, NULL);
    for (uint8_t i = 0; i < model.history_count; ++i) {
        lv_obj_t *chip = find_label_text(ps_shell_content(), statuses[i], false);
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
    dump_ppm("move-home", w, h);
    static const char *const controls[] = {"1 mm", "Home X", "Extrude 10", "Retract 10",
                                           "Motors off"};
    for (size_t i = 0; i < sizeof(controls) / sizeof(controls[0]); ++i) {
        lv_obj_t *label = find_label_text(ps_ui_layer(), controls[i], false);
        PS_CHECK(label != NULL);
        if (label)
            check_unclipped(lv_obj_get_parent(label), NULL);
    }
    lv_obj_clean(ps_ui_layer());
}

int main(void) {
    static const size_case sizes[] = {
        {800, 480}, {532, 300}, {480, 320}, {480, 800}, {720, 720}, {1024, 600},
    };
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
    check_cfg_reset();
    check_status_banner();
    check_overlay_cleanup();
    check_m17_autocomplete_direct();
    PS_CHECK(display_create(800, 480));
    m3e_tokens_set_scale_pct(100);
    ps_policy_reset();
    check_estop_offline_modal();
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
