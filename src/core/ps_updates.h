/*
 * Purpose: Defines bounded Moonraker update-manager and power-device snapshots.
 * Ownership: Caller owns every value; parsers copy bounded strings only.
 * Threading: Pure value operations; one owner thread at a time.
 * Lifetime: Fixed arrays only; no heap and no retained JSON.
 * Related: core/ps_updates.c, net/ps_updates_net.c, ui/ps_ui_types.h.
 */
#ifndef PS_UPDATES_H
#define PS_UPDATES_H

#include <stdbool.h>
#include <stdint.h>

#define PS_UPDATE_COMPONENT_MAX 12
#define PS_UPDATE_NAME_MAX 48
#define PS_UPDATE_VERSION_MAX 48
#define PS_POWER_DEVICE_MAX 8
#define PS_POWER_NAME_MAX 48
#define PS_POWER_STATUS_MAX 16

typedef enum ps_update_state {
    PS_UPDATE_UNKNOWN = 0,
    PS_UPDATE_UP_TO_DATE,
    PS_UPDATE_AVAILABLE,
    PS_UPDATE_DIRTY,
    PS_UPDATE_INVALID
} ps_update_state;

typedef struct ps_update_component {
    char name[PS_UPDATE_NAME_MAX];
    char current[PS_UPDATE_VERSION_MAX];
    char remote[PS_UPDATE_VERSION_MAX];
    uint32_t commits_behind;
    bool detached;
    ps_update_state state;
} ps_update_component;

typedef struct ps_update_status {
    bool enabled;
    bool available;
    bool truncated;
    bool busy;
    uint8_t count;
    ps_update_component components[PS_UPDATE_COMPONENT_MAX];
} ps_update_status;

typedef struct ps_power_device {
    char device[PS_POWER_NAME_MAX];
    char status[PS_POWER_STATUS_MAX];
    bool on;
    bool locked_while_printing;
} ps_power_device;

typedef struct ps_power_devices {
    bool enabled;
    bool available;
    bool truncated;
    uint8_t count;
    ps_power_device devices[PS_POWER_DEVICE_MAX];
} ps_power_devices;

void ps_updates_init(ps_update_status *updates);
void ps_power_devices_init(ps_power_devices *power);
const ps_update_component *ps_updates_at(const ps_update_status *updates, uint8_t index);
const ps_power_device *ps_power_at(const ps_power_devices *power, uint8_t index);
uint8_t ps_updates_pending(const ps_update_status *updates);
const char *ps_update_state_name(ps_update_state state);

#endif /* PS_UPDATES_H */
