/*
 * Purpose: Implements bounded update/power snapshots and update-state helpers.
 * Ownership: Mutates only caller-provided values.
 * Threading: Pure single-call helpers; no shared state.
 * Lifetime: No allocation; all data stays inside the caller's struct.
 * Related: core/ps_updates.h, net/ps_updates_net.c, ui/screens/ps_system_tier.c.
 */
#include "core/ps_updates.h"

#include <string.h>

void ps_updates_init(ps_update_status *updates) {
    if (updates != NULL) {
        memset(updates->components, 0, sizeof(updates->components));
        updates->enabled = false;
        updates->available = false;
        updates->truncated = false;
        updates->busy = false;
        updates->count = 0;
    }
}

void ps_power_devices_init(ps_power_devices *power) {
    if (power != NULL) {
        memset(power->devices, 0, sizeof(power->devices));
        power->enabled = false;
        power->available = false;
        power->truncated = false;
        power->count = 0;
    }
}

const ps_update_component *ps_updates_at(const ps_update_status *updates, uint8_t index) {
    if (updates == NULL || index >= updates->count || index >= PS_UPDATE_COMPONENT_MAX) {
        return NULL;
    }
    return &updates->components[index];
}

const ps_power_device *ps_power_at(const ps_power_devices *power, uint8_t index) {
    if (power == NULL || index >= power->count || index >= PS_POWER_DEVICE_MAX) {
        return NULL;
    }
    return &power->devices[index];
}

uint8_t ps_updates_pending(const ps_update_status *updates) {
    uint8_t index;
    uint8_t pending = 0;
    if (updates == NULL) {
        return 0;
    }
    for (index = 0; index < updates->count && index < PS_UPDATE_COMPONENT_MAX; index++) {
        ps_update_state state = updates->components[index].state;
        if (state == PS_UPDATE_AVAILABLE || state == PS_UPDATE_DIRTY ||
            state == PS_UPDATE_INVALID) {
            pending++;
        }
    }
    return pending;
}

const char *ps_update_state_name(ps_update_state state) {
    switch (state) {
    case PS_UPDATE_UP_TO_DATE:
        return "up-to-date";
    case PS_UPDATE_AVAILABLE:
        return "update";
    case PS_UPDATE_DIRTY:
        return "dirty";
    case PS_UPDATE_INVALID:
        return "invalid";
    case PS_UPDATE_UNKNOWN:
    default:
        return "unknown";
    }
}
