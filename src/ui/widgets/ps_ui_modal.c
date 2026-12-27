/*
 * Purpose: generic modal scrim/dialog and confirm dialog implementation.
 * Ownership: the scrim owns the dialog template and its caller-built content.
 * Thread/reentrancy: single UI thread only; callbacks are not reentrant.
 * Allocation/lifetime: template state freed on scrim delete; confirm state on panel delete.
 * Related: ui/widgets/ps_ui_modal.h, ui/ps_ui_m3.h
 */
#include "ui/widgets/ps_ui_modal.h"

#include "m3_tpl_dialog.h"
#include "m3_tpl_scrim.h"

typedef enum { PS_MODAL_BUTTON_TEXT = 0, PS_MODAL_BUTTON_FILLED } ps_modal_button_variant_t;

typedef struct {
    m3_tpl_scrim_state_t scrim;
    m3_tpl_dialog_state_t dialog;
    lv_obj_t *footer;
} modal_state_t;

typedef struct {
    ps_ui_m3_confirm_cb_t on_confirm;
    ps_ui_m3_confirm_cb_t release;
    void *user_data;
    lv_obj_t *dialog;
} confirm_state_t;

static void ps_modal_close_event(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void ps_modal_pad_all(lv_obj_t *obj, int32_t px) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, px, 0);
}

static void ps_modal_pad_hor(lv_obj_t *obj, int32_t px) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_LEFT, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_RIGHT, px, 0);
}

static void ps_modal_pad_ver(lv_obj_t *obj, int32_t px) {
    ps_ui_m3_num(obj, LV_STYLE_PAD_TOP, px, 0);
    ps_ui_m3_num(obj, LV_STYLE_PAD_BOTTOM, px, 0);
}

