/* Purpose: Provides translated UI strings from generated static tables.
 * Ownership: Generated strings are immutable and owned by the program.
 * Threading: Reads are reentrant; language selection belongs to the UI owner.
 * Lifetime: Returned pointers remain valid for the process lifetime.
 * Related: scripts/gen-i18n.py, ps_i18n_generated.h. */
#ifndef PS_I18N_H
#define PS_I18N_H

#include "ps_i18n_generated.h"
#include <stdint.h>

const char *ps_tr(ps_tr_key key, int32_t language);
#define PS_TR(key, language) ps_tr(PS_TR_##key, (language))

#endif
