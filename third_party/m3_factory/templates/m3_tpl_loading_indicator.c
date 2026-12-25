#include "m3_tpl_loading_indicator.h"

#include <math.h>

enum {
    CONTAINER_DP = 48,
    SHAPE_DP = 38,
    SEGMENT_MS = 600,
    CYCLE_MS = SEGMENT_MS * M3_SHAPE_COUNT,
    SETTLE_MS = 150,
    SPRING_STEP_MS = 32,
    FRAME_MS = 16,
    SUBSAMPLES = 4,
    SUBPIXEL_COVER = 64
};

static float morph_amount(uint32_t elapsed, m3_motion_t motion) {
    if (elapsed == 0U) {
        return 0.0f;
    }

    m3_spring_t spring = {0};
    m3_spring_target(&spring, 1.0f, motion, M3_DEFAULT_SPATIAL);
    for (uint32_t remaining = elapsed; remaining != 0U;) {
        const uint32_t step = remaining < SPRING_STEP_MS ? remaining : SPRING_STEP_MS;
        (void)m3_spring_step(&spring, (float)step / 1000.0f);
        remaining -= step;
    }

    const float position = fminf(1.0f, fmaxf(0.0f, spring.position));
    if (elapsed <= SEGMENT_MS - SETTLE_MS) {
        return position;
    }

    /* Land on the next keyframe even when the spatial spring is still moving. */
    const float settle = (float)(elapsed - (SEGMENT_MS - SETTLE_MS)) / (float)SETTLE_MS;
    return m3_lerp(position, 1.0f, settle * settle * (3.0f - 2.0f * settle));
}

static float shape_boundary(unsigned shape, float angle) {
    switch (shape % M3_SHAPE_COUNT) {
    case 0:
        /* Soft burst: eight shallow rounded lobes. */
        return 0.84f + 0.16f * cosf(8.0f * angle);
    case 1:
        /* Nine-sided cookie: nine rounded petals. */
        return 0.78f + 0.22f * cosf(9.0f * angle);
    case 2: {
        /* Pentagon: straight edges between five rounded corners. */
        const float sector = 6.28318530718f / 5.0f;
        const float local = fmodf(angle + 0.5f * sector, sector) - 0.5f * sector;
        return cosf(3.14159265359f / 5.0f) / cosf(local);
    }
    case 3: {
        /* Pill: superellipse with broad flattened sides. */
        const float c = fabsf(cosf(angle));
        const float s = fabsf(sinf(angle)) / 0.58f;
        const float c2 = c * c;
        const float s2 = s * s;
        return 1.0f / sqrtf(sqrtf(c2 * c2 + s2 * s2));
    }
    case 4:
        /* Sunny: eight pointed rays with sharp valleys. */
        return 0.68f + 0.32f * fabsf(cosf(4.0f * angle));
    case 5:
        /* Four-sided cookie: four deep rounded lobes. */
        return 0.70f + 0.30f * cosf(4.0f * angle);
    default: {
        /* Oval: elongated ellipse. */
        const float c = cosf(angle);
        const float s = sinf(angle);
        return 1.0f / sqrtf(c * c + (s * s) / (0.66f * 0.66f));
    }
    }
}

static void rasterize_mask(m3_tpl_loading_indicator_state_t *state, const float *vx,
                           const float *vy) {
    const int32_t size = state->mask_size;
    const int32_t stride = state->mask_stride;
    float crossings[M3_SHAPE_POINTS];
    uint16_t *row = state->scanline;
    for (int32_t y = 0; y < size; ++y) {
        lv_memset(row, (uint8_t)0U, (size_t)size * sizeof(uint16_t));
        for (unsigned sy = 0U; sy < (unsigned)SUBSAMPLES; ++sy) {
            const float sample_y = (float)y + ((float)sy + 0.5f) / (float)SUBSAMPLES;
            unsigned count = 0U;
            for (unsigned i = 0U; i < M3_SHAPE_POINTS; ++i) {
                const unsigned j = (i + 1U) % M3_SHAPE_POINTS;
                const float y0 = vy[i];
                const float y1 = vy[j];
                if ((y0 <= sample_y && y1 > sample_y) || (y1 <= sample_y && y0 > sample_y)) {
                    const float t = (sample_y - y0) / (y1 - y0);
                    const float x = vx[i] + t * (vx[j] - vx[i]);
                    unsigned slot = count;
                    while (slot > 0U && crossings[slot - 1U] > x) {
                        crossings[slot] = crossings[slot - 1U];
                        --slot;
                    }
                    crossings[slot] = x;
                    ++count;
                }
            }
            for (unsigned k = 0U; k + 1U < count; k += 2U) {
                float xa = crossings[k];
                float xb = crossings[k + 1U];
                if (xb <= 0.0f || xa >= (float)size) {
                    continue;
                }
                if (xa < 0.0f) {
                    xa = 0.0f;
                }
                if (xb > (float)size) {
                    xb = (float)size;
                }
                int32_t first = (int32_t)floorf(xa);
                int32_t last = (int32_t)ceilf(xb) - 1;
                if (first < 0) {
                    first = 0;
                }
                if (last >= size) {
                    last = size - 1;
                }
                for (int32_t px = first; px <= last; ++px) {
                    const float left = (float)px;
                    const float right = (float)(px + 1);
                    const float lo = xa > left ? xa : left;
                    const float hi = xb < right ? xb : right;
                    if (hi > lo) {
                        const unsigned add = (unsigned)lroundf((hi - lo) * (float)SUBPIXEL_COVER);
                        row[px] = (uint16_t)(row[px] + add);
                    }
                }
            }
        }
        uint8_t *out = state->mask + (size_t)y * (size_t)stride;
        for (int32_t px = 0; px < size; ++px) {
            const uint16_t value = row[px];
            out[px] = (uint8_t)(value > 255U ? 255U : value);
        }
    }
}

