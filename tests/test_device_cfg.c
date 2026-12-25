/*
 * Purpose: Offline tests for hardware profile parsing, persistence, seeding, and detection.
 * Ownership: Creates and removes temporary files under /tmp; no network or printer access.
 * Threading: Single-threaded test process.
 * Lifetime: Fixed stack buffers only; temporary files are removed before exit.
 * Related: config/ps_device_cfg.h, tests/ps_test_util.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "config/ps_device_cfg.h"
#include "ps_test_util.h"

static bool write_text(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return false;
    }
    if (fwrite(text, 1, strlen(text), file) != strlen(text)) {
        fclose(file);
        return false;
    }
    return fclose(file) == 0;
}

static bool same_cfg(const ps_device_cfg *a, const ps_device_cfg *b) {
    return strcmp(a->fb_path, b->fb_path) == 0 && a->native_width == b->native_width &&
           a->native_height == b->native_height && a->display_rotate == b->display_rotate &&
           a->screen_diagonal_tenths == b->screen_diagonal_tenths &&
           strcmp(a->present_mode, b->present_mode) == 0 &&
           strcmp(a->evdev_path, b->evdev_path) == 0 &&
           strcmp(a->backlight_path, b->backlight_path) == 0 &&
           strcmp(a->board_id, b->board_id) == 0;
}

static void test_defaults_and_parse(void) {
    const char *text = "# hardware profile\n"
                       "fb_path = /dev/fb1\n"
                       "native_width: 800\n"
                       "native_height=480\n"
                       "display_rotate: 0\n"
                       "screen_diagonal_in: 5.8\n"
                       "present_mode: mmap\n"
                       "evdev_path: /dev/input/event2\n"
                       "backlight_path: /sys/class/backlight/pwm/brightness\n"
                       "board_id: test-board\n";
    ps_device_cfg cfg;
    ps_device_cfg reparsed;
    char output[1024];
    size_t length = 0;
    ps_device_cfg_defaults(&cfg);
    PS_CHECK(cfg.valid);
    PS_CHECK(strcmp(cfg.fb_path, "/dev/fb0") == 0);
    PS_CHECK(strcmp(cfg.present_mode, "pwrite") == 0);
    PS_CHECK(strcmp(cfg.board_id, "unknown") == 0);
    PS_CHECK(cfg.screen_diagonal_tenths == 0);

    PS_CHECK(ps_device_cfg_parse(&cfg, text) == PS_OK);
    PS_CHECK(cfg.valid);
    PS_CHECK(strcmp(cfg.fb_path, "/dev/fb1") == 0);
    PS_CHECK(cfg.native_width == 800 && cfg.native_height == 480);
    PS_CHECK(cfg.display_rotate == 0);
    PS_CHECK(cfg.screen_diagonal_tenths == 58);
    PS_CHECK(strcmp(cfg.present_mode, "mmap") == 0);
    PS_CHECK(strcmp(cfg.evdev_path, "/dev/input/event2") == 0);
    PS_CHECK(strcmp(cfg.backlight_path, "/sys/class/backlight/pwm/brightness") == 0);
    PS_CHECK(strcmp(cfg.board_id, "test-board") == 0);

    PS_CHECK(ps_device_cfg_format(&cfg, output, sizeof(output), &length) == PS_OK);
    PS_CHECK(length == strlen(output));
    PS_CHECK(strstr(output, "screen_diagonal_in: 5.8\n") != NULL);
    PS_CHECK(strstr(output, "present_mode: mmap\n") != NULL);
    PS_CHECK(ps_device_cfg_parse(&reparsed, output) == PS_OK);
    PS_CHECK(same_cfg(&cfg, &reparsed));
    PS_CHECK(ps_device_cfg_format(&cfg, output, 20, &length) == PS_ERR_TOO_LARGE);
    {
        ps_device_cfg defaults;
        ps_device_cfg_defaults(&defaults);
        PS_CHECK(ps_device_cfg_format(&defaults, output, sizeof(output), &length) == PS_OK);
        PS_CHECK(strstr(output, "screen_diagonal_in: 0\n") != NULL);
    }
    PS_CHECK(ps_device_cfg_format(NULL, output, sizeof(output), &length) == PS_ERR_INVALID);
    PS_CHECK(ps_device_cfg_format(&cfg, NULL, sizeof(output), &length) == PS_ERR_INVALID);
}

static void test_invalid(void) {
    const char *bad[] = {
        "unknown_key: 1\n",       "display_rotate: 45\n", "screen_diagonal_tenths: 558\n",
        "present_mode: vblank\n", "native_width: -1\n",   "fb_path without separator\n",
    };
    ps_device_cfg cfg;
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        PS_CHECK(ps_device_cfg_parse(&cfg, bad[i]) == PS_ERR_INVALID);
    }
    {
        char long_line[200];
        memset(long_line, 'a', sizeof(long_line) - 1);
        long_line[sizeof(long_line) - 1] = '\0';
        PS_CHECK(ps_device_cfg_parse(&cfg, long_line) == PS_ERR_TOO_LARGE);
    }
    PS_CHECK(ps_device_cfg_parse(&cfg, NULL) == PS_ERR_INVALID);
    PS_CHECK(ps_device_cfg_parse(NULL, "fb_path: /dev/fb0\n") == PS_ERR_INVALID);
}

static void test_save_load_and_seed(void) {
    char directory[] = "/tmp/psdevcfgXXXXXX";
    char device_path[256];
    char profile_path[256];
    char missing_path[256];
    char saved[1024];
    size_t saved_length = 0;
    FILE *file;
    ps_device_cfg cfg;
    ps_device_cfg loaded;
    ps_device_cfg seeded;
    const char *profile_text = "board_id: k1-max\nfb_path: /dev/fb0\nnative_width: 480\n"
                               "native_height: 800\ndisplay_rotate: 90\n"
                               "screen_diagonal_tenths: 43\npresent_mode: pwrite\n"
                               "evdev_path: /dev/input/event0\n"
                               "backlight_path: /sys/class/backlight/pwm/brightness\n";
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(device_path, sizeof(device_path), "%s/device.cfg", directory);
    snprintf(profile_path, sizeof(profile_path), "%s/k1-max.cfg", directory);
    snprintf(missing_path, sizeof(missing_path), "%s/missing.cfg", directory);
    PS_CHECK(write_text(profile_path, profile_text));

    ps_device_cfg_defaults(&cfg);
    PS_CHECK(ps_device_cfg_load(&loaded, missing_path) == PS_ERR_IO);
    PS_CHECK(loaded.valid);
    PS_CHECK(ps_device_cfg_load(&loaded, device_path) == PS_ERR_IO);
    PS_CHECK(ps_device_cfg_save(device_path, &cfg) == PS_OK);
    {
        char temporary[300];
        snprintf(temporary, sizeof(temporary), "%s.tmp", device_path);
        PS_CHECK(access(temporary, F_OK) != 0);
        PS_CHECK(stat(device_path, &(struct stat){0}) == 0);
    }
    PS_CHECK(ps_device_cfg_load(&loaded, device_path) == PS_OK);
    PS_CHECK(same_cfg(&cfg, &loaded));

    PS_CHECK(ps_device_cfg_seed(&seeded, profile_path, device_path) == PS_OK);
    PS_CHECK(ps_device_cfg_load(&loaded, device_path) == PS_OK);
    PS_CHECK(strcmp(loaded.board_id, "unknown") == 0);

    unlink(device_path);
    PS_CHECK(ps_device_cfg_seed(&seeded, profile_path, device_path) == PS_OK);
    PS_CHECK(strcmp(seeded.board_id, "k1-max") == 0);
    PS_CHECK(seeded.native_width == 480 && seeded.native_height == 800);
    PS_CHECK(seeded.display_rotate == 90 && seeded.screen_diagonal_tenths == 43);
    PS_CHECK(ps_device_cfg_load(&loaded, device_path) == PS_OK);
    PS_CHECK(same_cfg(&seeded, &loaded));

    file = fopen(device_path, "rb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        saved_length = fread(saved, 1, sizeof(saved) - 1, file);
        saved[saved_length] = '\0';
        fclose(file);
    }
    PS_CHECK(write_text(device_path, "# keep me\n"));
    PS_CHECK(ps_device_cfg_seed(&seeded, profile_path, device_path) == PS_OK);
    file = fopen(device_path, "rb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        char kept[64];
        size_t got = fread(kept, 1, sizeof(kept) - 1, file);
        kept[got] = '\0';
        fclose(file);
        PS_CHECK(strcmp(kept, "# keep me\n") == 0);
    }
    PS_CHECK(ps_device_cfg_load(&loaded, missing_path) == PS_ERR_IO);
    PS_CHECK(write_text(device_path, "garbage\n"));
    PS_CHECK(ps_device_cfg_load(&loaded, device_path) == PS_ERR_INVALID);
    PS_CHECK(loaded.valid && strcmp(loaded.fb_path, "/dev/fb0") == 0);
    PS_CHECK(ps_device_cfg_save(NULL, &cfg) == PS_ERR_INVALID);
    PS_CHECK(ps_device_cfg_save(device_path, NULL) == PS_ERR_INVALID);
    (void)unlink(profile_path);
    (void)unlink(device_path);
    (void)rmdir(directory);
}

static void test_profiles_and_detect(void) {
    ps_device_cfg cfg;
    char directory[] = "/tmp/psdevdetectXXXXXX";
    char device_path[256];
    const char *cc2 = PS_FIXTURE_DIR "/../../config/devices/centauri-carbon-2.cfg";
    const char *k1 = PS_FIXTURE_DIR "/../../config/devices/k1-max.cfg";
    PS_CHECK(ps_device_cfg_load(&cfg, cc2) == PS_OK);
    PS_CHECK(strcmp(cfg.board_id, "centauri-carbon-2") == 0);
    PS_CHECK(cfg.native_width == 532 && cfg.native_height == 300);
    PS_CHECK(cfg.display_rotate == 0 && cfg.screen_diagonal_tenths == 35);
    PS_CHECK(strcmp(cfg.present_mode, "pwrite") == 0);
    PS_CHECK(strcmp(cfg.fb_path, "/dev/fb0") == 0);
    PS_CHECK(strcmp(cfg.evdev_path, "/dev/input/event0") == 0);
    PS_CHECK(strcmp(cfg.backlight_path, "/sys/class/backlight/backlight/brightness") == 0);
    PS_CHECK(ps_device_cfg_load(&cfg, k1) == PS_OK);
    PS_CHECK(strcmp(cfg.board_id, "k1-max") == 0);
    PS_CHECK(cfg.native_width == 480 && cfg.native_height == 800);
    PS_CHECK(cfg.display_rotate == 90 && cfg.screen_diagonal_tenths == 43);
    PS_CHECK(strcmp(cfg.backlight_path, "/sys/class/backlight/backlight_pwm0/brightness") == 0);

    /* A detected framebuffer takes precedence over board defaults, even in CI. */
    setenv("PICOSCREEN_BOARD_ID", "custom-board", 1);
    PS_CHECK(ps_device_cfg_detect(&cfg) == PS_OK);
    PS_CHECK(strcmp(cfg.board_id, "custom-board") == 0);
    PS_CHECK(cfg.valid);
    int32_t detected_width = cfg.native_width;
    int32_t detected_height = cfg.native_height;
    bool have_fb_size = detected_width > 0 && detected_height > 0;

    setenv("PICOSCREEN_BOARD_ID", "k1-max", 1);
    PS_CHECK(ps_device_cfg_detect(&cfg) == PS_OK);
    PS_CHECK(strcmp(cfg.board_id, "k1-max") == 0);
    PS_CHECK(cfg.native_width == (have_fb_size ? detected_width : 480));
    PS_CHECK(cfg.native_height == (have_fb_size ? detected_height : 800));
    PS_CHECK(cfg.display_rotate == 90 && cfg.screen_diagonal_tenths == 43);
    setenv("PICOSCREEN_BOARD_ID", "centauri-carbon-2", 1);
    PS_CHECK(ps_device_cfg_detect(&cfg) == PS_OK);
    PS_CHECK(strcmp(cfg.board_id, "centauri-carbon-2") == 0);
    PS_CHECK(cfg.native_width == (have_fb_size ? detected_width : 532));
    PS_CHECK(cfg.native_height == (have_fb_size ? detected_height : 300));
    PS_CHECK(cfg.screen_diagonal_tenths == 35);
    PS_CHECK(ps_device_cfg_detect(NULL) == PS_ERR_INVALID);
    unsetenv("PICOSCREEN_BOARD_ID");

    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(device_path, sizeof(device_path), "%s/device.cfg", directory);
    setenv("PICOSCREEN_BOARD_ID", "centauri-carbon-2", 1);
    PS_CHECK(ps_device_cfg_seed(&cfg, NULL, device_path) == PS_OK);
    PS_CHECK(strcmp(cfg.board_id, "centauri-carbon-2") == 0);
    PS_CHECK(access(device_path, F_OK) == 0);
    unsetenv("PICOSCREEN_BOARD_ID");
    (void)unlink(device_path);
    (void)rmdir(directory);
}

