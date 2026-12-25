/*
 * Purpose: Renders compact update rows for available and current components.
 * Ownership: Appends widgets to the caller's list body; owns no state or heap.
 * Threading: Single UI thread only; Update taps submit typed intents inline.
 * Lifetime: Widgets are LVGL-owned; callbacks re-read the current UI model by index.
 * Related: ps_system_updates.h, ps_system_updates.c, ui/ps_ui_intent.h
 */
#include "ui/screens/ps_system_updates.h"

#include <stdio.h>
#include <string.h>

#include "ps_build_config.h"

#include "config/ps_policy.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_system_pages_int.h"
#include "ui/widgets/ps_ui_widgets.h"

static lv_obj_t *list_row(lv_obj_t *parent) {
    lv_obj_t *row = ps_sys_tile(parent, PS_UI_M3_ROLE_SURFACE_LOW);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(row, ps_ui_m3_space(1), 0, ps_ui_m3_space(1));
    ps_ui_min_height(row, ps_ui_m3_scale_px(40));
    return row;
}

lv_obj_t *ps_system_updates_action(lv_obj_t *row, const char *label, int32_t min_width,
                                   ps_ui_m3_button_variant_t variant, lv_event_cb_t cb,
                                   void *data) {
    lv_obj_t *button = ps_ui_m3_button_create(row, label, variant);
    lv_obj_t *text = lv_obj_get_child(button, 0);
    int32_t width = ps_ui_m3_scale_px(min_width);
    ps_ui_dense(button);
    ps_ui_button_fit(button);
    if (text) {
        const lv_font_t *font = lv_obj_get_style_text_font(text, LV_PART_MAIN);
        lv_point_t size = {0, 0};
        if (font) {
            lv_text_get_size(&size, label, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            int32_t needed = size.x + 2 * ps_ui_m3_scale_px(8) + 2;
            if (needed > width)
                width = needed;
        }
    }
    lv_obj_set_size(button, width, ps_ui_m3_scale_px(34));
    lv_obj_set_ext_click_area(button, ps_ui_m3_scale_px(7));
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, data);
    return button;
}

lv_obj_t *ps_system_updates_row(lv_obj_t *parent, const char *name, const char *detail) {
    lv_obj_t *row = list_row(parent);
    lv_obj_t *info = ps_ui_col(row);
    lv_obj_set_flex_grow(info, 1);
    ps_ui_pad(info, 0, 0, 0);
    lv_obj_t *title = ps_ui_label(info, name, PS_UI_M3_TEXT_LABEL, PS_UI_M3_ROLE_ON_SURFACE);
    ps_ui_text_font(title, ps_ui_m3_font_base(12));
    ps_ui_fit(title);
    lv_obj_t *sub = ps_ui_caption(info, detail, PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(sub, ps_ui_m3_font_base(10));
    ps_ui_fit(sub);
    return row;
}

static bool component_update_ready(const ps_ui_model *model) {
    return model && model->link_state == PS_LINK_LIVE && !model->link_stale &&
           model->control_enabled && ps_ui_intent_control() && !model->updates_refreshing &&
           !model->updates_installing && !model->updates.busy &&
           !ps_print_state_is_active(model->snap.state);
}

static void update_pressed(lv_event_t *e) {
    int32_t index = (int32_t)(intptr_t)lv_event_get_user_data(e);
    const ps_ui_model *model = ps_ui_model_get();
    if (!component_update_ready(model) || !ps_policy_allow_updates_ui() || index < 0 ||
        index >= model->updates.count) {
        return;
    }
    const ps_update_component *component = &model->updates.components[index];
    if (component->state == PS_UPDATE_UP_TO_DATE || component->name[0] == '\0') {
        return;
    }
    (void)ps_ui_intent_submit(ps_intent_update_component(component->name));
}

void ps_system_updates_row_available(lv_obj_t *parent, uint8_t index,
                                     const ps_update_component *component) {
    char version[112];
    const char *current;
    const char *remote;
    if (!parent || !component) {
        return;
    }
    current = component->current[0] ? component->current : PS_UI_TR(version_installed_fallback);
    remote = component->remote[0] ? component->remote : PS_UI_TR(unknown);
    if (strcmp(component->name, "picoscreen") == 0) {
        const char *running = "v" PS_VERSION;
        if (component->state == PS_UPDATE_AVAILABLE) {
            snprintf(version, sizeof(version), "%s -> v%s", running,
                     remote + (*remote == 'v' || *remote == 'V'));
        } else {
            snprintf(version, sizeof(version), "%s -> %s • %s", running, remote,
                     ps_update_state_name(component->state));
        }
    } else if (component->state == PS_UPDATE_AVAILABLE) {
        snprintf(version, sizeof(version), "%s -> %s", current, remote);
    } else {
        snprintf(version, sizeof(version), "%s -> %s • %s", current, remote,
                 ps_update_state_name(component->state));
    }
    lv_obj_t *row = ps_system_updates_row(parent, component->name, version);
    lv_obj_t *button = ps_system_updates_action(row, PS_UI_TR(update), 76, PS_UI_M3_BUTTON_FILLED,
                                                update_pressed, (void *)(intptr_t)index);
    lv_obj_set_state(button, LV_STATE_DISABLED, !component_update_ready(ps_ui_model_get()));
}

void ps_system_updates_status(lv_obj_t *row, const char *label, bool current) {
    lv_obj_t *chip =
        ps_ui_chip(row, label, current ? PS_UI_M3_ROLE_SUCCESS : PS_UI_M3_ROLE_SURFACE_HIGH,
                   current ? PS_UI_M3_ROLE_ON_SUCCESS : PS_UI_M3_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(chip, ps_ui_m3_font_base(10));
}

void ps_system_updates_row_uptodate(lv_obj_t *parent, const ps_update_component *component) {
    if (!parent || !component)
        return;
    char installed[64];
    if (strcmp(component->name, "picoscreen") == 0) {
        /* PicoScreen registers its Moonraker component on Stable. */
        snprintf(installed, sizeof(installed), PS_UI_TR(version_stable_format), PS_VERSION);
    } else {
        snprintf(installed, sizeof(installed), "%s",
                 component->current[0] ? component->current : PS_UI_TR(version_installed_fallback));
    }
    lv_obj_t *row = ps_system_updates_row(parent, component->name, installed);
    ps_system_updates_status(row, PS_UI_TR(up_to_date), true);
}
