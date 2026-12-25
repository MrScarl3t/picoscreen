/*
 * Purpose: Implements the reopenable 4-slide Tips & Tricks overlay walkthrough.
 * Ownership: Owns the modal root pointers on ps_ui_layer(); callers only open/query/close.
 * Threading: Single UI thread; navigation callbacks rebuild the modal body synchronously.
 * Lifetime: LVGL-owned tree; delete resets pointers and slide index (no heap state).
 * Related: ps_guide_tour.h, ps_system_utility.c, ps_wizard.c, ps_modals.c
 */
#include "ui/screens/ps_guide_tour.h"

#include <stdio.h>

#include "m3e/m3e_button.h"
#include "m3e/m3e_icon_badge.h"
#include "m3e/m3e_modal.h"
#include "m3e/m3e_tokens.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"

typedef struct guide_slide {
    const char *icon;
    const char *title;
    const char *body;
} guide_slide;

static const guide_slide s_slides[] = {
    {LV_SYMBOL_IMAGE, "Quick Controls & Graph",
     "Tap legend pills to toggle individual heaters and sensors. Tap a temperature preset or use "
     "the on-screen controls for fast adjustments."},
    {LV_SYMBOL_LIST, "Smart Navigation",
     "Back returns to where you came from. Tap the active tab again to jump back to the top."},
    {LV_SYMBOL_POWER, "Power Shortcuts",
     "Press and hold any setting for 0.5 s to reset it to default. Use the "
     "quick-clear " LV_SYMBOL_CLOSE " on search."},
    {LV_SYMBOL_WARNING, "Safety & Sleep",
     "Choose E-STOP modes, enable screen lock, and tap the version five times in About to "
     "unlock Dev Optimizer."},
};

#define GUIDE_SLIDES ((int32_t)(sizeof(s_slides) / sizeof(s_slides[0])))

static lv_obj_t *s_dialog;
static lv_obj_t *s_skip;
static lv_obj_t *s_back;
static lv_obj_t *s_next;
static int32_t s_slide;

static void style_footer_button(lv_obj_t *button) {
    if (!button)
        return;
    lv_obj_set_height(button, m3e_scale_px(40));
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_ext_click_area(button, 4);
    ps_ui_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_12);
}

static void build_dots(lv_obj_t *parent) {
    lv_obj_t *dots = ps_ui_row(parent);
    ps_ui_pad(dots, 0, 0, m3e_space(1));
    for (int32_t i = 0; i < GUIDE_SLIDES; i++) {
        if (i == s_slide) {
            lv_obj_t *active = ps_ui_surface_box(dots, 8, M3E_ROLE_PRIMARY, false);
            lv_obj_set_width(active, 22);
            lv_obj_set_clickable(active, false);
        } else {
            (void)ps_ui_dot(dots, M3E_ROLE_OUTLINE_VARIANT, 8);
        }
    }
}

