/*
 * Purpose: resolves Montserrat faces for m3e text roles and dense typography scaling.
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
static const int32_t s_dense_role_px[M3E_TEXT_COUNT] = {16, 18, 22, 34, 14, 16};
static const int32_t s_dense_scale_pct = 120;

int32_t m3e__font_base_px(const lv_font_t *font) {
    for (int32_t i = 0; font && i < M3E_FONT_ENTRIES; i++)
        if (s_fonts[i].font == font)
            return s_fonts[i].px;
    return 0;
}

const lv_font_t *m3e__font_nearest(int32_t px) {
    if (M3E_FONT_ENTRIES <= 0)
        return NULL;
    int32_t best = 0;
    int32_t best_dist = px - s_fonts[0].px;
    if (best_dist < 0)
        best_dist = -best_dist;
    for (int32_t i = 1; i < M3E_FONT_ENTRIES; i++) {
        int32_t dist = px - s_fonts[i].px;
        if (dist < 0)
            dist = -dist;
        int32_t better = dist < best_dist;
        best = better ? i : best;
        best_dist = better ? dist : best_dist;
    }
    return s_fonts[best].font;
}

static int32_t scale_px_up(int32_t base_px, int32_t scale_pct) {
    int64_t v = (int64_t)base_px * scale_pct;
    v = v >= 0 ? (v + 50) / 100 : (v - 50) / 100;
    if (v > INT32_MAX)
        return INT32_MAX;
    if (v < INT32_MIN)
        return INT32_MIN;
    return (int32_t)v;
}

/* Explicit dense ladder at >=120%; zero means fall back to nearest scaling. */
static int32_t dense_base_px(int32_t base_px) {
    switch (base_px) {
    case 10:
        return 14;
    case 12:
        return 16;
    case 14:
        return 18;
    case 16:
        return 22;
    case 20:
        return 24;
    case 24:
        return 30;
    case 28:
        return 34;
    case 30:
    case 34:
    case 36:
        return 36;
    default:
        return 0;
    }
}

const lv_font_t *m3e__font_for_scaled_base(int32_t base_px, int32_t scale_pct) {
    if (base_px <= 0)
        return NULL;
    if (scale_pct >= s_dense_scale_pct) {
        int32_t dense = dense_base_px(base_px);
        if (dense > 0)
            return m3e__font_nearest(dense);
    }
    return m3e__font_nearest(scale_px_up(base_px, scale_pct));
}

const lv_font_t *m3e__font_for_text_role(m3e_text_role_t role, int32_t scale_pct) {
    if ((unsigned)role >= (unsigned)M3E_TEXT_COUNT)
        role = M3E_TEXT_BODY;
    if (scale_pct >= s_dense_scale_pct)
        return m3e__font_nearest(s_dense_role_px[role]);
    return m3e__font_for_scaled_base(s_default_px[role], scale_pct);
}
