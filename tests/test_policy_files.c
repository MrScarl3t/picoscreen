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

void test_file_precedence_and_readonly(void) {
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
