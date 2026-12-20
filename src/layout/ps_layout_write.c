/*
 * Purpose: Serialises the layout model and replaces config/layout.toml atomically.
 * Ownership: Writes only the caller's path; never retains file handles.
 * Threading: Caller serialises writes; uses a tmp file plus rename.
 * Lifetime: Bounded 4 KiB output buffer, no heap.
 * Related: layout/ps_layout.c, config/layout.toml
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "layout/ps_layout.h"

#include "core/ps_atomic_dir.h"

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

bool ps_layout_write_atomic(const ps_layout *layout, const char *path) {
    if (!layout || !path)
        return false;
    char tmp[512];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp.XXXXXX", path);
    if (n < 0 || (size_t)n >= sizeof(tmp))
        return false;

    int fd = ps_atomic_open_temp(tmp);
    if (fd < 0)
        return false;
    FILE *f = fdopen(fd, "wb");
    if (!f) {
        close(fd);
        unlink(tmp);
        return false;
    }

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

    bool ok = ferror(f) == 0;
    if (fflush(f) != 0)
        ok = false;
    if (ok && !ps_atomic_sync_file(fileno(f), path, 0644))
        ok = false;
    if (fclose(f) != 0)
        ok = false;
    if (!ok) {
        remove(tmp);
        return false;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return false;
    }
    return ps_atomic_sync_parent(path);
}
