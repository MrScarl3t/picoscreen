#include "ps_ui_test_harness.h"
#include "ui/screens/ps_console_macros.h"
#include "ui/screens/ps_text_keyboard.h"
#include "ui/widgets/ps_temp_dialog.h"
#include "ui/widgets/ps_ui_inputs.h"
#include "ui/widgets/ps_viz_mesh.h"
#include "ui/widgets/ps_viz_spool.h"

#define DELETE_FAULT_REASON "delete-failure-injection"
#define DELETE_MACRO_NAME "gcode_macro DELETE_MACRO"

typedef enum {
    FAIL_DELETE_NONE,
    FAIL_DELETE_TEMP,
    FAIL_DELETE_GRAPH,
    FAIL_DELETE_THUMB,
    FAIL_DELETE_FAULT,
    FAIL_DELETE_LOCK,
    FAIL_DELETE_GUIDE,
    FAIL_DELETE_KEYBOARD_TEXT,
    FAIL_DELETE_KEYBOARD_PAD,
    FAIL_DELETE_MACROS_PANE,
    FAIL_DELETE_WIDGET_SPOOL,
    FAIL_DELETE_WIDGET_MESH,
    FAIL_DELETE_WIDGET_TEMP_DIALOG,
    FAIL_DELETE_LOADING_INDICATOR,
} delete_failure_site;

static delete_failure_site s_fail_delete;
static lv_obj_t *s_fault_parent;
static lv_obj_t *s_fail_parent;
static lv_obj_t *s_fail_obj;
static unsigned s_delete_failures;

lv_event_dsc_t *__real_lv_obj_add_event_cb(lv_obj_t *obj, lv_event_cb_t event_cb,
                                           lv_event_code_t filter, void *user_data);

lv_event_dsc_t *__wrap_lv_obj_add_event_cb(lv_obj_t *obj, lv_event_cb_t event_cb,
                                           lv_event_code_t filter, void *user_data) {
    if (filter == LV_EVENT_DELETE) {
        bool match = false;
        if (s_fail_delete == FAIL_DELETE_TEMP && user_data)
            match = event_cb == ps_temp_free;
        else if ((s_fail_delete == FAIL_DELETE_GRAPH ||
                  s_fail_delete == FAIL_DELETE_LOADING_INDICATOR) &&
                 user_data)
            match = lv_obj_get_parent(obj) == s_fault_parent;
        else if (s_fail_delete == FAIL_DELETE_THUMB && user_data)
            match = lv_obj_check_type(obj, &lv_image_class);
        else if (s_fail_delete == FAIL_DELETE_FAULT && user_data == NULL)
            match = lv_obj_get_parent(obj) == s_fail_parent;
        else if (s_fail_delete == FAIL_DELETE_LOCK && user_data == NULL)
            match = lv_obj_get_parent(obj) == s_fail_parent;
        else if (s_fail_delete == FAIL_DELETE_GUIDE && user_data == NULL) {
            lv_obj_t *root = lv_obj_get_parent(obj);
            lv_obj_t *scrim = root ? lv_obj_get_parent(root) : NULL;
            match = scrim && lv_obj_get_parent(scrim) == s_fail_parent;
        } else if (s_fail_delete == FAIL_DELETE_KEYBOARD_TEXT && user_data == NULL)
            match = obj == s_fail_obj;
        else if (s_fail_delete == FAIL_DELETE_KEYBOARD_PAD && user_data == NULL)
            match = obj != s_fail_obj && lv_obj_get_parent(obj) == s_fail_parent;
        else if (s_fail_delete == FAIL_DELETE_MACROS_PANE && user_data == NULL)
            match = lv_obj_get_parent(obj) == s_fail_parent;
        else if ((s_fail_delete == FAIL_DELETE_WIDGET_SPOOL ||
                  s_fail_delete == FAIL_DELETE_WIDGET_MESH ||
                  s_fail_delete == FAIL_DELETE_WIDGET_TEMP_DIALOG) &&
                 user_data != NULL)
            match = lv_obj_get_user_data(obj) == user_data;
        if (match) {
            s_fail_delete = FAIL_DELETE_NONE;
            s_delete_failures++;
            return NULL;
        }
    }
    return __real_lv_obj_add_event_cb(obj, event_cb, filter, user_data);
}