static void build_slide(lv_obj_t *body) {
    const guide_slide *slide = &s_slides[s_slide];
    bool compact = m3e_tokens_compact();

    lv_obj_t *top = ps_ui_row(body);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    build_dots(top);
    char progress[16];
    snprintf(progress, sizeof(progress), "%d/%d", (int)(s_slide + 1), (int)GUIDE_SLIDES);
    lv_obj_t *step = ps_ui_label(top, progress, M3E_TEXT_CAPTION, M3E_ROLE_PRIMARY);
    ps_ui_text_font(step, &lv_font_montserrat_12);

    lv_obj_t *card = lv_obj_create(body);
    lv_obj_set_scrollable(card, false);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card, m3e_space(2), 0, m3e_space(2));
    m3e_style_apply_bg(card, M3E_ROLE_SURFACE_LOW);
    m3e_style_apply_outline(card, M3E_ROLE_OUTLINE_VARIANT);
    m3e_style_apply_shape(card, M3E_SHAPE_LG);
    (void)m3e_icon_badge_glyph(card, slide->icon, compact ? 40 : 48);

    lv_obj_t *text = ps_ui_col(card);
    lv_obj_set_flex_grow(text, 1);
    lv_obj_set_flex_align(text, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_t *title = ps_ui_label(text, slide->title, M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    lv_obj_set_width(title, LV_PCT(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(title, compact ? &lv_font_montserrat_16 : &lv_font_montserrat_20);

    lv_obj_t *copy = ps_ui_label(text, slide->body, M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(copy, LV_PCT(100));
    lv_label_set_long_mode(copy, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(copy, &lv_font_montserrat_12);
}

static void refresh_slide(void) {
    if (!s_dialog)
        return;
    lv_obj_t *body = m3e_modal_body(s_dialog);
    if (!body)
        return;
    lv_obj_clean(body);
    build_slide(body);
    bool last = s_slide >= GUIDE_SLIDES - 1;
    if (s_next) {
        char label[48];
        snprintf(label, sizeof(label), last ? LV_SYMBOL_OK " %s" : "%s " LV_SYMBOL_RIGHT,
                 last ? PS_UI_TR(get_started) : PS_UI_TR(next));
        m3e_button_set_label(s_next, label);
    }
    if (s_back)
        lv_obj_set_hidden(s_back, s_slide <= 0);
    ps_modal_finish(s_dialog);
}

static void skip_pressed(lv_event_t *e) {
    (void)e;
    ps_guide_tour_close();
}

static void back_pressed(lv_event_t *e) {
    (void)e;
    if (s_slide > 0) {
        s_slide--;
        refresh_slide();
    }
}

static void next_pressed(lv_event_t *e) {
    (void)e;
    if (s_slide >= GUIDE_SLIDES - 1) {
        ps_guide_tour_close();
        return;
    }
    s_slide++;
    refresh_slide();
}

static void tour_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_dialog)
        return;
    s_dialog = NULL;
    s_skip = s_back = s_next = NULL;
    s_slide = 0;
}

static void build_footer(lv_obj_t *dialog) {
    lv_obj_t *footer = m3e_modal_footer(dialog);
    if (!footer)
        return;
    s_skip = ps_modal_footer_button(dialog, PS_UI_TR(skip), M3E_BUTTON_TEXT);
    s_back = ps_modal_footer_button(dialog, PS_UI_TR(back), M3E_BUTTON_OUTLINED);
    s_next = ps_modal_footer_button(dialog, PS_UI_TR(next), M3E_BUTTON_FILLED);
    style_footer_button(s_skip);
    style_footer_button(s_back);
    style_footer_button(s_next);
    if (s_skip)
        lv_obj_add_event_cb(s_skip, skip_pressed, LV_EVENT_CLICKED, NULL);
    if (s_back)
        lv_obj_add_event_cb(s_back, back_pressed, LV_EVENT_CLICKED, NULL);
    if (s_next)
        lv_obj_add_event_cb(s_next, next_pressed, LV_EVENT_CLICKED, NULL);
}

bool ps_guide_tour_open(lv_obj_t *parent) {
    if (s_dialog)
        return true;
    if (!parent)
        parent = ps_ui_layer();
    if (!parent)
        return false;
    s_slide = 0;
    lv_obj_t *dialog = ps_modal_open(parent, "Tips & Tricks");
    if (!dialog)
        return false;
    m3e_modal_set_compact(dialog, m3e_tokens_compact());
    if (!lv_obj_add_event_cb(dialog, tour_deleted, LV_EVENT_DELETE, NULL)) {
        s_dialog = NULL;
        s_skip = s_back = s_next = NULL;
        s_slide = 0;
        m3e_modal_close(dialog);
        return false;
    }
    s_dialog = dialog;
    lv_obj_t *body = m3e_modal_body(dialog);
    if (body) {
        lv_obj_set_width(body, LV_PCT(100));
        ps_ui_pad(body, 0, m3e_space(1), 0);
    }
    build_footer(dialog);
    refresh_slide();
    return true;
}

void ps_guide_tour_close(void) {
    if (s_dialog) {
        m3e_modal_close(s_dialog);
        return;
    }
    s_skip = s_back = s_next = NULL;
    s_slide = 0;
}

bool ps_guide_tour_active(void) {
    return s_dialog != NULL;
}

int32_t ps_guide_tour_slide(void) {
    return s_slide;
}

void ps_guide_tour_show_slide(int32_t index) {
    if (index < 0)
        index = 0;
    else if (index >= GUIDE_SLIDES)
        index = GUIDE_SLIDES - 1;
    s_slide = index;
    refresh_slide();
}
