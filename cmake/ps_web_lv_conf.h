/*
 * Purpose: Uses the PicoScreen LVGL config without Linux display/input drivers.
 * Ownership: Emscripten builds only.
 * Threading: Compile-time configuration.
 * Lifetime: No runtime state.
 * Related: cmake/ps_lv_conf.h, third_party/lvgl/lv_conf.h, sim/ps_web.c
 */
#ifndef PS_WEB_LV_CONF_H
#define PS_WEB_LV_CONF_H

#include "ps_lv_conf.h"

#undef LV_USE_LINUX_FBDEV
#define LV_USE_LINUX_FBDEV 0
#undef LV_USE_EVDEV
#define LV_USE_EVDEV 0

#endif
