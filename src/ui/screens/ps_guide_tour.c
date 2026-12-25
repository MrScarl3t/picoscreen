/*
 * Purpose: Implements the reopenable 4-slide Tips & Tricks overlay walkthrough.
 * Ownership: Owns the modal root pointers on ps_ui_layer(); callers only open/query/close.
 * Threading: Single UI thread; navigation callbacks rebuild the modal body synchronously.
 * Lifetime: LVGL-owned tree; delete resets pointers and slide index (no heap state).
 * Related: ps_guide_tour.h, ps_system_utility.c, ps_wizard.c, ps_modals.c
 */
#include "ui/screens/ps_guide_tour.h"

#include <stdio.h>

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_modals.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct guide_slide {
    const char *icon;
    ps_tr_key title;
    ps_tr_key body;
} guide_slide;

static const guide_slide s_slides[] = {
    {LV_SYMBOL_IMAGE, PS_TR_guide_slide1_title, PS_TR_guide_slide1_body},
    {LV_SYMBOL_LIST, PS_TR_guide_slide2_title, PS_TR_guide_slide2_body},
    {LV_SYMBOL_POWER, PS_TR_guide_slide3_title, PS_TR_guide_slide3_body},
    {LV_SYMBOL_WARNING, PS_TR_guide_slide4_title, PS_TR_guide_slide4_body},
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
    lv_obj_set_height(button, ps_ui_m3_scale_px(40));
    lv_obj_set_width(button, LV_PCT(30));
    lv_obj_set_flex_grow(button, 0);
    lv_obj_set_ext_click_area(button, 4);
    ps_ui_text_font(lv_obj_get_child(button, 0), ps_ui_m3_font_base(12));
}

static void build_dots(lv_obj_t *parent) {
    lv_obj_t *dots = ps_ui_row(parent);
    ps_ui_pad(dots, 0, 0, ps_ui_m3_space(1));
    for (int32_t i = 0; i < GUIDE_SLIDES; i++) {
        if (i == s_slide) {
            lv_obj_t *active = ps_ui_surface_box(dots, 8, PS_UI_M3_ROLE_PRIMARY, false);
            lv_obj_set_width(active, 22);
            lv_obj_set_clickable(active, false);
        } else {
            (void)ps_ui_dot(dots, PS_UI_M3_ROLE_OUTLINE_VARIANT, 8);
        }
    }
}

