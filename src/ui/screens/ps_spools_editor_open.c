/*
 * Purpose: Select the active host slot and open the spool editor.
 * Ownership: Delegates modal ownership to ps_spools_editor.c.
 * Threading: Single UI thread only; called from LVGL callbacks.
 * Lifetime: No retained allocations; model remains owned by the UI context.
 * Related: ui/screens/ps_spools_editor.h, ps_spools_host.h
 */
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_spools_host.h"

void ps_spool_editor_open(lv_obj_t *parent, const ps_ui_ctx *ctx) {
    if (!ctx || !ctx->model)
        return;
    if (ps_spools_host_count() == 0)
        ps_spools_host_sync(&ctx->model->spools, ctx->model->toolheads, false);
    uint8_t index = 0;
    uint32_t active = ctx->model->spools.active_id;
    if (active != 0)
        for (uint8_t i = 0; i < ps_spools_host_count(); i++) {
            const ps_spool_host_slot *slot = ps_spools_host_at(i);
            if (slot && slot->source_spool_id == active) {
                index = i;
                break;
            }
        }
    ps_spool_editor_open_slot(parent, ctx, index);
}
