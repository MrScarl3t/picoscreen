/*
 * Purpose: Parses the bounded layout.toml subset and mutates tile order/visibility.
 * Ownership: Writes only into the caller's ps_layout.
 * Threading: Not synchronized; one UI/config owner.
 * Lifetime: All strings are copied into fixed buffers.
 * Related: layout/ps_layout.h, ui/widgets.def
 */
#include "layout/ps_layout.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static void copy_str(char *dst, size_t cap, const char *src, size_t len) {
    if (len >= cap)
        len = cap - 1;
    memcpy(dst, src, len);
    dst[len] = '\0';
}

/* Copies a TOML string value, stripping optional quotes and unescaping \" and \\. */
static bool parse_string(const char *value, char *dst, size_t cap) {
    while (*value == ' ' || *value == '\t')
        value++;
    size_t len = strlen(value);
    while (len > 0 && (value[len - 1] == '\r' || value[len - 1] == '\n' || value[len - 1] == ' ' ||
                       value[len - 1] == '\t'))
        len--;
    if (len >= 2 && value[0] == '"' && value[len - 1] == '"') {
        size_t out = 0;
        for (size_t i = 1; i + 1 < len; i++) {
            if (value[i] == '\\' && i + 2 < len && (value[i + 1] == '"' || value[i + 1] == '\\'))
                i++;
            if (out + 1 >= cap)
                return false;
            dst[out++] = value[i];
        }
        dst[out] = '\0';
        return true;
    }
    if (len >= cap)
        return false;
    copy_str(dst, cap, value, len);
    return true;
}

static bool parse_bool(const char *value, bool *out) {
    while (*value == ' ' || *value == '\t')
        value++;
    size_t len = strlen(value);
    while (len > 0 && (value[len - 1] == ' ' || value[len - 1] == '\t'))
        len--;
    if (len == 4 && strncmp(value, "true", 4) == 0) {
        *out = true;
        return true;
    }
    if (len == 5 && strncmp(value, "false", 5) == 0) {
        *out = false;
        return true;
    }
    return false;
}

static bool parse_rotation(const char *value, int32_t *out) {
    char *end = NULL;
    long rotation = strtol(value, &end, 10);
    if (end == value)
        return false;
    while (*end == ' ' || *end == '\t')
        end++;
    if (*end != '\0')
        return false;
    if (rotation != 0 && rotation != 90 && rotation != 180 && rotation != 270)
        return false;
    *out = (int32_t)rotation;
    return true;
}

