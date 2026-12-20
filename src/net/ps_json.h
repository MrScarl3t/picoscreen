/*
 * Purpose: Wraps yyjson with a fixed-size borrowed or temporary arena.
 * Ownership: Callers own the input and document; release frees any temporary arena.
 * Threading: One parse/document at a time per arena; no global state.
 * Lifetime: Document values point into the arena and are released explicitly.
 * Related: third_party/yyjson, net/ps_moonraker_parse.c.
 */
#ifndef PS_JSON_H
#define PS_JSON_H

#include <stddef.h>

#include "core/ps_err.h"
#include "yyjson.h"

#define PS_JSON_ARENA_BYTES (64u * 1024u)

typedef struct ps_json_doc {
    yyjson_doc *doc;
    yyjson_val *root;
    void *owned_arena;
} ps_json_doc;

ps_err_t ps_json_parse(char *text, size_t length, void *arena, size_t arena_capacity,
                       ps_json_doc *document);
/* Destructive parse. Text must have at least YYJSON_PADDING_SIZE writable bytes
 * beyond length and remain valid until release. */
ps_err_t ps_json_parse_inplace(char *text, size_t length, void *arena, size_t arena_capacity,
                               ps_json_doc *document);
/* Use for bounded HTTP parsers on small stacks. Release successful parses. */
ps_err_t ps_json_parse_temporary(char *text, size_t length, ps_json_doc *document);
void ps_json_release(ps_json_doc *document);

#endif