static void update_shape(m3_tpl_loading_indicator_state_t *state) {
    const unsigned from = state->phase / SEGMENT_MS;
    const unsigned to = (from + 1U) % M3_SHAPE_COUNT;
    const float radius = (float)m3_dp(state->ctx->density, SHAPE_DP) * 0.5f;
    const float amount = morph_amount(state->phase % SEGMENT_MS, state->ctx->motion);
    const float radians = 6.28318530718f * (float)state->phase / (float)CYCLE_MS;
    state->rotation_cos = cosf(radians);
    state->rotation_sin = sinf(radians);

    const float step = 6.28318530718f / (float)M3_SHAPE_POINTS;
    const float half = (float)state->mask_size * 0.5f;
    float vx[M3_SHAPE_POINTS];
    float vy[M3_SHAPE_POINTS];
    for (unsigned i = 0U; i < M3_SHAPE_POINTS; ++i) {
        const float angle = (float)i * step;
        const float factor =
            m3_lerp(shape_boundary(from, angle), shape_boundary(to, angle), amount);
        const float r = radius * factor;
        const float px = r * cosf(angle);
        const float py = r * sinf(angle);
        state->points[i] = (lv_point_precise_t){
            .x = (lv_value_precise_t)lroundf(px),
            .y = (lv_value_precise_t)lroundf(py),
        };
        vx[i] = half + px * state->rotation_cos - py * state->rotation_sin;
        vy[i] = half + px * state->rotation_sin + py * state->rotation_cos;
    }
    if (state->mask != NULL && state->scanline != NULL) {
        rasterize_mask(state, vx, vy);
    }
    lv_obj_invalidate(state->root);
}

static void draw_shape(lv_event_t *event) {
    const m3_tpl_loading_indicator_state_t *state = lv_event_get_user_data(event);
    if (state->mask == NULL || state->root == NULL) {
        return;
    }
    lv_layer_t *layer = lv_event_get_layer(event);
    lv_area_t bounds;
    lv_obj_get_coords(state->root, &bounds);
    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.base.layer = layer;
    image.src = &state->image;
    image.recolor = state->cfg.variant == M3_LOADING_INDICATOR_CONTAINED
                        ? state->ctx->colors.on_primary_container
                        : state->ctx->colors.primary;
    image.recolor_opa = LV_OPA_COVER;
    image.opa = LV_OPA_COVER;
    lv_draw_image(layer, &image, &bounds);
}

static void release_clock(m3_tpl_loading_indicator_state_t *state) {
    if (state->clock != NULL) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
}

static void release_mask(m3_tpl_loading_indicator_state_t *state) {
    if (state->mask != NULL) {
        lv_free(state->mask);
        state->mask = NULL;
    }
    if (state->scanline != NULL) {
        lv_free(state->scanline);
        state->scanline = NULL;
    }
    state->mask_size = 0;
    state->mask_stride = 0;
    state->image = (lv_image_dsc_t){0};
}

static bool allocate_mask(m3_tpl_loading_indicator_state_t *state) {
    const int32_t size = m3_dp(state->ctx->density, CONTAINER_DP);
    const uint32_t stride = lv_draw_buf_width_to_stride((uint32_t)size, LV_COLOR_FORMAT_A8);
    if (size <= 0 || stride == 0U) {
        return false;
    }
    const size_t pixels_bytes = (size_t)stride * (size_t)size;
    uint8_t *pixels = lv_malloc(pixels_bytes);
    uint16_t *scanline = lv_malloc((size_t)size * sizeof(uint16_t));
    if (pixels == NULL || scanline == NULL) {
        if (pixels != NULL) {
            lv_free(pixels);
        }
        if (scanline != NULL) {
            lv_free(scanline);
        }
        return false;
    }
    lv_memset(pixels, (uint8_t)0U, pixels_bytes);
    state->mask = pixels;
    state->scanline = scanline;
    state->mask_size = size;
    state->mask_stride = (int32_t)stride;
    state->image = (lv_image_dsc_t){
        .header =
            {
                .magic = (uint8_t)LV_IMAGE_HEADER_MAGIC,
                .cf = (uint8_t)LV_COLOR_FORMAT_A8,
                .flags = (uint16_t)0U,
                .w = (uint16_t)size,
                .h = (uint16_t)size,
                .stride = (uint16_t)stride,
            },
        .data_size = (uint32_t)pixels_bytes,
        .data = pixels,
    };
    return true;
}

