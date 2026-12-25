/*
 * Purpose: Verifies tier budgets, compile-time feature surfaces, and tier parsers.
 * Ownership: Test owns every buffer and model; no global runtime state.
 * Threading: Single-threaded; parsers are called directly.
 * Lifetime: All JSON and models are stack storage for one call.
 * Related: core/ps_budget.h, net/ps_spools_net.h, net/ps_updates_net.h.
 */
#include <stdio.h>
#include <string.h>

#include "config/ps_cfg.h"
#include "core/ps_budget.h"
#include "core/ps_files.h"
#include "core/ps_thumb_cache.h"
#include "net/ps_moonraker.h"
#include "ps_build_config.h"
#include "ps_test_util.h"

#if PS_TIER_ID >= 3
#include "net/ps_spools_net.h"
#endif
#if PS_TIER_ID >= 3
#include "net/ps_updates_net.h"
#endif
#include "core/ps_diag.h"

static void test_motion_defaults(void) {
    static const ps_motion_policy tier_motion[5] = {
        PS_MOTION_OFF,        PS_MOTION_OFF,        PS_MOTION_ESSENTIAL,
        PS_MOTION_EXPRESSIVE, PS_MOTION_EXPRESSIVE,
    };
    const ps_tier_budget *tier;
    int tier_id;
    int32_t expected;
    ps_settings settings;
    for (tier_id = PS_TIER_ULTRA_ECO; tier_id <= PS_TIER_FULL; tier_id++) {
        tier = ps_tier_lookup((ps_tier_t)tier_id);
        PS_CHECK(tier != NULL);
        if (tier == NULL) {
            continue;
        }
        PS_CHECK(tier->tier == (ps_tier_t)tier_id);
        PS_CHECK(tier->motion == tier_motion[tier_id - 1]);
        PS_CHECK(strcmp(ps_motion_policy_name(tier->motion), tier->motion == PS_MOTION_OFF ? "off"
                                                             : tier->motion == PS_MOTION_ESSENTIAL
                                                                 ? "essential"
                                                                 : "expressive") == 0);
        PS_CHECK(ps_tier_lookup_name(tier->name) == tier);
    }
    tier = ps_tier_current();
    PS_CHECK(tier != NULL);
    PS_CHECK(tier->motion == tier_motion[PS_TIER_ID - 1]);
    expected = (int32_t)tier_motion[PS_TIER_ID - 1];
    ps_settings_defaults(&settings);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_MOTION_LEVEL) == expected);
    PS_CHECK(ps_setting_get_bool(&settings, PS_SET_ANIMATIONS) == (expected != 0));
    PS_CHECK(strcmp(ps_setting_meta_at(PS_SET_MOTION_LEVEL)->default_text,
                    ps_motion_policy_name(tier->motion)) == 0);
    PS_CHECK(ps_cfg_parse("", 0, &settings, NULL) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_MOTION_LEVEL) == expected);
    PS_CHECK(ps_setting_get_bool(&settings, PS_SET_ANIMATIONS) == (expected != 0));
    const char *enabled = "[theme]\nmotion_level: full\n[ui]\nanimations: true\n";
    PS_CHECK(ps_cfg_parse(enabled, strlen(enabled), &settings, NULL) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_MOTION_LEVEL) == 2);
    PS_CHECK(ps_setting_get_bool(&settings, PS_SET_ANIMATIONS));
    const char *disabled = "[theme]\nmotion_level: off\n[ui]\nanimations: false\n";
    PS_CHECK(ps_cfg_parse(disabled, strlen(disabled), &settings, NULL) == PS_OK);
    PS_CHECK(ps_setting_get_int(&settings, PS_SET_MOTION_LEVEL) == 0);
    PS_CHECK(!ps_setting_get_bool(&settings, PS_SET_ANIMATIONS));
}

