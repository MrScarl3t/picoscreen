#include "ps_ui_test_harness.h"
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/widgets/ps_ui_widgets.h"

#if PS_TIER_ID >= 3
static void check_children(lv_obj_t *parent) {
    lv_area_t viewport;
    lv_obj_get_content_coords(parent, &viewport);
    for (uint32_t i = 0; i < lv_obj_get_child_count(parent); i++) {
        lv_obj_t *child = lv_obj_get_child(parent, i);
        if (lv_obj_is_hidden(child) || lv_obj_is_floating(child))
            continue;
        lv_area_t bounds;
        lv_obj_get_coords(child, &bounds);
        bool fits = bounds.x1 >= viewport.x1 && bounds.x2 <= viewport.x2 &&
                    bounds.y1 >= viewport.y1 && bounds.y2 <= viewport.y2;
        if (!fits)
            fprintf(stderr, "editor child %u: [%d,%d,%d,%d] viewport [%d,%d,%d,%d]\n", (unsigned)i,
                    (int)bounds.x1, (int)bounds.y1, (int)bounds.x2, (int)bounds.y2,
                    (int)viewport.x1, (int)viewport.y1, (int)viewport.x2, (int)viewport.y2);
        PS_CHECK(fits);
        if (!lv_obj_check_type(child, &lv_textarea_class))
            check_children(child);
    }
}

static void check_fit(lv_obj_t *layer, const char *tag, int32_t w, int32_t h) {
    lv_obj_update_layout(layer);
    lv_obj_t *title = test_ui_find_label_text(layer, "Spool editor", false);
    PS_CHECK(title != NULL);
    if (!title)
        return;
    lv_obj_t *dialog = lv_obj_get_parent(lv_obj_get_parent(title));
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    PS_CHECK(!lv_obj_is_scrollable(body));
    PS_CHECK(lv_obj_get_scroll_top(body) == 0);
    PS_CHECK(lv_obj_get_scroll_bottom(body) == 0);
    PS_CHECK(lv_obj_get_scroll_left(body) == 0);
    PS_CHECK(lv_obj_get_scroll_right(body) == 0);
    check_children(lv_obj_get_parent(dialog));
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm(tag, w, h);
}

void check_task8_editor_fit(void) {
    static const struct {
        int32_t w, h, diagonal;
    } cases[] = {
        {532, 300, 35},
        {800, 480, 53},
        {1024, 600, 70},
        {800, 480, 43},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        int32_t w = cases[i].w, h = cases[i].h;
        PS_CHECK(display_create(w, h));
        for (int light = 0; light <= 1; light++) {
            ps_ui_model model;
            test_ui_fill_live(&model, false, true);
            model.active_screen = PS_SCREEN_ID_spools;
            model.theme = light ? PS_UI_M3_MODE_LIGHT : PS_UI_M3_MODE_DARK;
            model.animations = false;
            model.screen_diagonal_tenths = cases[i].diagonal;
            model.toolheads = 1;
            model.spools.enabled = true;
            model.spools.available = !light;
            model.spools.lane_count = 0;
            model.spools.spool_count = 1;
            model.spools.active_id = 1;
            model.spools.spools[0].id = 1;
            snprintf(model.spools.spools[0].name, sizeof(model.spools.spools[0].name),
                     "Test PLA filament");
            snprintf(model.spools.spools[0].material, sizeof(model.spools.spools[0].material),
                     "PLA");
            model.spools.spools[0].remaining_g = 742.0f;
            model.spools.spools[0].remaining_pct = 74.2f;
            ps_ui_build(lv_screen_active(), &model);
            ps_ui_show_screen(PS_SCREEN_ID_spools);
            if (cases[i].diagonal == 43)
                PS_CHECK(ps_ui_m3_tokens_scale_pct() == 124);
            ps_spools_host_reset();
            ps_spools_host_sync(&model.spools, model.toolheads, true);
            lv_obj_t *layer = ps_ui_layer();
            lv_obj_clean(layer);
            ps_spool_editor_open_slot(layer, ps_ui_ctx_get(), 0);
            char tag[64];
            snprintf(tag, sizeof(tag), "task8-editor-%s-%d", light ? "light" : "dark",
                     (int)ps_ui_m3_tokens_scale_pct());
            check_fit(layer, tag, w, h);
            test_ui_click_label_button(layer, "More");
            lv_obj_t *extended = test_ui_find_label_text(layer, "PC", false);
            PS_CHECK(extended && effectively_visible(extended));
            snprintf(tag, sizeof(tag), "task8-editor-more-%s-%d", light ? "light" : "dark",
                     (int)ps_ui_m3_tokens_scale_pct());
            check_fit(layer, tag, w, h);
            test_ui_click_label_button(layer, "Less");
            PS_CHECK(extended && !effectively_visible(extended));
            snprintf(tag, sizeof(tag), "task8-editor-collapsed-%s-%d", light ? "light" : "dark",
                     (int)ps_ui_m3_tokens_scale_pct());
            check_fit(layer, tag, w, h);
            test_ui_click_label_button(layer, "Cancel");
            PS_CHECK(lv_obj_get_child_count(layer) == 0);
            lv_obj_clean(lv_layer_top());
            ps_spools_host_reset();
        }
    }
}
#endif
