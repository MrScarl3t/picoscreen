/*
 * Purpose: three-sector SDF filament spool visualisation with a percent readout.
 * Ownership: parent tree owns the spool; spool owns its raster, state, and rotation timer.
 * Thread/reentrancy: single UI thread only; setters invalidate the spool in place.
 * Allocation/lifetime: one bounded ARGB8888 buffer and state block per spool, freed on delete.
 * Related: ui/widgets/ps_viz_spool.h, ui/ps_ui_m3.h
 */
#include "ui/widgets/ps_viz_spool.h"

#include "ui/ps_ui_m3.h"

#include <math.h>
#include <stdlib.h>

#define PS_VIZ_SPOOL_MAX_PX 128

typedef struct {
    lv_obj_t *root;
    lv_obj_t *img;
    lv_obj_t *label;
    lv_image_dsc_t dsc;
    uint8_t *buf;
    int32_t size;
    int32_t pct;
    uint32_t filament_rgb;
    uint32_t generation;
    int32_t rotation;
    bool active;
    bool paused;
    lv_timer_t *timer;
} ps_viz_spool_state_t;

static inline float spool_clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

static void spool_ring_render(ps_viz_spool_state_t *sp, bool notify) {
    if (!sp || !sp->buf || sp->size <= 0)
        return;

    sp->generation = ps_ui_m3_generation();
    bool dark = ps_ui_m3_dark();
    int32_t s = sp->size;
    float half = (float)s * 0.5f;
    float scale = half - 1.0f; /* pixel radius corresponding to normalized 1.0 */

    uint32_t primary = ps_ui_m3_role_rgb(PS_UI_M3_ROLE_PRIMARY);
    uint32_t fil = sp->filament_rgb ? sp->filament_rgb : primary;
    uint32_t fil_hi = ps_ui_m3_lighten_rgb(fil, 0.28f);
    uint32_t fil_lo = ps_ui_m3_darken_rgb(fil, 0.24f);

    uint32_t surface = ps_ui_m3_role_rgb(PS_UI_M3_ROLE_SURFACE);
    uint32_t on_surface = ps_ui_m3_role_rgb(PS_UI_M3_ROLE_ON_SURFACE);
    uint32_t disc_col =
        dark ? ps_ui_m3_lighten_rgb(surface, 0.14f) : ps_ui_m3_lighten_rgb(on_surface, 0.10f);
    uint32_t disc_hi = ps_ui_m3_lighten_rgb(disc_col, dark ? 0.12f : 0.18f);
    uint32_t slot_bg = ps_ui_m3_darken_rgb(disc_col, 0.62f);
    uint32_t hub_bg = ps_ui_m3_mix_rgb(slot_bg, disc_col, 0.35f);
    uint32_t active_ring = ps_ui_m3_lighten_rgb(fil, 0.22f);

    /* Exact rounded 3-wedge geometry */
    const float r_halo = 0.99f;
    const float r_disc = sp->active ? 0.90f : 0.95f;
    const float r_out = sp->active ? 0.79f : 0.83f;
    const float r_in = 0.41f;     /* keeps clean bezel around arbor hole & % label */
    const float r_hub = 0.36f;    /* dark center hole for crisp % readout */
    const float half_ang = 0.62f; /* ~35.5 deg half-width (chunky wedges) */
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
            uint32_t col = ps_ui_m3_mix_rgb(disc_col, disc_hi, light);

            if (sp->active && r > r_disc) {
                float rim_t = spool_clamp01((r - r_disc) / aa + 0.5f);
                rim_t *= 0.68f + 0.32f * light;
                col = ps_ui_m3_mix_rgb(col, active_ring, rim_t * 0.92f);
            }

            /* 3 rounded annular-sector cutouts */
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
                    /* Deep empty cutout recess */
                    uint32_t wcol = slot_bg;
                    if (sp->pct > 0) {
                        /* Radial filament fill from hub outward */
                        float fill_t = spool_clamp01((r_fill - r) / aa + 0.5f);
                        if (fill_t > 0.0f) {
                            /* Subtle concentric wound filament strand sheen */
                            float wave = 0.5f + 0.5f * sinf((r - r_in) * 42.0f);
                            uint32_t fcol = ps_ui_m3_mix_rgb(fil_lo, fil, 0.70f + 0.30f * wave);
                            /* Gentle highlight along the outer filament wrap edge */
                            float edge = expf(-((r_fill - r) * (r_fill - r)) / (0.045f * 0.045f));
                            fcol = ps_ui_m3_mix_rgb(fcol, fil_hi, edge * 0.65f);
                            wcol = ps_ui_m3_mix_rgb(wcol, fcol, fill_t);
                        }
                    }
                    col = ps_ui_m3_mix_rgb(col, wcol, inside);
                }
            }

            /* Crisp center arbor hole for guaranteed % contrast */
            float hub_t = spool_clamp01((r_hub - r) / aa + 0.5f);
            if (hub_t > 0.0f)
                col = ps_ui_m3_mix_rgb(col, hub_bg, hub_t);

            uint32_t a8 = (uint32_t)(alpha * 255.0f + 0.5f);
            px[y * s + x] = (a8 << 24) | col;
        }
    }
    if (notify && sp->img)
        lv_obj_invalidate(sp->img);
}

