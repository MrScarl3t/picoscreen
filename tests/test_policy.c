/*
 * Purpose: Offline tests for ps_policy.cfg parsing, locks, precedence, and read-only open.
 * Ownership: Creates/removes one temporary directory; no printer or network access.
 * Threading: Single-threaded test process.
 * Lifetime: All buffers are stack/fixed; temporary files are removed before exit.
 * Related: config/ps_policy.h, config/ps_settings.h, ps_test_util.h.
 */
#include "test_policy_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config/ps_policy.h"
#include "config/ps_settings.h"
#include "ps_test_util.h"

static void test_defaults_and_missing(void) {
    char directory[] = "/tmp/pspolicyXXXXXX";
    char missing[256];
    ps_policy_reset();
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_DEFAULT);
    PS_CHECK(ps_policy_path()[0] == '\0');
    PS_CHECK(ps_policy_allow_dev_mode() == (PS_OEM_LOCK_DEV == 0));
    PS_CHECK(ps_policy_setting_locked(PS_SET_DEV_MODE) == (PS_OEM_LOCK_DEV != 0));
    PS_CHECK(ps_policy_allow_config_ui());
    PS_CHECK(ps_policy_allow_theme_edit());
    PS_CHECK(ps_policy_allow_network_edit());
    PS_CHECK(ps_policy_allow_printers_edit());
    PS_CHECK(ps_policy_allow_updates_ui());
    PS_CHECK(ps_policy_allow_wizard());
    PS_CHECK(ps_policy_allow_terminal());
    PS_CHECK(ps_policy_allow_calibration());
    PS_CHECK(!ps_policy_setting_locked(PS_SET_BACKLIGHT));
    PS_CHECK(ps_policy_setting_key_allowed("display.backlight"));

    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(missing, sizeof(missing), "%s/no-policy.cfg", directory);
    ps_policy_reset();
    PS_CHECK(ps_policy_load(missing) == PS_ERR_IO);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_IO_ERROR);
    PS_CHECK(strcmp(ps_policy_path(), missing) == 0);
    PS_CHECK(access(missing, F_OK) != 0);
    PS_CHECK(!ps_policy_allow_terminal());
    PS_CHECK(!ps_policy_allow_dev_mode());
    (void)rmdir(directory);
}

