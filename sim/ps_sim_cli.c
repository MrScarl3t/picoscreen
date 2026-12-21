/*
 * Purpose: Parses simulator snapshot CLI size and view arguments.
 * Ownership: Pure helpers; write only caller-provided outputs.
 * Threading: Reentrant; no global state.
 * Lifetime: No allocation; reads argv strings only.
 * Related: sim/ps_sim_cli.h, sim/picoscreen_sim.c.
 */
#include "ps_sim_cli.h"

#include <stdio.h>
#include <string.h>

#include "ps_build_config.h"
#include "ui/screens_ids.h"

bool ps_sim_parse_size(const char *text, int32_t *w, int32_t *h) {
    int a = 0, b = 0, used = 0;
    if (!text || sscanf(text, "%dx%d%n", &a, &b, &used) != 2 || text[used] != '\0')
        return false;
    if (a < 240 || b < 240 || a > 1280 || b > 1280)
        return false;
    *w = a;
    *h = b;
    return true;
}

int ps_sim_view_index(const char *view, bool *printing, bool *temp_modal, int32_t *tab) {
    *printing = false;
    *temp_modal = false;
    *tab = 0;
    if (!view || strcmp(view, "home") == 0)
        return PS_SCREEN_ID_home;
    if (strcmp(view, "temp-modal") == 0) {
        *temp_modal = true;
        return PS_SCREEN_ID_home;
    }
    if (strcmp(view, "print-files") == 0)
        return PS_SCREEN_ID_print;
    if (strcmp(view, "print-active") == 0) {
        *printing = true;
        return PS_SCREEN_ID_print;
    }
    if (strcmp(view, "console") == 0)
        return PS_SCREEN_ID_console;
    if (strcmp(view, "calibrate") == 0) {
#if PS_TIER_ID >= 3
        *tab = 2;
        return PS_SCREEN_ID_console;
#else
        return -1;
#endif
    }
    if (strcmp(view, "system") == 0 || strcmp(view, "updates") == 0 ||
        strcmp(view, "diagnostics") == 0) {
        if (strcmp(view, "updates") == 0 && PS_TIER_ID < 4)
            return -1;
        if (strcmp(view, "diagnostics") == 0 && PS_TIER_ID < 5)
            return -1;
        return PS_SCREEN_ID_system;
    }
    if (strcmp(view, "spools") == 0) {
#if PS_TIER_ID >= 3
        return PS_SCREEN_ID_spools;
#else
        return -1;
#endif
    }
    return -1;
}