static void ps_modal_focus_clear(lv_obj_t *obj) {
    ps_ui_m3_num(obj, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(obj, LV_STYLE_OUTLINE_WIDTH, 0, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(obj, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUSED);
    ps_ui_m3_num(obj, LV_STYLE_OUTLINE_OPA, LV_OPA_TRANSP, LV_STATE_FOCUS_KEY);
    ps_ui_m3_num(obj, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUSED);
    ps_ui_m3_num(obj, LV_STYLE_SHADOW_WIDTH, 0, LV_STATE_FOCUS_KEY);
}

static lv_obj_t *ps_modal_button_create(lv_obj_t *parent, const char *label,
                                        ps_modal_button_variant_t variant) {
    if (!parent)
        return NULL;
    bool compact = ps_ui_m3_compact();
    bool solid = variant == PS_MODAL_BUTTON_FILLED;
    ps_ui_m3_color_role_t fg_role = solid ? PS_UI_M3_ROLE_ON_PRIMARY : PS_UI_M3_ROLE_PRIMARY;
    lv_obj_t *btn = lv_button_create(parent);
    if (!btn)
        return NULL;
    lv_obj_set_scrollable(btn, false);
    ps_ui_m3_num(btn, LV_STYLE_MIN_HEIGHT, ps_ui_m3_scale_px(compact ? 32 : 44), 0);
    ps_ui_m3_num(btn, LV_STYLE_MIN_WIDTH, ps_ui_m3_scale_px(compact ? 40 : 64), 0);
    ps_modal_pad_hor(btn, ps_ui_m3_scale_px(compact ? 8 : 16));
    ps_modal_pad_ver(btn, ps_ui_m3_scale_px(compact ? 4 : 8));
    ps_ui_m3_num(btn, LV_STYLE_SHADOW_WIDTH, 0, 0);
    ps_ui_m3_num(btn, LV_STYLE_RADIUS, ps_ui_m3_scale_px(12), 0);
    ps_ui_m3_num(btn, LV_STYLE_RADIUS, ps_ui_m3_scale_px(6), LV_STATE_PRESSED);
    lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_ext_click_area(btn, ps_ui_m3_scale_px(compact ? 8 : 6));
    ps_modal_focus_clear(btn);
    if (solid) {
        ps_ui_m3_apply_bg(btn, PS_UI_M3_ROLE_PRIMARY);
        ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
        ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_80, LV_STATE_PRESSED);
    } else {
        ps_ui_m3_num(btn, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    }
    ps_ui_m3_num(btn, LV_STYLE_BORDER_WIDTH, 0, 0);
    lv_obj_t *text = ps_ui_m3_label_create(btn, label ? label : "", PS_UI_M3_TEXT_LABEL, fg_role);
    if (!text) {
        lv_obj_delete(btn);
        return NULL;
    }
    if (compact || solid) {
        const lv_font_t *font =
            ps_ui_m3_font_resolve(compact ? ps_ui_m3_font_base(10) : ps_ui_m3_font_base(16));
        if (font)
            ps_ui_m3_ptr(text, LV_STYLE_TEXT_FONT, font, 0);
    }
    ps_ui_m3_num(text, LV_STYLE_TRANSLATE_Y,
                 ps_ui_m3_tokens_font_family() == PS_UI_M3_FONT_MONO ? 0 : 1, 0);
    lv_obj_center(text);
    return btn;
}

/* Compact spacing: 18 px radius, 12 px padding, 12 px title, 32x32 close. */
static void apply_compact(lv_obj_t *dialog, bool compact) {
    ps_ui_m3_num(dialog, LV_STYLE_RADIUS, compact ? 18 : 22, 0);
    ps_modal_pad_all(dialog, compact ? ps_ui_m3_space(3) : ps_ui_m3_space(6));
    ps_ui_m3_num(dialog, LV_STYLE_PAD_ROW, compact ? ps_ui_m3_space(2) : ps_ui_m3_space(4), 0);
    lv_obj_t *head = lv_obj_get_child(dialog, 0);
    lv_obj_t *title = head ? lv_obj_get_child(head, 0) : NULL;
    lv_obj_t *close = head ? lv_obj_get_child(head, 1) : NULL;
    if (title) {
        lv_obj_remove_style(title, ps_ui_m3_text_style(PS_UI_M3_TEXT_TITLE), 0);
        lv_obj_remove_style(title, ps_ui_m3_text_style(PS_UI_M3_TEXT_CAPTION), 0);
        lv_obj_add_style(
            title, ps_ui_m3_text_style(compact ? PS_UI_M3_TEXT_CAPTION : PS_UI_M3_TEXT_TITLE), 0);
    }
    if (close) {
        int32_t size = ps_ui_m3_scale_px(32);
        lv_obj_set_size(close, size, size);
        ps_ui_m3_num(close, LV_STYLE_MIN_WIDTH, 0, 0);
        ps_ui_m3_num(close, LV_STYLE_MIN_HEIGHT, 0, 0);
        ps_modal_pad_all(close, 0);
        ps_ui_m3_num(close, LV_STYLE_RADIUS, LV_RADIUS_CIRCLE, 0);
        ps_ui_m3_apply_bg(close, PS_UI_M3_ROLE_SECONDARY_CONTAINER);
        ps_ui_m3_apply_fg(lv_obj_get_child(close, 0), PS_UI_M3_ROLE_ON_SECONDARY_CONTAINER);
        ps_ui_m3_num(close, LV_STYLE_BG_OPA, LV_OPA_COVER, 0);
        ps_ui_m3_num(close, LV_STYLE_BORDER_WIDTH, 0, 0);
        lv_obj_set_ext_click_area(close, compact ? 10 : 8);
    }
}

static lv_obj_t *ps_modal_box_create(lv_obj_t *parent, lv_flex_flow_t flow) {
    lv_obj_t *box = lv_obj_create(parent);
    if (!box)
        return NULL;
    lv_obj_set_scrollable(box, false);
    lv_obj_set_width(box, LV_PCT(100));
    lv_obj_set_height(box, LV_SIZE_CONTENT);
    ps_ui_m3_num(box, LV_STYLE_BG_OPA, LV_OPA_TRANSP, 0);
    ps_ui_m3_num(box, LV_STYLE_BORDER_WIDTH, 0, 0);
    ps_modal_pad_all(box, 0);
    lv_obj_set_flex_flow(box, flow);
    return box;
}

static bool ps_modal_build_head(lv_obj_t *dialog, lv_obj_t *title_label, const char *close_label) {
    lv_obj_t *head = ps_modal_box_create(dialog, LV_FLEX_FLOW_ROW);
    if (!head)
        return false;
    lv_obj_move_to_index(head, 0);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(head, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);

    lv_obj_set_parent(title_label, head);
    if (lv_obj_get_parent(title_label) != head)
        return false;
    lv_obj_set_hidden(title_label, false);
    lv_obj_remove_local_style_prop(title_label, LV_STYLE_TEXT_FONT, 0);
    lv_obj_remove_local_style_prop(title_label, LV_STYLE_TEXT_LETTER_SPACE, 0);
    lv_obj_remove_local_style_prop(title_label, LV_STYLE_TEXT_LINE_SPACE, 0);
    lv_obj_remove_local_style_prop(title_label, LV_STYLE_TEXT_COLOR, 0);
    ps_ui_m3_apply_fg(title_label, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_flex_grow(title_label, 1);

    lv_obj_t *close = ps_modal_button_create(head, close_label, PS_MODAL_BUTTON_TEXT);
    if (!close)
        return false;
    lv_obj_t *text = lv_obj_get_child(close, 0);
    if (text) {
        const lv_font_t *font = ps_ui_m3_font_resolve(ps_ui_m3_font_base(16));
        if (font)
            ps_ui_m3_ptr(text, LV_STYLE_TEXT_FONT, font, 0);
    }
    if (!lv_obj_add_event_cb(close, ps_modal_close_event, LV_EVENT_CLICKED, dialog))
        return false;
    return true;
}

static void ps_modal_prepare_body(lv_obj_t *body, void *user) {
    (void)user;
    ps_ui_m3_num(body, LV_STYLE_PAD_ROW, ps_ui_m3_space(2), 0);
}

static lv_obj_t *ps_modal_build_footer(lv_obj_t *dialog) {
    lv_obj_t *footer = ps_modal_box_create(dialog, LV_FLEX_FLOW_ROW);
    if (!footer)
        return NULL;
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    ps_ui_m3_num(footer, LV_STYLE_PAD_COLUMN, ps_ui_m3_space(2), 0);
    return footer;
}

static void ps_modal_scrim_deleted(lv_event_t *e) {
    modal_state_t *st = lv_event_get_user_data(e);
    m3_tpl_dialog_destroy(&st->dialog);
    lv_free(st);
}

static modal_state_t *ps_modal_state(lv_obj_t *dialog) {
    return dialog ? lv_obj_get_user_data(lv_obj_get_parent(dialog)) : NULL;
}

lv_obj_t *ps_ui_m3_modal_create_with_close_label(lv_obj_t *parent, const char *title,
                                                 const char *close_label) {
    if (!parent)
        return NULL;
    modal_state_t *st = lv_malloc_zeroed(sizeof(*st));
    if (!st)
        return NULL;
    const m3_context_t *ctx = ps_ui_m3_context();
    const m3_tpl_scrim_cfg_t scrim_cfg = {.visible = true};
    lv_obj_update_layout(parent);
    lv_obj_t *scrim = m3_tpl_scrim_create(parent, ctx, &st->scrim, &scrim_cfg);
    if (!scrim || !lv_obj_add_event_cb(scrim, ps_modal_scrim_deleted, LV_EVENT_DELETE, st)) {
        m3_tpl_scrim_destroy(&st->scrim);
        lv_free(st);
        return NULL;
    }

    /* The outer scrim handles modality and keeps the dialog under the caller's parent. */
    const m3_tpl_dialog_cfg_t dialog_cfg = {.build_content = ps_modal_prepare_body, .open = true};
    lv_obj_t *root = m3_tpl_dialog_create(scrim, ctx, &st->dialog, &dialog_cfg);
    if (!root) {
        lv_obj_delete(scrim);
        return NULL;
    }
    lv_obj_set_user_data(root, st);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_flex_align(root, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *dialog = st->dialog.panel;
    /* Caller-built actions open immediately and do not need the template's ripple clock. */
    lv_timer_pause(st->dialog.clock);
    ps_ui_m3_num(dialog, LV_STYLE_OPA, LV_OPA_COVER, 0);
    ps_ui_m3_num(dialog, LV_STYLE_TRANSLATE_Y, 0, 0);
    lv_obj_set_scrollable(dialog, false);
    lv_obj_set_width(dialog, LV_PCT(82));
    ps_ui_m3_num(dialog, LV_STYLE_MAX_WIDTH, 440, 0);
    lv_obj_remove_local_style_prop(dialog, LV_STYLE_BG_COLOR, 0);
    ps_ui_m3_apply_bg(dialog, PS_UI_M3_ROLE_SURFACE_CONTAINER);

    /* The template action row uses text buttons. Callers supply their own button roles. */
    st->footer = ps_modal_build_footer(dialog);
    if (!st->footer || !ps_modal_build_head(dialog, st->dialog.headline, close_label)) {
        lv_obj_delete(scrim);
        return NULL;
    }
    ps_ui_m3_modal_set_title(dialog, title);
    apply_compact(dialog, ps_ui_m3_compact());
    return dialog;
}

lv_obj_t *ps_ui_m3_modal_create(lv_obj_t *parent, const char *title) {
    return ps_ui_m3_modal_create_with_close_label(parent, title, LV_SYMBOL_CLOSE);
}

void ps_ui_m3_modal_set_compact(lv_obj_t *dialog, bool compact) {
    if (dialog)
        apply_compact(dialog, compact);
}

void ps_ui_m3_modal_set_width(lv_obj_t *dialog, int32_t width) {
    if (!dialog)
        return;
    ps_ui_m3_num(dialog, LV_STYLE_MAX_WIDTH, width, 0);
    lv_obj_set_width(dialog, width);
}

void ps_ui_m3_modal_set_title(lv_obj_t *dialog, const char *title) {
    modal_state_t *st = ps_modal_state(dialog);
    if (st)
        lv_label_set_text(st->dialog.headline, title ? title : "");
}

lv_obj_t *ps_ui_m3_modal_body(lv_obj_t *dialog) {
    modal_state_t *st = ps_modal_state(dialog);
    return st ? st->dialog.custom : NULL;
}

lv_obj_t *ps_ui_m3_modal_footer(lv_obj_t *dialog) {
    modal_state_t *st = ps_modal_state(dialog);
    return st ? st->footer : NULL;
}

void ps_ui_m3_modal_close(lv_obj_t *dialog) {
    modal_state_t *st = ps_modal_state(dialog);
    if (st && st->scrim.root)
        m3_tpl_scrim_destroy(&st->scrim);
}

static void confirm_delete(lv_event_t *e) {
    confirm_state_t *st = lv_event_get_user_data(e);
    if (!st)
        return;
    if (st->release)
        st->release(st->user_data);
    lv_free(st);
}

static void confirm_cancel(lv_event_t *e) {
    ps_ui_m3_modal_close(lv_event_get_user_data(e));
}

static void confirm_accept(lv_event_t *e) {
    confirm_state_t *st = lv_event_get_user_data(e);
    if (!st || !st->dialog)
        return;
    /* Close first: the dialog frees st, and the callback may delete more objects. */
    ps_ui_m3_confirm_cb_t cb = st->on_confirm;
    void *user_data = st->user_data;
    ps_ui_m3_confirm_cb_t release = st->release;
    lv_obj_t *dialog = st->dialog;
    st->release = NULL;
    ps_ui_m3_modal_close(dialog);
    if (cb)
        cb(user_data);
    if (release)
        release(user_data);
}

lv_obj_t *ps_ui_m3_confirm_dialog(lv_obj_t *parent, const char *title, const char *message,
                                  const char *confirm_label, const char *cancel_label,
                                  ps_ui_m3_confirm_cb_t on_confirm, void *user_data) {
    return ps_ui_m3_confirm_dialog_owned(parent, title, message, confirm_label, cancel_label,
                                         on_confirm, user_data, NULL);
}

lv_obj_t *ps_ui_m3_confirm_dialog_owned(lv_obj_t *parent, const char *title, const char *message,
                                        const char *confirm_label, const char *cancel_label,
                                        ps_ui_m3_confirm_cb_t on_confirm, void *user_data,
                                        ps_ui_m3_confirm_cb_t release) {
    confirm_state_t *st = lv_malloc_zeroed(sizeof(*st));
    if (!st) {
        if (release)
            release(user_data);
        return NULL;
    }
    lv_obj_t *dialog = ps_ui_m3_modal_create(parent, title);
    if (!dialog) {
        lv_free(st);
        if (release)
            release(user_data);
        return NULL;
    }
    st->on_confirm = on_confirm;
    st->release = release;
    st->user_data = user_data;
    st->dialog = dialog;
    lv_obj_set_user_data(dialog, st);
    if (!lv_obj_add_event_cb(dialog, confirm_delete, LV_EVENT_DELETE, st)) {
        lv_obj_set_user_data(dialog, NULL);
        lv_free(st);
        ps_ui_m3_modal_close(dialog);
        if (release)
            release(user_data);
        return NULL;
    }

    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_t *msg = body ? ps_ui_m3_label_create(body, message ? message : "", PS_UI_M3_TEXT_BODY,
                                                 PS_UI_M3_ROLE_ON_SURFACE_VARIANT)
                         : NULL;
    if (!msg) {
        ps_ui_m3_modal_close(dialog);
        return NULL;
    }
    lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(msg, LV_PCT(100));

    lv_obj_t *footer = ps_ui_m3_modal_footer(dialog);
    lv_obj_t *cancel = footer
                           ? ps_modal_button_create(footer, cancel_label ? cancel_label : "Cancel",
                                                    PS_MODAL_BUTTON_TEXT)
                           : NULL;
    lv_obj_t *ok = footer ? ps_modal_button_create(footer, confirm_label ? confirm_label : "OK",
                                                   PS_MODAL_BUTTON_FILLED)
                          : NULL;
    if (!cancel || !ok) {
        ps_ui_m3_modal_close(dialog);
        return NULL;
    }
    if (!lv_obj_add_event_cb(cancel, confirm_cancel, LV_EVENT_CLICKED, dialog)) {
        ps_ui_m3_modal_close(dialog);
        return NULL;
    }
    if (!lv_obj_add_event_cb(ok, confirm_accept, LV_EVENT_CLICKED, st)) {
        ps_ui_m3_modal_close(dialog);
        return NULL;
    }
    return dialog;
}
