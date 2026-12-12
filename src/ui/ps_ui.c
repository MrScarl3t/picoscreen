/*
 * Purpose: Implements the UI facade, model copy, layout load, and screen switching.
 * Ownership: Owns one model copy and the loaded layout; widgets belong to LVGL.
 * Threading: Single UI thread only.
 * Lifetime: Static storage; rebuilds delete and recreate children.
 * Related: ui/ps_ui.h, ui/ps_shell.c, layout/ps_layout.h
 */
#include "ui/ps_ui.h"

#include <string.h>

#include "core/ps_budget.h"
#include "m3e/m3e_motion.h"

#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"

static ps_ui_model s_model;
static ps_layout s_layout;
static ps_ui_ctx s_ctx;
static lv_obj_t *s_parent;
static lv_obj_t *s_layer;

static lv_obj_t *(*const k_factories[])(lv_obj_t *, const ps_ui_ctx *) = {
#define X(id, title, symbol, guard, tier) ps_screen_##id,
#include "ui/screens.def"
#undef X
};

static void rebuild(void) {
    if (!s_parent)
        return;
    lv_obj_clean(s_parent);
    ps_shell_build(s_parent, &s_model, s_ctx.bp, ps_ui_show_screen);
    ps_ui_show_screen(s_model.active_screen);
}

void ps_ui_init(void) {
    ps_subjects_init();
    const ps_tier_budget *tier = ps_tier_current();
    if (tier) {
        if (tier->motion == PS_MOTION_OFF)
            m3e_motion_set_mode(M3E_MOTION_OFF);
        else if (tier->motion == PS_MOTION_ESSENTIAL)
            m3e_motion_set_mode(M3E_MOTION_ESSENTIAL);
        else
            m3e_motion_set_mode(M3E_MOTION_EXPRESSIVE);
    }
    memset(&s_model, 0, sizeof(s_model));
    ps_layout_load(&s_layout, PS_LAYOUT_DEFAULT_PATH);
    s_ctx.layout = &s_layout;
    s_ctx.model = &s_model;
}

void ps_ui_build(lv_obj_t *parent, const ps_ui_model *model) {
    s_parent = parent;
    if (model)
        s_model = *model;
    m3e_tokens_init(s_model.seed ? s_model.seed : 0x6750A4, s_model.theme);
    lv_obj_set_style_bg_color(parent, m3e_color(M3E_ROLE_SURFACE), 0);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, 0);
    s_layer = lv_layer_top();
    ps_ui_apply();
    lv_display_t *disp = lv_display_get_default();
    s_ctx.bp = ps_breakpoint_resolve(lv_display_get_horizontal_resolution(disp),
                                     lv_display_get_vertical_resolution(disp));
    rebuild();
}

void ps_ui_set_model(const ps_ui_model *model) {
    if (!model)
        return;
    int32_t active = s_model.active_screen;
    bool theme_changed = model->theme != s_model.theme;
    bool reflow = theme_changed || model->snap.state != s_model.snap.state ||
                  model->caps.flags != s_model.caps.flags || model->firmware != s_model.firmware ||
                  model->toolheads != s_model.toolheads;
    s_model = *model;
    s_model.active_screen = active;
    if (theme_changed)
        m3e_tokens_retheme(s_model.seed ? s_model.seed : 0x6750A4, s_model.theme);
    ps_ui_apply();
    if (reflow)
        rebuild();
}

void ps_ui_apply(void) {
    s_ctx.guard.caps = s_model.caps.flags;
    s_ctx.guard.toolheads = s_model.toolheads ? s_model.toolheads : 1;
    s_ctx.guard.firmware = s_model.firmware;
    ps_subjects_update(&s_model);
}

void ps_ui_show_screen(int32_t index) {
    if (!s_parent || index < 0 || index >= ps_ui_screen_count())
        return;
    s_model.active_screen = index;
    lv_subject_set_int(ps_subj_screen, index);
    ps_shell_set_selected(index);
    lv_obj_t *content = ps_shell_content();
    if (!content)
        return;
    uint32_t keep = 0;
    while (lv_obj_get_child_count(content) > 1) {
        lv_obj_t *child = lv_obj_get_child(content, 1);
        lv_obj_delete(child);
        if (++keep > 8)
            break;
    }
    lv_obj_t *page = k_factories[index](content, &s_ctx);
    if (page) {
        lv_obj_set_width(page, LV_PCT(100));
        lv_obj_set_flex_grow(page, 1);
    }
}

void ps_ui_rebuild(void) {
    rebuild();
}

void ps_ui_theme_toggle(void) {
    s_model.theme = s_model.theme == M3E_MODE_DARK ? M3E_MODE_LIGHT : M3E_MODE_DARK;
    m3e_tokens_retheme(s_model.seed ? s_model.seed : 0x6750A4, s_model.theme);
    lv_subject_set_int(ps_subj_theme, (int32_t)s_model.theme);
    rebuild();
}

void ps_ui_set_seed(uint32_t seed) {
    s_model.seed = seed ? seed : 0x6750A4;
    m3e_tokens_retheme(s_model.seed, s_model.theme);
    rebuild();
}

int32_t ps_ui_screen_count(void) {
    return ps_shell_screen_count();
}

const ps_ui_model *ps_ui_model_get(void) {
    return &s_model;
}

ps_breakpoint ps_ui_breakpoint(void) {
    return s_ctx.bp;
}

lv_obj_t *ps_ui_layer(void) {
    return s_layer ? s_layer : lv_layer_top();
}

const ps_ui_ctx *ps_ui_ctx_get(void) {
    return &s_ctx;
}
