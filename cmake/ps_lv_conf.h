/*
 * Purpose: Uses the PicoScreen LVGL config with a non-Montserrat default font.
 * Ownership: Shared build-time LVGL configuration for native and cross builds.
 * Threading: Compile-time configuration.
 * Lifetime: No runtime state.
 * Related: third_party/lvgl/lv_conf.h, cmake/ps_web_lv_conf.h
 */
#ifndef PS_LV_CONF_H
#define PS_LV_CONF_H

#include "../third_party/lvgl/lv_conf.h"

#undef LV_FONT_DEFAULT
#define LV_FONT_DEFAULT LV_FONT_DEFAULT_UNSCII_16

/* Migrated M3 template controls use more objects and timers per screen than 224 KiB allows. */
#undef LV_MEM_SIZE
#define LV_MEM_SIZE (320 * 1024)

#endif
