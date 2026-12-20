/*
 * Purpose: Shares fixed printer-store state plus internal parser and I/O helpers.
 * Ownership: Store state is static storage owned by ps_printers.c; pointers are borrowed.
 * Threading: Single-threaded config owner; no synchronization or heap allocation.
 * Lifetime: State lives for process lifetime; profile data changes only on mutation.
 * Related: config/ps_printers.h, ps_printers_parse.c, ps_printers_io.c.
 */
#ifndef PS_PRINTERS_INT_H
#define PS_PRINTERS_INT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "config/ps_printers.h"

#define PS_PRINTERS_PATH_MAX 256
#define PS_PRINTERS_TMP_MAX 272
#define PS_PRINTERS_FILE_MAX 8192
#define PS_PRINTERS_VERSION 2

typedef struct ps_printers_store {
    char path[PS_PRINTERS_PATH_MAX];
    ps_printer_profile profiles[PS_PRINTERS_MAX];
    size_t count;
    size_t active;
} ps_printers_store;

bool ps_printers_copy_text(char *out, size_t cap, const char *text);
bool ps_printers_valid_name(const char *name);
bool ps_printers_valid_host(const char *host);
bool ps_printers_valid_port(int32_t port);
bool ps_printers_parse_url_host_port(const char *text, char *host, size_t host_cap, int32_t *port,
                                     bool *tls);
bool ps_printers_caps_valid(const ps_printer_caps_cache *caps);
unsigned ps_printers_caps_flags(const ps_printer_caps_cache *caps);
bool ps_printers_caps_parse_line(char *value, ps_printer_profile *profiles, size_t count,
                                 bool *has_caps);
bool ps_printers_format_url(const ps_printer_profile *profile, char *out, size_t cap);
bool ps_printers_parse_text(char *text, ps_printers_store *store);
bool ps_printers_parse_uint(const char *text, uint32_t minimum, uint32_t maximum, uint32_t *out);
bool ps_printers_derive_path(const char *config_path, char *out, size_t cap);
bool ps_printers_load(ps_printers_store *store);
ps_err_t ps_printers_save(const ps_printers_store *store);

#endif
