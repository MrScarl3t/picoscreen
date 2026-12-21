/*
 * Purpose: generic modal scrim/dialog, confirm dialog and fading toast.
 * Ownership: dialogs own their scrim; callback state freed on dialog delete.
 * Thread/reentrancy: single UI thread only.
 * Allocation/lifetime: confirm state allocated per dialog; toast self-deletes.
 * Related: m3e_button, m3e_tokens, m3e_modal_temp.c.
 */
#include "m3e/m3e_modal.h"

#include "m3e/m3e_button.h"
#include "m3e/m3e_tokens.h"

typedef struct {
    m3e_confirm_cb_t on_confirm;
    m3e_confirm_cb_t release;
    void *user_data;
} confirm_state_t;

static void toast_opa_exec(void *var, int32_t value) {
    lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)LV_CLAMP(value, 0, 255), 0);
}

static void toast_y_exec(void *var, int32_t value) {
    lv_obj_set_style_translate_y((lv_obj_t *)var, value, 0);
}

static void toast_done(lv_anim_t *a) {
    lv_obj_delete((lv_obj_t *)a->var);
}

static void modal_close_event(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

/* Compact spacing: 18 px radius, 12 px padding, 12 px header, 32x32 close. */
static void apply_compact(lv_obj_t *dialog, bool compact) {
    lv_obj_set_style_radius(dialog, compact ? 18 : 22, 0);
    lv_obj_set_style_pad_all(dialog, compact ? m3e_space(3) : m3e_space(6), 0);
    lv_obj_set_style_pad_row(dialog, compact ? m3e_space(2) : m3e_space(4), 0);
    lv_obj_t *head = lv_obj_get_child(dialog, 0);
    lv_obj_t *title = head ? lv_obj_get_child(head, 0) : NULL;
    lv_obj_t *close = head ? lv_obj_get_child(head, 1) : NULL;
    if (title) {
        lv_obj_remove_style(title, m3e_text_style(M3E_TEXT_TITLE), 0);
        lv_obj_remove_style(title, m3e_text_style(M3E_TEXT_CAPTION), 0);
        lv_obj_add_style(title, m3e_text_style(compact ? M3E_TEXT_CAPTION : M3E_TEXT_TITLE), 0);
    }
    if (close) {
        int32_t size = m3e_scale_px(32);
        lv_obj_set_size(close, size, size);
        lv_obj_set_style_min_width(close, 0, 0);
        lv_obj_set_style_min_height(close, 0, 0);
        lv_obj_set_style_pad_all(close, 0, 0);
        lv_obj_set_style_radius(close, LV_RADIUS_CIRCLE, 0);
        m3e_style_apply_bg(close, M3E_ROLE_SECONDARY_CONTAINER);
        m3e_style_apply_fg(lv_obj_get_child(close, 0), M3E_ROLE_ON_SECONDARY_CONTAINER);
        lv_obj_set_style_bg_opa(close, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(close, 0, 0);
        lv_obj_set_ext_click_area(close, compact ? 10 : 8);
    }
}

lv_obj_t *m3e_modal_create(lv_obj_t *parent, const char *title) {
    lv_obj_t *scrim = lv_obj_create(parent);
    lv_obj_set_scrollable(scrim, false);
    lv_obj_set_ignore_layout(scrim, true);
    lv_obj_set_size(scrim, LV_PCT(100), LV_PCT(100));
    lv_obj_set_pos(scrim, 0, 0);
    m3e_style_apply_bg(scrim, M3E_ROLE_SCRIM);
    lv_obj_set_style_bg_opa(scrim, LV_OPA_60, 0);
    lv_obj_set_style_border_width(scrim, 0, 0);
    lv_obj_set_style_radius(scrim, 0, 0);
    lv_obj_set_style_pad_all(scrim, 0, 0);

    lv_obj_t *dialog = lv_obj_create(scrim);
    lv_obj_set_scrollable(dialog, false);
    lv_obj_set_width(dialog, LV_PCT(82));
    lv_obj_set_height(dialog, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(dialog, 440, 0);
    lv_obj_center(dialog);
    m3e_style_apply_bg(dialog, M3E_ROLE_SURFACE_CONTAINER);
    m3e_style_apply_shape(dialog, M3E_SHAPE_XXL);
    lv_obj_set_style_shadow_width(dialog, 24, 0);
    lv_obj_set_style_shadow_opa(dialog, LV_OPA_30, 0);
    lv_obj_set_style_shadow_color(dialog, m3e_color(M3E_ROLE_SHADOW), 0);
    lv_obj_set_flex_flow(dialog, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *head = lv_obj_create(dialog);
    lv_obj_set_scrollable(head, false);
    lv_obj_set_width(head, LV_PCT(100));
    lv_obj_set_height(head, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(head, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(head, 0, 0);
    lv_obj_set_style_pad_all(head, 0, 0);
    lv_obj_set_flex_flow(head, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(head, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(head, m3e_space(2), 0);

    lv_obj_t *title_label =
        m3e_label_create(head, title ? title : "", M3E_TEXT_TITLE, M3E_ROLE_ON_SURFACE);
    lv_label_set_long_mode(title_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_flex_grow(title_label, 1);

    lv_obj_t *close = m3e_button_create(head, LV_SYMBOL_CLOSE, M3E_BUTTON_TEXT);
    lv_obj_t *close_label = lv_obj_get_child(close, 0);
    if (close_label)
        lv_obj_set_style_text_font(close_label, m3e_font_resolve(&lv_font_montserrat_16), 0);
    lv_obj_add_event_cb(close, modal_close_event, LV_EVENT_CLICKED, dialog);

    lv_obj_t *body = lv_obj_create(dialog);
    lv_obj_set_scrollable(body, false);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_height(body, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, m3e_space(2), 0);

    lv_obj_t *footer = lv_obj_create(dialog);
    lv_obj_set_scrollable(footer, false);
    lv_obj_set_width(footer, LV_PCT(100));
    lv_obj_set_height(footer, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(footer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(footer, 0, 0);
    lv_obj_set_style_pad_all(footer, 0, 0);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(footer, m3e_space(2), 0);
    apply_compact(dialog, m3e_tokens_compact());
    return dialog;
}

void m3e_modal_set_compact(lv_obj_t *dialog, bool compact) {
    if (dialog)
        apply_compact(dialog, compact);
}

void m3e_modal_set_title(lv_obj_t *dialog, const char *title) {
    if (!dialog)
        return;
    lv_obj_t *head = lv_obj_get_child(dialog, 0);
    lv_obj_t *label = head ? lv_obj_get_child(head, 0) : NULL;
    if (label)
        lv_label_set_text(label, title ? title : "");
}

lv_obj_t *m3e_modal_body(lv_obj_t *dialog) {
    return dialog ? lv_obj_get_child(dialog, 1) : NULL;
}

lv_obj_t *m3e_modal_footer(lv_obj_t *dialog) {
    return dialog ? lv_obj_get_child(dialog, 2) : NULL;
}

void m3e_modal_close(lv_obj_t *dialog) {
    if (!dialog)
        return;
    lv_obj_t *scrim = lv_obj_get_parent(dialog);
    if (scrim)
        lv_obj_delete(scrim);
}

static void confirm_delete(lv_event_t *e) {
    confirm_state_t *st = lv_event_get_user_data(e);
    if (st->release)
        st->release(st->user_data);
    lv_free(st);
}

static void confirm_cancel(lv_event_t *e) {
    m3e_modal_close(lv_event_get_user_data(e));
}

static void confirm_accept(lv_event_t *e) {
    confirm_state_t *st = lv_event_get_user_data(e);
    lv_obj_t *dialog = lv_obj_get_parent(lv_event_get_target(e));
    dialog = lv_obj_get_parent(dialog);
    if (!st || !dialog)
        return;
    /* Close first: the dialog frees st, and the callback may delete more objects. */
    m3e_confirm_cb_t cb = st->on_confirm;
    void *user_data = st->user_data;
    m3e_confirm_cb_t release = st->release;
    st->release = NULL;
    m3e_modal_close(dialog);
    if (cb)
        cb(user_data);
    if (release)
        release(user_data);
}

lv_obj_t *m3e_confirm_dialog(lv_obj_t *parent, const char *title, const char *message,
                             const char *confirm_label, const char *cancel_label,
                             m3e_confirm_cb_t on_confirm, void *user_data) {
    return m3e_confirm_dialog_owned(parent, title, message, confirm_label, cancel_label, on_confirm,
                                    user_data, NULL);
}

lv_obj_t *m3e_confirm_dialog_owned(lv_obj_t *parent, const char *title, const char *message,
                                   const char *confirm_label, const char *cancel_label,
                                   m3e_confirm_cb_t on_confirm, void *user_data,
                                   m3e_confirm_cb_t release) {
    confirm_state_t *st = lv_malloc(sizeof(*st));
    if (!st) {
        if (release)
            release(user_data);
        return NULL;
    }
    lv_obj_t *dialog = m3e_modal_create(parent, title);
    if (!dialog) {
        lv_free(st);
        if (release)
            release(user_data);
        return NULL;
    }
    st->on_confirm = on_confirm;
    st->release = release;
    st->user_data = user_data;
    lv_obj_set_user_data(dialog, st);
    lv_obj_add_event_cb(dialog, confirm_delete, LV_EVENT_DELETE, st);

    lv_obj_t *body = m3e_modal_body(dialog);
    lv_obj_t *msg =
        m3e_label_create(body, message ? message : "", M3E_TEXT_BODY, M3E_ROLE_ON_SURFACE_VARIANT);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(msg, LV_PCT(100));

    lv_obj_t *footer = m3e_modal_footer(dialog);
    lv_obj_t *cancel =
        m3e_button_create(footer, cancel_label ? cancel_label : "Cancel", M3E_BUTTON_TEXT);
    lv_obj_t *ok =
        m3e_button_create(footer, confirm_label ? confirm_label : "OK", M3E_BUTTON_FILLED);
    lv_obj_add_event_cb(cancel, confirm_cancel, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(ok, confirm_accept, LV_EVENT_CLICKED, st);
    return dialog;
}

lv_obj_t *m3e_toast_create(lv_obj_t *parent, const char *text, uint32_t duration_ms) {
    lv_obj_t *toast = lv_obj_create(parent);
    lv_obj_set_scrollable(toast, false);
    lv_obj_set_ignore_layout(toast, true);
    lv_obj_set_size(toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    m3e_style_apply_bg(toast, M3E_ROLE_SURFACE_CONTAINER_HIGH);
    m3e_style_apply_shape(toast, M3E_SHAPE_FULL);
    lv_obj_set_style_border_width(toast, 1, 0);
    lv_obj_set_style_border_color(toast, m3e_color(M3E_ROLE_PRIMARY), 0);
    lv_obj_set_style_border_opa(toast, LV_OPA_COVER, 0);
    /* Reference toast: px-3.5 (14 px), py-1.5 (6 px), bottom-3 (12 px). */
    lv_obj_set_style_pad_hor(toast, 14, 0);
    lv_obj_set_style_pad_ver(toast, 6, 0);
    lv_obj_set_style_shadow_width(toast, 12, 0);
    lv_obj_set_style_shadow_opa(toast, LV_OPA_20, 0);
    lv_obj_set_style_shadow_color(toast, m3e_color(M3E_ROLE_SHADOW), 0);
    lv_obj_set_flex_flow(toast, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(toast, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(toast, m3e_space(2), 0);
    lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -m3e_space(3));

    lv_obj_t *dot = lv_obj_create(toast);
    lv_obj_set_scrollable(dot, false);
    lv_obj_set_size(dot, 8, 8);
    lv_obj_set_style_bg_color(dot, m3e_color(M3E_ROLE_PRIMARY), 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_set_style_pad_all(dot, 0, 0);
    m3e_label_create(toast, text ? text : "", M3E_TEXT_CAPTION, M3E_ROLE_ON_SURFACE);

    lv_obj_set_style_opa(toast, LV_OPA_TRANSP, 0);
    lv_obj_set_style_translate_y(toast, m3e_space(1), 0);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, toast);
    lv_anim_set_exec_cb(&a, toast_opa_exec);
    lv_anim_set_values(&a, LV_OPA_TRANSP, LV_OPA_COVER);
    lv_anim_set_duration(&a, 140);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
    lv_anim_init(&a);
    lv_anim_set_var(&a, toast);
    lv_anim_set_exec_cb(&a, toast_y_exec);
    lv_anim_set_values(&a, m3e_space(1), 0);
    lv_anim_set_duration(&a, 140);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
    lv_anim_start(&a);
    lv_anim_init(&a);
    lv_anim_set_var(&a, toast);
    lv_anim_set_exec_cb(&a, toast_opa_exec);
    lv_anim_set_values(&a, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_duration(&a, 240);
    lv_anim_set_delay(&a, duration_ms + 140);
    lv_anim_set_early_apply(&a, false);
    lv_anim_set_completed_cb(&a, toast_done);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in);
    lv_anim_start(&a);
    return toast;
}
