/*
 * Purpose: Implements bounded spool slots initialized from lanes/spools with sort and online.
 * Ownership: Module owns static slot storage; callers borrow read-only pointers.
 * Thread/reentrancy: Single UI thread only; pure local mutation, no I/O or heap.
 * Allocation/lifetime: Static fixed array; resync/reinit replaces values deterministically.
 * Related: ps_spools_host.h, ui/screens/ps_spools.c, ui/screens/ps_spools_editor.c
 */
#include "ui/screens/ps_spools_host.h"
#include <stdio.h>
#include <string.h>
static ps_spool_host_slot s_slots[PS_SPOOLS_HOST_MAX];
static uint8_t s_count;
static uint32_t s_signature;
static bool s_initialized;
static ps_spools_sort_mode s_sort_mode = PS_SPOOLS_SORT_ID;
static uint32_t hash_u32(uint32_t hash, uint32_t value) {
    for (uint8_t i = 0; i < 4; i++) {
        hash ^= (value >> (i * 8)) & 255u;
        hash *= 16777619u;
    }
    return hash;
}
static uint32_t hash_str(uint32_t hash, const char *text) {
    if (!text)
        return hash_u32(hash, 0);
    while (*text) {
        hash ^= (uint8_t)*text++;
        hash *= 16777619u;
    }
    return hash_u32(hash, 0);
}
static uint32_t hash_float(uint32_t hash, float value) {
    uint32_t bits = 0;
    memcpy(&bits, &value, sizeof(bits));
    return hash_u32(hash, bits);
}
static uint32_t source_signature(const ps_spools *spools, uint8_t toolheads, bool inventory) {
    uint32_t hash = 2166136261u;
    hash = hash_u32(hash, toolheads);
    hash = hash_u32(hash, inventory ? 1u : 0u);
    hash = hash_u32(hash, inventory ? (uint32_t)s_sort_mode : 0u);
    if (!spools)
        return hash_u32(hash, 0);
    bool use_spools = spools->spool_count > 0 && (inventory || spools->lane_count == 0);
    bool use_lanes = spools->lane_count > 0 && !use_spools;
    uint32_t mode = use_spools ? 1u : (use_lanes ? 2u : 0u);
    hash = hash_u32(hash, mode);
    hash = hash_u32(hash, spools->active_id);
    hash = hash_u32(hash, spools->spool_count);
    hash = hash_u32(hash, spools->lane_count);
    for (uint8_t i = 0; i < spools->spool_count; i++) {
        const ps_spool *s = &spools->spools[i];
        hash = hash_u32(hash, s->id);
        hash = hash_u32(hash, s->color_rgb);
        hash = hash_u32(hash, s->active ? 1u : 0u);
        hash = hash_float(hash, s->remaining_g);
        hash = hash_float(hash, s->remaining_pct);
        hash = hash_str(hash, s->material);
        hash = hash_str(hash, s->name);
    }
    for (uint8_t i = 0; i < spools->lane_count; i++) {
        const ps_tool_lane *lane = &spools->lanes[i];
        hash = hash_u32(hash, lane->index);
        hash = hash_u32(hash, (uint32_t)lane->spool_id);
        hash = hash_u32(hash, lane->color_rgb);
        hash = hash_u32(hash, lane->present ? 1u : 0u);
        hash = hash_float(hash, lane->remaining_pct);
        hash = hash_str(hash, lane->material);
    }
    return hash;
}
static bool pct_of(float value, uint8_t *out) {
    if (value < 0.0f || value > 100.0f)
        return false;
    float rounded = value + 0.5f;
    if (rounded < 0.0f)
        rounded = 0.0f;
    if (rounded > 100.0f)
        rounded = 100.0f;
    *out = (uint8_t)rounded;
    return true;
}
static void copy_text(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0)
        return;
    if (!src)
        src = "";
    size_t n = strlen(src);
    if (n >= cap)
        n = cap - 1;
    memcpy(dst, src, n);
    dst[n] = '\0';
}
static ps_spool_host_slot *new_slot(const char *label, uint8_t tool) {
    if (s_count >= PS_SPOOLS_HOST_MAX)
        return NULL;
    ps_spool_host_slot *slot = &s_slots[s_count];
    memset(slot, 0, sizeof(*slot));
    slot->index = s_count;
    slot->tool = tool;
    slot->group = PS_SPOOL_GROUP_OFF;
    copy_text(slot->label, sizeof(slot->label), label);
    s_count++;
    return slot;
}
static void label_for(char *buf, size_t cap, uint32_t slot_no, uint8_t tool) {
    snprintf(buf, cap, "S%u (T%u)", (unsigned)slot_no, (unsigned)tool);
}
static void init_from_lanes(const ps_spools *spools) {
    for (uint8_t i = 0; i < spools->lane_count && s_count < PS_SPOOLS_HOST_MAX; i++) {
        const ps_tool_lane *lane = &spools->lanes[i];
        uint32_t slot_no =
            lane->spool_id > 0 ? (uint32_t)lane->spool_id : (uint32_t)(lane->index + 1);
        char label[16];
        label_for(label, sizeof(label), slot_no, lane->index);
        ps_spool_host_slot *slot = new_slot(label, lane->index);
        if (!slot)
            return;
        slot->present = lane->present || lane->material[0] != '\0';
        slot->active = lane->spool_id > 0 && (uint32_t)lane->spool_id == spools->active_id;
        slot->rgb = lane->color_rgb;
        slot->source_spool_id = lane->spool_id > 0 ? (uint32_t)lane->spool_id : 0;
        slot->has_pct = slot->present && pct_of(lane->remaining_pct, &slot->pct);
        copy_text(slot->material, sizeof(slot->material),
                  lane->material[0] ? lane->material : (slot->present ? "Loaded" : ""));
    }
}
static float remaining_score(const ps_spool *s) {
    return s->remaining_pct >= 0.0f ? s->remaining_pct : s->remaining_g;
}
static bool spool_less(const ps_spool *a, const ps_spool *b) {
    switch (s_sort_mode) {
    case PS_SPOOLS_SORT_REMAINING:
        if (remaining_score(a) != remaining_score(b))
            return remaining_score(a) > remaining_score(b);
        return a->id < b->id;
    case PS_SPOOLS_SORT_MATERIAL: {
        int cmp = strcmp(a->material, b->material);
        return cmp != 0 ? cmp < 0 : a->id < b->id;
    }
    case PS_SPOOLS_SORT_COLOR:
        if (a->color_rgb != b->color_rgb)
            return a->color_rgb < b->color_rgb;
        return a->id < b->id;
    case PS_SPOOLS_SORT_ID:
    default:
        return a->id < b->id;
    }
}
static uint8_t spool_order(const ps_spools *spools, const ps_spool *out[PS_SPOOL_MAX]) {
    uint8_t count = spools->spool_count;
    if (count > PS_SPOOL_MAX)
        count = PS_SPOOL_MAX;
    for (uint8_t i = 0; i < count; i++) {
        const ps_spool *item = &spools->spools[i];
        uint8_t j = i;
        while (j > 0 && spool_less(item, out[j - 1])) {
            out[j] = out[j - 1];
            j--;
        }
        out[j] = item;
    }
    return count;
}
static void init_from_spools(const ps_spools *spools, uint8_t toolheads, bool inventory) {
    const ps_spool *ordered[PS_SPOOL_MAX];
    uint8_t count = spool_order(spools, ordered);
    /* A direct printer exposes one tool slot and keeps inventory complete. */
    bool direct = !inventory && toolheads <= 1 && spools->lane_count == 0;
    uint8_t visible = direct ? 1 : count;
    if (direct) {
        uint8_t i = 0;
        while (i < count && !ordered[i]->active &&
               (!spools->active_id || ordered[i]->id != spools->active_id))
            i++;
        if (i == count) {
            (void)new_slot("T0", 0);
            return;
        }
        ordered[0] = ordered[i];
    }
    for (uint8_t i = 0; i < visible && s_count < PS_SPOOLS_HOST_MAX; i++) {
        const ps_spool *s = ordered[i];
        uint8_t tool = toolheads ? (uint8_t)(i % toolheads) : 0;
        char label[16];
        label_for(label, sizeof(label), (uint32_t)i + 1u, tool);
        ps_spool_host_slot *slot = new_slot(direct ? "T0" : label, tool);
        if (!slot)
            return;
        slot->present = true;
        slot->active = s->active || (spools->active_id != 0 && s->id == spools->active_id);
        slot->rgb = s->color_rgb;
        slot->source_spool_id = s->id;
        slot->grams = s->remaining_g;
        if (s->remaining_g > 0.0f && s->remaining_pct > 0.0f)
            slot->total_g = s->remaining_g * 100.0f / s->remaining_pct;
        else if (s->remaining_g > 0.0f)
            slot->total_g = s->remaining_g;
        slot->has_pct = pct_of(s->remaining_pct, &slot->pct);
        copy_text(slot->material, sizeof(slot->material), s->material[0] ? s->material : "Loaded");
    }
}
static void init_empty(uint8_t toolheads) {
    uint8_t tools = toolheads ? toolheads : 1;
    for (uint8_t i = 0; i < tools && s_count < PS_SPOOLS_HOST_MAX; i++) {
        char label[16];
        label_for(label, sizeof(label), (uint32_t)i + 1u, i);
        (void)new_slot(tools == 1 ? "T0" : label, i);
    }
}
void ps_spools_host_reset(void) {
    memset(s_slots, 0, sizeof(s_slots));
    s_count = 0;
    s_signature = 0;
    s_initialized = false;
    s_sort_mode = PS_SPOOLS_SORT_ID;
}
void ps_spools_host_set_sort(ps_spools_sort_mode mode) {
    if ((uint32_t)mode < (uint32_t)PS_SPOOLS_SORT_COUNT)
        s_sort_mode = mode;
}
ps_spools_sort_mode ps_spools_host_sort(void) {
    return s_sort_mode;
}
bool ps_spools_host_connected(const ps_spools *spools) {
    return spools && spools->enabled && spools->available;
}
bool ps_spools_host_online(const ps_spools *spools) {
    return ps_spools_host_connected(spools) && spools->spool_count > 0;
}
void ps_spools_host_sync(const ps_spools *spools, uint8_t toolheads, bool inventory) {
    uint32_t signature = source_signature(spools, toolheads, inventory);
    if (s_initialized && signature == s_signature && s_count > 0)
        return;
    memset(s_slots, 0, sizeof(s_slots));
    s_count = 0;
    s_signature = signature;
    s_initialized = true;
    if (!spools) {
        init_empty(toolheads);
        return;
    }
    if (inventory && spools->spool_count == 0)
        return;
    bool use_spools = spools->spool_count > 0 && (inventory || spools->lane_count == 0);
    if (use_spools)
        init_from_spools(spools, toolheads, inventory);
    else if (spools->lane_count > 0)
        init_from_lanes(spools);
    else
        init_empty(toolheads);
}
uint8_t ps_spools_host_count(void) {
    return s_count;
}
const ps_spool_host_slot *ps_spools_host_at(uint8_t index) {
    return index < s_count ? &s_slots[index] : NULL;
}
bool ps_spools_host_save(uint8_t index, const char *material, uint32_t rgb, uint8_t group,
                         float remaining_g) {
    if (index >= s_count)
        return false;
    ps_spool_host_slot *slot = &s_slots[index];
    slot->present = true;
    slot->rgb = rgb;
    slot->group = group < PS_SPOOL_GROUP_COUNT ? group : PS_SPOOL_GROUP_OFF;
    if (material && material[0])
        copy_text(slot->material, sizeof(slot->material), material);
    else if (!slot->material[0])
        copy_text(slot->material, sizeof(slot->material), "PLA");
    if (remaining_g >= 0.0f) {
        if (slot->total_g <= 0.0f && slot->grams > 0.0f && slot->has_pct && slot->pct > 0)
            slot->total_g = slot->grams * 100.0f / (float)slot->pct;
        if (slot->total_g <= 0.0f)
            slot->total_g = 1000.0f;
        slot->grams = remaining_g;
        float pct = slot->total_g > 0.0f ? remaining_g * 100.0f / slot->total_g : 0.0f;
        slot->pct = (uint8_t)(pct >= 100.0f ? 100.0f : (pct <= 0.0f ? 0.0f : pct + 0.5f));
        slot->has_pct = true;
    }
    if (!slot->has_pct) {
        slot->pct = 100;
        slot->has_pct = true;
    }
    return true;
}
const char *ps_spools_host_group_label(uint8_t group) {
    switch (group) {
    case PS_SPOOL_GROUP_A:
        return "Group A";
    case PS_SPOOL_GROUP_B:
        return "Group B";
    case PS_SPOOL_GROUP_C:
        return "Group C";
    case PS_SPOOL_GROUP_OFF:
    default:
        return "Off";
    }
}
