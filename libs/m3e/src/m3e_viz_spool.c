/*
 * Purpose: Three-sector anti-aliased SDF filament spool with an active halo.
 * Ownership: Parent owns the spool; spool owns its RGB raster and timer.
 * Thread/reentrancy: Single LVGL thread only.
 * Allocation/lifetime: One bounded ARGB8888 buffer freed on object deletion.
 * Related: m3e_viz.h, m3e_motion, m3e_tokens.
 */
#include "m3e/m3e_viz.h"

#include "m3e/m3e_motion.h"
#include "m3e/m3e_tokens.h"

#include <math.h>
#include <stdlib.h>

#define MAX_SPOOL_PX 128

typedef struct {
    lv_obj_t *root;
    lv_obj_t *img;
    lv_obj_t *label;
    lv_image_dsc_t dsc;
    uint8_t *buf;
    int32_t size;
    int32_t pct;
    uint32_t filament_rgb;
    int32_t rotation;
    bool active;
    bool paused;
    lv_timer_t *timer;
} spool_ring_t;

static inline float spool_clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static inline uint32_t spool_mix(uint32_t a, uint32_t b, float t) {
    t = spool_clamp01(t);
    uint32_t ar = (a >> 16) & 0xFFu, ag = (a >> 8) & 0xFFu, ab = a & 0xFFu;
    uint32_t br = (b >> 16) & 0xFFu, bg = (b >> 8) & 0xFFu, bb = b & 0xFFu;
    uint32_t r = (uint32_t)((float)ar + (float)((int32_t)br - (int32_t)ar) * t);
    uint32_t g = (uint32_t)((float)ag + (float)((int32_t)bg - (int32_t)ag) * t);
    uint32_t bl = (uint32_t)((float)ab + (float)((int32_t)bb - (int32_t)ab) * t);
    return (r << 16) | (g << 8) | bl;
}

