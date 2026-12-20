/* Purpose: Share temperature sensor validation and selection for query and session parsers. */
/* Ownership: Mutates caller-owned sensor or snapshot values only. */
/* Threading: Reentrant across independent snapshots. */
/* Lifetime: No retained JSON values or allocations. */
/* Related: net/ps_session_merge_thermal.c and net/ps_moonraker_query_telemetry.c. */
#ifndef PS_SENSOR_PARSE_H
#define PS_SENSOR_PARSE_H

#include "core/ps_snapshot.h"
#include "core/ps_str.h"
#include "net/ps_json_access.h"
#include <math.h>

static inline bool read_sensor(yyjson_val *object, ps_sensor_state *sensor) {
    double value = number_at(object, "temperature", NAN);
    if (isfinite(value) && value >= -100.0 && value <= 500.0) {
        sensor->present = true;
        sensor->current_c = (float)value;
        return true;
    }
    return false;
}

static inline bool is_temperature_host(const char *name) {
    return strncmp(name, "temperature_host", 16) == 0 && (name[16] == '\0' || name[16] == ' ');
}

static inline int mcu_sensor_priority(const char *name) {
    if (strcmp(name, "mcu") == 0 || strcmp(name, "temperature_sensor mcu_temp") == 0 ||
        strcmp(name, "temperature_sensor mcu") == 0 ||
        strcmp(name, "temperature_sensor mainboard") == 0 ||
        strcmp(name, "temperature_sensor mainboard_temp") == 0) {
        return 3;
    }
    if (ps_contains_ci(name, "nozzle") && ps_contains_ci(name, "mcu")) {
        return 1;
    }
    if (ps_contains_ci(name, "mcu") || ps_contains_ci(name, "mainboard") ||
        ps_contains_ci(name, "board")) {
        return 2;
    }
    return 0;
}

static inline void apply_mcu_sensor(yyjson_val *object, const char *name, ps_snapshot *snapshot) {
    int priority = mcu_sensor_priority(name);
    if (priority <= 0 || priority < (int)snapshot->mcu_temp_priority) {
        return;
    }
    if (read_sensor(object, &snapshot->mcu_temp) && priority > (int)snapshot->mcu_temp_priority) {
        snapshot->mcu_temp_priority = (uint8_t)priority;
    }
}

#endif
