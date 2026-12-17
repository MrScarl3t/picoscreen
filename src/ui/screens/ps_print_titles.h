/*
 * Purpose: Pure smart file-title shortening and file-type classification helpers.
 * Ownership: Stateless utilities writing into caller-provided bounded buffers.
 * Thread/reentrancy: Reentrant; no shared mutable state or global buffers.
 * Allocation/lifetime: No heap; outputs are truncated to the caller's capacity.
 * Related: ui/screens/ps_print_files.c, ui/screens/ps_print_badge.c
 */
#ifndef PS_PRINT_TITLES_H
#define PS_PRINT_TITLES_H

#include <stddef.h>

typedef enum ps_print_file_type {
    PS_PRINT_FILE_GCODE = 0,
    PS_PRINT_FILE_3MF,
    PS_PRINT_FILE_TEXT,
    PS_PRINT_FILE_UNKNOWN
} ps_print_file_type;

/* Shortens a filename for tile titles: strips extension, turns '+'/'_' into
 * spaces, collapses whitespace, and drops trailing slicer suffixes already
 * shown as metadata. Falls back to the original filename if nothing remains. */
void ps_print_smart_title(const char *filename, char *out, size_t cap);

/* Classifies by file extension (case-insensitive): GCODE/3MF/text/unknown. */
ps_print_file_type ps_print_file_type_of(const char *filename);

/* Compact badge label: "GCODE", "3MF", "TXT", or "N/A" for unknown/binary. */
const char *ps_print_file_type_label(ps_print_file_type type);

#endif /* PS_PRINT_TITLES_H */