static void test_flags_and_malformed(void) {
    const char *all_false =
        "[policy]\r\n"
        "allow_dev_mode = false\r\nallow_config_ui = false\r\nallow_theme_edit = false\r\n"
        "allow_network_edit = false\r\nallow_printers_edit = false\r\n"
        "allow_updates_ui = false\r\nallow_wizard = false\r\nallow_terminal = false\r\n"
        "allow_calibration = false\r\n";
    const char *all_true = "[policy]\n"
                           "allow_dev_mode: true\nallow_config_ui = true\nallow_theme_edit = true\n"
                           "allow_network_edit = true\nallow_printers_edit = true\n"
                           "allow_updates_ui = true\nallow_wizard = true\nallow_terminal = true\n"
                           "allow_calibration = true\n";
    char big[PS_POLICY_MAX_LINE + 32];
    memset(big, 'a', sizeof(big) - 2);
    big[sizeof(big) - 2] = '\n';
    big[sizeof(big) - 1] = '\0';
    PS_CHECK(ps_policy_parse(all_false, strlen(all_false)) == PS_OK);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_LOADED);
    PS_CHECK(!ps_policy_allow_dev_mode());
    PS_CHECK(!ps_policy_allow_config_ui());
    PS_CHECK(!ps_policy_allow_theme_edit());
    PS_CHECK(!ps_policy_allow_network_edit());
    PS_CHECK(!ps_policy_allow_printers_edit());
    PS_CHECK(!ps_policy_allow_updates_ui());
    PS_CHECK(!ps_policy_allow_wizard());
    PS_CHECK(!ps_policy_allow_terminal());
    PS_CHECK(!ps_policy_allow_calibration());
    PS_CHECK(ps_policy_parse(all_true, strlen(all_true)) == PS_OK);
    PS_CHECK(ps_policy_allow_config_ui());
    PS_CHECK(ps_policy_allow_theme_edit());
    PS_CHECK(ps_policy_allow_network_edit());
    PS_CHECK(ps_policy_allow_printers_edit());
    PS_CHECK(ps_policy_allow_updates_ui());
    PS_CHECK(ps_policy_allow_wizard());
    PS_CHECK(ps_policy_allow_terminal());
    PS_CHECK(ps_policy_allow_calibration());
    PS_CHECK(ps_policy_allow_dev_mode() == (PS_OEM_LOCK_DEV == 0));
    /* Comments and unrelated sections remain valid. */
    {
        const char *text = "# comment\n; comment\n[other]\nignored = nope\n"
                           "[policy]\nallow_terminal = false\n";
        PS_CHECK(ps_policy_parse(text, strlen(text)) == PS_OK);
        PS_CHECK(!ps_policy_allow_terminal());
        PS_CHECK(ps_policy_allow_wizard());
    }
    PS_CHECK(ps_policy_parse("[policy]\nallow_dev_mode maybe\n",
                             strlen("[policy]\nallow_dev_mode maybe\n")) == PS_ERR_INVALID);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_INVALID);
    PS_CHECK(!ps_policy_allow_terminal());
    PS_CHECK(!ps_policy_allow_dev_mode());
    PS_CHECK(ps_policy_parse("[policy]\nallow_dev_mode = maybe\n",
                             strlen("[policy]\nallow_dev_mode = maybe\n")) == PS_ERR_INVALID);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_INVALID);
    PS_CHECK(ps_policy_parse("[policy\nallow_wizard = false\n",
                             strlen("[policy\nallow_wizard = false\n")) == PS_ERR_INVALID);
    PS_CHECK(ps_policy_parse(big, strlen(big)) == PS_ERR_TOO_LARGE);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_INVALID);
    PS_CHECK(!ps_policy_allow_wizard());
    const char unknown[] = "[policy]\nunknown_key = false\n";
    PS_CHECK(ps_policy_parse(unknown, sizeof(unknown) - 1) == PS_ERR_INVALID);
    const char embedded_nul[] = "[policy]\nallow_terminal = true\0\n";
    PS_CHECK(ps_policy_parse(embedded_nul, sizeof(embedded_nul) - 1) == PS_ERR_INVALID);
    PS_CHECK(ps_policy_parse("", 0) == PS_ERR_INVALID);
    PS_CHECK(!ps_policy_allow_terminal() && ps_policy_setting_locked(PS_SET_BACKLIGHT));
}
static void test_lock_settings(void) {
    const char *text = "[policy]\n"
                       "lock_settings = seed_color, moonraker_url , display_rotate, backlight, "
                       "theme.theme_mode, mode, ui.dev, features.camera\n";
    PS_CHECK(ps_policy_parse(text, strlen(text)) == PS_OK);
    PS_CHECK(ps_policy_setting_locked(PS_SET_SEED_COLOR));
    PS_CHECK(ps_policy_setting_locked(PS_SET_MOONRAKER_URL));
    PS_CHECK(ps_policy_setting_locked(PS_SET_DISPLAY_ROTATE));
    PS_CHECK(ps_policy_setting_locked(PS_SET_BACKLIGHT));
    PS_CHECK(ps_policy_setting_locked(PS_SET_THEME_MODE));
    PS_CHECK(ps_policy_setting_locked(PS_SET_DEV_MODE));
    PS_CHECK(!ps_policy_setting_locked(PS_SET_AUTO_SLEEP));
    PS_CHECK(ps_policy_setting_key_locked("seed_color"));
    PS_CHECK(ps_policy_setting_key_locked("theme.seed_color"));
    PS_CHECK(ps_policy_setting_key_locked("theme.mode"));
    PS_CHECK(ps_policy_setting_key_locked("ui.dev"));
    PS_CHECK(!ps_policy_setting_key_locked("unknown_key"));
    PS_CHECK(!ps_policy_setting_key_allowed("unknown_key"));
    PS_CHECK(ps_policy_setting_key_locked("features.camera"));
    PS_CHECK(!ps_policy_setting_key_allowed("features.camera"));
    PS_CHECK(!ps_policy_setting_key_locked("display.auto_sleep"));
    PS_CHECK(!ps_policy_setting_key_allowed("display.backlight"));
    PS_CHECK(ps_policy_setting_key_allowed("display.auto_sleep"));
    PS_CHECK(ps_policy_parse("[policy]\nlock_settings = mode\n",
                             strlen("[policy]\nlock_settings = mode\n")) == PS_OK);
    PS_CHECK(ps_policy_setting_locked(PS_SET_THEME_MODE));
    PS_CHECK(!ps_policy_setting_locked(PS_SET_BACKLIGHT));

    PS_CHECK(ps_policy_parse("[policy]\nlock_settings =\n",
                             strlen("[policy]\nlock_settings =\n")) == PS_OK);
    PS_CHECK(!ps_policy_setting_locked(PS_SET_THEME_MODE));
    PS_CHECK(ps_policy_setting_key_allowed("display.backlight"));
    const char unknown_lock[] = "[policy]\nlock_settings = unknown_key\n";
    PS_CHECK(ps_policy_parse(unknown_lock, sizeof(unknown_lock) - 1) == PS_ERR_INVALID);
    PS_CHECK(!ps_policy_setting_key_allowed("display.backlight"));
}