static void build_slide(lv_obj_t *body) {
    const guide_slide *slide = &s_slides[s_slide];
    bool compact = ps_ui_m3_tokens_compact();

    lv_obj_t *top = ps_ui_row(body);
    lv_obj_set_width(top, LV_PCT(100));
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    build_dots(top);
    char progress[16];
    snprintf(progress, sizeof(progress), "%d/%d", (int)(s_slide + 1), (int)GUIDE_SLIDES);
    lv_obj_t *step = ps_ui_label(top, progress, PS_UI_M3_TEXT_CAPTION, PS_UI_M3_ROLE_PRIMARY);
    ps_ui_text_font(step, ps_ui_m3_font_base(12));

    lv_obj_t *card = lv_obj_create(body);
    lv_obj_set_scrollable(card, false);
    lv_obj_set_width(card, LV_PCT(100));
    lv_obj_set_height(card, 0);
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card, ps_ui_m3_space(2), 0, ps_ui_m3_space(2));
    ps_ui_m3_style_apply_bg(card, PS_UI_M3_ROLE_SURFACE_LOW);
    ps_ui_m3_style_apply_outline(card, PS_UI_M3_ROLE_OUTLINE_VARIANT);
    ps_ui_m3_style_apply_shape(card, PS_UI_M3_SHAPE_LG);
    (void)ps_ui_m3_icon_badge_glyph(card, slide->icon, compact ? 40 : 48);

    lv_obj_t *text = ps_ui_col(card);
    lv_obj_set_flex_grow(text, 1);
    lv_obj_set_flex_align(text, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    const ps_ui_model *model = ps_ui_model_get();
    int32_t language = model ? model->language : 0;
    lv_obj_t *title = ps_ui_label(text, ps_tr(slide->title, language), PS_UI_M3_TEXT_TITLE,
                                  PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_width(title, LV_PCT(100));
    lv_label_set_long_mode(title, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(title, compact ? ps_ui_m3_font_base(16) : ps_ui_m3_font_base(20));

    lv_obj_t *copy = ps_ui_label(text, ps_tr(slide->body, language), PS_UI_M3_TEXT_CAPTION,
                                 PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    lv_obj_set_width(copy, LV_PCT(100));
    lv_label_set_long_mode(copy, LV_LABEL_LONG_WRAP);
    ps_ui_text_font(copy, ps_ui_m3_font_base(12));
}

static void refresh_slide(void) {
    if (!s_dialog)
        return;
    lv_obj_t *body = ps_ui_m3_modal_body(s_dialog);
    if (!body)
        return;
    lv_obj_clean(body);
    build_slide(body);
    bool last = s_slide >= GUIDE_SLIDES - 1;
    if (s_next) {
        char label[48];
        snprintf(label, sizeof(label), last ? LV_SYMBOL_OK " %s" : "%s " LV_SYMBOL_RIGHT,
                 last ? PS_UI_TR(get_started) : PS_UI_TR(next));
        ps_ui_m3_button_set_label(s_next, label);
    }
    if (s_back)
        lv_obj_set_hidden(s_back, s_slide <= 0);
    ps_modal_finish(s_dialog);
}

static void skip_pressed(lv_event_t *e) {
    (void)e;
    ps_guide_tour_close();
}

static void refresh_slide_async(void *unused) {
    (void)unused;
    refresh_slide();
}

static void back_pressed(lv_event_t *e) {
    (void)e;
    if (s_slide > 0) {
        s_slide--;
        lv_async_call(refresh_slide_async, NULL);
    }
}

static void next_pressed(lv_event_t *e) {
    (void)e;
    if (s_slide >= GUIDE_SLIDES - 1) {
        ps_guide_tour_close();
        return;
    }
    s_slide++;
    lv_async_call(refresh_slide_async, NULL);
}

static void tour_deleted(lv_event_t *e) {
    if (lv_event_get_target(e) != s_dialog)
        return;
    s_dialog = NULL;
    s_skip = s_back = s_next = NULL;
    s_slide = 0;
}

static void build_footer(lv_obj_t *dialog) {
    lv_obj_t *footer = ps_ui_m3_modal_footer(dialog);
    if (!footer)
        return;
    s_skip = ps_modal_footer_button(dialog, PS_UI_TR(skip), PS_UI_M3_BUTTON_TEXT);
    s_back = ps_modal_footer_button(dialog, PS_UI_TR(back), PS_UI_M3_BUTTON_OUTLINED);
    s_next = ps_modal_footer_button(dialog, PS_UI_TR(next), PS_UI_M3_BUTTON_FILLED);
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
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(guide_tour_title));
    if (!dialog)
        return false;
    ps_ui_m3_modal_set_compact(dialog, ps_ui_m3_tokens_compact());
    if (!lv_obj_add_event_cb(dialog, tour_deleted, LV_EVENT_DELETE, NULL)) {
        s_dialog = NULL;
        s_skip = s_back = s_next = NULL;
        s_slide = 0;
        ps_ui_m3_modal_close(dialog);
        return false;
    }
    s_dialog = dialog;
    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    if (body) {
        lv_obj_set_width(body, LV_PCT(100));
        lv_obj_set_height(body, ps_ui_m3_tokens_compact() ? ps_ui_m3_scale_px(116)
                                                          : ps_ui_m3_scale_px(144));
        ps_ui_pad(body, 0, ps_ui_m3_space(1), 0);
    }
    build_footer(dialog);
    refresh_slide();
    return true;
}

void ps_guide_tour_close(void) {
    if (s_dialog) {
        ps_ui_m3_modal_close(s_dialog);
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