static void test_tier_shape(void) {
    const ps_tier_budget *tier = ps_tier_current();
    PS_CHECK(PS_TIER_ID >= 1 && PS_TIER_ID <= 5);
    PS_CHECK(strcmp(PS_TIER_NAME, tier->name) == 0);
    PS_CHECK(tier->motion == PS_MOTION_OFF || tier->motion == PS_MOTION_ESSENTIAL ||
             tier->motion == PS_MOTION_EXPRESSIVE);
#if PS_TIER_ID <= 1
    PS_CHECK(PS_THUMB_SLOTS == 0);
    PS_CHECK(PS_THUMB_BUDGET_BYTES == 0);
    PS_CHECK(tier->motion == PS_MOTION_OFF);
#elif PS_TIER_ID == 2
    PS_CHECK(PS_THUMB_SLOTS == 12);
    PS_CHECK(PS_THUMB_TILE == 64);
    PS_CHECK(PS_THUMB_BUDGET_BYTES == 200u * 1024u);
    PS_CHECK(tier->motion == PS_MOTION_OFF);
#elif PS_TIER_ID == 3
    PS_CHECK(PS_THUMB_SLOTS == 12);
    PS_CHECK(PS_THUMB_TILE == 80);
    PS_CHECK(PS_THUMB_BUDGET_BYTES == 240u * 1024u);
    PS_CHECK(tier->motion == PS_MOTION_ESSENTIAL);
#elif PS_TIER_ID == 4
    PS_CHECK(PS_THUMB_SLOTS == 31);
    PS_CHECK(PS_THUMB_TILE == 96);
    PS_CHECK(PS_THUMB_BUDGET_BYTES == 1024u * 1024u);
#else
    PS_CHECK(PS_THUMB_SLOTS == 64);
    PS_CHECK(PS_THUMB_TILE == 96);
    PS_CHECK(PS_THUMB_BUDGET_BYTES == 2048u * 1024u);
#endif
#if PS_THUMB_SLOTS > 0
    PS_CHECK(PS_THUMB_TILE_BYTES == (size_t)PS_THUMB_TILE * PS_THUMB_TILE * 3u);
    PS_CHECK(sizeof(ps_thumb_cache) <= PS_THUMB_BUDGET_BYTES);
#endif
#if PS_TIER_ID <= 2
    PS_CHECK(PS_FILES_MAX == (PS_TIER_ID == 1 ? 16 : 64));
#elif PS_TIER_ID == 3
    PS_CHECK(PS_FILES_MAX == 96);
#else
    PS_CHECK(PS_FILES_MAX == 128);
#endif
}

#if PS_TIER_ID >= 3
static void test_spool_parse(void) {
    static char status[] =
        "{\"result\":{\"enabled\":true,\"active_spool_id\":5,\"spools\":["
        "{\"id\":5,\"name\":\"Galaxy Black\",\"material\":\"PLA\",\"color_hex\":\"#1C1C1E\","
        "\"remaining_weight\":742.0,\"remaining_pct\":74},"
        "{\"spool_id\":6,\"name\":\"Ocean Blue\",\"material\":\"PETG\",\"color\":\"1E88E5\","
        "\"remaining_pct\":38}],"
        "\"lanes\":[{\"index\":0,\"spool_id\":5,\"material\":\"PLA\","
        "\"color_hex\":\"1E88E5\",\"remaining_pct\":74}]}}";
    static char disabled[] = "{\"result\":{\"enabled\":false}}";
    static char spool_id[] = "{\"result\":{\"spool_id\":6}}";
    ps_spools spools;
    ps_spools_init(&spools);
    PS_CHECK(ps_parse_spoolman_status(status, strlen(status), &spools) == PS_OK);
    PS_CHECK(spools.enabled && spools.available);
    PS_CHECK(spools.spool_count == 2);
    PS_CHECK(spools.active_id == 5);
    PS_CHECK(ps_spools_find(&spools, 5) != NULL);
    PS_CHECK(ps_spools_find(&spools, 5)->color_rgb == 0x1C1C1Eu);
    PS_CHECK(ps_spools_find(&spools, 6)->color_rgb == 0x1E88E5u);
    PS_CHECK(spools.lane_count == 1 && spools.lanes[0].present);
    PS_CHECK(ps_spools_set_active(&spools, 6));
    PS_CHECK(ps_spools_find(&spools, 6)->active && !ps_spools_find(&spools, 5)->active);
    PS_CHECK(!ps_spools_set_active(&spools, 99));
    PS_CHECK(spools.active_id == 6);
    PS_CHECK(ps_spools_find(&spools, 6)->active && !ps_spools_find(&spools, 5)->active);
    PS_CHECK(ps_spool_color_parse("0xABCDEF") == 0xABCDEFu);
    PS_CHECK(ps_spool_color_parse("bad") == 0);
    PS_CHECK(ps_parse_spoolman_status(disabled, strlen(disabled), &spools) == PS_ERR_UNSUPPORTED);
    PS_CHECK(ps_parse_spoolman_spool_id(spool_id, strlen(spool_id), &spools) == PS_OK);
    PS_CHECK(spools.active_id == 6);
    {
        static char connected[] = "{\"result\":{\"spoolman_connected\":true}}";
        PS_CHECK(ps_parse_spoolman_status(connected, strlen(connected), &spools) == PS_OK);
        PS_CHECK(spools.enabled && spools.available && spools.spool_count == 0);
    }
    {
        static char malformed[] = "{\"result\":{\"enabled\":true,\"spools\":["
                                  "{\"name\":\"No id\",\"remaining_pct\":50},"
                                  "{\"id\":7,\"remaining_pct\":150}]}}";
        PS_CHECK(ps_parse_spoolman_status(malformed, strlen(malformed), &spools) == PS_OK);
        PS_CHECK(spools.spool_count == 1 && spools.spools[0].id == 7);
        PS_CHECK(spools.spools[0].remaining_pct < 0.0f);
    }
}
#endif