/* Optional PPM dump for side-by-side visual review: PS_UI_RENDER_DIR=<dir>. */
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
    if (lv_obj_check_type(obj, &lv_image_class)) {
        const void *src = lv_image_get_src(obj);
        /* Count decoded file thumbnails only, skipping template Material symbol icons. */
        if (src && lv_image_src_get_type(src) == LV_IMAGE_SRC_VARIABLE &&
            ((const lv_image_dsc_t *)src)->header.cf == LV_COLOR_FORMAT_RGB565A8)
            count++;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        count += count_image_objects(lv_obj_get_child(obj, (int32_t)i));
    return count;
}

void check_thumb_tiles_lvgl_heap(int32_t w, int32_t h) {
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
    test_ui_dump_ppm("print-thumb-tiles-12", w, h);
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

void check_printer_history_reset(void) {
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

void check_delete_registration_failure(void) {
    ps_ui_model model;
    lv_obj_clean(ps_ui_layer());
    lv_obj_clean(lv_layer_top());
    ps_overlays_set_locked(false);
    ps_overlays_set_ambient(PS_AMBIENT_OVERLAY_NONE);
    test_ui_fill_live(&model, false, true);
    ps_ui_ctx ctx = {.model = &model};
    const delete_failure_site sites[] = {
        FAIL_DELETE_TEMP,
        FAIL_DELETE_GRAPH,
#if PS_THUMB_SLOTS > 0
        FAIL_DELETE_THUMB,
#endif
        FAIL_DELETE_FAULT,
        FAIL_DELETE_LOCK,
        FAIL_DELETE_GUIDE,
        FAIL_DELETE_KEYBOARD_TEXT,
        FAIL_DELETE_KEYBOARD_PAD,
        FAIL_DELETE_MACROS_PANE,
        FAIL_DELETE_WIDGET_SPOOL,
        FAIL_DELETE_WIDGET_MESH,
        FAIL_DELETE_WIDGET_TEMP_DIALOG,
        FAIL_DELETE_LOADING_INDICATOR,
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
            s_fail_parent = parent;
            s_fail_obj = NULL;
            s_fail_delete = sites[i];

            if (sites[i] == FAIL_DELETE_TEMP) {
                ps_modal_temp(parent, &ctx, "Toolhead", PS_HEATER_TOOLHEAD, 100);
                PS_CHECK(ps_temp_open_dialog == NULL);
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
            } else if (sites[i] == FAIL_DELETE_GRAPH) {
                lv_obj_t *card = ps_home_graph_card(parent, &ctx);
                PS_CHECK(card != NULL && lv_obj_get_user_data(card) == NULL);
#if PS_THUMB_SLOTS > 0
            } else if (sites[i] == FAIL_DELETE_THUMB) {
                lv_obj_t *fallback = ps_ui_thumb_box(parent, thumb_key, 64, 64);
                PS_CHECK(fallback != NULL && count_image_objects(parent) == 0);
                for (size_t j = 0; j < PS_THUMB_SLOTS; j++)
                    PS_CHECK(cache->slots[j].pins == 0);
#endif
            } else if (sites[i] == FAIL_DELETE_FAULT) {
                ps_overlays_attach(parent);
                ps_overlays_raise_fault(DELETE_FAULT_REASON);
                PS_CHECK(!ps_overlays_fault_active());
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
                s_fail_delete = FAIL_DELETE_NONE;
                ps_overlays_raise_fault(DELETE_FAULT_REASON);
                PS_CHECK(ps_overlays_fault_active());
                PS_CHECK(lv_obj_get_child_count(parent) == 1);
                lv_obj_clean(parent);
                PS_CHECK(!ps_overlays_fault_active());
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
            } else if (sites[i] == FAIL_DELETE_LOCK) {
                ps_overlays_attach(parent);
                ps_overlays_set_locked(true);
                PS_CHECK(!ps_overlays_locked());
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
                s_fail_delete = FAIL_DELETE_NONE;
                ps_overlays_set_locked(true);
                PS_CHECK(ps_overlays_locked());
                PS_CHECK(lv_obj_get_child_count(parent) == 1);
                ps_overlays_set_locked(false);
                PS_CHECK(!ps_overlays_locked());
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
            } else if (sites[i] == FAIL_DELETE_GUIDE) {
                PS_CHECK(!ps_guide_tour_open(parent));
                PS_CHECK(!ps_guide_tour_active());
                PS_CHECK(ps_guide_tour_slide() == 0);
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
            } else if (sites[i] == FAIL_DELETE_KEYBOARD_TEXT ||
                       sites[i] == FAIL_DELETE_KEYBOARD_PAD) {
                lv_obj_t *textarea = lv_textarea_create(parent);
                lv_obj_t *pad;
                PS_CHECK(textarea != NULL);
                s_fail_obj = textarea;
                pad = ps_text_keyboard(parent, textarea);
                PS_CHECK(pad == NULL);
                PS_CHECK(lv_obj_get_child_count(parent) == 1);
                s_fail_delete = FAIL_DELETE_NONE;
                pad = ps_text_keyboard(parent, textarea);
                PS_CHECK(pad != NULL);
                if (pad)
                    lv_obj_delete(pad);
                PS_CHECK(lv_obj_get_child_count(parent) == 1);
            } else if (sites[i] == FAIL_DELETE_MACROS_PANE) {
                lv_obj_t *pane;
                model.caps.object_count = 1;
                snprintf(model.caps.objects[0], sizeof(model.caps.objects[0]), "%s",
                         DELETE_MACRO_NAME);
                pane = ps_console_macros_pane(parent, &ctx);
                PS_CHECK(pane == NULL);
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
                s_fail_delete = FAIL_DELETE_NONE;
                pane = ps_console_macros_pane(parent, &ctx);
                PS_CHECK(pane != NULL);
                if (pane)
                    lv_obj_delete(pane);
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
                model.caps.object_count = 0;
            } else if (sites[i] == FAIL_DELETE_WIDGET_SPOOL) {
                PS_CHECK(ps_viz_spool_create(parent, 72) == NULL);
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
            } else if (sites[i] == FAIL_DELETE_WIDGET_MESH) {
                PS_CHECK(ps_viz_mesh_create(parent, 2, 2) == NULL);
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
            } else if (sites[i] == FAIL_DELETE_WIDGET_TEMP_DIALOG) {
                PS_CHECK(ps_temp_dialog_create(parent, "Temperature", 100.0f, NULL, NULL) == NULL);
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
            } else if (sites[i] == FAIL_DELETE_LOADING_INDICATOR) {
                lv_display_t *display = lv_obj_get_display(parent);
                uint32_t events_before = lv_display_get_event_count(display);
                bool contained = attempt % 2 != 0;
                PS_CHECK(ps_ui_m3_loading_indicator_create(parent, contained) == NULL);
                PS_CHECK(lv_obj_get_child_count(parent) == 0);
                lv_obj_t *indicator = ps_ui_m3_loading_indicator_create(parent, contained);
                PS_CHECK(indicator != NULL);
                if (indicator)
                    lv_obj_delete(indicator);
                PS_CHECK(lv_display_get_event_count(display) == events_before);
            }

            PS_CHECK(s_delete_failures == failures_before + 1);
            s_fail_delete = FAIL_DELETE_NONE;
            s_fault_parent = NULL;
            s_fail_parent = NULL;
            s_fail_obj = NULL;
            PS_CHECK(timer_count() == timers_before);
            lv_obj_delete(parent);
            ps_home_graph_set_paused(true);
            ps_home_graph_set_paused(false);
            test_ui_advance_ms(1100);
            PS_CHECK(timer_count() == timers_before);
            lv_mem_monitor_t after;
            lv_mem_monitor(&after);
            PS_CHECK(after.used_cnt == before.used_cnt);
            /* Block sizes can shift on first use, and free-list coalescing can shift
             * free_size by one block header even with no extra live blocks. */
            if (attempt == 0 || (attempt == 1 && after.free_size == before.free_size))
                settled_free = after.free_size;
            PS_CHECK(after.free_size == settled_free);
        }
    }
    ps_overlays_attach(lv_layer_top());
#if PS_THUMB_SLOTS > 0
    ps_thumb_cache_clear(cache);
#endif
}