void ps_layout_default(ps_layout *layout) {
    if (!layout)
        return;
    memset(layout, 0, sizeof(*layout));
    layout->rotation = 0;
    layout->valid = true;
#define X(wid, title, guard_expr, tier)                                                       \
    do {                                                                                      \
        if (layout->count >= PS_LAYOUT_MAX_TILES)                                             \
            return;                                                                           \
        ps_layout_tile *tile = &layout->tiles[layout->count++];                               \
        copy_str(tile->id, sizeof(tile->id), #wid, sizeof(#wid) - 1);                         \
        tile->visible = true;                                                                 \
        tile->known = true;                                                                   \
        copy_str(tile->guard_text, sizeof(tile->guard_text), guard_expr, strlen(guard_expr)); \
        ps_guard_parse(&tile->guard, guard_expr);                                             \
    } while (0);
#include "ui/widgets.def"
#undef X
    (void)0;
}

bool ps_widget_known(const char *id) {
    if (!id)
        return false;
#define X(wid, title, guard_expr, tier) \
    if (strcmp(id, #wid) == 0)          \
        return true;
#include "ui/widgets.def"
#undef X
    return false;
}

static void finish_tile(ps_layout_tile *tile) {
    tile->known = ps_widget_known(tile->id);
    if (tile->guard_text[0] == '\0')
        memcpy(tile->guard_text, "always", sizeof("always"));
    tile->guard.valid = ps_guard_parse(&tile->guard, tile->guard_text);
}

bool ps_layout_parse(ps_layout *layout, const char *text) {
    if (!layout || !text)
        return false;
    memset(layout, 0, sizeof(*layout));
    layout->rotation = 0;
    layout->valid = false;

    ps_layout_tile *current = NULL;
    uint8_t current_seen = 0;
    uint8_t top_seen = 0;
    const char *line = text;
    while (*line) {
        const char *end = strchr(line, '\n');
        size_t len = end ? (size_t)(end - line) : strlen(line);
        char buf[160];
        if (len >= sizeof(buf))
            return false;
        memcpy(buf, line, len);
        buf[len] = '\0';

        bool quoted = false;
        for (char *cursor = buf; *cursor; cursor++) {
            if (quoted && *cursor == '\\' && cursor[1]) {
                cursor++;
            } else if (*cursor == '"') {
                quoted = !quoted;
            } else if (!quoted && *cursor == '#') {
                *cursor = '\0';
                break;
            }
        }
        char *s = buf;
        while (*s == ' ' || *s == '\t')
            s++;
        size_t slen = strlen(s);
        while (slen > 0 && (s[slen - 1] == ' ' || s[slen - 1] == '\t' || s[slen - 1] == '\r'))
            s[--slen] = '\0';

        if (strcmp(s, "[[tile]]") == 0) {
            if (layout->count >= PS_LAYOUT_MAX_TILES)
                return false;
            current = &layout->tiles[layout->count++];
            memset(current, 0, sizeof(*current));
            current->visible = true;
            current_seen = 0;
        } else if (*s) {
            char *eq = strchr(s, '=');
            if (!eq)
                return false;
            *eq = '\0';
            char *key = s;
            char *value = eq + 1;
            size_t klen = strlen(key);
            while (klen > 0 && (key[klen - 1] == ' ' || key[klen - 1] == '\t'))
                key[--klen] = '\0';
            if (klen == 0)
                return false;
            if (strcmp(key, "rotation") == 0) {
                if ((top_seen & 1u) != 0)
                    return false;
                top_seen |= 1u;
                if (!parse_rotation(value, &layout->rotation))
                    return false;
            } else if (strcmp(key, "version") == 0) {
                if ((top_seen & 2u) != 0)
                    return false;
                top_seen |= 2u;
            } else if (current && strcmp(key, "id") == 0) {
                if ((current_seen & 1u) != 0)
                    return false;
                current_seen |= 1u;
                if (!parse_string(value, current->id, sizeof(current->id)))
                    return false;
            } else if (current && strcmp(key, "guard") == 0) {
                if ((current_seen & 2u) != 0)
                    return false;
                current_seen |= 2u;
                if (!parse_string(value, current->guard_text, sizeof(current->guard_text)))
                    return false;
            } else if (current && strcmp(key, "visible") == 0) {
                bool visible;
                if ((current_seen & 4u) != 0)
                    return false;
                current_seen |= 4u;
                if (!parse_bool(value, &visible))
                    return false;
                current->visible = visible;
            } else {
                return false;
            }
        }

        if (!end)
            break;
        line = end + 1;
    }

    for (uint8_t i = 0; i < layout->count; i++) {
        if (layout->tiles[i].id[0] == '\0')
            return false;
        for (uint8_t j = 0; j < i; j++) {
            if (strcmp(layout->tiles[i].id, layout->tiles[j].id) == 0)
                return false;
        }
        finish_tile(&layout->tiles[i]);
        if (layout->tiles[i].known && !layout->tiles[i].guard.valid)
            return false;
    }
    layout->valid = layout->count > 0;
    return layout->valid;
}

bool ps_layout_load(ps_layout *layout, const char *path) {
    const long max_bytes = 4096;
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    struct stat state;
    if (fd < 0 || fstat(fd, &state) != 0 || !S_ISREG(state.st_mode)) {
        if (fd >= 0)
            close(fd);
        ps_layout_default(layout);
        return false;
    }
    FILE *f = fdopen(fd, "rb");
    if (!f) {
        close(fd);
        ps_layout_default(layout);
        return false;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        ps_layout_default(layout);
        return false;
    }
    long size = ftell(f);
    if (size < 0 || size >= max_bytes) {
        fclose(f);
        ps_layout_default(layout);
        return false;
    }
    char *buffer = malloc((size_t)size + 1);
    if (!buffer) {
        fclose(f);
        ps_layout_default(layout);
        return false;
    }
    rewind(f);
    size_t n = fread(buffer, 1, (size_t)size, f);
    bool read_ok = n == (size_t)size && ferror(f) == 0;
    fclose(f);
    buffer[n] = '\0';
    bool valid = read_ok && ps_layout_parse(layout, buffer);
    free(buffer);
    if (!valid)
        ps_layout_default(layout);
    return valid;
}

bool ps_layout_tile_active(const ps_layout_tile *tile, const ps_guard_ctx *ctx) {
    if (!tile || !tile->visible || !tile->known || !tile->guard.valid)
        return false;
    return ps_guard_eval(&tile->guard, ctx);
}

const ps_layout_tile *ps_layout_find(const ps_layout *layout, const char *id) {
    if (!layout || !id)
        return NULL;
    for (uint8_t i = 0; i < layout->count; i++) {
        if (strcmp(layout->tiles[i].id, id) == 0)
            return &layout->tiles[i];
    }
    return NULL;
}

bool ps_layout_move(ps_layout *layout, uint8_t from, uint8_t to) {
    if (!layout || from >= layout->count || to >= layout->count || from == to)
        return false;
    ps_layout_tile moved = layout->tiles[from];
    if (from < to)
        memmove(&layout->tiles[from], &layout->tiles[from + 1],
                (size_t)(to - from) * sizeof(ps_layout_tile));
    else
        memmove(&layout->tiles[to + 1], &layout->tiles[to],
                (size_t)(from - to) * sizeof(ps_layout_tile));
    layout->tiles[to] = moved;
    return true;
}

bool ps_layout_swap(ps_layout *layout, uint8_t a, uint8_t b) {
    if (!layout || a >= layout->count || b >= layout->count)
        return false;
    ps_layout_tile tmp = layout->tiles[a];
    layout->tiles[a] = layout->tiles[b];
    layout->tiles[b] = tmp;
    return true;
}

bool ps_layout_set_visible(ps_layout *layout, const char *id, bool visible) {
    if (!layout || !id)
        return false;
    for (uint8_t i = 0; i < layout->count; i++) {
        if (strcmp(layout->tiles[i].id, id) == 0) {
            layout->tiles[i].visible = visible;
            return true;
        }
    }
    return false;
}
