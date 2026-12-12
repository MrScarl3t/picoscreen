/*
 * Purpose: Provides deterministic printer data so snapshots and the SDL preview are stable.
 * Ownership: Caller owns the model; no module state.
 * Threading: Pure fill for one caller.
 * Lifetime: Copies bounded strings into the model.
 * Related: sim/ps_mock.h, ui/ps_ui_types.h
 */
#include "ps_mock.h"

#include <string.h>

static void set_str(char *dst, size_t cap, const char *src) {
    size_t n = strlen(src);
    if (n >= cap)
        n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

void ps_mock_fill(ps_ui_model *m, bool printing, bool full_caps) {
    memset(m, 0, sizeof(*m));
    set_str(m->snap.printer.host, sizeof(m->snap.printer.host), "192.168.178.141");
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

    m->caps.flags = PS_CAP_EXTRUDER | PS_CAP_HEATER_BED | PS_CAP_PROBE | PS_CAP_BED_MESH |
                    PS_CAP_GCODE_MOVE | PS_CAP_PRINT_STATS | PS_CAP_VIRTUAL_SDCARD;
    if (full_caps)
        m->caps.flags |= PS_CAP_CHAMBER | PS_CAP_MMU | PS_CAP_CAMERA | PS_CAP_EXCLUDE_OBJECT;
    m->firmware = PS_FIRMWARE_KLIPPER;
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
    for (uint8_t i = 0; i < m->file_count; i++) {
        set_str(m->files[i].name, sizeof(m->files[i].name), names[i]);
        m->files[i].minutes = mins[i];
        m->files[i].grams = 80.0f + (float)i * 12.5f;
    }

    m->console_count = 3;
    set_str(m->console[0], PS_UI_CONSOLE_WIDTH, "PicoScreen M2b UI connected to Moonraker (mock)");
    set_str(m->console[1], PS_UI_CONSOLE_WIDTH, "Klipper state: Ready");
    set_str(m->console[2], PS_UI_CONSOLE_WIDTH, "echo: Last valid G-code: G28");

    m->theme = M3E_MODE_DARK;
    m->seed = 0x3B82F6;
    m->rotation = 0;
    m->active_screen = 0;
}
