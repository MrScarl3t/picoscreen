#include "m3_tpl_pull_to_refresh.h"

#include <math.h>

enum {
    SLOP_DP = 8,
    TRIGGER_DP = 80,
    MAX_PULL_DP = 96,
    INDICATOR_DP = 48,
    SHAPE_DP = 38,
    REST_INSET_DP = 12,
    MAX_INSET_DP = 24,
    FRAME_MS = 16,
    SEGMENT_MS = 600,
    CYCLE_MS = SEGMENT_MS * M3_SHAPE_COUNT,
    SETTLE_MS = 150,
    SPRING_STEP_MS = 32,
    SUBSAMPLES = 4,
    SUBPIXEL_COVER = 64,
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

    const float settle = (float)(elapsed - (SEGMENT_MS - SETTLE_MS)) / (float)SETTLE_MS;
    return m3_lerp(position, 1.0f, settle * settle * (3.0f - 2.0f * settle));
}

static float shape_boundary(unsigned shape, float angle) {
    switch (shape % M3_SHAPE_COUNT) {
    case 0:
        return 0.84f + 0.16f * cosf(8.0f * angle);
    case 1:
        return 0.78f + 0.22f * cosf(9.0f * angle);
    case 2: {
        const float sector = 6.28318530718f / 5.0f;
        const float local = fmodf(angle + 0.5f * sector, sector) - 0.5f * sector;
        return cosf(3.14159265359f / 5.0f) / cosf(local);
    }
    case 3: {
        const float c = fabsf(cosf(angle));
        const float s = fabsf(sinf(angle)) / 0.58f;
        const float c2 = c * c;
        const float s2 = s * s;
        return 1.0f / sqrtf(sqrtf(c2 * c2 + s2 * s2));
    }
    case 4:
        return 0.68f + 0.32f * fabsf(cosf(4.0f * angle));
    case 5:
        return 0.70f + 0.30f * cosf(4.0f * angle);
    default: {
        const float c = cosf(angle);
        const float s = sinf(angle);
        return 1.0f / sqrtf(c * c + (s * s) / (0.66f * 0.66f));
    }
    }
}