static void advance(lv_timer_t *timer) {
    m3_tpl_loading_indicator_state_t *state = lv_timer_get_user_data(timer);
    const uint32_t now = lv_tick_get();
    const uint32_t elapsed = now - state->last_tick;
    state->last_tick = now;
    state->phase = (state->phase + elapsed % CYCLE_MS) % CYCLE_MS;
    update_shape(state);
}

static void root_deleted(lv_event_t *event) {
    m3_tpl_loading_indicator_state_t *state = lv_event_get_user_data(event);
    release_clock(state);
    release_mask(state);
    state->root = NULL;
    state->ctx = NULL;
    state->phase = 0U;
}

lv_obj_t *m3_tpl_loading_indicator_create(lv_obj_t *parent, const m3_context_t *ctx,
                                          m3_tpl_loading_indicator_state_t *state,
                                          const m3_tpl_loading_indicator_cfg_t *cfg) {
    *state = (m3_tpl_loading_indicator_state_t){.ctx = ctx, .root = m3_box(parent)};
    if (state->root == NULL) {
        return NULL;
    }

    lv_obj_set_clickable(state->root, false);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_style_radius(state->root, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_add_event_cb(state->root, root_deleted, LV_EVENT_DELETE, state);
    lv_obj_add_event_cb(state->root, draw_shape, LV_EVENT_DRAW_MAIN, state);
    if (!allocate_mask(state)) {
        lv_obj_delete(state->root);
        return NULL;
    }
    m3_tpl_loading_indicator_sync(state, cfg);
    return state->root;
}

void m3_tpl_loading_indicator_sync(m3_tpl_loading_indicator_state_t *state,
                                   const m3_tpl_loading_indicator_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }

    state->cfg = *cfg;
    const int32_t size = m3_dp(state->ctx->density, CONTAINER_DP);
    lv_obj_set_size(state->root, size, size);
    const bool contained = cfg->variant == M3_LOADING_INDICATOR_CONTAINED;
    lv_obj_set_style_bg_color(state->root, state->ctx->colors.primary_container, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->root, contained ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_MAIN);

    if (cfg->reduced_motion || state->ctx->motion == M3_REDUCED) {
        release_clock(state);
        state->phase = 0U;
    } else if (state->clock == NULL) {
        state->last_tick = lv_tick_get();
        state->clock = lv_timer_create(advance, FRAME_MS, state);
    }
    update_shape(state);
}

void m3_tpl_loading_indicator_destroy(m3_tpl_loading_indicator_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

static void free_preview(lv_event_t *event) {
    lv_free(lv_event_get_user_data(event));
}

static void preview_row(lv_obj_t *stage, const m3_context_t *ctx, const char *caption,
                        m3_tpl_loading_indicator_cfg_t cfg) {
    m3_tpl_loading_indicator_state_t *state = lv_malloc(sizeof(*state));
    if (state == NULL) {
        return;
    }

    lv_obj_t *row = m3_box(stage);
    lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, m3_dp(ctx->density, 16), LV_PART_MAIN);

    lv_obj_t *indicator = m3_tpl_loading_indicator_create(row, ctx, state, &cfg);
    if (indicator == NULL) {
        lv_obj_delete(row);
        lv_free(state);
        return;
    }

    lv_obj_add_event_cb(indicator, free_preview, LV_EVENT_DELETE, state);
    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, caption);
    m3_type_apply(label, ctx->density, M3_BODY_MEDIUM, false);
    lv_obj_set_style_text_color(label, ctx->colors.on_surface, LV_PART_MAIN);
}

void m3_tpl_loading_indicator_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    preview_row(stage, ctx, "Plain", (m3_tpl_loading_indicator_cfg_t){0});
    preview_row(stage, ctx, "Contained",
                (m3_tpl_loading_indicator_cfg_t){.variant = M3_LOADING_INDICATOR_CONTAINED});
    preview_row(stage, ctx, "Reduced motion",
                (m3_tpl_loading_indicator_cfg_t){
                    .variant = M3_LOADING_INDICATOR_CONTAINED,
                    .reduced_motion = true,
                });
}