static void test_surface_gates(void) {
    const char *theme = "[policy]\nallow_theme_edit = false\n";
    const char *network = "[policy]\nallow_network_edit = false\n";
    const char *printers = "[policy]\nallow_printers_edit = false\n";
    const char *calibration = "[policy]\nallow_calibration = false\n";
    const char *dev = "[policy]\nallow_dev_mode = false\n";
    const char *updates = "[policy]\nallow_updates_ui = false\n";
    PS_CHECK(ps_policy_parse("[policy]\n", strlen("[policy]\n")) == PS_OK);
    PS_CHECK(ps_policy_setting_key_allowed("theme.seed_color"));
    PS_CHECK(ps_policy_setting_key_allowed("network.net_ip"));
    PS_CHECK(ps_policy_setting_key_allowed("connection.moonraker_url"));
    PS_CHECK(ps_policy_setting_key_allowed("touch.min_x"));
    PS_CHECK(ps_policy_setting_key_allowed("features.active_sheet"));
    PS_CHECK(ps_policy_setting_key_allowed("home.show_graph"));

    PS_CHECK(ps_policy_parse(theme, strlen(theme)) == PS_OK);
    PS_CHECK(!ps_policy_setting_key_allowed("theme.seed_color"));
    PS_CHECK(ps_policy_setting_key_allowed("display.backlight"));
    PS_CHECK(ps_policy_parse(network, strlen(network)) == PS_OK);
    PS_CHECK(!ps_policy_setting_key_allowed("network.net_ip"));
    PS_CHECK(ps_policy_setting_key_allowed("theme.seed_color"));
    PS_CHECK(ps_policy_parse(printers, strlen(printers)) == PS_OK);
    PS_CHECK(!ps_policy_setting_key_allowed("connection.moonraker_url"));
    PS_CHECK(ps_policy_setting_key_allowed("network.net_ip"));
    PS_CHECK(ps_policy_parse(calibration, strlen(calibration)) == PS_OK);
    PS_CHECK(!ps_policy_setting_key_allowed("touch.min_x"));
    PS_CHECK(!ps_policy_setting_key_allowed("features.active_sheet"));
    PS_CHECK(ps_policy_setting_key_allowed("home.show_graph"));
    PS_CHECK(ps_policy_parse(dev, strlen(dev)) == PS_OK);
    PS_CHECK(!ps_policy_setting_key_allowed("ui.dev"));
    PS_CHECK(ps_policy_setting_key_allowed("display.backlight"));
    PS_CHECK(ps_policy_parse(updates, strlen(updates)) == PS_OK);
    PS_CHECK(ps_policy_setting_locked(PS_SET_UPDATE_CHANNEL));
    PS_CHECK(ps_policy_setting_locked(PS_SET_UPDATE_MANIFEST_URL));
    PS_CHECK(!ps_policy_setting_key_allowed("updates.channel"));
    PS_CHECK(!ps_policy_setting_key_allowed("updates.update_manifest_url"));
    PS_CHECK(ps_policy_setting_key_allowed("display.backlight"));
}

int main(void) {
    test_defaults_and_missing();
    test_flags_and_malformed();
    test_lock_settings();
    test_surface_gates();
    test_file_precedence_and_readonly();
    return ps_test_report("policy");
}
