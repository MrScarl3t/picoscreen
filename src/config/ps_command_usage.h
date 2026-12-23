/*
 * Purpose: Stores bounded, ranked counts for normalized console command names.
 * Ownership: Caller owns the table and all input buffers.
 * Threading: The settings owner serializes all access.
 * Lifetime: Counts and names are inline, with no allocation.
 * Related: config/ps_cfg.h, ui/screens/ps_console_commands.h.
 */
#ifndef PS_COMMAND_USAGE_H
#define PS_COMMAND_USAGE_H

#include <stdbool.h>
#include <stdint.h>

#define PS_COMMAND_NAME_MAX 36
#define PS_COMMAND_USAGE_MAX 64
#define PS_COMMAND_USAGE_KEY_PREFIX "use_"

typedef struct ps_command_usage_entry {
    char name[PS_COMMAND_NAME_MAX];
    uint32_t count;
} ps_command_usage_entry;

typedef struct ps_command_usage {
    /* Descending count, with ties ordered by ascending command name. */
    ps_command_usage_entry entries[PS_COMMAND_USAGE_MAX];
    uint8_t count;
} ps_command_usage;

/* Accepts only an ASCII command identifier and folds it to uppercase. */
bool ps_command_name_normalize(char out[PS_COMMAND_NAME_MAX], const char *name);
bool ps_command_usage_restore(ps_command_usage *usage, const char *name, const char *count);
bool ps_command_usage_record(ps_command_usage *usage, const char *name);

#endif