static bool should_spin(const ps_viz_spool_state_t *sp) {
    return sp && sp->active && !sp->paused && sp->img && sp->root &&
           ps_ui_m3_decorations_enabled() && lv_obj_is_visible(sp->root);
}

static void stop_spin(ps_viz_spool_state_t *sp) {
    if (!sp || !sp->timer)
        return;
    ps_ui_m3_untrack_timer(sp->timer);
    lv_timer_delete(sp->timer);
    sp->timer = NULL;
}

static void spool_tick(lv_timer_t *timer) {
    ps_viz_spool_state_t *sp = lv_timer_get_user_data(timer);
    if (!should_spin(sp)) {
        stop_spin(sp);
        return;
    }
    sp->rotation = (sp->rotation + 9) % 3600;
    lv_image_set_rotation(sp->img, sp->rotation);
}

static void spool_draw(lv_event_t *event) {
    ps_viz_spool_state_t *sp = lv_event_get_user_data(event);
    if (!sp)
        return;
    if (sp->generation != ps_ui_m3_generation()) {
        /* Reuse the existing raster in place; the root draw precedes child draw. */
        spool_ring_render(sp, false);
    }
    if (!sp->timer && should_spin(sp)) {
        sp->timer = lv_timer_create(spool_tick, 33, sp);
        if (sp->timer)
            ps_ui_m3_track_timer(sp->timer);
    }
}

static void spool_release(ps_viz_spool_state_t *sp) {
    if (!sp)
        return;
    stop_spin(sp);
    if (sp->img) {
        lv_image_set_src(sp->img, NULL);
        sp->img = NULL;
    }
    free(sp->buf);
    sp->buf = NULL;
    lv_free(sp);
}

static void spool_delete(lv_event_t *event) {
    lv_obj_t *obj = lv_event_get_target(event);
    ps_viz_spool_state_t *sp = lv_event_get_user_data(event);
    if (obj)
        lv_obj_set_user_data(obj, NULL);
    spool_release(sp);
}

