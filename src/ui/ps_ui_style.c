#include "config/ps_policy.h"
#include "core/ps_budget.h"
#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"
#include "ui/ps_overlays.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_internal.h"
#include "ui/ps_ui_util.h"

static int32_t s_panel_diagonal;

void ps_ui_refresh_styles(void) {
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
    m3e_font_family_t family = M3E_FONT_SANS;
    if (m && m->font == 2)
        family = M3E_FONT_MONO;
    else if (m && m->font == 4)
        family = M3E_FONT_COMPACT;
    m3e_tokens_set_font_family(family);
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
    int32_t old_pct = m3e_tokens_scale_pct();
    m3e_tokens_set_scale_pct(ps_layout_scale_pct(w, h, diag));
    return old_pct != m3e_tokens_scale_pct();
}

void ps_ui_apply_motion(const ps_ui_model *m) {
    int32_t level = m && m->animations ? m->motion_level : 0;
    const ps_tier_budget *tier = ps_tier_current();
    int32_t cap = tier ? (int32_t)tier->motion : (int32_t)PS_MOTION_EXPRESSIVE;
    int32_t speed = m ? m->motion_speed : 0;
    if (level < 0)
        level = 0;
    if (level > 2)
        level = 2;
    if (level > cap)
        level = cap;
    if (speed <= 0)
        speed = 100;
    m3e_motion_set_speed((uint32_t)speed);
    switch (level) {
    case 0:
        m3e_motion_set_mode(M3E_MOTION_OFF);
        break;
    case 1:
        m3e_motion_set_mode(M3E_MOTION_ESSENTIAL);
        break;
    default:
        m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
        break;
    }
}

ps_breakpoint ps_ui_resolve_breakpoint(void) {
    lv_display_t *disp = lv_display_get_default();
    if (!disp)
        return ps_ui_context.bp;
    return ps_breakpoint_resolve(m3e_panel_dp(lv_display_get_horizontal_resolution(disp)),
                                 m3e_panel_dp(lv_display_get_vertical_resolution(disp)));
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