static void spool_ring_render(spool_ring_t *sp) {
    if (!sp || !sp->buf || sp->size <= 0)
        return;

    bool dark = m3e_tokens_mode() == M3E_MODE_DARK;
    int32_t s = sp->size;
    float half = (float)s * 0.5f;
    float scale = half - 1.0f; /* pixel radius corresponding to normalized 1.0 */

    /* Colors matching spoolman.svg (#343434 disc, #111 cutout shadow, filament
     * fill) */
    uint32_t fil = sp->filament_rgb ? sp->filament_rgb : m3e_color_hex(M3E_ROLE_PRIMARY);
    uint32_t fil_hi = spool_mix(fil, 0xFFFFFFu, 0.28f);
    uint32_t fil_lo = spool_mix(fil, 0x000000u, 0.24f);
    uint32_t disc_col = 0x343434u;
    uint32_t disc_hi = dark ? 0x4A4E56u : 0x565C66u;
    uint32_t slot_bg = 0x111111u;
    uint32_t hub_bg = dark ? 0x14181Fu : 0x20242Bu;
    uint32_t active_ring = spool_mix(fil, 0xFFFFFFu, 0.22f);

    /* Exact rounded 3-wedge geometry */
    const float r_halo = 0.99f;
    const float r_disc = sp->active ? 0.90f : 0.95f;
    const float r_out = sp->active ? 0.79f : 0.83f;
    const float r_in = 0.41f;     /* keeps clean bezel around arbor hole & % label */
    const float r_hub = 0.36f;    /* dark center hole for crisp white % readout */
    const float half_ang = 0.62f; /* ~35.5 deg half-width (classic chunky Spoolman wedges) */
    const float cr = 0.068f;      /* rounded wedge corner radius */
    const float sector = 2.0f * 3.14159265f / 3.0f;
    const float nx = -sinf(half_ang);
    const float ny = cosf(half_ang);

    float fill_frac = (float)sp->pct / 100.0f;
    float r_fill =
        r_in + (r_out - r_in - (sp->pct > 0 && sp->pct < 100 ? 0.03f : 0.0f)) * fill_frac;
    float aa = 1.35f / scale; /* smooth ~1.35 px anti-aliasing edge */

    uint32_t *px = (uint32_t *)sp->buf;
    for (int32_t y = 0; y < s; y++) {
        float dy = ((float)y + 0.5f - half) / scale;
        for (int32_t x = 0; x < s; x++) {
            float dx = ((float)x + 0.5f - half) / scale;
            float r = sqrtf(dx * dx + dy * dy);

            /* Subtle active glow ring outside spool disc */
            float outer_r = sp->active ? r_halo : r_disc;
            float alpha = spool_clamp01((outer_r - r) / aa + 0.5f);
            if (alpha <= 0.004f) {
                px[y * s + x] = 0u;
                continue;
            }

            /* Base spool disc with gentle top-left specular bevel */
            float light = spool_clamp01(0.5f - 0.35f * dy - 0.25f * dx);
            uint32_t col = spool_mix(disc_col, disc_hi, light);

            if (sp->active && r > r_disc) {
                float rim_t = spool_clamp01((r - r_disc) / aa + 0.5f);
                rim_t *= 0.68f + 0.32f * light;
                col = spool_mix(col, active_ring, rim_t * 0.92f);
            }

            /* 3 rounded annular-sector cutouts (Spoolman signature!) */
            if (r > r_in - cr && r < r_out + cr) {
                float ang = remainderf(atan2f(dy, dx), sector);
                float aabs = fabsf(ang);
                float sx = cosf(aabs) * r;
                float sy = sinf(aabs) * r;
                float d_ang = (sx * nx + sy * ny) + cr;
                float d_out = r - (r_out - cr);
                float d_in = (r_in + cr) - r;
                float ox = d_ang > 0.0f ? d_ang : 0.0f;
                float dr = d_out > d_in ? d_out : d_in;
                float oy = dr > 0.0f ? dr : 0.0f;
                float m = d_ang > dr ? d_ang : dr;
                float dist = sqrtf(ox * ox + oy * oy) + (m < 0.0f ? m : 0.0f) - cr;

                float inside = spool_clamp01(-dist / aa + 0.5f);
                if (inside > 0.0f) {
                    /* Deep #111 empty cutout recess */
                    uint32_t wcol = slot_bg;
                    if (sp->pct > 0) {
                        /* Radial filament fill from hub outward */
                        float fill_t = spool_clamp01((r_fill - r) / aa + 0.5f);
                        if (fill_t > 0.0f) {
                            /* Subtle concentric wound filament strand sheen */
                            float wave = 0.5f + 0.5f * sinf((r - r_in) * 42.0f);
                            uint32_t fcol = spool_mix(fil_lo, fil, 0.70f + 0.30f * wave);
                            /* Gentle highlight right along the outer filament wrap edge */
                            float edge = expf(-((r_fill - r) * (r_fill - r)) / (0.045f * 0.045f));
                            fcol = spool_mix(fcol, fil_hi, edge * 0.65f);
                            wcol = spool_mix(wcol, fcol, fill_t);
                        }
                    }
                    col = spool_mix(col, wcol, inside);
                }
            }

            /* Crisp center arbor hole for guaranteed % contrast */
            float hub_t = spool_clamp01((r_hub - r) / aa + 0.5f);
            if (hub_t > 0.0f) {
                col = spool_mix(col, hub_bg, hub_t);
            }

            uint32_t a8 = (uint32_t)(alpha * 255.0f + 0.5f);
            px[y * s + x] = (a8 << 24) | col;
        }
    }
    if (sp->img)
        lv_obj_invalidate(sp->img);
}

static bool should_spin(const spool_ring_t *sp) {
    return sp->active && !sp->paused && sp->img && m3e_motion_mode() == M3E_MOTION_EXPRESSIVE &&
           lv_obj_is_visible(sp->root);
}

static void stop_spin(spool_ring_t *sp) {
    if (sp->timer) {
        lv_timer_delete(sp->timer);
        sp->timer = NULL;
    }
}

static void spool_tick(lv_timer_t *timer) {
    spool_ring_t *sp = lv_timer_get_user_data(timer);
    if (!should_spin(sp)) {
        stop_spin(sp);
        return;
    }
    sp->rotation = (sp->rotation + 9) % 3600;
    lv_image_set_rotation(sp->img, sp->rotation);
}

