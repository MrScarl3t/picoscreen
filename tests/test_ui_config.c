/*
 * Purpose: Headless smoke test rendering every view at all five breakpoints.
 * Ownership: Test owns the display and framebuffer; no files are written.
 * Threading: Single-threaded; LVGL initialised once.
 * Lifetime: Malloc per size, freed after each size.
 * Related: ui/ps_ui.h, sim/ps_mock.c, layout/ps_breakpoint.h
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"

#include "config/ps_policy.h"
#include "m3e/m3e_inputs.h"
#include "m3e/m3e_tokens.h"

#include "ps_mock.h"
#include "ps_test_util.h"
#include "test_ui_internal.h"
#include "ui/ps_overlays.h"
#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_events.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"
#include "ui/ps_usb_banner.h"
#include "ui/screens/ps_calibration.h"
#include "ui/screens/ps_console_autocomplete.h"
#include "ui/screens/ps_guide_tour.h"
#include "ui/screens/ps_home_graph.h"
#include "ui/screens/ps_modal_camera.h"
#include "ui/screens/ps_modal_color.h"
#include "ui/screens/ps_modal_dryer.h"
#include "ui/screens/ps_modal_exclude.h"
#include "ui/screens/ps_modal_file.h"
#include "ui/screens/ps_modal_mmu_path.h"
#include "ui/screens/ps_modal_stats.h"
#include "ui/screens/ps_modal_temp_internal.h"
#include "ui/screens/ps_modals.h"
#include "ui/screens/ps_print_badge.h"
#include "ui/screens/ps_print_folders.h"
#include "ui/screens/ps_print_layout.h"
#include "ui/screens/ps_print_screens.h"
#include "ui/screens/ps_print_titles.h"
#include "ui/screens/ps_spools_editor.h"
#include "ui/screens/ps_spools_host.h"
#include "ui/screens/ps_spools_pick.h"
#include "ui/screens/ps_spools_remaining.h"
#include "ui/screens/ps_system_network_config.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/screens/ps_wizard.h"
#include "ui/screens/ps_wizard_int.h"

static size_t cfg_preview_test_text(char *out, size_t cap, void *user) {
    static const char text[] = "dev: false\n";
    size_t length = sizeof(text) - 1;
    size_t copy;
    (void)user;
    if (out == NULL || cap == 0) {
        return 0;
    }
    copy = length < cap ? length : cap;
    memcpy(out, text, copy);
    return length;
}

static size_t cfg_preview_test_fail(char *out, size_t cap, void *user) {
    (void)out;
    (void)cap;
    (void)user;
    return 0;
}

void check_cfg_preview(void) {
    char out[64];
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 0);
    ps_ui_set_cfg_preview_provider(cfg_preview_test_text, NULL);
    memset(out, 'x', sizeof(out));
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 11);
    PS_CHECK(strcmp(out, "dev: false\n") == 0);
    out[0] = 'x';
    PS_CHECK(ps_ui_cfg_preview(out, 4) == 0);
    PS_CHECK(out[0] == '\0');
    PS_CHECK(ps_ui_cfg_preview(NULL, sizeof(out)) == 0);
    ps_ui_set_cfg_preview_provider(cfg_preview_test_fail, NULL);
    out[0] = 'x';
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 0);
    PS_CHECK(out[0] == '\0');
    ps_ui_set_cfg_preview_provider(NULL, NULL);
    PS_CHECK(ps_ui_cfg_preview(out, sizeof(out)) == 0);
}

typedef struct cfg_io_capture {
    int sets;
    char key[32];
    char value[32];
} cfg_io_capture;

static bool cfg_io_test_get(const char *key, char *out, size_t cap, void *user) {
    (void)user;
    if (strcmp(key, "theme.mode") != 0 || !out || cap == 0)
        return false;
    snprintf(out, cap, "light");
    return true;
}

static bool cfg_io_test_set(const char *key, const char *value, void *user) {
    cfg_io_capture *capture = user;
    capture->sets++;
    snprintf(capture->key, sizeof(capture->key), "%s", key ? key : "");
    snprintf(capture->value, sizeof(capture->value), "%s", value ? value : "");
    return true;
}

void check_cfg_io(void) {
    char out[16];
    cfg_io_capture capture = {0};
    PS_CHECK(!ps_ui_cfg_get("theme.mode", out, sizeof(out)));
    PS_CHECK(!ps_ui_cfg_set("theme.mode", "dark"));
    ps_ui_set_cfg_io(cfg_io_test_get, cfg_io_test_set, &capture);
    PS_CHECK(ps_ui_cfg_get("theme.mode", out, sizeof(out)));
    PS_CHECK(strcmp(out, "light") == 0);
    PS_CHECK(!ps_ui_cfg_get("missing.key", out, sizeof(out)));
    PS_CHECK(!ps_ui_cfg_get("theme.mode", out, 0));
    PS_CHECK(ps_ui_cfg_set("theme.mode", "dark"));
    PS_CHECK(capture.sets == 1 && strcmp(capture.key, "theme.mode") == 0 &&
             strcmp(capture.value, "dark") == 0);
    ps_ui_set_cfg_io(NULL, NULL, NULL);
    PS_CHECK(!ps_ui_cfg_get("theme.mode", out, sizeof(out)));
    PS_CHECK(!ps_ui_cfg_set("theme.mode", "dark"));
}

typedef struct cfg_reset_capture {
    int calls;
    char key[32];
} cfg_reset_capture;

static bool cfg_reset_test(const char *key, void *user) {
    cfg_reset_capture *capture = user;
    capture->calls++;
    snprintf(capture->key, sizeof(capture->key), "%s", key ? key : "");
    return strcmp(key ? key : "", "theme.mode") == 0;
}

void check_cfg_reset(void) {
    cfg_reset_capture capture = {0};
    PS_CHECK(!ps_ui_cfg_reset("theme.mode"));
    ps_ui_set_cfg_reset_provider(cfg_reset_test, &capture);
    PS_CHECK(ps_ui_cfg_reset("theme.mode"));
    PS_CHECK(capture.calls == 1 && strcmp(capture.key, "theme.mode") == 0);
    PS_CHECK(!ps_ui_cfg_reset("missing.key"));
    PS_CHECK(capture.calls == 1 && strcmp(capture.key, "theme.mode") == 0);
    PS_CHECK(!ps_ui_cfg_reset(NULL));
    PS_CHECK(capture.calls == 1);
    ps_ui_set_cfg_reset_provider(NULL, NULL);
    PS_CHECK(!ps_ui_cfg_reset("theme.mode"));
}

static bool network_cfg_get(const char *key, char *out, size_t cap, void *user) {
    if (strcmp(key, "network.net_iface") != 0)
        return false;
    snprintf(out, cap, "%s", (const char *)user);
    return true;
}

typedef struct {
    const char *invalid_field;
    const char *invalid_value;
    unsigned writes;
} network_address_case;

static bool network_address_get(const char *key, char *out, size_t cap, void *user) {
    const network_address_case *fixture = user;
    const char *value = "";
    if (strcmp(key, fixture->invalid_field) == 0)
        value = fixture->invalid_value;
    else if (strcmp(key, "network.net_ip_mode") == 0 || strcmp(key, "network.net_dns_mode") == 0)
        value = "1";
    else if (strcmp(key, "network.net_ip") == 0)
        value = "192.0.2.2/24";
    else if (strcmp(key, "network.net_gw") == 0)
        value = "192.0.2.1";
    else if (strcmp(key, "network.net_dns1") == 0)
        value = "192.0.2.53";
    snprintf(out, cap, "%s", value);
    return true;
}

static bool network_address_set(const char *key, const char *value, void *user) {
    (void)key;
    (void)value;
    network_address_case *fixture = user;
    fixture->writes++;
    return false;
}

void check_network_keyboard_rebuild(void) {
    char iface[16] = "wlan-test";
    ps_wifi_state wifi = {0};
    lv_obj_t *layer = ps_ui_layer();
    lv_obj_clean(layer);
    ps_ui_set_cfg_io(network_cfg_get, NULL, iface);
    lv_obj_t *page = lv_obj_create(lv_screen_active());
    ps_system_network_build_config(page, &wifi);
    lv_obj_t *field = test_ui_find_textarea(page);
    PS_CHECK(field != NULL);
    if (field) {
        lv_obj_send_event(field, LV_EVENT_PRESSED, NULL);
        PS_CHECK(lv_obj_get_child_count(layer) == 0);
        lv_obj_send_event(field, LV_EVENT_CLICKED, NULL);
        lv_obj_t *input = test_ui_find_textarea(layer);
        PS_CHECK(input != NULL);
        if (input) {
            lv_textarea_set_text(input, "wlan-edit");
            lv_obj_clean(page);
            test_ui_click_label_button(layer, "Done");
            PS_CHECK(lv_obj_get_child_count(layer) == 0);
            ps_system_network_build_config(page, &wifi);
            field = test_ui_find_textarea(page);
            PS_CHECK(field && strcmp(lv_textarea_get_text(field), "wlan-edit") == 0);
        }
    }

    if (field) {
        lv_obj_send_event(field, LV_EVENT_CLICKED, NULL);
        PS_CHECK(test_ui_find_textarea(layer) != NULL);
    }
    ps_ui_cfg_reloaded();
    PS_CHECK(test_ui_find_textarea(layer) == NULL);
    snprintf(iface, sizeof(iface), "%s", "wlan-restored");
    lv_obj_clean(page);
    ps_system_network_build_config(page, &wifi);
    field = test_ui_find_textarea(page);
    PS_CHECK(field && strcmp(lv_textarea_get_text(field), "wlan-restored") == 0);

    network_address_case invalid[] = {
        {"network.net_ip", "192.0.2.2/33", 0},
        {"network.net_gw", "192.0.2.1/24", 0},
        {"network.net_dns1", "300.0.2.53", 0},
        {"network.net_dns2", "2001:db8::zz", 0},
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        ps_ui_set_cfg_io(network_address_get, network_address_set, &invalid[i]);
        ps_ui_cfg_reloaded();
        lv_obj_clean(page);
        ps_system_network_build_config(page, &wifi);
        test_ui_click_label_button(page, "Apply network settings");
        PS_CHECK(invalid[i].writes == 0);
        lv_obj_clean(layer);
    }
    lv_obj_delete(page);
    lv_obj_clean(layer);
    ps_ui_set_cfg_io(NULL, NULL, NULL);
    lv_timer_handler();
}
