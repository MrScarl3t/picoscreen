/*
 * Purpose: Selects a preheat material and targets the selected tool's heater.
 * Ownership: Creates one modal subtree; per-dialog state is owned by the dialog.
 * Threading: Single UI thread; callbacks submit typed command intents.
 * Lifetime: State freed on LV_EVENT_DELETE of the dialog.
 * Related: ui/screens/ps_modals.h, core/ps_intent.h, core/ps_spools.h
 */
#include "ui/screens/ps_modals.h"

#include <stdio.h>

#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

typedef struct {
    bool available;
    int loaded_preset;
    uint8_t preset;
} preheat_tool;

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *presets;
    lv_obj_t *targets;
    preheat_tool tools[PS_PREHEAT_TOOL_COUNT];
    uint8_t active;
    bool has_bed;
} preheat_state;

#if PS_TIER_ID >= 3
static int spool_preset(const ps_spools *spools, uint32_t id) {
    const ps_spool *spool = ps_spools_find(spools, id);
    return spool ? ps_intent_preset_index(spool->material) : -1;
}

static int loaded_preset(const ps_spools *spools, uint8_t tool, bool single_tool) {
    for (uint8_t i = 0; i < spools->lane_count && i < PS_TOOL_LANE_MAX; i++) {
        const ps_tool_lane *lane = &spools->lanes[i];
        if (!lane->present || lane->index != tool)
            continue;
        if (lane->material[0])
            return ps_intent_preset_index(lane->material);
        if (lane->spool_id > 0)
            return spool_preset(spools, (uint32_t)lane->spool_id);
    }
    /* A global Spoolman id identifies the nozzle only on a single-tool printer. */
    return single_tool && tool == 0 ? spool_preset(spools, spools->active_id) : -1;
}
#endif

static void preheat_detect(preheat_state *st, const ps_ui_model *model) {
    st->active = PS_PREHEAT_TOOL_COUNT;
    if (!model)
        return;

    uint8_t count = 0;
    for (uint8_t i = 0; i < PS_PREHEAT_TOOL_COUNT; i++) {
        preheat_tool *tool = &st->tools[i];
        tool->loaded_preset = -1;
        tool->available = ps_intent_preheat_tool_available(&model->caps, i);
        if (tool->available) {
            if (count == 0)
                st->active = i;
            count++;
        }
    }

    st->has_bed = (model->caps.flags & PS_CAP_HEATER_BED) != 0;
#if PS_TIER_ID >= 3
    bool single_tool = count == 1 && model->toolheads <= 1;
    for (uint8_t i = 0; i < PS_PREHEAT_TOOL_COUNT; i++) {
        if (st->tools[i].available)
            st->tools[i].loaded_preset = loaded_preset(&model->spools, i, single_tool);
    }
#endif
}

static bool preheat_bed(const preheat_state *st) {
    return st->active == 0 && st->has_bed;
}

static uint8_t preheat_preset(const preheat_tool *tool) {
    return tool->loaded_preset >= 0 ? (uint8_t)tool->loaded_preset : tool->preset;
}

static void preheat_paint(preheat_state *st) {
    if (st->active >= PS_PREHEAT_TOOL_COUNT) {
        lv_obj_set_hidden(st->presets, true);
        lv_label_set_text(st->targets, PS_UI_TR(unavailable));
        return;
    }
    const preheat_tool *tool = &st->tools[st->active];
    const ps_material_preset *preset = ps_intent_preset(preheat_preset(tool));
    bool loaded = tool->loaded_preset >= 0;
    lv_obj_set_hidden(st->presets, loaded);
    if (!loaded && !ps_ui_m3_button_get_checked(lv_obj_get_child(st->presets, tool->preset)))
        ps_ui_m3_connected_group_select(st->presets, tool->preset, false);

    char material[64];
    if (loaded)
        snprintf(material, sizeof(material), PS_UI_TR(preheat_loaded_material), preset->name);
    else
        snprintf(material, sizeof(material), "%s", preset->name);

    char text[144];
    if (preheat_bed(st)) {
        snprintf(text, sizeof(text), "%s %d°C\n%s %d°C", material, (int)preset->toolhead_c,
                 PS_UI_TR(bed), (int)preset->bed_c);
    } else {
        snprintf(text, sizeof(text), "%s %d°C", material, (int)preset->toolhead_c);
    }
    lv_label_set_text(st->targets, text);
}

static void preheat_pick_tool(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    int32_t tool = lv_obj_get_index(lv_event_get_current_target(e));
    if (tool < 0 || tool >= PS_PREHEAT_TOOL_COUNT || !st->tools[tool].available ||
        tool == st->active)
        return;
    st->active = (uint8_t)tool;
    preheat_paint(st);
    ps_modal_finish(st->dialog);
}

static void preheat_pick_preset(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    int32_t index = lv_obj_get_index(lv_event_get_current_target(e));
    if (st->active >= PS_PREHEAT_TOOL_COUNT || index < 0 || index > UINT8_MAX ||
        !ps_intent_preset((uint8_t)index))
        return;
    preheat_tool *tool = &st->tools[st->active];
    if (tool->loaded_preset >= 0)
        return;
    tool->preset = (uint8_t)index;
    preheat_paint(st);
}

