/*
 * Purpose: Parses simulator snapshot CLI size and view arguments.
 * Ownership: Pure helpers; write only caller-provided outputs.
 * Threading: Reentrant; no global state.
 * Lifetime: No allocation; reads argv strings only.
 * Related: sim/picoscreen_sim.c.
 */
#ifndef PS_SIM_CLI_H
#define PS_SIM_CLI_H

#include <stdbool.h>
#include <stdint.h>

bool ps_sim_parse_size(const char *text, int32_t *w, int32_t *h);
int ps_sim_view_index(const char *view, bool *printing, bool *temp_modal, int32_t *tab);

#endif /* PS_SIM_CLI_H */
