#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "core/ps_budget.h"
#include "core/ps_snapshot.h"
#include "core/ps_time.h"
#include "net/ps_moonraker.h"
#include "ps_build_config.h"

static const char *yes_no(bool value) {
    return value ? "yes" : "no";
}

static void print_capabilities(const ps_capabilities *capabilities) {
    printf("objects: %u%s\n", (unsigned)capabilities->object_count,
           capabilities->truncated ? " (truncated)" : "");
    printf("capabilities: extruder=%s bed=%s chamber=%s probe=%s mesh=%s shaper=%s mpc=%s "
           "sensor=%s temp_sensor=%s mmu=%s afc=%s\n",
           yes_no((capabilities->flags & PS_CAP_EXTRUDER) != 0),
           yes_no((capabilities->flags & PS_CAP_HEATER_BED) != 0),
           yes_no((capabilities->flags & PS_CAP_CHAMBER) != 0),
           yes_no((capabilities->flags & PS_CAP_PROBE) != 0),
           yes_no((capabilities->flags & PS_CAP_BED_MESH) != 0),
           yes_no((capabilities->flags & PS_CAP_INPUT_SHAPER) != 0),
           yes_no((capabilities->flags & PS_CAP_MPC) != 0),
           yes_no((capabilities->flags & PS_CAP_FILAMENT_SENSOR) != 0),
           yes_no((capabilities->flags & PS_CAP_TEMP_SENSOR) != 0),
           yes_no((capabilities->flags & PS_CAP_MMU) != 0),
           yes_no((capabilities->flags & PS_CAP_AFC) != 0));
}

static void print_snapshot(const ps_snapshot *snapshot) {
    int64_t now = ps_now_ms();
    printf("snapshot: state=%s progress=%.1f%% hotend=%.1f/%.1f bed=%.1f/%.1f "
           "duration=%us file=%s\n",
           ps_print_state_name(snapshot->state), snapshot->progress * 100.0f,
           (double)snapshot->hotend.current_c, (double)snapshot->hotend.target_c,
           (double)snapshot->bed.current_c, (double)snapshot->bed.target_c,
           (unsigned)snapshot->print_duration_s,
           snapshot->filename[0] != '\0' ? snapshot->filename : "-");
    printf("freshness: %s (limit %d ms)\n", ps_snapshot_is_fresh(snapshot, now) ? "fresh" : "stale",
           PS_SNAPSHOT_FRESH_MS);
}

int main(int argc, char **argv) {
    const char *url;
    const char *token;
    ps_moonraker moonraker;
    const ps_tier_budget *tier = ps_tier_current();
    ps_err_t error;
    if (argc > 2) {
        fprintf(stderr, "usage: ps-probe [http://host:port]\n");
        return 2;
    }
    url = argc == 2 ? argv[1] : getenv("PICOSCREEN_MOONRAKER_URL");
    if (url == NULL || url[0] == '\0') {
        url = "http://127.0.0.1:7125";
    }
    token = getenv("PICOSCREEN_MOONRAKER_TOKEN");
    printf("PicoScreen %s probe (tier %s, motion %s, isa %s, compiler %s)\n", PS_VERSION,
           PS_TIER_NAME, ps_motion_policy_name(tier->motion), PS_BUILD_ISA, PS_BUILD_COMPILER);
    ps_moonraker_init(&moonraker);
    error = ps_moonraker_configure(&moonraker, url, token, NULL);
    if (error != PS_OK) {
        fprintf(stderr, "probe: configuration failed: %s\n", ps_err_name(error));
        return 1;
    }
    printf("target: %s:%u\n", moonraker.url.host, (unsigned)moonraker.url.port);
    error = ps_moonraker_fetch(&moonraker);
    if (error != PS_OK) {
        fprintf(stderr, "probe: fetch failed: %s\n", ps_err_name(error));
        return 1;
    }
    printf("moonraker: %s klippy: %s (%s) api: %s firmware: %s mcu: %s\n",
           moonraker.server.moonraker_version[0] != '\0' ? moonraker.server.moonraker_version : "-",
           moonraker.server.klippy_state[0] != '\0' ? moonraker.server.klippy_state : "-",
           moonraker.server.klippy_version[0] != '\0' ? moonraker.server.klippy_version : "-",
           moonraker.server.api_version[0] != '\0' ? moonraker.server.api_version : "-",
           ps_firmware_name(moonraker.server.firmware),
           moonraker.server.mcu_app[0] != '\0' ? moonraker.server.mcu_app : "-");
    printf("app: %s version=%s\n",
           moonraker.server.app_name[0] != '\0' ? moonraker.server.app_name : "-",
           moonraker.server.software_version[0] != '\0' ? moonraker.server.software_version : "-");
    printf("printer: %s hostname=%s warnings=%s failed_components=%s\n",
           moonraker.printer.name[0] != '\0' ? moonraker.printer.name : "-",
           moonraker.server.hostname[0] != '\0' ? moonraker.server.hostname : "-",
           yes_no(moonraker.server.has_warnings), yes_no(moonraker.server.has_failed_components));
    print_capabilities(&moonraker.capabilities);
    print_snapshot(&moonraker.snapshot);
    return 0;
}
