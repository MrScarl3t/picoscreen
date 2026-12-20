/*
 * Purpose: Offline tests for ps_policy.cfg parsing, locks, precedence, and read-only open.
 * Ownership: Creates/removes one temporary directory; no printer or network access.
 * Threading: Single-threaded test process.
 * Lifetime: All buffers are stack/fixed; temporary files are removed before exit.
 * Related: config/ps_policy.h, config/ps_settings.h, ps_test_util.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config/ps_policy.h"
#include "config/ps_settings.h"
#include "ps_test_util.h"

static bool write_text(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    size_t length = strlen(text);
    if (file == NULL)
        return false;
    if (fwrite(text, 1, length, file) != length) {
        fclose(file);
        return false;
    }
    return fclose(file) == 0;
}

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

static void test_file_precedence_and_readonly(void) {
    char directory[] = "/tmp/pspolicyXXXXXX";
    char prefix_dir_path[256], etc1[256], etc2[256], prefix_policy[256], explicit_path[256],
        bad_path[256];
    char large_path[256], hint[256], hidden_hint[256];
    char content[512];
    FILE *file;
    bool ok;

    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(prefix_dir_path, sizeof(prefix_dir_path), "%s/prefix", directory);
    snprintf(etc1, sizeof(etc1), "%s/prefix/etc", directory);
    snprintf(etc2, sizeof(etc2), "%s/prefix/etc/picoscreen", directory);
    PS_CHECK(mkdir(prefix_dir_path, 0755) == 0);
    PS_CHECK(mkdir(etc1, 0755) == 0);
    PS_CHECK(mkdir(etc2, 0755) == 0);
    snprintf(prefix_policy, sizeof(prefix_policy), "%s/prefix/etc/picoscreen/policy.cfg",
             directory);
    snprintf(explicit_path, sizeof(explicit_path), "%s/explicit.cfg", directory);
    snprintf(bad_path, sizeof(bad_path), "%s/bad.cfg", directory);
    snprintf(large_path, sizeof(large_path), "%s/large.cfg", directory);
    snprintf(hint, sizeof(hint), "%s/prefix/etc/picoscreen/picoscreen.cfg", directory);
    snprintf(hidden_hint, sizeof(hidden_hint), "%s/prefix/var/.picoscreen.cfg", directory);

    PS_CHECK(write_text(prefix_policy, "[policy]\nallow_wizard = false\n"));
    PS_CHECK(write_text(explicit_path, "[policy]\nallow_terminal = false\n"));
    PS_CHECK(write_text(bad_path, "[policy]\nallow_dev_mode = maybe\n"));

    /* Read-only load: explicit file, no rewrite and no neighboring files created. */
    PS_CHECK(chmod(explicit_path, 0444) == 0);
    unsetenv("PICOSCREEN_POLICY");
    unsetenv("PICOSCREEN_PREFIX");
    PS_CHECK(ps_policy_load(explicit_path) == PS_OK);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_LOADED);
    PS_CHECK(strcmp(ps_policy_path(), explicit_path) == 0);
    PS_CHECK(!ps_policy_allow_terminal());
    PS_CHECK(ps_policy_allow_wizard());
    file = fopen(explicit_path, "rb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        size_t got = fread(content, 1, sizeof(content) - 1, file);
        fclose(file);
        content[got] = '\0';
        PS_CHECK(strcmp(content, "[policy]\nallow_terminal = false\n") == 0);
    }
    PS_CHECK(chmod(explicit_path, 0644) == 0);

    /* Default search finds <prefix>/etc/picoscreen/policy.cfg via env and hint. */
    {
        char prefix[256];
        char *slash = strstr(hint, "/etc/picoscreen/");
        PS_CHECK(slash != NULL);
        if (slash != NULL) {
            size_t len = (size_t)(slash - hint);
            memcpy(prefix, hint, len);
            prefix[len] = '\0';
            setenv("PICOSCREEN_PREFIX", prefix, 1);
            PS_CHECK(ps_policy_load_default(hint) == PS_OK);
            PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_LOADED);
            PS_CHECK(strcmp(ps_policy_path(), prefix_policy) == 0);
            PS_CHECK(!ps_policy_allow_wizard());
            PS_CHECK(ps_policy_allow_terminal());
        }
    }

    unsetenv("PICOSCREEN_PREFIX");
    PS_CHECK(ps_policy_load_default(hidden_hint) == PS_OK);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_LOADED);
    PS_CHECK(strcmp(ps_policy_path(), prefix_policy) == 0);
    PS_CHECK(!ps_policy_allow_wizard());

    setenv("PICOSCREEN_POLICY", explicit_path, 1);
    PS_CHECK(ps_policy_load_default(hint) == PS_OK);
    PS_CHECK(strcmp(ps_policy_path(), explicit_path) == 0);
    PS_CHECK(!ps_policy_allow_terminal());
    unsetenv("PICOSCREEN_POLICY");

    /* Invalid and oversized files disable restricted actions. */
    ok = write_text(large_path, "");
    PS_CHECK(ok);
    file = fopen(large_path, "wb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        for (int i = 0; i < PS_POLICY_MAX_BYTES + 32; i++)
            (void)fputc('#', file);
        fclose(file);
    }
    PS_CHECK(ps_policy_load(bad_path) == PS_ERR_INVALID);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_INVALID);
    PS_CHECK(strcmp(ps_policy_path(), bad_path) == 0);
    PS_CHECK(!ps_policy_allow_dev_mode());
    PS_CHECK(ps_policy_load(large_path) == PS_ERR_TOO_LARGE);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_INVALID);
    PS_CHECK(!ps_policy_allow_wizard());

    PS_CHECK(unlink(prefix_policy) == 0);
    PS_CHECK(symlink(explicit_path, prefix_policy) == 0);
    PS_CHECK(ps_policy_load_default(hint) == PS_ERR_IO);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_IO_ERROR);
    PS_CHECK(strcmp(ps_policy_path(), prefix_policy) == 0);
    PS_CHECK(!ps_policy_allow_wizard());
    PS_CHECK(unlink(prefix_policy) == 0);
    PS_CHECK(mkfifo(prefix_policy, 0600) == 0);
    PS_CHECK(ps_policy_load_default(hint) == PS_ERR_IO);
    PS_CHECK(ps_policy_status_get() == PS_POLICY_STATUS_IO_ERROR);
    PS_CHECK(!ps_policy_allow_config_ui());

    (void)unlink(explicit_path);
    (void)unlink(prefix_policy);
    (void)unlink(bad_path);
    (void)unlink(large_path);
    (void)rmdir(etc2);
    (void)rmdir(etc1);
    (void)rmdir(prefix_dir_path);
    (void)rmdir(directory);
}

int main(void) {
    test_defaults_and_missing();
    test_flags_and_malformed();
    test_lock_settings();
    test_surface_gates();
    test_file_precedence_and_readonly();
    return ps_test_report("policy");
}