#if PS_TIER_ID >= 3
static void test_update_parse(void) {
    static char updates_json[] =
        "{\"result\":{\"version_info\":{"
        "\"klipper\":{\"version\":\"v0.12.0\",\"remote_version\":\"v0.13.0\","
        "\"commits_behind\":4},"
        "\"moonraker\":{\"version\":\"v0.9.1\",\"remote_version\":\"v0.9.1\"},"
        "\"system\":{\"version\":\"2026.11.2\",\"remote_version\":\"2026.12.1\","
        "\"dirty\":true}}}}";
    static char power_json[] =
        "{\"result\":{\"devices\":["
        "{\"device\":\"printer_psu\",\"status\":\"on\",\"locked_while_printing\":true},"
        "{\"device\":\"lights\",\"status\":\"off\"}]}}";
    static char absent[] = "{\"result\":{}}";
    ps_update_status updates;
    ps_power_devices power;
    ps_updates_init(&updates);
    ps_power_devices_init(&power);
    PS_CHECK(ps_parse_update_status(updates_json, strlen(updates_json), &updates) == PS_OK);
    PS_CHECK(updates.count == 3);
    PS_CHECK(updates.components[0].state == PS_UPDATE_AVAILABLE);
    PS_CHECK(updates.components[0].commits_behind == 4);
    PS_CHECK(updates.components[1].state == PS_UPDATE_UP_TO_DATE);
    PS_CHECK(updates.components[2].state == PS_UPDATE_DIRTY);
    PS_CHECK(ps_updates_pending(&updates) == 2);
    PS_CHECK(strcmp(ps_update_state_name(PS_UPDATE_DIRTY), "dirty") == 0);
    PS_CHECK(ps_parse_power_devices(power_json, strlen(power_json), &power) == PS_OK);
    {
        static char moonraker_json[] =
            "{\"result\":{\"version_info\":{"
            "\"klipper\":{\"version\":\"v1\",\"remote_version\":\"v2\","
            "\"commits_behind\":[\"a\",\"b\"]},"
            "\"moonraker\":{\"version\":\"m1\",\"remote_version\":\"m1\","
            "\"is_valid\":false},"
            "\"system\":{\"version\":\"s1\",\"remote_version\":\"s1\","
            "\"is_dirty\":true}}}}";
        ps_update_status real;
        PS_CHECK(ps_parse_update_status(moonraker_json, strlen(moonraker_json), &real) == PS_OK);
        PS_CHECK(real.count == 3);
        PS_CHECK(real.components[0].state == PS_UPDATE_AVAILABLE);
        PS_CHECK(real.components[0].commits_behind == 2);
        PS_CHECK(real.components[1].state == PS_UPDATE_INVALID);
        PS_CHECK(real.components[2].state == PS_UPDATE_DIRTY);
    }
    PS_CHECK(power.count == 2);
    PS_CHECK(power.devices[0].on && power.devices[0].locked_while_printing);
    PS_CHECK(!power.devices[1].on);
    PS_CHECK(ps_parse_update_status(absent, strlen(absent), &updates) == PS_ERR_UNSUPPORTED);
    PS_CHECK(ps_parse_power_devices(absent, strlen(absent), &power) == PS_ERR_UNSUPPORTED);
}
#endif

static void test_diag_sample(void) {
    ps_diag diag;
    ps_diag_inputs inputs;
    ps_diag_init(&diag);
    PS_CHECK(diag.cpu_pct_x10 == 0);
    memset(&inputs, 0, sizeof(inputs));
    inputs.flush_count = 600;
    inputs.elapsed_ms = 10000;
    inputs.ws_reconnects = 2;
    inputs.ws_rtt_ms = 11;
    inputs.ws_messages = 40;
    ps_diag_sample(&diag, &inputs);
    PS_CHECK(diag.fps_x10 == 600);
    PS_CHECK(diag.ws_reconnects == 2);
    PS_CHECK(diag.ws_rtt_ms == 11);
    PS_CHECK(diag.cpu_pct_x10 <= 10000u);
    PS_CHECK(diag.uptime_s == 10);
    (void)ps_diag_read_proc(&diag);
    if (diag.proc_ok) {
        PS_CHECK(diag.anon_kib > 0 || diag.private_dirty_kib > 0);
    }
}

static void test_server_capabilities(void) {
    static char json[] = "{\"result\":{\"moonraker_version\":\"v0.9.1\",\"components\":["
                         "\"spoolman\",\"device_power\",\"update_manager\"]}}";
    ps_server_info server;
    ps_capabilities caps;
    memset(&server, 0, sizeof(server));
    memset(&caps, 0, sizeof(caps));
    PS_CHECK(ps_parse_server_info(json, strlen(json), &server) == PS_OK);
    PS_CHECK(server.has_spoolman && server.has_power && server.has_update);
    ps_capabilities_apply_server(&caps, &server);
    PS_CHECK((caps.flags & (PS_CAP_SPOOLMAN | PS_CAP_POWER | PS_CAP_UPDATE)) ==
             (PS_CAP_SPOOLMAN | PS_CAP_POWER | PS_CAP_UPDATE));
}

int main(void) {
    test_tier_shape();
    test_motion_defaults();
    test_server_capabilities();
#if PS_TIER_ID >= 3
    test_spool_parse();
#endif
#if PS_TIER_ID >= 3
    test_update_parse();
#endif
    test_diag_sample();
    return ps_test_report("tiers");
}
