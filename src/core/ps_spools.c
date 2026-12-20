/*
 * Purpose: Implements bounded spool lookup, active selection, and color parsing.
 * Ownership: Mutates only caller-provided ps_spools values.
 * Threading: Pure single-call helpers; no shared state.
 * Lifetime: No allocation; all data stays inside the caller's struct.
 * Related: core/ps_spools.h, net/ps_spools_net.c, ui/screens/ps_spools.c.
 */
#include "core/ps_spools.h"

#include <string.h>

void ps_spools_init(ps_spools *spools) {
    if (spools == NULL) {
        return;
    }
    memset(spools->spools, 0, sizeof(spools->spools));
    spools->enabled = false;
    spools->available = false;
    spools->truncated = false;
    spools->active_id = 0;
    spools->spool_count = 0;
    spools->lane_count = 0;
}

const ps_spool *ps_spools_at(const ps_spools *spools, uint8_t index) {
    if (spools == NULL || index >= spools->spool_count || index >= PS_SPOOL_MAX) {
        return NULL;
    }
    return &spools->spools[index];
}

const ps_spool *ps_spools_find(const ps_spools *spools, uint32_t id) {
    uint8_t index;
    if (spools == NULL || id == 0) {
        return NULL;
    }
    for (index = 0; index < spools->spool_count && index < PS_SPOOL_MAX; index++) {
        if (spools->spools[index].id == id) {
            return &spools->spools[index];
        }
    }
    return NULL;
}

bool ps_spools_set_active(ps_spools *spools, uint32_t id) {
    uint8_t index;
    bool found = false;
    if (spools == NULL || id == 0) {
        return false;
    }
    for (index = 0; index < spools->spool_count && index < PS_SPOOL_MAX; index++) {
        if (spools->spools[index].id == id) {
            found = true;
            break;
        }
    }
    if (!found) {
        return false;
    }
    for (index = 0; index < spools->spool_count && index < PS_SPOOL_MAX; index++) {
        spools->spools[index].active = spools->spools[index].id == id;
    }
    spools->active_id = id;
    return true;
}

static int hex_digit(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }
    if (character >= 'a' && character <= 'f') {
        return character - 'a' + 10;
    }
    if (character >= 'A' && character <= 'F') {
        return character - 'A' + 10;
    }
    return -1;
}

uint32_t ps_spool_color_parse(const char *text) {
    uint32_t value = 0;
    int digit;
    uint8_t used = 0;
    if (text == NULL) {
        return 0;
    }
    if (text[0] == '#') {
        text++;
    } else if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        text += 2;
    }
    while (text[0] != '\0' && used < 6) {
        digit = hex_digit(text[0]);
        if (digit < 0) {
            return 0;
        }
        value = (value << 4) | (uint32_t)digit;
        used++;
        text++;
    }
    return used == 6 && text[0] == '\0' ? value : 0;
}