static void rasterize_mask(m3_tpl_pull_to_refresh_state_t *state, const float *vx,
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

static void release_mask(m3_tpl_pull_to_refresh_state_t *state) {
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

static bool allocate_mask(m3_tpl_pull_to_refresh_state_t *state) {
    const int32_t size = m3_dp(state->ctx->density, INDICATOR_DP);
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

static void draw_arrow(lv_layer_t *layer, const m3_tpl_pull_to_refresh_state_t *state, int32_t x,
                       int32_t y) {
    const m3_density_t d = state->ctx->density;
    const int32_t reach = m3_dp(d, 9);
    const int32_t wing = m3_dp(d, 6);
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color =
        state->armed ? state->ctx->colors.on_primary_container : state->ctx->colors.primary;
    line.width = m3_dp(d, 2);
    line.p1 = (lv_point_precise_t){(lv_value_precise_t)x, (lv_value_precise_t)(y - reach)};
    line.p2 = (lv_point_precise_t){(lv_value_precise_t)x, (lv_value_precise_t)(y + reach)};
    lv_draw_line(layer, &line);
    line.p1 = (lv_point_precise_t){(lv_value_precise_t)(x - wing),
                                   (lv_value_precise_t)(y + reach - wing)};
    lv_draw_line(layer, &line);
    line.p1.x = (lv_value_precise_t)(x + wing);
    lv_draw_line(layer, &line);
}

static void draw_loading(lv_layer_t *layer, m3_tpl_pull_to_refresh_state_t *state,
                         const lv_area_t *bounds) {
    if (state->mask == NULL || state->scanline == NULL) {
        return;
    }
    const uint32_t phase = state->clock != NULL ? lv_tick_elaps(state->started_at) % CYCLE_MS : 0U;
    const unsigned from = phase / SEGMENT_MS;
    const unsigned to = (from + 1U) % M3_SHAPE_COUNT;
    const float amount = morph_amount(phase % SEGMENT_MS, state->ctx->motion);
    const float radius = (float)m3_dp(state->ctx->density, SHAPE_DP) * 0.5f;
    const float angle = 6.28318530718f * (float)phase / (float)CYCLE_MS;
    const float cosine = cosf(angle);
    const float sine = sinf(angle);
    const float step = 6.28318530718f / (float)M3_SHAPE_POINTS;
    const float half = (float)state->mask_size * 0.5f;
    float vx[M3_SHAPE_POINTS];
    float vy[M3_SHAPE_POINTS];
    for (unsigned i = 0U; i < M3_SHAPE_POINTS; ++i) {
        const float theta = (float)i * step;
        const float factor =
            m3_lerp(shape_boundary(from, theta), shape_boundary(to, theta), amount);
        const float r = radius * factor;
        const float px = r * cosf(theta);
        const float py = r * sinf(theta);
        vx[i] = half + px * cosine - py * sine;
        vy[i] = half + px * sine + py * cosine;
    }
    rasterize_mask(state, vx, vy);

    lv_draw_image_dsc_t image;
    lv_draw_image_dsc_init(&image);
    image.base.layer = layer;
    image.src = &state->image;
    image.recolor = state->ctx->colors.on_primary_container;
    image.recolor_opa = LV_OPA_COVER;
    image.opa = LV_OPA_COVER;
    lv_draw_image(layer, &image, bounds);
}

static void draw_indicator(lv_event_t *event) {
    m3_tpl_pull_to_refresh_state_t *state = lv_event_get_user_data(event);
    if (state->custom_indicator) {
        return;
    }
    lv_layer_t *layer = lv_event_get_param(event);
    lv_area_t bounds;
    lv_obj_get_coords(state->indicator, &bounds);
    if (state->cfg.refreshing) {
        draw_loading(layer, state, &bounds);
    } else {
        const int32_t x = bounds.x1 + lv_area_get_width(&bounds) / 2;
        const int32_t y = bounds.y1 + lv_area_get_height(&bounds) / 2;
        draw_arrow(layer, state, x, y);
    }
}

static void tick_indicator(lv_timer_t *timer) {
    const m3_tpl_pull_to_refresh_state_t *state = lv_timer_get_user_data(timer);
    lv_obj_invalidate(state->indicator);
}

static void stop_clock(m3_tpl_pull_to_refresh_state_t *state) {
    if (state->clock != NULL) {
        lv_timer_delete(state->clock);
        state->clock = NULL;
    }
}

static void sync_indicator(m3_tpl_pull_to_refresh_state_t *state, bool replace_child) {
    if (replace_child) {
        lv_obj_clean(state->indicator);
        state->custom_indicator = false;
        if (state->cfg.refreshing && state->cfg.create_indicator != NULL) {
            lv_obj_t *child = state->cfg.create_indicator(state->indicator, state->ctx,
                                                          state->cfg.indicator_user);
            if (child != NULL) {
                lv_obj_center(child);
                state->custom_indicator = true;
            }
        }
    }
    if (!state->cfg.refreshing || state->custom_indicator || state->ctx->motion == M3_REDUCED) {
        stop_clock(state);
    } else if (state->clock == NULL) {
        state->started_at = lv_tick_get();
        state->clock = lv_timer_create(tick_indicator, FRAME_MS, state);
    }
}

static void render_indicator(const m3_tpl_pull_to_refresh_state_t *state) {
    const bool refreshing = state->cfg.refreshing;
    const bool visible = refreshing || (state->dragging && state->travel > 0);
    lv_obj_set_hidden(state->indicator, !visible);
    if (!visible) {
        return;
    }

    const m3_density_t d = state->ctx->density;
    const int32_t inset = m3_dp(d, REST_INSET_DP);
    int32_t y = inset;
    if (!refreshing) {
        const int32_t size = m3_dp(d, INDICATOR_DP);
        const int32_t limit = m3_dp(d, MAX_INSET_DP);
        const int32_t threshold = m3_dp(d, TRIGGER_DP);
        y = (int32_t)((int64_t)state->travel * (size + (int64_t)inset) / threshold) - size;
        if (y > limit) {
            y = limit;
        }
    }
    lv_obj_set_y(state->indicator, y);
    const m3_colors_t *colors = &state->ctx->colors;
    lv_obj_set_style_bg_color(state->indicator,
                              refreshing || state->armed ? colors->primary_container
                                                         : colors->surface_container_high,
                              LV_PART_MAIN);
    lv_obj_invalidate(state->indicator);
}

static void clear_pull(m3_tpl_pull_to_refresh_state_t *state) {
    if (state->pointer != NULL) {
        lv_obj_set_scrollable(state->root, true);
    }
    state->pointer = NULL;
    state->travel = 0;
    state->dragging = false;
    state->armed = false;
}

static void start_pull(m3_tpl_pull_to_refresh_state_t *state, lv_indev_t *pointer) {
    if (state->pointer != NULL || state->cfg.disabled || state->cfg.refreshing ||
        state->cfg.refresh == NULL || lv_obj_get_scroll_y(state->root) != 0) {
        return;
    }
    state->pointer = pointer;
    lv_indev_get_point(pointer, &state->origin);
    /* Hold the viewport at the top until the pointer chooses a direction. */
    lv_obj_set_scrollable(state->root, false);
}

static void track_pull(m3_tpl_pull_to_refresh_state_t *state, lv_indev_t *pointer) {
    lv_point_t point;
    lv_indev_get_point(pointer, &point);
    const int64_t dx = (int64_t)point.x - state->origin.x;
    const int64_t dy = (int64_t)point.y - state->origin.y;
    const int64_t sideways = dx < 0 ? -dx : dx;
    const m3_density_t d = state->ctx->density;
    if (!state->dragging) {
        const int32_t slop = m3_dp(d, SLOP_DP);
        if (sideways < slop && dy < slop && dy > -slop) {
            return;
        }
        if (dy < slop || dy <= sideways) {
            clear_pull(state);
            return;
        }
        state->dragging = true;
    }

    const int32_t limit = m3_dp(d, MAX_PULL_DP);
    state->travel = dy > limit ? limit : dy > 0 ? (int32_t)dy : 0;
    state->armed = state->travel >= m3_dp(d, TRIGGER_DP);
    render_indicator(state);
}

static void release_pull(m3_tpl_pull_to_refresh_state_t *state) {
    const bool armed = state->armed;
    clear_pull(state);
    if (armed) {
        m3_tpl_pull_to_refresh_cfg_t cfg = state->cfg;
        cfg.refreshing = true;
        m3_tpl_pull_to_refresh_sync(state, &cfg);
        cfg.refresh(cfg.user);
    } else {
        render_indicator(state);
    }
}

static void viewport_event(lv_event_t *event) {
    m3_tpl_pull_to_refresh_state_t *state = lv_event_get_user_data(event);
    if (lv_event_get_target(event) != state->root) {
        return;
    }
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) {
        lv_obj_remove_event_cb(state->root, viewport_event);
        stop_clock(state);
        release_mask(state);
        *state = (m3_tpl_pull_to_refresh_state_t){0};
        return;
    }
    if (code == LV_EVENT_PRESS_LOST || code == LV_EVENT_INDEV_RESET || code == LV_EVENT_SCROLL) {
        if (state->pointer != NULL &&
            (code == LV_EVENT_PRESS_LOST ||
             (code == LV_EVENT_INDEV_RESET && lv_event_get_param(event) == state->pointer) ||
             (code == LV_EVENT_SCROLL && lv_obj_get_scroll_y(state->root) != 0))) {
            clear_pull(state);
            render_indicator(state);
        }
        return;
    }

    lv_indev_t *pointer = lv_indev_active();
    if (pointer == NULL || lv_indev_get_type(pointer) != LV_INDEV_TYPE_POINTER) {
        return;
    }
    if (code == LV_EVENT_PRESSED) {
        start_pull(state, pointer);
    } else if (pointer == state->pointer) {
        if (code == LV_EVENT_PRESSING) {
            track_pull(state, pointer);
        } else if (code == LV_EVENT_RELEASED) {
            release_pull(state);
        }
    }
}

lv_obj_t *m3_tpl_pull_to_refresh_create(lv_obj_t *parent, const m3_context_t *ctx,
                                        m3_tpl_pull_to_refresh_state_t *state,
                                        const m3_tpl_pull_to_refresh_cfg_t *cfg) {
    *state = (m3_tpl_pull_to_refresh_state_t){.ctx = ctx, .root = m3_box(parent)};
    if (state->root == NULL) {
        return NULL;
    }
    lv_obj_add_event_cb(state->root, viewport_event, LV_EVENT_ALL, state);
    state->content = m3_box(state->root);
    state->indicator = m3_box(state->root);
    if (state->content == NULL || state->indicator == NULL) {
        m3_tpl_pull_to_refresh_destroy(state);
        return NULL;
    }

    lv_obj_set_size(state->root, lv_pct(100), m3_dp(ctx->density, 160));
    lv_obj_set_clickable(state->root, true);
    lv_obj_set_click_focusable(state->root, false);
    lv_obj_set_press_lock(state->root, true);
    lv_obj_set_scrollable(state->root, true);
    lv_obj_set_scroll_dir(state->root, LV_DIR_VER);
    lv_obj_set_scroll_elastic(state->root, false);
    lv_obj_set_scroll_chain_ver(state->root, false);
    lv_obj_set_scrollbar_mode(state->root, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_clip_corner(state->root, true, LV_PART_MAIN);
    lv_obj_set_size(state->content, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_floating(state->indicator, true);
    lv_obj_set_click_focusable(state->indicator, false);
    lv_obj_set_style_bg_opa(state->indicator, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(state->indicator, ctx->colors.shadow, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(state->indicator, m3_dp(ctx->density, 6), LV_PART_MAIN);
    lv_obj_set_style_shadow_offset_y(state->indicator, m3_dp(ctx->density, 2), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(state->indicator, LV_OPA_30, LV_PART_MAIN);
    lv_obj_add_event_cb(state->indicator, draw_indicator, LV_EVENT_DRAW_MAIN, state);
    if (!allocate_mask(state)) {
        m3_tpl_pull_to_refresh_destroy(state);
        return NULL;
    }
    m3_tpl_pull_to_refresh_sync(state, cfg);
    return state->root;
}

void m3_tpl_pull_to_refresh_sync(m3_tpl_pull_to_refresh_state_t *state,
                                 const m3_tpl_pull_to_refresh_cfg_t *cfg) {
    if (state->root == NULL) {
        return;
    }
    const bool replace_child =
        state->cfg.refreshing != cfg->refreshing ||
        (cfg->refreshing && (state->cfg.create_indicator != cfg->create_indicator ||
                             state->cfg.indicator_user != cfg->indicator_user));
    if (cfg->refreshing || cfg->disabled || cfg->refresh == NULL) {
        clear_pull(state);
    }
    state->cfg = *cfg;
    const m3_density_t d = state->ctx->density;
    lv_obj_set_style_bg_color(state->root, state->ctx->colors.surface_container_low, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(state->root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(state->root, m3_dp(d, 16), LV_PART_MAIN);
    const int32_t size = m3_dp(d, INDICATOR_DP);
    lv_obj_set_size(state->indicator, size, size);
    lv_obj_set_style_radius(state->indicator, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_align(state->indicator, LV_ALIGN_TOP_MID, 0, 0);
    sync_indicator(state, replace_child);
    render_indicator(state);
}

void m3_tpl_pull_to_refresh_destroy(m3_tpl_pull_to_refresh_state_t *state) {
    if (state->root != NULL) {
        lv_obj_delete(state->root);
    }
}

typedef struct {
    m3_tpl_pull_to_refresh_state_t viewport;
    lv_obj_t *caption;
    lv_timer_t *completion;
} preview_t;

static void finish_preview(lv_timer_t *timer) {
    preview_t *preview = lv_timer_get_user_data(timer);
    lv_timer_delete(timer);
    preview->completion = NULL;
    m3_tpl_pull_to_refresh_cfg_t cfg = preview->viewport.cfg;
    cfg.refreshing = false;
    m3_tpl_pull_to_refresh_sync(&preview->viewport, &cfg);
    lv_label_set_text(preview->caption, "Pull down to refresh");
}

static void refresh_preview(void *user) {
    preview_t *preview = user;
    lv_label_set_text(preview->caption, "Refreshing");
    preview->completion = lv_timer_create(finish_preview, 950, preview);
    if (preview->completion == NULL) {
        m3_tpl_pull_to_refresh_cfg_t cfg = preview->viewport.cfg;
        cfg.refreshing = false;
        m3_tpl_pull_to_refresh_sync(&preview->viewport, &cfg);
        lv_label_set_text(preview->caption, "Pull down to refresh");
    }
}

static void free_preview(lv_event_t *event) {
    if (lv_event_get_target(event) != lv_event_get_current_target(event)) {
        return;
    }
    preview_t *preview = lv_event_get_user_data(event);
    if (preview->completion != NULL) {
        lv_timer_delete(preview->completion);
    }
    lv_free(preview);
}

static void add_preview(lv_obj_t *stage, const m3_context_t *ctx, bool refreshing) {
    preview_t *preview = lv_malloc(sizeof(*preview));
    if (preview == NULL) {
        return;
    }
    *preview = (preview_t){0};
    lv_obj_t *group = m3_box(stage);
    lv_obj_set_size(group, lv_pct(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(group, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(group, m3_dp(ctx->density, 4), LV_PART_MAIN);
    preview->caption = lv_label_create(group);
    lv_label_set_text(preview->caption, "Pull down to refresh");
    m3_type_apply(preview->caption, ctx->density, M3_TITLE_MEDIUM, true);
    lv_obj_set_style_text_color(preview->caption, ctx->colors.on_surface, LV_PART_MAIN);

    const m3_tpl_pull_to_refresh_cfg_t cfg = {
        .refresh = refresh_preview, .user = preview, .refreshing = refreshing};
    lv_obj_t *root = m3_tpl_pull_to_refresh_create(group, ctx, &preview->viewport, &cfg);
    if (root == NULL) {
        lv_obj_delete(group);
        lv_free(preview);
        return;
    }
    lv_obj_add_event_cb(root, free_preview, LV_EVENT_DELETE, preview);
    lv_obj_set_height(root, m3_dp(ctx->density, 108));

    lv_obj_t *content = preview->viewport.content;
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(content, m3_dp(ctx->density, 16), LV_PART_MAIN);
    static const char *const items[] = {
        "Recent activity",
        "Shared files",
        "Saved searches",
        "Downloads",
    };
    for (size_t i = 0; i < sizeof(items) / sizeof(items[0]); ++i) {
        lv_obj_t *row = m3_box(content);
        lv_obj_set_size(row, lv_pct(100), m3_dp(ctx->density, 36));
        lv_obj_set_style_border_width(row, m3_dp(ctx->density, 1), LV_PART_MAIN);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, LV_PART_MAIN);
        lv_obj_set_style_border_color(row, ctx->colors.outline_variant, LV_PART_MAIN);
        lv_obj_t *label = lv_label_create(row);
        lv_obj_set_clickable(label, false);
        lv_label_set_text(label, items[i]);
        m3_type_apply(label, ctx->density, M3_BODY_MEDIUM, false);
        lv_obj_set_style_text_color(label, ctx->colors.on_surface, LV_PART_MAIN);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
    }
    if (refreshing) {
        refresh_preview(preview);
    }
}

void m3_tpl_pull_to_refresh_demo(lv_obj_t *stage, const m3_context_t *ctx) {
    add_preview(stage, ctx, false);
    add_preview(stage, ctx, true);
}
