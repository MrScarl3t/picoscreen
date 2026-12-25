/*
 * Purpose: Provides deterministic printer data so snapshots and the SDL preview are stable.
 * Ownership: Caller owns the model; no module state.
 * Threading: Pure fill for one caller.
 * Lifetime: Copies bounded strings into the model.
 * Related: sim/ps_mock.h, ui/ps_ui_types.h
 */
#include "ps_mock.h"

#include <string.h>

#include "config/ps_settings.h"
#include "core/ps_budget.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"

static void set_str(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap)
        n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

void ps_mock_fill(ps_ui_model *m, bool printing, bool full_caps) {
    memset(m, 0, sizeof(*m));
    m->mock_host_metrics = true;
    m->mock_usb_lan = full_caps;
    m->host_metrics = (ps_host_metrics){
        .valid = PS_HOST_METRIC_CPU | PS_HOST_METRIC_RAM | PS_HOST_METRIC_STORAGE |
                 PS_HOST_METRIC_UPTIME,
        .cpu_pct = 23,
        .ram_used_mib = 316,
        .ram_total_mib = 1024,
        .storage_free_gib = 12,
        .storage_total_gib = 16,
        .uptime_s = 14760,
    };
    set_str(m->kinematics, sizeof(m->kinematics), "CoreXY");
    set_str(m->snap.printer.host, sizeof(m->snap.printer.host), "192.0.2.10");
    m->snap.printer.port = 7125;
    set_str(m->snap.printer.name, sizeof(m->snap.printer.name), "Voron 2.4");
    m->snap.state = printing ? PS_PRINT_PRINTING : PS_PRINT_STANDBY;
    m->snap.hotend.present = true;
    m->snap.hotend.current_c = 205.0f;
    m->snap.hotend.target_c = 205.0f;
    m->snap.bed.present = true;
    m->snap.bed.current_c = 60.0f;
    m->snap.bed.target_c = 60.0f;
    m->snap.chamber.present = full_caps;
    m->snap.chamber.current_c = 38.0f;
    m->snap.chamber.target_c = 40.0f;
    m->snap.progress = printing ? 0.68f : 0.0f;
    m->snap.speed_factor = 1.0f;
    m->snap.flow_factor = 1.0f;
    m->snap.print_duration_s = printing ? 4320u : 0u;
    m->snap.estimated_total_s = printing ? 6120u : 0u;
    set_str(m->snap.filename, sizeof(m->snap.filename),
            printing ? "Voron_StealthBurner_Main.gcode" : "Gridfinity_2x3_Bin.gcode");
    m->snap.pressure_advance_valid = true;
    m->snap.pressure_advance = 0.04f;
    m->snap.max_accel_valid = true;
    m->snap.max_accel = 3000.0f;
    m->snap.max_velocity_valid = true;
    m->snap.max_velocity = 300.0f;
    m->snap.mesh_valid = true;
    m->snap.mesh_rows = 4;
    m->snap.mesh_cols = 4;
    set_str(m->snap.mesh_profile, sizeof(m->snap.mesh_profile), "default");
    for (uint8_t r = 0; r < 4; r++) {
        for (uint8_t c = 0; c < 4; c++) {
            float dr = (float)r - 1.5f;
            float dc = (float)c - 1.5f;
            m->snap.mesh[r][c] = 0.02f * (dr * dr - dc * dc);
        }
    }

    m->caps.flags = PS_CAP_EXTRUDER | PS_CAP_HEATER_BED | PS_CAP_PROBE | PS_CAP_BED_MESH |
                    PS_CAP_MPC | PS_CAP_GCODE_MOVE | PS_CAP_PRINT_STATS | PS_CAP_VIRTUAL_SDCARD;
    if (full_caps)
        m->caps.flags |= PS_CAP_CHAMBER | PS_CAP_MMU | PS_CAP_AFC | PS_CAP_CAMERA |
                         PS_CAP_EXCLUDE_OBJECT | PS_CAP_JOB_QUEUE | PS_CAP_HISTORY |
                         PS_CAP_SPOOLMAN | PS_CAP_POWER | PS_CAP_UPDATE;
    m->modules = (1u << PS_MODULE_JOB_QUEUE) | (1u << PS_MODULE_HISTORY) |
                 (1u << PS_MODULE_CAMERA) | (1u << PS_MODULE_SPOOLMAN) |
                 (1u << PS_MODULE_TIMELAPSE) | (1u << PS_MODULE_MMU) | (1u << PS_MODULE_MESH) |
                 (1u << PS_MODULE_INPUT_SHAPER);
    m->firmware = PS_FIRMWARE_KALICO;
    set_str(m->klippy_state, sizeof(m->klippy_state), "Ready");
    m->klippy_shutdown = false;
    m->toolheads = 1;
    m->z_offset = -0.02f;
    m->layer = printing ? 142 : 0;
    m->layers = printing ? 210 : 0;
    m->eta_s = printing ? 2040u : 0u;
    m->pid_temp = 210;
    m->pid_target = 210;

    m->light_on = true;
    m->fan_count = 3;
    m->fans[0] = 65;
    m->fans[1] = 100;
    m->fans[2] = 50;

    m->color_count = 4;
    set_str(m->colors[0], sizeof(m->colors[0]), "PLA");
    set_str(m->colors[1], sizeof(m->colors[1]), "PETG");
    set_str(m->colors[2], sizeof(m->colors[2]), "ASA");
    set_str(m->colors[3], sizeof(m->colors[3]), "TPU");
    m->active_color = 0;

    m->alert_count = 1;
    set_str(m->alerts[0], sizeof(m->alerts[0]), "Nevermore Carbon filter due");

    m->file_count = 4;
    const char *names[] = {"Gridfinity_2x3_Bin.gcode", "Benchy_0.2mm_PLA.gcode",
                           "Voron_StealthBurner_Main.gcode", "Calibration_Cube.gcode"};
    const uint32_t mins[] = {95, 18, 102, 42};
    const uint32_t sizes[] = {300000u, 482304u, 900000u, 120000u};
    for (uint8_t i = 0; i < m->file_count; i++) {
        set_str(m->files[i].name, sizeof(m->files[i].name), names[i]);
        set_str(m->files[i].path, sizeof(m->files[i].path), names[i]);
        set_str(m->files[i].filament_type, sizeof(m->files[i].filament_type), "PLA");
        m->files[i].size = sizes[i];
        m->files[i].modified = 1700000000 + (int64_t)i * 100;
        m->files[i].minutes = mins[i];
        m->files[i].grams = 80.0f + (float)i * 12.5f;
    }

    m->queue_count = 3;
    const char *queued[] = {"Benchy_0.2mm_PLA.gcode", "Calibration_Cube.gcode",
                            "Voron_StealthBurner_Main.gcode"};
    const uint32_t queued_mins[] = {18, 42, 102};
    for (uint8_t i = 0; i < m->queue_count; i++) {
        set_str(m->queue[i].name, sizeof(m->queue[i].name), queued[i]);
        m->queue[i].minutes = queued_mins[i];
    }

    m->history_count = 3;
    const char *historical[] = {"Gridfinity_2x3_Bin.gcode", "Benchy_0.2mm_PLA.gcode",
                                "Failed_Overhang_Test.gcode"};
    const char *status[] = {"completed", "completed", "cancelled"};
    const uint32_t history_mins[] = {95, 18, 7};
    for (uint8_t i = 0; i < m->history_count; i++) {
        set_str(m->history[i].name, sizeof(m->history[i].name), historical[i]);
        set_str(m->history[i].status, sizeof(m->history[i].status), status[i]);
        m->history[i].minutes = history_mins[i];
        m->history[i].grams = 60.0f + (float)i * 8.0f;
    }

    m->console_count = 3;
    set_str(m->console[0], PS_UI_CONSOLE_WIDTH, "Connected to Moonraker");
    set_str(m->console[1], PS_UI_CONSOLE_WIDTH, "Klipper state: Ready");
    set_str(m->console[2], PS_UI_CONSOLE_WIDTH, "echo: Last valid G-code: G28");

#if PS_TIER_ID >= 3
    m->spools.enabled = true;
    m->spools.available = true;
    m->spools.active_id = 1;
    m->spools.spool_count = 4;
    {
        const char *names[] = {"Galaxy Black", "Ocean Blue", "Signal Green", "Solar Orange"};
        const char *materials[] = {"PLA", "PETG", "ABS", "ASA"};
        const uint32_t colors[] = {0x1C1C1E, 0x1E88E5, 0x43A047, 0xEF6C00};
        const float grams[] = {742.0f, 388.0f, 905.0f, 156.0f};
        const uint8_t pct[] = {74, 38, 90, 15};
        for (uint8_t i = 0; i < m->spools.spool_count; i++) {
            ps_spool *spool = &m->spools.spools[i];
            spool->id = (uint32_t)(i + 1u);
            set_str(spool->name, sizeof(spool->name), names[i]);
            set_str(spool->material, sizeof(spool->material), materials[i]);
            spool->color_rgb = colors[i];
            spool->remaining_g = grams[i];
            spool->remaining_pct = pct[i];
            spool->active = i == 0;
        }
    }
    m->spools.lane_count = 4;
    for (uint8_t i = 0; i < m->spools.lane_count; i++) {
        ps_tool_lane *lane = &m->spools.lanes[i];
        lane->index = i;
        lane->spool_id = (uint32_t)(i + 1u);
        lane->present = true;
        lane->remaining_pct = (uint8_t)(90u - i * 18u);
        set_str(lane->material, sizeof(lane->material), i == 0 ? "PLA" : "PETG");
        lane->color_rgb = 0x1E88E5u << (i % 3);
    }
#endif
#if PS_TIER_ID >= 4
    m->updates.enabled = true;
    m->updates.available = true;
    m->updates.count = 3;
    {
        const char *names[] = {"klipper", "moonraker", "system"};
        const char *current[] = {"v0.12.0", "v0.9.1", "2026.11.2"};
        const char *remote[] = {"v0.13.0", "v0.9.1", "2026.12.1"};
        const ps_update_state states[] = {PS_UPDATE_AVAILABLE, PS_UPDATE_UP_TO_DATE,
                                          PS_UPDATE_DIRTY};
        for (uint8_t i = 0; i < m->updates.count; i++) {
            ps_update_component *component = &m->updates.components[i];
            set_str(component->name, sizeof(component->name), names[i]);
            set_str(component->current, sizeof(component->current), current[i]);
            set_str(component->remote, sizeof(component->remote), remote[i]);
            component->state = states[i];
            component->commits_behind = i == 0 ? 4u : 0u;
        }
    }
    m->power.enabled = true;
    m->power.available = true;
    m->power.count = 4;
    {
        const char *devices[] = {"printer_psu", "lights", "chamber_fan", "aux_output"};
        const bool on[] = {true, true, false, false};
        for (uint8_t i = 0; i < m->power.count; i++) {
            ps_power_device *device = &m->power.devices[i];
            set_str(device->device, sizeof(device->device), devices[i]);
            set_str(device->status, sizeof(device->status), on[i] ? "on" : "off");
            device->on = on[i];
            device->locked_while_printing = i == 0;
        }
    }
#endif
    m->diag.rss_kib = 2380;
    m->diag.hwm_kib = 2560;
    m->diag.pss_kib = 2368;
    m->diag.flush_count = 1234;
    m->diag.elapsed_ms = 20000;
    m->diag.ws_reconnects = 1;
    m->diag.ws_rtt_ms = 12;
    m->diag.ws_messages = 48;
    m->diag.fps_x10 = 598;
    m->diag.cpu_pct_x10 = 50;
    m->diag.uptime_s = 20;
    m->diag.proc_ok = true;

    m->theme = PS_UI_M3_MODE_DARK;
    m->seed = 0x3B82F6;
    m->rotation = 0;
    m->font = 0;
    m->motion_speed = 100;
    m->sleep_during_print = false;
    m->ambient_mode = 1;
    m->ambient_brightness = 25;
    m->ambient_content = 0;
    m->ambient_pixel_shift = true;
    m->estop_mode = 0;
    m->touch_lock_hold_ms = 2000;
    m->fault_attention = 1;
    m->log_level = 2;
    m->language = 0;
    m->auto_reconnect = true;
    m->first_run_complete = false;
    m->dev_mode = false;
    m->profile = 0;
    m->show_graph = true;
    m->overview_mode = 0;
    m->graph_history_pts = 60;
    m->thumbnails = true;
    m->motion_level = ps_tier_current()->motion;
    m->animations = m->motion_level != PS_MOTION_OFF;
    m->poll_rate_hz = 4;
    m->changed_only = true;
    m->console_limit = 200;
    m->debug_overlay = false;
    m->touch_targets = true;
    m->network_timeout = 5;
    m->maint_carbon_h = 250;
    m->maint_nozzle_h = 84;
    m->maint_lube_h = 240;
    m->active_screen = 0;
    if (ps_ui_events_count() == 0) {
        ps_ui_events_record("Connection restored", "Moonraker session live");
        ps_ui_events_record("Maintenance", "Nozzle inspection serviced");
        ps_ui_events_record("Firmware recovery", "Firmware restart requested");
    }
}
