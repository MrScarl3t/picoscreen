/*
 * Purpose: Serialises the layout model and replaces config/layout.toml atomically.
 * Ownership: Writes only the caller's path; never retains file handles.
 * Threading: Caller serialises writes; uses a tmp file plus rename.
 * Lifetime: Streams layout text to a temporary file.
 * Related: layout/ps_layout.c, config/layout.toml
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "layout/ps_layout.h"

#include "core/ps_file_atomic.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static void write_escaped(FILE *f, const char *value) {
    for (; *value != '\0'; value++) {
        if (*value == '"' || *value == '\\')
            fputc('\\', f);
        fputc(*value, f);
    }
}

static bool emit_layout(FILE *f, void *context) {
    const ps_layout *layout = context;
    fprintf(f, "# PicoScreen layout (generated; safe to edit while stopped)\n");
    fprintf(f, "version = 1\n");
    fprintf(f, "rotation = %d\n", (int)layout->rotation);
    for (uint8_t i = 0; i < layout->count; i++) {
        const ps_layout_tile *tile = &layout->tiles[i];
        fprintf(f, "\n[[tile]]\n");
        fprintf(f, "id = \"");
        write_escaped(f, tile->id);
        fprintf(f, "\"\n");
        fprintf(f, "visible = %s\n", tile->visible ? "true" : "false");
        fprintf(f, "guard = \"");
        write_escaped(f, tile->guard_text);
        fprintf(f, "\"\n");
    }

    return ferror(f) == 0;
}

bool ps_layout_write_atomic(const ps_layout *layout, const char *path) {
    if (!layout || !path)
        return false;
    return ps_file_atomic_stream(path, emit_layout, (void *)layout) == PS_OK;
}