static void preheat_apply(lv_event_t *e) {
    preheat_state *st = lv_event_get_user_data(e);
    if (st->active >= PS_PREHEAT_TOOL_COUNT)
        return;
    uint8_t preset = preheat_preset(&st->tools[st->active]);
    ps_command_intent intent = ps_intent_preheat_tool(preset, st->active, preheat_bed(st));
    ps_ui_m3_modal_close(st->dialog);
    (void)ps_ui_intent_submit(intent);
}

static void preheat_delete(lv_event_t *e) {
    lv_free(lv_event_get_user_data(e));
}

static lv_obj_t *preheat_segment(lv_obj_t *group, const char *label, bool selected,
                                 lv_event_cb_t clicked, preheat_state *st) {
    lv_obj_t *button = ps_ui_m3_connected_group_add(group, label, selected, clicked, st);
    lv_obj_set_flex_grow(button, 1);
    lv_obj_set_width(button, 0);
    return button;
}

static void preheat_build_tools(lv_obj_t *body, preheat_state *st) {
    lv_obj_t *group = ps_ui_m3_connected_group_create(body);
    lv_obj_set_width(group, LV_PCT(100));
    static const char *const labels[PS_PREHEAT_TOOL_COUNT] = {"T0", "T1", "T2", "T3"};
    const uint32_t colors[PS_PREHEAT_TOOL_COUNT] = {
        ps_ui_m3_role_rgb(PS_UI_M3_ROLE_PRIMARY), ps_ui_m3_series_rgb(PS_UI_M3_SERIES_T1),
        ps_ui_m3_series_rgb(PS_UI_M3_SERIES_BED), ps_ui_m3_series_rgb(PS_UI_M3_SERIES_CHAMBER)};
    for (uint8_t i = 0; i < PS_PREHEAT_TOOL_COUNT; i++) {
        lv_obj_t *button =
            preheat_segment(group, labels[i], i == st->active, preheat_pick_tool, st);
        lv_obj_t *text = lv_obj_get_child(button, 0);
        lv_obj_set_flex_flow(button, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(button, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER);
        ps_ui_pad(button, 0, 0, ps_ui_m3_space(1));
        uint32_t color =
            i != 0 && colors[i] == colors[0] ? ps_ui_m3_series_rgb(PS_UI_M3_SERIES_MCU) : colors[i];
        ps_ui_color_swatch(button, color, ps_ui_m3_space(2));

        if (!st->tools[i].available) {
            lv_obj_add_style(button, ps_ui_m3_bg_style(PS_UI_M3_ROLE_SURFACE_CONTAINER),
                             LV_STATE_DISABLED);
            lv_obj_add_style(text, ps_ui_m3_fg_style(PS_UI_M3_ROLE_ON_SURFACE_VARIANT),
                             LV_STATE_DISABLED);
            lv_obj_set_state(button, LV_STATE_DISABLED, true);
            lv_obj_set_state(text, LV_STATE_DISABLED, true);
        }
    }
}

void ps_modal_preheat(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    lv_obj_t *dialog = ps_modal_open(parent, PS_UI_TR(preheat));
    if (!dialog)
        return;
    preheat_state *st = lv_malloc(sizeof(*st));
    if (!st) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    *st = (preheat_state){.dialog = dialog};
    if (!lv_obj_add_event_cb(dialog, preheat_delete, LV_EVENT_DELETE, st)) {
        lv_free(st);
        ps_ui_m3_modal_close(dialog);
        return;
    }
    preheat_detect(st, ctx ? ctx->model : NULL);

    lv_obj_t *body = ps_ui_m3_modal_body(dialog);
    lv_obj_set_width(body, LV_PCT(100));
    ps_ui_pad(body, 0, ps_ui_m3_space(1), ps_ui_m3_space(1));
    preheat_build_tools(body, st);

    st->presets = ps_ui_m3_connected_group_create(body);
    lv_obj_set_width(st->presets, LV_PCT(100));
    const ps_material_preset *preset;
    const lv_font_t *font = ps_ui_m3_font_base(LV_MAX(12, ps_ui_m3_scale_px(12)));
    for (uint8_t i = 0; (preset = ps_intent_preset(i)) != NULL; i++) {
        lv_obj_t *button =
            preheat_segment(st->presets, preset->name, i == 0, preheat_pick_preset, st);
        ps_ui_m3_ptr(lv_obj_get_child(button, 0), LV_STYLE_TEXT_FONT, font, 0);
    }

    st->targets = ps_ui_m3_label_create(body, "", PS_UI_M3_TEXT_BODY, PS_UI_M3_ROLE_ON_SURFACE);
    lv_obj_set_width(st->targets, LV_PCT(100));

    lv_obj_t *apply = ps_modal_footer_button(dialog, PS_UI_TR(apply), PS_UI_M3_BUTTON_FILLED);
    if (!apply) {
        ps_ui_m3_modal_close(dialog);
        return;
    }
    lv_obj_set_state(apply, LV_STATE_DISABLED, st->active >= PS_PREHEAT_TOOL_COUNT);
    lv_obj_add_event_cb(apply, preheat_apply, LV_EVENT_CLICKED, st);
    preheat_paint(st);
    ps_modal_finish(dialog);
}
