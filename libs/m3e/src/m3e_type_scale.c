/*
 * Purpose: resolves Montserrat faces for m3e text roles at the active display scale.
 * Ownership: module-owned static tables; callers borrow const lv_font_t pointers.
 * Thread/reentrancy: not thread-safe; read-only tables, call from the single UI thread.
 * Allocation/lifetime: static storage only; fonts live for the process.
 * Related: m3e_type_scale.h, m3e_tokens.c, m3e_font_resolve, trace tests.
 */
#include "m3e_type_scale.h"

typedef struct m3e_font_entry {
    int32_t px;
    const lv_font_t *font;
} m3e_font_entry_t;

static const m3e_font_entry_t s_fonts[] = {
    {10, &lv_font_montserrat_10}, {12, &lv_font_montserrat_12}, {14, &lv_font_montserrat_14},
    {16, &lv_font_montserrat_16}, {18, &lv_font_montserrat_18}, {20, &lv_font_montserrat_20},
    {22, &lv_font_montserrat_22}, {24, &lv_font_montserrat_24}, {28, &lv_font_montserrat_28},
    {30, &lv_font_montserrat_30}, {34, &lv_font_montserrat_34}, {36, &lv_font_montserrat_36},
};
#define M3E_FONT_ENTRIES ((int32_t)(sizeof(s_fonts) / sizeof(s_fonts[0])))

/* Order matches m3e_text_role_t: LABEL, BODY, TITLE, HEADLINE, MICRO, CAPTION. */
static const int32_t s_default_px[M3E_TEXT_COUNT] = {14, 16, 20, 28, 10, 12};
int32_t m3e__font_base_px(const lv_font_t *font) {
    for (int32_t i = 0; font && i < M3E_FONT_ENTRIES; i++)
        if (s_fonts[i].font == font)
            return s_fonts[i].px;
    return 0;
}

const lv_font_t *m3e__font_for_scaled_base(int32_t base_px, int32_t scale_pct) {
    if (base_px <= 0)
        return NULL;
    /* Compare in hundredths of a pixel so rounding cannot change the nearest face. */
    int32_t target = base_px * scale_pct;
    int32_t best = 0;
    for (int32_t i = 1; i < M3E_FONT_ENTRIES; i++) {
        if (2 * target <= 100 * (s_fonts[best].px + s_fonts[i].px))
            break;
        best = i;
    }
    return s_fonts[best].font;
}

const lv_font_t *m3e__font_for_text_role(m3e_text_role_t role, int32_t scale_pct) {
    if ((unsigned)role >= (unsigned)M3E_TEXT_COUNT)
        role = M3E_TEXT_BODY;
    return m3e__font_for_scaled_base(s_default_px[role], scale_pct);
}
