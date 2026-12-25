#include "test_ui_internal.h"

#include "core/ps_budget.h"
#include "ps_test_util.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_spools_filter.h"
#include "ui/screens/ps_spools_host.h"

#if PS_TIER_ID >= 3
static unsigned timer_count(void) {
    unsigned count = 0;
    for (lv_timer_t *timer = lv_timer_get_next(NULL); timer; timer = lv_timer_get_next(timer))
        count++;
    return count;
}

static unsigned show_spools_tab(int32_t tab) {
    ps_ui_set_screen_subtab(PS_SCREEN_ID_spools, tab);
    ps_ui_refresh_screen();
    lv_obj_update_layout(lv_screen_active());
    unsigned before_draw = timer_count();
    lv_refr_now(NULL);
    return before_draw;
}

static void check_spool_card(uint32_t id, const char *title, bool active) {
    const ps_spool_host_slot *slot = ps_spools_host_at(0);
    PS_CHECK(ps_spools_host_count() == 1 && slot && slot->source_spool_id == id);
    PS_CHECK(slot && slot->active == active);
    lv_obj_t *content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, title, false) != NULL);
    PS_CHECK((test_ui_find_label_text(content, "ACT", false) != NULL) == active);
}

void check_task11_spool_activity(int32_t w, int32_t h) {
    ps_ui_model model;
    test_ui_fill_live(&model, false, true);
    model.active_screen = PS_SCREEN_ID_spools;
    model.file_layout = PS_PRINT_LAYOUT_AUTO;
    model.theme = w == 532 ? PS_UI_M3_MODE_LIGHT : PS_UI_M3_MODE_DARK;
    model.animations = true;
    model.motion_level = PS_MOTION_EXPRESSIVE;
    model.toolheads = 1;
    model.spools = (ps_spools){
        .enabled = true,
        .available = true,
        .active_id = 7,
        .spool_count = 1,
        .spools = {{.id = 7,
                    .name = "Galaxy Black",
                    .material = "PLA",
                    .color_rgb = 0x1C1C1E,
                    .remaining_pct = 57}},
        .lane_count = 1,
        .lanes = {{.spool_id = 9, .material = "PLA", .remaining_pct = 34, .present = true}},
    };
    ps_spools_host_reset();
    ps_spools_filter_reset();
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_spools);
    unsigned idle = show_spools_tab(0);
    check_spool_card(9, "S9 - T0", false);
    PS_CHECK(timer_count() == idle);
    test_ui_dump_ppm("task11-toolheads-inactive", w, h);

    show_spools_tab(1);
    check_spool_card(7, "Galaxy Black", true);
    PS_CHECK(timer_count() == idle);
    test_ui_dump_ppm("task11-spoolman-active", w, h);

    model.spools.lanes[0] = (ps_tool_lane){.spool_id = 7,
                                           .material = "PLA",
                                           .color_rgb = 0x1C1C1E,
                                           .remaining_pct = 57,
                                           .present = true};
    ps_ui_set_model(&model);
    show_spools_tab(0);
    check_spool_card(7, "S7 - T0", true);
    PS_CHECK(timer_count() == idle + 1);
    test_ui_dump_ppm("task11-toolheads-active", w, h);

    show_spools_tab(1);
    PS_CHECK(timer_count() == idle);

    model.spools.lane_count = 0;
    model.toolheads = 2;
    ps_ui_set_model(&model);
    show_spools_tab(0);
    check_spool_card(7, "S1 - T0", false);
    PS_CHECK(timer_count() == idle);
    ps_spools_host_reset();
}
#endif
