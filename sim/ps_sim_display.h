/* Purpose: Shared simulator display and headless snapshot entry point. */
/* Ownership: Simulator owns the framebuffer and display. */
/* Threading: Single simulator thread. */
/* Lifetime: Framebuffer replaced on resize, freed on exit. */
/* Related: picoscreen_sim.c, ps_sim_display.c. */
#ifndef PS_SIM_DISPLAY_H
#define PS_SIM_DISPLAY_H
#include "lvgl.h"
#include "ui/ps_ui.h"
extern bool ps_sim_dirty;
extern uint16_t *ps_sim_fb;
extern int32_t ps_sim_width;
extern int32_t ps_sim_height;
extern ps_ui_model ps_sim_model;
bool ps_sim_display_create(int32_t w, int32_t h);
int ps_sim_run_snapshot(int argc, char **argv);
#endif