lv_obj_t *ps_viz_spool_create(lv_obj_t *parent, int32_t size) {
    if (!parent)
        return NULL;
    size = LV_CLAMP(24, size, PS_VIZ_SPOOL_MAX_PX);
    lv_obj_t *root = lv_obj_create(parent);
    if (!root)
        return NULL;
    lv_obj_remove_style_all(root);
    lv_obj_set_scrollable(root, false);
    lv_obj_set_clickable(root, false);
    lv_obj_set_size(root, size, size);

    ps_viz_spool_state_t *sp = lv_malloc_zeroed(sizeof(*sp));
    if (!sp) {
        lv_obj_delete(root);
        return NULL;
    }
    sp->root = root;
    sp->size = size;

    size_t bytes = (size_t)size * (size_t)size * 4u;
    /* Keep the bounded raster outside the shared LVGL object heap. */
    sp->buf = malloc(bytes);
    if (!sp->buf)
        goto fail;
    sp->dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    sp->dsc.header.cf = LV_COLOR_FORMAT_ARGB8888;
    sp->dsc.header.w = (uint32_t)size;
    sp->dsc.header.h = (uint32_t)size;
    sp->dsc.header.stride = (uint32_t)size * 4u;
    sp->dsc.data_size = (uint32_t)bytes;
    sp->dsc.data = sp->buf;

    sp->img = lv_image_create(root);
    if (!sp->img)
        goto fail;
    lv_obj_set_clickable(sp->img, false);
    spool_ring_render(sp, false);
    lv_image_set_src(sp->img, &sp->dsc);
    lv_obj_center(sp->img);

    sp->label = lv_label_create(root);
    if (!sp->label)
        goto fail;
    lv_obj_set_clickable(sp->label, false);
    lv_obj_set_width(sp->label, LV_PCT(100));
    ps_ui_m3_num(sp->label, LV_STYLE_TEXT_ALIGN, LV_TEXT_ALIGN_CENTER, 0);
    ps_ui_m3_color(sp->label, LV_STYLE_TEXT_COLOR, ps_ui_m3_white(), 0);
    const lv_font_t *font = ps_ui_m3_font_px(size >= 72 ? 12 : 10, 400);
    if (font)
        ps_ui_m3_ptr(sp->label, LV_STYLE_TEXT_FONT, font, 0);
    lv_label_set_text(sp->label, "0%");
    lv_obj_center(sp->label);

    lv_obj_set_user_data(root, sp);
    lv_event_dsc_t *delete_dsc = lv_obj_add_event_cb(root, spool_delete, LV_EVENT_DELETE, sp);
    if (!delete_dsc) {
        lv_obj_set_user_data(root, NULL);
        spool_release(sp);
        lv_obj_delete(root);
        return NULL;
    }
    lv_event_dsc_t *draw_dsc = lv_obj_add_event_cb(root, spool_draw, LV_EVENT_DRAW_MAIN, sp);
    if (!draw_dsc) {
        /* DELETE callback releases sp and the raster. */
        lv_obj_delete(root);
        return NULL;
    }
    return root;

fail:
    spool_release(sp);
    lv_obj_delete(root);
    return NULL;
}

void ps_viz_spool_set_value(lv_obj_t *spool, int32_t percent) {
    ps_viz_spool_state_t *sp = spool ? lv_obj_get_user_data(spool) : NULL;
    int32_t pct = LV_CLAMP(0, percent, 100);
    if (!sp || sp->pct == pct)
        return;
    sp->pct = pct;
    if (sp->label)
        lv_label_set_text_fmt(sp->label, "%d%%", (int)pct);
    spool_ring_render(sp, true);
}

void ps_viz_spool_set_color(lv_obj_t *spool, uint32_t rgb) {
    ps_viz_spool_state_t *sp = spool ? lv_obj_get_user_data(spool) : NULL;
    if (!sp || sp->filament_rgb == rgb)
        return;
    sp->filament_rgb = rgb;
    spool_ring_render(sp, true);
}

void ps_viz_spool_set_active(lv_obj_t *spool, bool active) {
    ps_viz_spool_state_t *sp = spool ? lv_obj_get_user_data(spool) : NULL;
    if (!sp || sp->active == active)
        return;
    sp->active = active;
    if (!active) {
        stop_spin(sp);
        sp->rotation = 0;
        if (sp->img)
            lv_image_set_rotation(sp->img, 0);
    }
    spool_ring_render(sp, true);
    if (active && sp->root)
        lv_obj_invalidate(sp->root);
}

void ps_viz_spool_set_paused(lv_obj_t *spool, bool paused) {
    ps_viz_spool_state_t *sp = spool ? lv_obj_get_user_data(spool) : NULL;
    if (!sp || sp->paused == paused)
        return;
    sp->paused = paused;
    if (paused)
        stop_spin(sp);
    else if (sp->root)
        lv_obj_invalidate(sp->root);
}
