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

int ps_sim_view_index(const char *view, bool *printing, bool *temp_modal) {
    *printing = false;
    *temp_modal = false;
    if (!view || strcmp(view, "home") == 0)
        return 0;
    if (strcmp(view, "temp-modal") == 0) {
        *temp_modal = true;
        return 0;
    }
    if (strcmp(view, "print-files") == 0)
        return 1;
    if (strcmp(view, "print-active") == 0) {
        *printing = true;
        return 1;
    }
    if (strcmp(view, "console") == 0)
        return 2;
    if (strcmp(view, "system") == 0)
        return 3;
    return -1;
}
