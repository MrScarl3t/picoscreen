/* Purpose: Common bounded string and ASCII helpers. */
/* Ownership: All buffers belong to the caller. */
/* Threading: Reentrant when caller buffers are independent. */
/* Lifetime: No allocation or retained state. */
/* Related: core/ps_files.c and configuration parsers. */
#ifndef PS_STR_H
#define PS_STR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Returns whether the complete string fits; NULL source means empty. */
bool ps_copy_text(char *dst, size_t cap, const char *src);
char ps_lower_ascii(char value);
bool ps_contains_ci(const char *text, const char *needle);
char *ps_trim(char *text);
int32_t ps_clamp_percent(int32_t value);
/* Appends a complete string or leaves the destination unchanged. */
bool ps_str_append(char *dst, size_t cap, const char *src);

#endif
