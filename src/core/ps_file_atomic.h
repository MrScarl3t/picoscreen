/* Purpose: Durably replace a file using an exclusive temporary file. */
/* Ownership: Caller owns paths, data and callback context. */
/* Threading: Caller serializes writers to the same destination. */
/* Lifetime: Temporary file and descriptors are released before return. */
/* Related: config writers and layout/ps_layout_write.c. */
#ifndef PS_FILE_ATOMIC_H
#define PS_FILE_ATOMIC_H

#include "core/ps_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* A directory sync failure after rename reports PS_ERR_IO after replacement. */
ps_err_t ps_file_atomic_write(const char *path, const void *data, size_t length);
ps_err_t ps_file_atomic_stream(const char *path, bool (*emit)(FILE *, void *), void *context);

#endif
