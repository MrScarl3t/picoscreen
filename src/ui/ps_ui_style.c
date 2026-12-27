#include "config/ps_policy.h"
#include "ui/ps_overlays.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_internal.h"
#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

static int32_t s_panel_diagonal;

void ps_ui_refresh_styles(void) {
    ps_ui_m3_update();
    lv_obj_report_style_change(NULL);
    lv_obj_t *screen = lv_screen_active();
    if (screen) {
        lv_obj_refresh_style(screen, LV_PART_ANY, LV_STYLE_PROP_ANY);
        lv_obj_invalidate(screen);
    }
    if (ps_ui_top_layer) {
        lv_obj_refresh_style(ps_ui_top_layer, LV_PART_ANY, LV_STYLE_PROP_ANY);
        lv_obj_invalidate(ps_ui_top_layer);
    }
}

void ps_ui_apply_font_family(const ps_ui_model *m) {
    ps_ui_m3_font_family_t family = PS_UI_M3_FONT_SANS;
    if (m && m->font == 2)
        family = PS_UI_M3_FONT_MONO;
    else if (m && m->font == 4)
        family = PS_UI_M3_FONT_COMPACT;
    ps_ui_m3_tokens_set_font_family(family);
    ps_ui_m3_update();
}

void ps_ui_set_panel_diagonal(int32_t tenths) {
    s_panel_diagonal = tenths;
}

bool ps_ui_apply_scale(const ps_ui_model *m) {
    lv_display_t *disp = lv_display_get_default();
    int32_t w = disp ? lv_display_get_horizontal_resolution(disp) : 0;
    int32_t h = disp ? lv_display_get_vertical_resolution(disp) : 0;
    int32_t diag = m ? m->screen_diagonal_tenths : 0;
    if (diag <= 0)
        diag = s_panel_diagonal;
    int32_t old_pct = ps_ui_m3_tokens_scale_pct();
    ps_ui_m3_tokens_set_scale_pct(ps_layout_scale_pct(w, h, diag));
    ps_ui_m3_update();
    return old_pct != ps_ui_m3_tokens_scale_pct();
}

void ps_ui_apply_motion(const ps_ui_model *m) {
    int32_t level = m && m->animations ? m->motion_level : 0;
    int32_t speed = m ? m->motion_speed : 0;
    if (level < 0)
        level = 0;
    if (level > 2)
        level = 2;
    if (speed <= 0)
        speed = 100;
    ps_ui_m3_motion_set_speed((uint32_t)speed);
    switch (level) {
    case 0:
        ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_OFF);
        break;
    case 1:
        ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_ESSENTIAL);
        break;
    default:
        ps_ui_m3_motion_set_mode(PS_UI_M3_MOTION_EXPRESSIVE);
        break;
    }
    ps_ui_m3_update();
}

ps_breakpoint ps_ui_resolve_breakpoint(void) {
    lv_display_t *disp = lv_display_get_default();
    if (!disp)
        return ps_ui_context.bp;
    int32_t width_dp = ps_ui_m3_panel_dp(lv_display_get_horizontal_resolution(disp));
    int32_t height_dp = ps_ui_m3_panel_dp(lv_display_get_vertical_resolution(disp));
    /* Material 3 uses < 600 dp. PicoScreen includes the boundary in compact. */
    bool compact_width = m3_window_class((m3_density_t){.dpi = 160.0F}, width_dp - 1) == M3_COMPACT;
    return ps_breakpoint_resolve_with_compact_width(width_dp, height_dp, compact_width);
}

void ps_home_graph_set_paused(bool paused) __attribute__((weak));
void ps_home_graph_set_paused(bool paused) {
    (void)paused;
}

static bool s_display_dark;

void ps_ui_set_display_dark(bool dark) {
    if (s_display_dark == dark)
        return;
    s_display_dark = dark;
    ps_home_graph_set_paused(dark);
    ps_overlays_set_display_dark(dark);
    ps_ui_timers_set_dark(dark);
}
