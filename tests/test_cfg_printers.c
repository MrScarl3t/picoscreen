#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "config/ps_cfg.h"
#include "config/ps_printers.h"
#include "config/ps_printers_int.h"
#include "config/ps_settings.h"
#include "ps_test_util.h"
#include "test_cfg_internal.h"

void test_printer_caps(void) {
    char directory[] = "/tmp/pscapsXXXXXX";
    char config_path[256];
    char store_path[256];
    FILE *file;
    ps_printer_caps_cache caps;
    ps_printer_caps_cache loaded;
    ps_printer_profile profile;
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(config_path, sizeof(config_path), "%s/picoscreen.cfg", directory);
    snprintf(store_path, sizeof(store_path), "%s/printers.cfg", directory);
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.1:7125", "Moonraker") == PS_OK);
    PS_CHECK(ps_printers_caps(0, &caps));
    PS_CHECK(strcmp(caps.firmware, "unknown") == 0);
    PS_CHECK(strcmp(caps.kinematics, "unknown") == 0);
    PS_CHECK(!caps.job_queue && !caps.spoolman && !caps.update_manager && !caps.chamber);
    PS_CHECK(!caps.webcam && !caps.extruder_mpc && !caps.bed_mpc);
    memset(&caps, 0, sizeof(caps));
    strcpy(caps.firmware, "kalico");
    strcpy(caps.kinematics, "corexy");
    caps.job_queue = true;
    caps.update_manager = true;
    caps.chamber = true;
    caps.extruder_mpc = true;
    PS_CHECK(ps_printers_set_caps(0, &caps) == PS_OK);
    PS_CHECK(ps_printers_set_caps(3, &caps) == PS_ERR_INVALID);
    {
        ps_printer_caps_cache empty_caps;
        ps_printer_profile parsed[1];
        bool has_caps[1] = {false};
        char empty_firmware[] = "|corexy|1";
        char empty_kinematics[] = "klipper||1";
        memset(&empty_caps, 0, sizeof(empty_caps));
        PS_CHECK(!ps_printers_caps_valid(&empty_caps));
        PS_CHECK(ps_printers_set_caps(0, &empty_caps) == PS_ERR_INVALID);
        memset(parsed, 0, sizeof(parsed));
        PS_CHECK(!ps_printers_caps_parse_line(empty_firmware, parsed, 1, has_caps));
        PS_CHECK(!ps_printers_caps_parse_line(empty_kinematics, parsed, 1, has_caps));
        PS_CHECK(!has_caps[0]);
    }
    loaded = caps;
    loaded.firmware[0] = 'b';
    loaded.firmware[1] = 'a';
    loaded.firmware[2] = '|';
    loaded.firmware[3] = '\0';
    PS_CHECK(ps_printers_set_caps(0, &loaded) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_add("Workshop", "192.0.2.5", 7126) == PS_OK);
    PS_CHECK(ps_printers_caps(1, &loaded));
    PS_CHECK(strcmp(loaded.firmware, "unknown") == 0 && !loaded.webcam);
    memset(&loaded, 0, sizeof(loaded));
    strcpy(loaded.firmware, "klipper");
    strcpy(loaded.kinematics, "cartesian");
    loaded.webcam = true;
    PS_CHECK(ps_printers_set_caps(1, &loaded) == PS_OK);
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.1:7125", "Moonraker") == PS_OK);
    PS_CHECK(ps_printers_count() == 2);
    PS_CHECK(ps_printers_caps(0, &loaded) && strcmp(loaded.firmware, "kalico") == 0);
    PS_CHECK(loaded.job_queue && loaded.update_manager && loaded.chamber && loaded.extruder_mpc);
    PS_CHECK(!loaded.webcam && !loaded.spoolman && !loaded.bed_mpc);
    PS_CHECK(ps_printers_caps(1, &loaded) && strcmp(loaded.firmware, "klipper") == 0);
    PS_CHECK(loaded.webcam && strcmp(loaded.kinematics, "cartesian") == 0);
    profile = *ps_printers_at(1);
    PS_CHECK(strcmp(profile.caps.firmware, "klipper") == 0);
    PS_CHECK(ps_printers_update(1, "Workshop Renamed", "192.0.2.5", 7126) == PS_OK);
    PS_CHECK(ps_printers_caps(1, &loaded) && strcmp(loaded.firmware, "klipper") == 0);
    PS_CHECK(loaded.webcam);
    PS_CHECK(ps_printers_update(1, "Workshop Moved", "192.0.2.6", 7126) == PS_OK);
    PS_CHECK(ps_printers_caps(1, &loaded) && strcmp(loaded.firmware, "unknown") == 0);
    PS_CHECK(!loaded.webcam);
    PS_CHECK(!ps_printers_caps(2, &loaded));
    PS_CHECK(!ps_printers_caps(0, NULL));
    PS_CHECK(ps_printers_set_caps(0, NULL) == PS_ERR_INVALID);

    file = fopen(store_path, "wb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        (void)fputs("version: 1\nactive: 0\nprinter: Old|192.0.2.9|7125\n", file);
        fclose(file);
    }
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.1:7125", "Moonraker") == PS_OK);
    PS_CHECK(ps_printers_count() == 1);
    PS_CHECK(ps_printers_caps(0, &loaded));
    PS_CHECK(strcmp(loaded.firmware, "unknown") == 0);
    PS_CHECK(strcmp(loaded.kinematics, "unknown") == 0);
    PS_CHECK(!loaded.job_queue && !loaded.spoolman && !loaded.update_manager && !loaded.chamber &&
             !loaded.webcam && !loaded.extruder_mpc && !loaded.bed_mpc);
    PS_CHECK(ps_printers_set_caps(0, &loaded) == PS_OK);
    {
        char text[512];
        size_t got;
        file = fopen(store_path, "rb");
        PS_CHECK(file != NULL);
        got = file != NULL ? fread(text, 1, sizeof(text) - 1, file) : 0;
        if (file != NULL) {
            fclose(file);
        }
        text[got] = '\0';
        PS_CHECK(strstr(text, "version: 2") != NULL);
        PS_CHECK(strstr(text, "caps: unknown|unknown|0") != NULL);
    }
    (void)unlink(store_path);
    (void)unlink(config_path);
    (void)rmdir(directory);
}

