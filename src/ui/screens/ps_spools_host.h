/*
 * Purpose: Bounded host-local slot drafts for Spools when Spoolman reports no spools.
 * Ownership: Module owns one static fixed-size slot array; callers receive borrowed pointers.
 * Thread/reentrancy: Single UI thread only; no heap allocation and no backend calls.
 * Allocation/lifetime: Static storage up to 16 slots; reset or resync replaces contents.
 * Related: ui/screens/ps_spools.c, ui/screens/ps_spools_editor.c, core/ps_spools.h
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

typedef struct ps_spool_host_slot {
    uint8_t index;
    uint8_t tool;
    uint8_t group;
    bool present;
    bool active;
    bool has_pct;
    uint8_t pct;
    uint32_t rgb;
    uint32_t source_spool_id;
    float grams;
    char label[16];
    char material[PS_SPOOL_MATERIAL_MAX];
} ps_spool_host_slot;

void ps_spools_host_reset(void);
void ps_spools_host_sync(const ps_spools *spools, uint8_t toolheads, bool inventory);
uint8_t ps_spools_host_count(void);
const ps_spool_host_slot *ps_spools_host_at(uint8_t index);
bool ps_spools_host_save(uint8_t index, const char *material, uint32_t rgb, uint8_t group);
const char *ps_spools_host_group_label(uint8_t group);

#endif /* PS_SPOOLS_HOST_H */
