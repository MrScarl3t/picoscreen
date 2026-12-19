/* Internal entry points shared by platform test modules. */
#ifndef TEST_PLATFORM_INTERNAL_H
#define TEST_PLATFORM_INTERNAL_H
#include "app/ps_app_internal.h"
#include <linux/input.h>
void init_test_app(ps_app *app);
void set_input_event(struct input_event *, uint16_t, uint16_t, int32_t);
void test_touch_rotations(void);
void test_fbdev_rgb565(void);
void test_fbdev_argb32(void);
void test_fbdev_argb32_alpha(void);
void test_fbdev_memory_overflow(void);
void test_fbdev_set_rotation_live(void);
void test_evdev_set_rotation_live(void);
void test_evdev_calibration_bounds(void);
void test_evdev_calibration_sample(void);
void test_evdev_mt_positions_preferred(void);
void test_evdev_btn_touch_release_clears_slots(void);
void test_evdev_syn_dropped(void);
void test_evdev_eof_and_open_failure(void);
void test_app_touch_calibration_apply(void);
void test_fbdev_rotation(void);
void test_power_set_auto_sleep(void);
void test_backlight_and_power(void);
void test_http_async(void);
void test_adaptive_tick_and_dark(void);
void test_display_ambient_modes(void);
void test_evdev_multi_sample(void);
void test_evdev_fast_tap_fifo(void);
void test_evdev_press_move_release_deadzone(void);
void test_evdev_queue_overflow_preserves_release(void);
void test_indev_continue_reading(void);
void test_touch_poll_drains_all(void);
void test_console_seed_async(void);
void test_config_seed_shared(void);
void test_kinematics_seed_fallback(void);
void test_kinematics_seed_retry(void);
void test_model_sync_preserves_settings(void);
void test_model_sync_klippy_state(void);
void test_usb_mount_parse(void);
void test_usb_unmount_rejects(void);
void test_usb_mount_poll(void);
void test_usb_list_async(void);
void test_files_history_async(void);
void test_file_retry_and_versions(void);
void test_current_file_and_thumbnail_setting(void);
void test_headless_bench(void);
#endif
