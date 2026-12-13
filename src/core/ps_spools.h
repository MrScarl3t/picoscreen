/*
 * Purpose: Defines bounded Spoolman spool and MMU lane snapshots for Tier 3+.
 * Ownership: Caller owns every value; parsers copy strings, no pointers retained.
 * Threading: Pure value operations; one owner thread at a time.
 * Lifetime: Fixed arrays only; no heap and no retained JSON.
 * Related: core/ps_spools.c, net/ps_spools_net.c, ui/ps_ui_types.h.
 */
#ifndef PS_SPOOLS_H
#define PS_SPOOLS_H

#include <stdbool.h>
#include <stdint.h>

#define PS_SPOOL_MAX 16
#define PS_SPOOL_NAME_MAX 48
#define PS_SPOOL_MATERIAL_MAX 24
#define PS_TOOL_LANE_MAX 8

typedef struct ps_spool {
    uint32_t id;
    char name[PS_SPOOL_NAME_MAX];
    char material[PS_SPOOL_MATERIAL_MAX];
    uint32_t color_rgb;
    float remaining_g;
    float remaining_pct;
    bool active;
} ps_spool;

typedef struct ps_tool_lane {
    uint8_t index;
    int32_t spool_id;
    char material[PS_SPOOL_MATERIAL_MAX];
    uint32_t color_rgb;
    float remaining_pct;
    bool present;
} ps_tool_lane;

typedef struct ps_spools {
    bool enabled;
    bool available;
    bool truncated;
    uint32_t active_id;
    uint8_t spool_count;
    ps_spool spools[PS_SPOOL_MAX];
    uint8_t lane_count;
    ps_tool_lane lanes[PS_TOOL_LANE_MAX];
} ps_spools;

void ps_spools_init(ps_spools *spools);
const ps_spool *ps_spools_at(const ps_spools *spools, uint8_t index);
const ps_spool *ps_spools_find(const ps_spools *spools, uint32_t id);
bool ps_spools_set_active(ps_spools *spools, uint32_t id);
/* Parses "RRGGBB", "#RRGGBB" or "0xRRGGBB"; returns 0xRRGGBB or 0. */
uint32_t ps_spool_color_parse(const char *text);

#endif /* PS_SPOOLS_H */