static void test_overlong_file(void) {
    char directory[] = "/tmp/psdevlargeXXXXXX";
    char path[256];
    char buffer[PS_DEVICE_CFG_MAX_BYTES + 1];
    ps_device_cfg cfg;
    FILE *file;
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(path, sizeof(path), "%s/device.cfg", directory);
    for (size_t i = 0; i < sizeof(buffer); i++) {
        buffer[i] = (i % 128 == 127) ? '\n' : '#';
    }
    buffer[PS_DEVICE_CFG_MAX_BYTES] = '\n';
    file = fopen(path, "wb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        PS_CHECK(fwrite(buffer, 1, PS_DEVICE_CFG_MAX_BYTES, file) == PS_DEVICE_CFG_MAX_BYTES);
        PS_CHECK(fclose(file) == 0);
    }
    ps_device_cfg_defaults(&cfg);
    PS_CHECK(ps_device_cfg_load(&cfg, path) == PS_OK);
    PS_CHECK(strcmp(cfg.fb_path, "/dev/fb0") == 0);

    file = fopen(path, "wb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        PS_CHECK(fwrite(buffer, 1, PS_DEVICE_CFG_MAX_BYTES + 1, file) ==
                 PS_DEVICE_CFG_MAX_BYTES + 1);
        PS_CHECK(fclose(file) == 0);
    }
    PS_CHECK(ps_device_cfg_load(&cfg, path) == PS_ERR_TOO_LARGE);
    PS_CHECK(strcmp(cfg.fb_path, "/dev/fb0") == 0);
    (void)unlink(path);
    (void)rmdir(directory);
}

int main(void) {
    test_defaults_and_parse();
    test_invalid();
    test_save_load_and_seed();
    test_profiles_and_detect();
    test_overlong_file();
    return ps_test_report("device_cfg");
}
