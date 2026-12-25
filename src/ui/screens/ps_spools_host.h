/*
 * Purpose: Bounded host-local Spools slots with inventory sorting and Spoolman online status.
 * Ownership: Module owns one static fixed-size slot array; callers receive borrowed pointers.
 * Thread/reentrancy: Single UI thread only; no heap allocation and no backend calls.
 * Allocation/lifetime: Static storage up to 16 slots; reset or resync replaces contents.
 * Related: ui/screens/ps_spools.c, ps_spools_editor.c, ps_spools_item.c, core/ps_spools.h
 */
#ifndef PS_SPOOLS_HOST_H
#define PS_SPOOLS_HOST_H

#include <stdbool.h>
#include <stdint.h>

#include "core/ps_spools.h"

#define PS_SPOOLS_HOST_MAX 16

typedef enum ps_spool_group {
    PS_SPOOL_GROUP_OFF = 0,
    PS_SPOOL_GROUP_A,
    PS_SPOOL_GROUP_B,
    PS_SPOOL_GROUP_C,
    PS_SPOOL_GROUP_COUNT
} ps_spool_group;

typedef enum ps_spools_sort_mode {
    PS_SPOOLS_SORT_ID = 0,
    PS_SPOOLS_SORT_REMAINING,
    PS_SPOOLS_SORT_MATERIAL,
    PS_SPOOLS_SORT_COLOR,
    PS_SPOOLS_SORT_COUNT
} ps_spools_sort_mode;

typedef struct ps_spool_host_slot {
    uint8_t index;
    uint8_t tool;
    uint8_t group;
    bool present;
    bool active; /* Activity in the current view. */
    bool has_pct;
    uint8_t pct;
    uint32_t rgb;
    uint32_t source_spool_id;
    float grams;
    float total_g;
    char label[16];
    char material[PS_SPOOL_MATERIAL_MAX];
} ps_spool_host_slot;

void ps_spools_host_reset(void);
/* Selects the inventory (Spoolman tab) ordering; lane order is never sorted. */
void ps_spools_host_set_sort(ps_spools_sort_mode mode);
ps_spools_sort_mode ps_spools_host_sort(void);
/* True when Spoolman is enabled/available. */
bool ps_spools_host_connected(const ps_spools *spools);
/* True when Spoolman is connected and has at least one spool. */
bool ps_spools_host_online(const ps_spools *spools);
void ps_spools_host_sync(const ps_spools *spools, uint8_t toolheads, bool inventory);
uint8_t ps_spools_host_count(void);
const ps_spool_host_slot *ps_spools_host_at(uint8_t index);
/* Saves slot draft; remaining_g < 0 keeps the existing host-local amount/pct.
 * Keeps the slot's current Spoolman linkage. */
bool ps_spools_host_save(uint8_t index, const char *material, uint32_t rgb, uint8_t group,
                         float remaining_g);
/* Saves slot draft and updates source_spool_id when non-zero (quick-pick linkage). */
bool ps_spools_host_save_with_source(uint8_t index, const char *material, uint32_t rgb,
                                     uint8_t group, float remaining_g, uint32_t source_spool_id);
const char *ps_spools_host_group_label(uint8_t group);

#endif /* PS_SPOOLS_HOST_H */
