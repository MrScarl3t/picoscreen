/*
 * Purpose: Verifies touch transforms, fbdev conversion, backlight, and bench boot.
 * Ownership: Creates temporary memory framebuffers only; no device access.
 * Threading: Single-threaded; the bench run owns LVGL for its duration.
 * Lifetime: All buffers are closed before main returns.
 * Related: platform headers, app/ps_app.h, tests/ps_test_util.h.
 */
#include <fcntl.h>
#include <linux/input.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "app/ps_app.h"
#include "app/ps_app_internal.h"
#include "app/ps_app_sync.h"
#include "app/ps_app_usb.h"
#include "config/ps_settings.h"
#include "core/ps_thumb_cache.h"
#include "core/ps_time.h"
#include "layout/ps_layout.h"
#include "net/ps_http_async.h"
#include "net/ps_url.h"
#include "platform/ps_backlight.h"
#include "platform/ps_evdev.h"
#include "platform/ps_fbdev.h"
#include "platform/ps_usb_mount.h"
#include "ps_test_util.h"
#include "ui/ps_overlays.h"

#include "test_platform_internal.h"

void test_model_sync_preserves_settings(void) {
    ps_ui_model model;
    ps_session session;
    uint64_t sequence = 0;
    int32_t link_seen = -1;
    bool stale_seen = false;
    int64_t now = ps_now_ms();
    memset(&model, 0, sizeof(model));
    ps_session_init(&session);
    session.state = PS_SESSION_LIVE;
    session.status.state = PS_SESSION_LIVE;
    session.status.connected = true;
    session.status.klippy_ready = true;
    session.status.last_message_monotonic_ms = now;
    session.status.last_status_monotonic_ms = now;
    session.snapshot.sequence = 7;
    session.snapshot.updated_monotonic_ms = now;
    session.snapshot.hotend.present = true;
    session.snapshot.hotend.current_c = 201.0f;
    session.snapshot.object_count = 1;
    snprintf(session.snapshot.objects[0], sizeof(session.snapshot.objects[0]), "Benchy");
    session.generation = 9;
    session.control_enabled = true;
    model.font = 3;
    model.motion_speed = 150;
    model.sleep_during_print = true;
    model.ambient_mode = 2;
    model.ambient_brightness = 45;
    model.ambient_content = 1;
    model.ambient_pixel_shift = false;
    model.estop_mode = 2;
    model.touch_lock_hold_ms = 3000;
    model.fault_attention = 3;
    model.log_level = 4;
    model.language = 2;
    model.auto_reconnect = false;
    model.network_timeout = 12;
    model.maint_carbon_h = 11;
    model.maint_nozzle_h = 22;
    model.maint_lube_h = 33;
    model.active_screen = 2;
    model.active_sheet = 2;
    model.sheet_offsets_milli[0] = -40;
    model.sheet_offsets_milli[1] = 5;
    model.sheet_offsets_milli[2] = -20;
    model.sheet_offsets_milli[3] = 25;
    model.mpc_fan_breakpoints = 5;
    model.mpc_ambient_sensor = true;
    model.usb_present = true;
    snprintf(model.usb_mount, sizeof(model.usb_mount), "/media/usb");
    model.usb_file_count = 1;
    snprintf(model.usb_files[0].name, sizeof(model.usb_files[0].name), "usb.gcode");
#if PS_TIER_ID >= 3
    model.self_update_status = PS_OK;
    snprintf(model.self_update_available_version, sizeof(model.self_update_available_version),
             "0.0.2");
    model.self_install_can_request = true;
    model.self_install_offer_id = 4;
#endif
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
#if PS_TIER_ID >= 3
    PS_CHECK(model.self_update_status == PS_OK);
    PS_CHECK(strcmp(model.self_update_available_version, "0.0.2") == 0);
    PS_CHECK(model.self_install_can_request);
    PS_CHECK(model.self_install_offer_id == 4);
#endif
    PS_CHECK(model.snap.hotend.current_c == 201.0f);
    PS_CHECK(model.font == 3);
    PS_CHECK(model.motion_speed == 150);
    PS_CHECK(model.sleep_during_print);
    PS_CHECK(model.ambient_mode == 2);
    PS_CHECK(model.ambient_brightness == 45);
    PS_CHECK(model.ambient_content == 1);
    PS_CHECK(!model.ambient_pixel_shift);
    PS_CHECK(model.estop_mode == 2);
    PS_CHECK(model.touch_lock_hold_ms == 3000);
    PS_CHECK(model.fault_attention == 3);
    PS_CHECK(model.log_level == 4);
    PS_CHECK(model.language == 2);
    PS_CHECK(!model.auto_reconnect);
    PS_CHECK(model.network_timeout == 12);
    PS_CHECK(model.maint_carbon_h == 11);
    PS_CHECK(model.maint_nozzle_h == 22);
    PS_CHECK(model.maint_lube_h == 33);
    PS_CHECK(model.active_screen == 2);
    PS_CHECK(model.active_sheet == 2);
    PS_CHECK(model.sheet_offsets_milli[0] == -40);
    PS_CHECK(model.sheet_offsets_milli[1] == 5);
    PS_CHECK(model.sheet_offsets_milli[2] == -20);
    PS_CHECK(model.sheet_offsets_milli[3] == 25);
    PS_CHECK(model.mpc_fan_breakpoints == 5);
    PS_CHECK(model.mpc_ambient_sensor);
    PS_CHECK(model.usb_present);
    PS_CHECK(strcmp(model.usb_mount, "/media/usb") == 0);
    PS_CHECK(model.usb_file_count == 1);
    PS_CHECK(strcmp(model.usb_files[0].name, "usb.gcode") == 0);
    PS_CHECK(model.generation == 9);
    PS_CHECK(model.object_count == 1);
    PS_CHECK(strcmp(model.objects[0], "Benchy") == 0);
    model.update_pending = 2;
    model.host_pressure = 13;
    model.pid_target = 200;
    session.snapshot.sequence++;
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(model.update_pending == 2);
    PS_CHECK(model.host_pressure == 13);
    PS_CHECK(model.pid_target == 200);
    PS_CHECK(model.object_count == 1);
    PS_CHECK(strcmp(model.objects[0], "Benchy") == 0);
    PS_CHECK(model.usb_present);
    PS_CHECK(strcmp(model.usb_mount, "/media/usb") == 0);
    PS_CHECK(model.usb_file_count == 1);
    PS_CHECK(strcmp(model.usb_files[0].name, "usb.gcode") == 0);
}