static void spool_draw(lv_event_t *event) {
    spool_ring_t *sp = lv_event_get_user_data(event);
    if (!sp->timer && should_spin(sp))
        sp->timer = lv_timer_create(spool_tick, 33, sp);
}

static void spool_delete(lv_event_t *event) {
    spool_ring_t *sp = lv_event_get_user_data(event);
    stop_spin(sp);
    if (sp->img) {
        lv_image_set_src(sp->img, NULL);
    }
    free(sp->buf);
    lv_free(sp);
}

lv_obj_t *m3e_spool_ring_create(lv_obj_t *parent, int32_t size) {
    size = LV_CLAMP(24, size, MAX_SPOOL_PX);
    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_remove_style_all(root);
    lv_obj_set_scrollable(root, false);
    lv_obj_set_clickable(root, false);
    lv_obj_set_size(root, size, size);

    spool_ring_t *sp = lv_malloc_zeroed(sizeof(*sp));
    if (!sp) {
        lv_obj_delete(root);
        return NULL;
    }

    sp->root = root;
    sp->size = size;
    lv_obj_set_user_data(root, sp);
    lv_obj_add_event_cb(root, spool_delete, LV_EVENT_DELETE, sp);
    lv_obj_add_event_cb(root, spool_draw, LV_EVENT_DRAW_MAIN, sp);

    uint32_t bytes = (uint32_t)(size * size * 4);
    /* Keep the bounded raster outside the shared LVGL object heap. */
    sp->buf = malloc(bytes);
    if (sp->buf) {
        sp->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        sp->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
        sp->dsc.header.w = (uint32_t)size;
        sp->dsc.header.h = (uint32_t)size;
        sp->dsc.header.stride = (uint32_t)size * 4u;
        sp->dsc.data_size = bytes;
        sp->dsc.data = sp->buf;
        sp->img = lv_image_create(root);
        lv_obj_set_clickable(sp->img, false);
        spool_ring_render(sp);
        lv_image_set_src(sp->img, &sp->dsc);
        lv_obj_center(sp->img);
    }
    sp->label = lv_label_create(root);
    lv_obj_set_clickable(sp->label, false);
    lv_obj_set_width(sp->label, LV_PCT(100));
    lv_obj_set_style_text_align(sp->label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(sp->label, lv_color_white(), 0);
    lv_obj_set_style_text_font(sp->label,
                               size >= 72 ? &lv_font_montserrat_12 : &lv_font_montserrat_10, 0);
    lv_label_set_text(sp->label, "0%");
    lv_obj_center(sp->label);
    return root;
}

void m3e_spool_ring_set_value(lv_obj_t *spool, int32_t percent) {
    spool_ring_t *sp = spool ? lv_obj_get_user_data(spool) : NULL;
    percent = LV_CLAMP(0, percent, 100);
    if (!sp || sp->pct == percent)
        return;
    sp->pct = percent;
    lv_label_set_text_fmt(sp->label, "%d%%", (int)percent);
    spool_ring_render(sp);
}

void m3e_spool_ring_set_color(lv_obj_t *spool, uint32_t rgb) {
    spool_ring_t *sp = spool ? lv_obj_get_user_data(spool) : NULL;
    if (!sp || sp->filament_rgb == rgb)
        return;
    sp->filament_rgb = rgb;
    spool_ring_render(sp);
}

void m3e_spool_ring_set_active(lv_obj_t *spool, bool active) {
    spool_ring_t *sp = spool ? lv_obj_get_user_data(spool) : NULL;
    if (!sp || sp->active == active)
        return;
    sp->active = active;
    if (!active) {
        stop_spin(sp);
        sp->rotation = 0;
        if (sp->img)
            lv_image_set_rotation(sp->img, 0);
    }
    spool_ring_render(sp);
}

void m3e_spool_ring_set_paused(lv_obj_t *spool, bool paused) {
    spool_ring_t *sp = spool ? lv_obj_get_user_data(spool) : NULL;
    if (!sp || sp->paused == paused)
        return;
    sp->paused = paused;
    if (paused)
        stop_spin(sp);
    else
        lv_obj_invalidate(spool);
}
