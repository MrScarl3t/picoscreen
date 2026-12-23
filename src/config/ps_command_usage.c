#include "config/ps_command_usage.h"

#include <string.h>

static bool digit(char c) {
    return c >= '0' && c <= '9';
}

bool ps_command_name_normalize(char out[PS_COMMAND_NAME_MAX], const char *name) {
    if (!name || !*name)
        return false;
    for (uint8_t i = 0; i < PS_COMMAND_NAME_MAX; i++) {
        char c = name[i];
        if (c == '\0') {
            out[i] = '\0';
            return true;
        }
        if (c >= 'a' && c <= 'z')
            c = (char)(c - 'a' + 'A');
        if (!(c >= 'A' && c <= 'Z') && c != '_' && !(i > 0 && digit(c)))
            return false;
        out[i] = c;
    }
    return false;
}

static uint8_t find(const ps_command_usage *usage, const char *name) {
    uint8_t i = 0;
    while (i < usage->count && strcmp(usage->entries[i].name, name) != 0)
        i++;
    return i;
}

static void insert(ps_command_usage *usage, uint8_t index, ps_command_usage_entry entry) {
    while (index > 0) {
        const ps_command_usage_entry *prev = &usage->entries[index - 1];
        if (prev->count > entry.count ||
            (prev->count == entry.count && strcmp(prev->name, entry.name) < 0))
            break;
        usage->entries[index] = *prev;
        index--;
    }
    usage->entries[index] = entry;
}

bool ps_command_usage_restore(ps_command_usage *usage, const char *name, const char *count) {
    ps_command_usage_entry entry = {0};
    if (!usage || usage->count >= PS_COMMAND_USAGE_MAX || !count ||
        !ps_command_name_normalize(entry.name, name) || find(usage, entry.name) < usage->count)
        return false;
    for (; *count; count++) {
        if (!digit(*count) || entry.count > (UINT32_MAX - (uint32_t)(*count - '0')) / 10u)
            return false;
        entry.count = entry.count * 10u + (uint32_t)(*count - '0');
    }
    if (entry.count == 0)
        return false;
    insert(usage, usage->count, entry);
    usage->count++;
    return true;
}

bool ps_command_usage_record(ps_command_usage *usage, const char *name) {
    ps_command_usage_entry entry = {0};
    if (!usage || !ps_command_name_normalize(entry.name, name))
        return false;
    uint8_t index = find(usage, entry.name);
    if (index < usage->count) {
        entry.count = usage->entries[index].count;
        if (entry.count == UINT32_MAX)
            return false;
    } else if (usage->count < PS_COMMAND_USAGE_MAX) {
        usage->count++;
    } else {
        /* Reserve room for new commands by evicting the lowest-ranked entry. */
        index--;
    }
    entry.count++;
    insert(usage, index, entry);
    return true;
}