void test_model_sync_klippy_state(void) {
    ps_ui_model model;
    ps_session session;
    uint64_t sequence = 0;
    int32_t link_seen = -1;
    bool stale_seen = false;
    int64_t now = ps_now_ms();
    memset(&model, 0, sizeof(model));
    ps_session_init(&session);
    session.state = PS_SESSION_LIVE;
    session.status.state = PS_SESSION_LIVE;
    session.status.connected = true;
    session.status.klippy_ready = true;
    session.status.last_message_monotonic_ms = now;
    session.status.last_status_monotonic_ms = now;
    session.snapshot.sequence = 12;
    session.snapshot.updated_monotonic_ms = now;
    snprintf(session.server.klippy_state, sizeof(session.server.klippy_state), "shutdown");
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(strcmp(model.klippy_state, "shutdown") == 0);
    PS_CHECK(model.klippy_shutdown);

    /* Klippy state changes must reach the UI without a new snapshot sequence. */
    snprintf(session.server.klippy_state, sizeof(session.server.klippy_state), "Ready");
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(strcmp(model.klippy_state, "Ready") == 0);
    PS_CHECK(!model.klippy_shutdown);

    /* Snapshot rebuilds preserve the klippy fields and case-insensitive match. */
    snprintf(session.server.klippy_state, sizeof(session.server.klippy_state),
             "Printer is in SHUTDOWN");
    session.snapshot.sequence++;
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(strcmp(model.klippy_state, "Printer is in SHUTDOWN") == 0);
    PS_CHECK(model.klippy_shutdown);

    /* An empty server field must not wipe the retained klippy state on rebuild. */
    session.server.klippy_state[0] = '\0';
    session.snapshot.sequence++;
    PS_CHECK(ps_app_model_sync(&model, &session, now, &sequence, &link_seen, &stale_seen));
    PS_CHECK(strcmp(model.klippy_state, "Printer is in SHUTDOWN") == 0);
    PS_CHECK(model.klippy_shutdown);
}

