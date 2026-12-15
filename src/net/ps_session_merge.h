/*
 * Purpose: Exposes bounded printer.cfg calibration values parsed from Moonraker status.
 * Ownership: Values live in a fixed session sidecar; callers copy before reuse.
 * Threading: Single session owner thread; getters return borrowed values.
 * Lifetime: Pointers remain valid until the session's next status merge.
 * Related: net/ps_session_merge.c, net/ps_session_parse.c, ui/ps_ui_types.h.
 */
#ifndef PS_SESSION_MERGE_H
#define PS_SESSION_MERGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PS_CAL_STRING_MAX 16

typedef struct ps_calibration {
    bool seen;
    bool bed_mesh_present;
    bool mesh_min_valid;
    bool mesh_max_valid;
    bool mesh_count_valid;
    float mesh_min_x;
    float mesh_min_y;
    float mesh_max_x;
    float mesh_max_y;
    uint16_t probe_count_x;
    uint16_t probe_count_y;
    char mesh_algorithm[PS_CAL_STRING_MAX];

    bool input_shaper_present;
    bool shaper_x_valid;
    bool shaper_y_valid;
    char shaper_type_x[PS_CAL_STRING_MAX];
    char shaper_type_y[PS_CAL_STRING_MAX];
    float shaper_freq_x;
    float shaper_freq_y;

    bool probe_present;
    bool probe_z_valid;
    char probe_section[PS_CAL_STRING_MAX];
    float probe_z_offset;

    bool extruder_present;
    char extruder_control[PS_CAL_STRING_MAX];
    bool extruder_pa_valid;
    float extruder_pa;
    bool extruder_nozzle_valid;
    float extruder_nozzle;
    bool extruder_max_temp_valid;
    float extruder_max_temp;

    bool bed_present;
    char bed_control[PS_CAL_STRING_MAX];
    bool bed_pid_valid;
    float pid_kp;
    float pid_ki;
    float pid_kd;
    bool bed_max_temp_valid;
    float bed_max_temp;
} ps_calibration;

struct ps_session;
const ps_calibration *ps_session_calibration_get(const struct ps_session *session);
/* Clears the calibration sidecar before a raw printer.cfg refresh cycle. */
void ps_session_calibration_reset_cfg(struct ps_session *session);
/* Parses raw Klipper INI configuration text into the session calibration sidecar. */
void ps_session_apply_calibration_cfg(struct ps_session *session, const char *cfg, size_t len);

#endif /* PS_SESSION_MERGE_H */
