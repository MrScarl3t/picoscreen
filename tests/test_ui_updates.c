#include "config/ps_policy.h"
#include "lvgl.h"
#include "net/ps_updates_net.h"
#include "platform/ps_net_wifi.h"
#include "ps_build_config.h"
#include "ps_test_util.h"
#include "test_ui_internal.h"
#include "ui/ps_shell.h"
#include "ui/ps_ui.h"
#include "ui/ps_ui_intent.h"
#include "ui/screens/ps_system_pages.h"
#include "ui/widgets/ps_ui_widgets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if PS_TIER_ID >= 3
static void seed_update_component(ps_update_component *component, const char *name,
                                  const char *current, const char *remote, ps_update_state state) {
    memset(component, 0, sizeof(*component));
    snprintf(component->name, sizeof(component->name), "%s", name);
    snprintf(component->current, sizeof(component->current), "%s", current);
    snprintf(component->remote, sizeof(component->remote), "%s", remote);
    component->state = state;
    component->commits_behind = state == PS_UPDATE_AVAILABLE ? 4u : 0u;
}
static bool update_cfg_get(const char *key, char *out, size_t cap, void *user) {
    if (strcmp(key, "updates.channel") != 0)
        return false;
    snprintf(out, cap, "%s", (const char *)user);
    return true;
}
static bool update_cfg_set(const char *key, const char *value, void *user) {
    if (strcmp(key, "updates.channel") != 0)
        return false;
    snprintf((char *)user, 16, "%s", value);
    return true;
}
static int check_update_button_labels(lv_obj_t *obj, const char *text) {
    int count = 0;
    if (!obj)
        return 0;
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char *label_text = lv_label_get_text(obj);
        if (label_text && strcmp(label_text, text) == 0) {
            lv_obj_t *button = lv_obj_get_parent(obj);
            const lv_font_t *font = lv_obj_get_style_text_font(obj, LV_PART_MAIN);
            lv_point_t size = {0, 0};
            lv_area_t la;
            lv_area_t ba;
            PS_CHECK(button != NULL);
            PS_CHECK(font != NULL);
            if (button && font) {
                lv_text_get_size(&size, text, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                lv_obj_get_coords(obj, &la);
                lv_obj_get_coords(button, &ba);
                int32_t lw = la.x2 - la.x1 + 1;
                int32_t lh = la.y2 - la.y1 + 1;
                int32_t bw = ba.x2 - ba.x1 + 1;
                int32_t bh = ba.y2 - ba.y1 + 1;
                int32_t line_h = lv_font_get_line_height(font);
                PS_CHECK(size.x > 0 && size.y > 0);
                PS_CHECK(lw >= size.x);
                PS_CHECK(bw >= size.x);
                PS_CHECK(lh <= line_h + 2);
                PS_CHECK(lh <= size.y + 2);
                PS_CHECK(bh >= line_h);
                PS_CHECK(la.x1 >= ba.x1 && la.x2 <= ba.x2);
                PS_CHECK(la.y1 >= ba.y1 && la.y2 <= ba.y2);
            }
            count++;
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        count += check_update_button_labels(lv_obj_get_child(obj, (int32_t)i), text);
    return count;
}
static bool capture_check(ps_ui_action action, int32_t arg, void *user) {
    (void)arg;
    if (action == PS_UI_ACTION_UPDATE_CHECK)
        ++*(int *)user;
    return true;
}
#if !PS_OEM_LOCK_DEV
static void check_channel(lv_obj_t *content, const char *selected) {
    static const char *const labels[] = {"Stable", "Beta", "Nightly"};
    for (size_t i = 0; i < 3; i++) {
        lv_obj_t *label = test_ui_find_label_text(content, labels[i], false);
        PS_CHECK(label != NULL);
        if (!label)
            continue;
        lv_obj_t *choice = lv_obj_get_parent(label);
        bool active = strcmp(labels[i], selected) == 0;
        PS_CHECK(lv_obj_has_state(choice, LV_STATE_CHECKED) == active);
        PS_CHECK(lv_obj_get_style_bg_opa(choice, LV_PART_MAIN) == LV_OPA_COVER);
        PS_CHECK(lv_color_eq(lv_obj_get_style_bg_color(choice, LV_PART_MAIN),
                             ps_ui_m3_role_color(active ? PS_UI_M3_ROLE_PRIMARY
                                                        : PS_UI_M3_ROLE_SECONDARY_CONTAINER)));
    }
}
static void check_managed_channel_note(void) {
    lv_timer_handler();
    ps_system_section_set(PS_SYS_UPDATES);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    lv_obj_t *content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content,
                                     "Moonraker-managed PicoScreen updates use Stable releases.",
                                     false) != NULL);
    PS_CHECK(test_ui_count_label_text(content, "picoscreen", false) == 1);
    ps_ui_show_screen(PS_SCREEN_ID_dev);
}
static void check_dev_channel(char *channel) {
    ps_ui_show_screen(PS_SCREEN_ID_dev);
    lv_obj_t *content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "Update channel", false) != NULL);
    check_channel(content, "Stable");
    test_ui_click_label_button(content, "Beta");
    PS_CHECK(strcmp(channel, "1") == 0);
    check_managed_channel_note();
    content = ps_shell_content();
    check_channel(content, "Beta");
    test_ui_click_label_button(content, "Nightly");
    PS_CHECK(strcmp(channel, "2") == 0);
    check_managed_channel_note();
    content = ps_shell_content();
    check_channel(content, "Nightly");
    const char policy[] = "[policy]\nallow_update_channel_edit = false\n";
    PS_CHECK(ps_policy_parse(policy, sizeof(policy) - 1) == PS_OK);
    ps_ui_refresh_screen();
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "Nightly (OEM locked)", false) != NULL);
    PS_CHECK(!test_ui_find_label_text(content, "Stable", false));
    PS_CHECK(!ps_ui_cfg_set("updates.channel", "0"));
    PS_CHECK(strcmp(channel, "2") == 0);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Refresh", false) != NULL);
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "2 updates available", false) != NULL);
    ps_policy_reset();
}
#endif
static void check_network(int32_t w, int32_t h) {
    ps_system_network_reset();
    PS_CHECK(setenv("PS_NET_IFACE", "ps-test-missing", 1) == 0);
    ps_system_section_set(PS_SYS_NETWORK);
    ps_ui_refresh_screen();
    const struct timespec delay = {.tv_nsec = 1000000};
    for (unsigned i = 0; i < 3000 && ps_wifi_job_busy(); ++i) {
        nanosleep(&delay, NULL);
        test_ui_advance_ms(10);
    }
    PS_CHECK(!ps_wifi_job_busy());
    lv_obj_t *content = ps_shell_content();
    lv_obj_update_layout(content);
    PS_CHECK(test_ui_count_label_text(content, "Current connection", false) == 1);
    PS_CHECK(test_ui_count_label_text(content, "Wi-Fi unavailable", false) == 1);
    PS_CHECK(test_ui_count_label_text(content, "Scan Wi-Fi", false) == 0);
    PS_CHECK(test_ui_count_label_text(content, "IP & DNS settings", false) == 1);
    PS_CHECK(check_update_button_labels(content, "Refresh") == 1);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("system-network", w, h);
    PS_CHECK(unsetenv("PS_NET_IFACE") == 0);
}
void test_ui_render_system_pages(int32_t w, int32_t h) {
    check_network(w, h);
    ps_system_section_set(PS_SYS_PRINTERS);
    ps_ui_refresh_screen();
    lv_refr_now(lv_display_get_default());
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), "Add Printer", false) != NULL);
    test_ui_dump_ppm("system-printers", w, h);
    ps_system_section_set(PS_SYS_COUNT);
    ps_ui_refresh_screen();
}
void check_m21_system_updates(int32_t w, int32_t h) {
    ps_ui_model model;
    lv_obj_t *content;
    char channel[16] = "0";
    ps_ui_set_cfg_io(update_cfg_get, update_cfg_set, channel);
    test_ui_fill_live(&model, false, true);
    memset(&model.updates, 0, sizeof(model.updates));
    model.updates.enabled = true;
    model.updates.available = true;
    model.updates.count = 5;
    seed_update_component(&model.updates.components[0], "klipper", "v0.12.0", "v0.13.0",
                          PS_UPDATE_AVAILABLE);
    seed_update_component(&model.updates.components[1], "moonraker", "v0.9.1", "v0.9.2",
                          PS_UPDATE_AVAILABLE);
    seed_update_component(&model.updates.components[2], "system", "2026.11.2", "2026.11.2",
                          PS_UPDATE_UP_TO_DATE);
    seed_update_component(&model.updates.components[3], "fluidd", "v1.30.0", "v1.30.0",
                          PS_UPDATE_UP_TO_DATE);
    seed_update_component(&model.updates.components[4], "klipperscreen", "v0.1.0", "v0.1.0",
                          PS_UPDATE_UP_TO_DATE);
    model.self_update_status = PS_OK;
    strcpy(model.self_update_installed_version, "0.0.1");
    strcpy(model.self_update_available_version, "0.0.2");
    model.self_install_can_request = true;
    model.control_enabled = true;
    model.dev_mode = true;
    model.active_screen = PS_SCREEN_ID_system;
    bool prev_control = ps_ui_intent_control();
    ps_ui_intent_set_control(true);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    ps_ui_m3_tokens_set_scale_pct(w == 800 ? 124 : 100);
    ps_ui_refresh_screen();
    content = ps_shell_content();
    lv_obj_update_layout(content);
    lv_obj_t *subtitle = test_ui_find_label_text(content, "3 available", false);
    PS_CHECK(subtitle != NULL);
    if (subtitle)
        PS_CHECK(lv_obj_get_style_text_align(subtitle, LV_PART_MAIN) == LV_TEXT_ALIGN_CENTER);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("system-hub-polish", w, h);
    check_network(w, h);
    ps_system_section_set(PS_SYS_UPDATES);
    ps_ui_refresh_screen();
    lv_obj_update_layout(ps_shell_content());
    content = ps_shell_content();
    PS_CHECK(test_ui_find_label_text(content, "Components", false) != NULL);
    PS_CHECK(!test_ui_find_label_text(content, "Channel", false));
    PS_CHECK(!test_ui_find_label_text(content, "Stable", false));
    PS_CHECK(test_ui_count_label_text(content, "picoscreen", false) == 1);
    PS_CHECK(test_ui_find_label_text(content, "3 updates available", false) != NULL);
    lv_obj_t *name = test_ui_find_label_text(content, "picoscreen", false);
    lv_obj_t *version = test_ui_find_label_text(content, "v0.0.1 (unverified) -> v0.0.2", false);
    PS_CHECK(name && version);
    if (name && version) {
        lv_obj_t *info = lv_obj_get_parent(name);
        lv_obj_t *row = lv_obj_get_parent(info);
        PS_CHECK(lv_obj_get_parent(version) == info);
        PS_CHECK(lv_obj_get_child_count(row) == 2);
        PS_CHECK(check_update_button_labels(row, "Update") == 1);
    }
    PS_CHECK(test_ui_count_label_text(content, "Update", false) == 3);
    PS_CHECK(test_ui_count_label_text(content, "Up to date", false) == 3);
    PS_CHECK(test_ui_find_label_text(content, "klipper", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "v0.12.0 -> v0.13.0", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "moonraker", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "system", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "klipperscreen", false) != NULL);
    lv_refr_now(lv_display_get_default());
    test_ui_dump_ppm("m21-updates", w, h);
    PS_CHECK(test_ui_distinct_colors(w, h) >= 3);
    PS_CHECK(check_update_button_labels(content, "Update") == 3);
    PS_CHECK(check_update_button_labels(content, "Refresh") == 1);
    PS_CHECK(test_ui_count_label_text(content, "Update All", false) == 1);
    const char *update_rows[] = {"klipper", "moonraker"};
    for (size_t i = 0; i < sizeof(update_rows) / sizeof(update_rows[0]); i++) {
        lv_obj_t *row_name = test_ui_find_label_text(content, update_rows[i], false);
        PS_CHECK(row_name != NULL);
        if (row_name) {
            lv_obj_t *row = lv_obj_get_parent(lv_obj_get_parent(row_name));
            lv_obj_t *update_label = test_ui_find_label_text(row, "Update", false);
            PS_CHECK(update_label != NULL);
            if (update_label)
                PS_CHECK(!lv_obj_has_state(lv_obj_get_parent(update_label), LV_STATE_DISABLED));
        }
    }
    lv_obj_t *all_label = test_ui_find_label_text(content, "Update All", false);
    PS_CHECK(all_label != NULL);
    if (all_label)
        PS_CHECK(!lv_obj_has_state(lv_obj_get_parent(all_label), LV_STATE_DISABLED));
    int checks = 0;
    (void)ps_updates_take_refresh_request();
    ps_ui_set_action_observer(capture_check, &checks);
    test_ui_click_label_button(content, "Refresh");
    PS_CHECK(checks == 1 && ps_updates_take_refresh_request());
    ps_ui_set_action_observer(NULL, NULL);
    static const char restart_note[] = "Restart required to finish update.";
    PS_CHECK(!test_ui_find_label_text(content, restart_note, false));
    model.update_restart_required = true;
    model.updates.available = false;
    ps_ui_set_model(&model);
    ps_ui_refresh_screen();
    PS_CHECK(test_ui_find_label_text(ps_shell_content(), restart_note, false) != NULL);
    model.updates.available = true;
    model.update_restart_required = false;
    /* A stable managed component replaces the self-update offer and its count. */
    seed_update_component(&model.updates.components[4], "picoscreen", "v0.0.29", "v0.0.29",
                          PS_UPDATE_UP_TO_DATE);
    ps_ui_build(lv_screen_active(), &model);
    ps_ui_show_screen(PS_SCREEN_ID_system);
    content = ps_shell_content();
    PS_CHECK(test_ui_count_label_text(content, "picoscreen", false) == 1);
    PS_CHECK(test_ui_find_label_text(content, "v" PS_VERSION " (stable)", false) != NULL);
    PS_CHECK(test_ui_find_label_text(content, "2 updates available", false) != NULL);
    lv_obj_t *managed_name = test_ui_find_label_text(content, "picoscreen", false);
    PS_CHECK(managed_name != NULL);
    if (managed_name)
        PS_CHECK(test_ui_find_label_text(lv_obj_get_parent(lv_obj_get_parent(managed_name)),
                                         "Up to date", false) != NULL);
    seed_update_component(&model.updates.components[4], "picoscreen", "v0.0.29", "v99.0.0",
                          PS_UPDATE_AVAILABLE);
    ps_ui_set_model(&model);
    ps_ui_refresh_screen();
    content = ps_shell_content();
    PS_CHECK(test_ui_count_label_text(content, "picoscreen", false) == 1);
    PS_CHECK(test_ui_find_label_text(content, "v" PS_VERSION " -> v99.0.0", false) != NULL);
    managed_name = test_ui_find_label_text(content, "picoscreen", false);
    lv_obj_update_layout(content);
    if (managed_name)
        PS_CHECK(check_update_button_labels(lv_obj_get_parent(lv_obj_get_parent(managed_name)),
                                            "Update") == 1);
    seed_update_component(&model.updates.components[4], "picoscreen", "v0.0.29", "v0.0.29",
                          PS_UPDATE_UP_TO_DATE);
    ps_ui_set_model(&model);
#if !PS_OEM_LOCK_DEV
    check_dev_channel(channel);
#endif
    ps_ui_m3_tokens_set_scale_pct(124);
    ps_ui_refresh_screen();
    content = ps_shell_content();
    lv_obj_update_layout(content);
    PS_CHECK(check_update_button_labels(content, "Update") == 2);
    ps_ui_m3_tokens_set_scale_pct(100);
    ps_ui_set_cfg_io(NULL, NULL, NULL);
    ps_system_section_set(PS_SYS_COUNT);
    lv_obj_clean(lv_layer_top());
    ps_ui_intent_set_control(prev_control);
}
#endif
