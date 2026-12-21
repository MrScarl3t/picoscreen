/*
 * Purpose: Renders Spools slot cards with full filament ring, active badge, and tap routing.
 * Ownership: Creates card widgets under parent; module keeps no state.
 * Thread/reentrancy: Single UI thread only; click callbacks open modals on the UI layer.
 * Allocation/lifetime: Cards own copied spool targets until widget deletion.
 * Related: ps_spools_cards.h, ps_spools_item.h, ps_spools_editor.h, ui/ps_ui_util.h
 */
#include "ui/screens/ps_spools_cards.h"

#include <stdio.h>
#include <string.h>

#include "m3e/m3e_card.h"
#include "m3e/m3e_tokens.h"
#include "m3e/m3e_viz.h"

#include "ui/ps_ui.h"
#include "ui/ps_ui_util.h"
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_spools_filter.h"
#include "ui/screens/ps_spools_item.h"

typedef struct {
    uint32_t spool_id;
    uint8_t slot_index;
} spool_card_target;

static void open_editor(lv_event_t *e) {
    uint8_t slot_index = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    ps_spool_editor_open_slot(ps_ui_layer(), ps_ui_ctx_get(), slot_index);
}

static void open_item(lv_event_t *e) {
    const spool_card_target *target = lv_event_get_user_data(e);
    ps_spools_item_open(ps_ui_layer(), ps_ui_ctx_get(), target->spool_id, target->slot_index);
}

static void free_card_target(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static const ps_spool *slot_source_spool(const ps_spool_host_slot *slot) {
    const ps_ui_ctx *ctx = ps_ui_ctx_get();
    if (!slot || !ctx || !ctx->model || slot->source_spool_id == 0)
        return NULL;
    return ps_spools_find(&ctx->model->spools, slot->source_spool_id);
}

static const char *card_title(const ps_spool_host_slot *slot, bool inventory) {
    if (inventory) {
        const ps_spool *spool = slot_source_spool(slot);
        if (spool && spool->name[0])
            return spool->name;
    }
    return slot->label;
}

static void detail_text(char *buf, size_t cap, const ps_spool_host_slot *slot) {
    if (!slot->present) {
        snprintf(buf, cap, "Empty • tap to assign");
        return;
    }
    const char *material = slot->material[0] ? slot->material : "Loaded";
    bool grouped = slot->group != PS_SPOOL_GROUP_OFF;
    const char *group = ps_spools_host_group_label(slot->group);
    if (grouped && slot->has_pct)
        snprintf(buf, cap, "%s • %s • %u%%", material, group, (unsigned)slot->pct);
    else if (grouped)
        snprintf(buf, cap, "%s • %s", material, group);
    else if (slot->has_pct && slot->grams > 0.0f)
        snprintf(buf, cap, "%s • %.0f g • %u%%", material, (double)slot->grams,
                 (unsigned)slot->pct);
    else if (slot->has_pct)
        snprintf(buf, cap, "%s • %u%%", material, (unsigned)slot->pct);
    else
        snprintf(buf, cap, "%s • %.0f g", material, (double)slot->grams);
}

static lv_obj_t *act_pill(lv_obj_t *parent, bool active) {
    int32_t height = m3e_scale_px(16);
    lv_obj_t *pill = ps_ui_flat_box(parent, height, M3E_ROLE_PRIMARY, false);
    if (!active)
        ps_ui_transparent(pill);
    lv_obj_set_size(pill, m3e_scale_px(30), height);
    lv_obj_t *label = ps_ui_label(pill, active ? "ACT" : "", M3E_TEXT_MICRO, M3E_ROLE_ON_PRIMARY);
    lv_obj_set_clickable(label, false);
    return pill;
}

lv_obj_t *ps_spools_card_create(lv_obj_t *parent, const ps_spool_host_slot *slot, bool list,
                                bool fill, bool inventory, int32_t ring_px) {
    ps_card_parts card = ps_ui_card(parent, NULL, M3E_CARD_STANDARD);
    lv_obj_set_flex_grow(card.card, 1);
    lv_obj_set_height(card.card, fill ? LV_PCT(100) : (list ? 104 : 120));
    ps_ui_card_fill(&card);
    ps_ui_pad(card.card, m3e_space(1), m3e_scale_px(1), 0);
    lv_event_cb_t tap = open_editor;
    void *target = (void *)(uintptr_t)slot->index;
    if (inventory && slot->source_spool_id != 0) {
        spool_card_target *item = lv_malloc(sizeof(*item));
        if (item) {
            *item = (spool_card_target){slot->source_spool_id, slot->index};
            lv_obj_add_event_cb(card.card, free_card_target, LV_EVENT_DELETE, item);
        }
        tap = item ? open_item : NULL;
        target = item;
    }
    lv_obj_set_flex_flow(card.header, LV_FLEX_FLOW_ROW);
    if (tap) {
        lv_obj_add_event_cb(card.card, tap, LV_EVENT_CLICKED, target);
        lv_obj_add_event_cb(card.header, tap, LV_EVENT_CLICKED, target);
    }
    lv_obj_set_clickable(card.header, true);
    lv_obj_set_flex_align(card.header, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_height(card.header, m3e_scale_px(20));
    const char *name = card_title(slot, inventory);
    char title_text[32];
    const char *suffix = inventory ? NULL : strstr(name, " (T");
    if (suffix) {
        if (ps_spools_filter_selected() >= 0)
            snprintf(title_text, sizeof(title_text), "%.*s", (int)(suffix - name), name);
        else
            snprintf(title_text, sizeof(title_text), "%.*s · T%u", (int)(suffix - name), name,
                     (unsigned)slot->tool);
        name = title_text;
    }
    lv_obj_t *title = ps_ui_label(card.header, name, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE);
    ps_ui_text_center(title);
    ps_ui_text_font(title, &lv_font_montserrat_10);
    ps_ui_single_line(title);
    lv_obj_set_width(title, 0);
    lv_obj_set_flex_grow(title, 1);
    (void)act_pill(card.header, slot->active);

    lv_obj_set_flex_flow(card.body, list ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card.body, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    ps_ui_pad(card.body, 0, 1, 4);

    lv_obj_t *ring_box = ps_ui_row(card.body);
    lv_obj_set_size(ring_box, ring_px, ring_px);
    lv_obj_set_flex_align(ring_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_clickable(ring_box, false);
    lv_obj_t *ring = m3e_spool_ring_create(ring_box, ring_px);
    m3e_spool_ring_set_color(ring, slot->present ? slot->rgb : 0);
    m3e_spool_ring_set_value(ring, slot->has_pct ? (int32_t)slot->pct : 0);

    char line[80];
    detail_text(line, sizeof(line), slot);
    lv_obj_t *detail = ps_ui_label(card.body, line, M3E_TEXT_LABEL, M3E_ROLE_ON_SURFACE_VARIANT);
    ps_ui_text_font(detail, ring_px >= 100 ? &lv_font_montserrat_12 : &lv_font_montserrat_10);
    if (list) {
        lv_obj_set_flex_grow(detail, 1);
        lv_obj_set_width(detail, 0);
        ps_ui_single_line(detail);
    } else {
        lv_obj_set_width(detail, LV_PCT(100));
        ps_ui_text_center(detail);
        lv_label_set_long_mode(detail, LV_LABEL_LONG_DOT);
    }
    return card.card;
}
