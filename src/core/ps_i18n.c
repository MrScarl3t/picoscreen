/* Purpose: Selects a language table with a compact English fallback.
 * Ownership: Does not allocate or retain caller state.
 * Threading: Pure lookup, safe for concurrent readers.
 * Lifetime: Returned generated strings are process-lifetime constants.
 * Related: ps_i18n.h, ps_i18n_generated.h. */
#include "core/ps_i18n.h"

const char *ps_tr(ps_tr_key key, int32_t language) {
    if ((unsigned)key >= PS_TR_COUNT)
        return "";
    if ((unsigned)language >= PS_I18N_LANGUAGES)
        language = 0;
    uint16_t offset = ps_i18n_offsets[language][key];
    if (!offset)
        offset = ps_i18n_offsets[0][key];
    return (const char *)(ps_i18n_pool + offset);
}
