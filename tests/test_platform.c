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

int main(void) {
    test_touch_rotations();
    test_fbdev_rgb565();
    test_fbdev_argb32();
    test_fbdev_argb32_alpha();
    test_fbdev_memory_overflow();
    test_fbdev_set_rotation_live();
    test_evdev_set_rotation_live();
    test_evdev_calibration_bounds();
    test_evdev_calibration_sample();
    test_evdev_mt_positions_preferred();
    test_evdev_btn_touch_release_clears_slots();
    test_evdev_multi_sample();
    test_evdev_syn_dropped();
    test_evdev_eof_and_open_failure();
    test_app_touch_calibration_apply();
    test_evdev_fast_tap_fifo();
    test_evdev_press_move_release_deadzone();
    test_evdev_queue_overflow_preserves_release();
    test_touch_poll_drains_all();
    test_fbdev_rotation();
    test_power_set_auto_sleep();
    test_backlight_and_power();
    test_http_async();
    test_adaptive_tick_and_dark();
    test_poll_wakeups();
    test_display_ambient_modes();
    test_platform_followups();
    test_console_seed_async();
    test_console_direction_restart();
    test_config_seed_shared();
    test_config_seed_fallback();
    test_config_seed_single_shot();
    test_model_sync_preserves_settings();
    test_model_sync_klippy_state();
    test_usb_mount_parse();
    test_usb_unmount_rejects();
    test_usb_mount_poll();
    test_usb_list_async();
    test_files_history_async();
    test_file_retry_and_versions();
    test_file_poll_gating();
    test_current_file_and_thumbnail_setting();
    test_indev_continue_reading();
    test_headless_bench();
    return ps_test_report("platform");
}