void test_printers_store(void) {
    char directory[] = "/tmp/psprintersXXXXXX";
    char config_path[256];
    char store_path[256];
    char temporary[264];
    char url[192];
    const ps_printer_profile *profile;
    FILE *file;
    size_t index;
    if (mkdtemp(directory) == NULL) {
        PS_CHECK(false);
        return;
    }
    snprintf(config_path, sizeof(config_path), "%s/picoscreen.cfg", directory);
    snprintf(store_path, sizeof(store_path), "%s/printers.cfg", directory);
    snprintf(temporary, sizeof(temporary), "%s.tmp", store_path);
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.1:7125", "Moonraker") == PS_OK);
    PS_CHECK(ps_printers_count() == 1);
    PS_CHECK(ps_printers_active() == 0);
    PS_CHECK(ps_printers_at(1) == NULL);
    profile = ps_printers_at(0);
    PS_CHECK(profile != NULL);
    if (profile != NULL) {
        PS_CHECK(strcmp(profile->name, "Moonraker") == 0);
        PS_CHECK(strcmp(profile->host, "127.0.0.1") == 0);
        PS_CHECK(profile->port == 7125);
    }
    PS_CHECK(ps_printers_url(0, url, sizeof(url)));
    PS_CHECK(strcmp(url, "http://127.0.0.1:7125") == 0);
    PS_CHECK(ps_printers_url(1, url, sizeof(url)) == false);
    PS_CHECK(access(temporary, F_OK) != 0);
    PS_CHECK(access(store_path, F_OK) == 0);
    PS_CHECK(ps_printers_add("Host port", "192.0.2.5:7125", 7125) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_add("Name port", "example.test:7125", 7125) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_add("Bad v6", "2001:db8:::1", 7125) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_add("IPv6", "2001:db8::1", 7125) == PS_OK);
    PS_CHECK(ps_printers_url(1, url, sizeof(url)));
    PS_CHECK(strcmp(url, "http://[2001:db8::1]:7125") == 0);
    PS_CHECK(ps_printers_remove(1) == PS_OK);
    PS_CHECK(ps_printers_add("IPv6 bracket", "[2001:db8::2]", 7125) == PS_OK);
    PS_CHECK(ps_printers_url(1, url, sizeof(url)));
    PS_CHECK(strcmp(url, "http://[2001:db8::2]:7125") == 0);
    PS_CHECK(ps_printers_remove(1) == PS_OK);
    PS_CHECK(ps_printers_add("Hostname", "example.test", 7125) == PS_OK);
    PS_CHECK(ps_printers_remove(1) == PS_OK);
    PS_CHECK(ps_printers_add("Workshop", "192.0.2.5", 7126) == PS_OK);
    PS_CHECK(ps_printers_count() == 2);
    PS_CHECK(ps_printers_add("Duplicate", "192.0.2.5", 7126) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_add("Bad port", "192.0.2.5", 0) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_add("Bad host", "192.0.2.5/evil", 7126) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_update(1, "Workshop 2", "192.0.2.2", 80) == PS_OK);
    profile = ps_printers_at(1);
    PS_CHECK(profile != NULL);
    if (profile != NULL) {
        PS_CHECK(strcmp(profile->name, "Workshop 2") == 0);
        PS_CHECK(strcmp(profile->host, "192.0.2.2") == 0);
        PS_CHECK(profile->port == 80);
    }
    PS_CHECK(ps_printers_update(2, "Missing", "192.0.2.3", 80) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_update(0, "", "192.0.2.3", 80) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_init(config_path, "http://192.0.2.9:9999", "Other") == PS_OK);
    PS_CHECK(ps_printers_count() == 2);
    PS_CHECK(ps_printers_active() == 0);
    profile = ps_printers_at(0);
    PS_CHECK(profile != NULL && strcmp(profile->name, "Moonraker") == 0);
    profile = ps_printers_at(1);
    PS_CHECK(profile != NULL && strcmp(profile->name, "Workshop 2") == 0);
    PS_CHECK(ps_printers_url(1, url, sizeof(url)));
    PS_CHECK(strcmp(url, "http://192.0.2.2:80") == 0);
    PS_CHECK(ps_printers_activate(1, url, sizeof(url)) == PS_OK);
    PS_CHECK(strcmp(url, "http://192.0.2.2:80") == 0);
    PS_CHECK(ps_printers_active() == 1);
    PS_CHECK(ps_printers_activate(2, url, sizeof(url)) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_activate(0, url, 4) == PS_ERR_TOO_LARGE);
    PS_CHECK(ps_printers_init(config_path, "http://192.0.2.9:9999", "Other") == PS_OK);
    PS_CHECK(ps_printers_count() == 2);
    PS_CHECK(ps_printers_active() == 1);
    PS_CHECK(ps_printers_remove(1) == PS_OK);
    PS_CHECK(ps_printers_count() == 1);
    PS_CHECK(ps_printers_active() == 0);
    PS_CHECK(ps_printers_at(0) != NULL && strcmp(ps_printers_at(0)->name, "Moonraker") == 0);
    PS_CHECK(ps_printers_remove(0) == PS_ERR_INVALID);
    PS_CHECK(ps_printers_count() == 1);
    for (index = 1; index < PS_PRINTERS_MAX; index++) {
        char name[32];
        char host[32];
        snprintf(name, sizeof(name), "Profile %u", (unsigned)index);
        snprintf(host, sizeof(host), "192.0.2.%u", (unsigned)(index + 10));
        PS_CHECK(ps_printers_add(name, host, (int32_t)(7100 + index)) == PS_OK);
    }
    PS_CHECK(ps_printers_count() == PS_PRINTERS_MAX);
    PS_CHECK(ps_printers_add("Overflow", "192.0.2.99", 7200) == PS_ERR_TOO_LARGE);
    file = fopen(store_path, "wb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        (void)fputs("version: 1\nactive: 9\n", file);
        fclose(file);
    }
    PS_CHECK(ps_printers_init(config_path, "http://192.0.2.3", "Seed") == PS_ERR_IO);
    PS_CHECK(ps_printers_count() == 0);
    file = fopen(store_path, "rb");
    PS_CHECK(file != NULL);
    if (file != NULL) {
        char unchanged[64];
        size_t used = fread(unchanged, 1, sizeof(unchanged) - 1, file);
        unchanged[used] = '\0';
        PS_CHECK(strcmp(unchanged, "version: 1\nactive: 9\n") == 0);
        fclose(file);
    }
    PS_CHECK(unlink(store_path) == 0);
    PS_CHECK(ps_printers_init(config_path, "http://192.0.2.3", "Seed") == PS_OK);
    PS_CHECK(ps_printers_count() == 1);
    PS_CHECK(ps_printers_active() == 0);
    profile = ps_printers_at(0);
    PS_CHECK(profile != NULL);
    if (profile != NULL) {
        PS_CHECK(strcmp(profile->name, "Seed") == 0);
        PS_CHECK(strcmp(profile->host, "192.0.2.3") == 0);
        PS_CHECK(profile->port == 80);
    }
    PS_CHECK(unlink(store_path) == 0);
    PS_CHECK(ps_printers_init(config_path, "https://192.0.2.3", "Secure") == PS_OK);
    PS_CHECK(ps_printers_url(0, url, sizeof(url)));
    PS_CHECK(strcmp(url, "https://192.0.2.3:443") == 0);
    PS_CHECK(ps_printers_init(config_path, "http://127.0.0.1", "Other") == PS_OK);
    PS_CHECK(ps_printers_url(0, url, sizeof(url)));
    PS_CHECK(strcmp(url, "https://192.0.2.3:443") == 0);
    PS_CHECK(ps_printers_init(NULL, "http://127.0.0.1:7125", "Moonraker") == PS_ERR_INVALID);
    PS_CHECK(ps_printers_count() == 0);
    (void)unlink(temporary);
    (void)unlink(store_path);
    (void)unlink(config_path);
    (void)rmdir(directory);
}