void test_usb_mount_parse(void) {
    static const char *PROC = "rootfs / rootfs rw 0 0\n"
                              "overlay / overlay rw 0 0\n"
                              "/dev/mmcblk0p1 /boot vfat rw 0 0\n"
                              "/dev/sda1 /media/usb vfat rw,nosuid 0 0\n"
                              "/dev/sdb1 /run/media/user/USB exfat rw 0 0\n"
                              "/dev/sdc1 /mnt/usb ntfs3 rw 0 0\n"
                              "/dev/sdd1 /mnt/usb ext4 rw 0 0\n"
                              "/dev/sde1 /media ntfs rw 0 0\n";
    static const char *ONLY_EXT4 = "/dev/sda1 /media/usb ext4 rw 0 0\n";
    static const char *PARENT_PATH = "/dev/sda1 /media/usb/../other vfat rw 0 0\n";
    static const char *ESCAPED = "/dev/sda1 /media/My\\040USB vfat rw 0 0\n";
    char mount[PS_USB_MOUNT_PATH_MAX];
    PS_CHECK(ps_usb_mount_parse(PROC, strlen(PROC), mount, sizeof(mount)));
    PS_CHECK(strcmp(mount, "/media/usb") == 0);
    PS_CHECK(!ps_usb_mount_parse(ONLY_EXT4, strlen(ONLY_EXT4), mount, sizeof(mount)));
    PS_CHECK(!ps_usb_mount_parse(PARENT_PATH, strlen(PARENT_PATH), mount, sizeof(mount)));
    static const char DOTTED[] = "/dev/sda1 /media/foo..bar vfat rw 0 0\n";
    PS_CHECK(ps_usb_mount_parse(DOTTED, sizeof(DOTTED) - 1, mount, sizeof(mount)));
    PS_CHECK(strcmp(mount, "/media/foo..bar") == 0);
    PS_CHECK(ps_usb_mount_parse(ESCAPED, strlen(ESCAPED), mount, sizeof(mount)));
    PS_CHECK(strcmp(mount, "/media/My USB") == 0);
    {
        const char *line = "/dev/sdb1 /run/media/user/USB exfat rw 0 0\n";
        const char *small = "/dev/sda1 /media/usb vfat rw 0 0\n";
        PS_CHECK(ps_usb_mount_parse(line, strlen(line), mount, sizeof(mount)));
        PS_CHECK(strcmp(mount, "/run/media/user/USB") == 0);
        PS_CHECK(!ps_usb_mount_parse(small, strlen(small), mount, 8));
    }
}

void test_usb_unmount_rejects(void) {
    char long_path[PS_USB_MOUNT_PATH_MAX + 8];
    PS_CHECK(ps_usb_unmount(NULL) == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("mnt/usb") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/mnt/") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/media") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/tmp/usb") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/mnt/../etc") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/media/usb/../x") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/media/usb/sub/..") == PS_ERR_INVALID);
    PS_CHECK(ps_usb_unmount("/run/media/a\nb") == PS_ERR_INVALID);
    memset(long_path, 'a', sizeof(long_path));
    memcpy(long_path, "/media/", 7);
    long_path[sizeof(long_path) - 1] = '\0';
    PS_CHECK(ps_usb_unmount(long_path) == PS_ERR_INVALID);
}
