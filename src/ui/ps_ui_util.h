/*
 * Purpose: Shared non-screen helpers so screens never call raw LVGL style APIs.
 * Ownership: Helpers create children of the caller's parent; caller owns the tree.
 * Threading: Single UI thread only.
 * Lifetime: Returns borrowed LVGL objects; no module state.
 * Related: ui/screens, ui/ps_ui_m3.h
 */
#ifndef PS_UI_UTIL_H
#define PS_UI_UTIL_H

#include <stddef.h>
#include <stdint.h>

#include "config/ps_modules.h"
#include "core/ps_thumb_cache.h"
#include "ui/ps_ui_m3.h"
#include "ui/ps_ui_types.h"
#include "ui/widgets/ps_ui_button.h"
#include "ui/widgets/ps_ui_card.h"

#include "lvgl.h"

typedef struct ps_card_parts {
    lv_obj_t *card;
    lv_obj_t *header;
    lv_obj_t *body;
    lv_obj_t *footer;
} ps_card_parts;

/* Containers with transparent background and no border/padding. */
lv_obj_t *ps_ui_row(lv_obj_t *parent);
lv_obj_t *ps_ui_col(lv_obj_t *parent);
/* Timer owners must call ps_ui_timer_delete, including during object teardown. */
lv_timer_t *ps_ui_timer_create(lv_timer_cb_t cb, uint32_t period, void *user_data);
void ps_ui_timer_delete(lv_timer_t *timer);
void ps_overlay_stop_timer(lv_timer_t **timer);
lv_obj_t *ps_overlay_create_root(lv_obj_t *layer);
void ps_modal_close_cb(lv_event_t *event);
lv_obj_t *ps_ui_empty_state(lv_obj_t *parent, const char *text);
void ps_ui_timers_set_dark(bool dark);
void ps_ui_label_set_if_changed(lv_obj_t *label, const char *text);

void ps_ui_transparent(lv_obj_t *obj);
void ps_ui_pad(lv_obj_t *obj, int32_t all, int32_t row_gap, int32_t col_gap);
void ps_ui_pad_horizontal(lv_obj_t *obj, int32_t padding);

/* Reserves the active vertical scrollbar's track before child geometry is measured. */
void ps_ui_scrollbar_gutter(lv_obj_t *obj);

/* Sets a minimum height without fixing the object's final size. */
void ps_ui_min_height(lv_obj_t *obj, int32_t height);

/* Card with a title and a body slot ready for content. */
ps_card_parts ps_ui_card(lv_obj_t *parent, const char *title, ps_ui_m3_card_variant_t variant);

/* Lets the body expand inside cards with a fixed or growing height. */
typedef enum {
    PS_UI_CARD_COMPACT,
    PS_UI_CARD_TIGHT,
    PS_UI_CARD_TILE,
    PS_UI_CARD_HOME,
    PS_UI_CARD_WIDE,
    PS_UI_CARD_FLUSH,
} ps_ui_card_insets;

void ps_ui_pad_media_card(const ps_card_parts *card, int32_t inset);
void ps_ui_card_inset(const ps_card_parts *card, ps_ui_card_insets insets);
ps_card_parts ps_ui_card_std(lv_obj_t *parent, const char *title, ps_ui_m3_card_variant_t variant);
lv_obj_t *ps_ui_tab_bar(lv_obj_t *parent, const char *const *labels, uint32_t count,
                        uint32_t active, lv_event_cb_t clicked);
lv_obj_t *ps_ui_toolbar_row(lv_obj_t *parent);
lv_obj_t *ps_ui_section_header(lv_obj_t *parent, const char *title, const char *action,
                               lv_event_cb_t clicked, void *user_data);
lv_obj_t *ps_ui_kv_row(lv_obj_t *parent, const char *key, const char *value);
lv_obj_t *ps_ui_action_button(lv_obj_t *parent, const char *label,
                              ps_ui_m3_button_variant_t variant, bool disabled,
                              lv_event_cb_t clicked, void *user_data);
lv_obj_t *ps_ui_stat_bar_row(lv_obj_t *parent, const char *label, const char *value,
                             int32_t percent);
void ps_ui_card_fill(ps_card_parts *parts);

/* Labels bound to int/string subjects (LVGL observers auto-detach with the label). */
lv_obj_t *ps_ui_label(lv_obj_t *parent, const char *text, ps_ui_m3_text_role_t text_role,
                      ps_ui_m3_role_t color_role);
lv_obj_t *ps_ui_bind_int(lv_obj_t *parent, lv_subject_t *subject, const char *fmt,
                         ps_ui_m3_text_role_t text_role, ps_ui_m3_role_t color_role);
lv_obj_t *ps_ui_bind_str(lv_obj_t *parent, lv_subject_t *subject, ps_ui_m3_text_role_t text_role,
                         ps_ui_m3_role_t color_role);
/* Binds a temperature label: negative/unavailable subjects render "--", else "%d°". */
void ps_ui_bind_temp_label(lv_obj_t *label, lv_subject_t *subject);
lv_obj_t *ps_ui_bind_temp(lv_obj_t *parent, lv_subject_t *subject, ps_ui_m3_text_role_t text_role,
                          ps_ui_m3_role_t color_role);

/* Small uppercase caption used above tile values. */
lv_obj_t *ps_ui_caption(lv_obj_t *parent, const char *text, ps_ui_m3_role_t color_role);

/* Forces a label to a single clipped line with centered alignment. */
void ps_ui_text_center(lv_obj_t *obj);

/* Applies token colours, 48 px height, and placeholder contrast to a textarea. */
void ps_ui_input_style(lv_obj_t *textarea);

/* Small square button for steppers: clears the 64 px minimum and horizontal padding. */
void ps_ui_compact_button(lv_obj_t *button, int32_t size);

/* Compact viewport density: 14 px font, 32-36 px controls. */
void ps_ui_dense(lv_obj_t *obj);

/* Explicit bitmap font for compact labels; maps Montserrat through the active typeface family. */
void ps_ui_text_font(lv_obj_t *obj, const lv_font_t *font);

/* Keeps a button's label on one line and centred. */
void ps_ui_button_fit(lv_obj_t *button);

/* Small filled circle in a token role colour (legend dot / colour swatch). */
lv_obj_t *ps_ui_dot(lv_obj_t *parent, ps_ui_m3_role_t role, int32_t size);
/* Circle filled with a spool filament RGB colour (0xRRGGBB, 0 = neutral outline). */
void ps_ui_color_swatch_set(lv_obj_t *swatch, uint32_t rgb);
lv_obj_t *ps_ui_color_swatch(lv_obj_t *parent, uint32_t rgb, int32_t size);
void ps_ui_single_line(lv_obj_t *label);

/* Ellipsises to the available width so long names never clip mid-glyph. */
void ps_ui_fit(lv_obj_t *label);

/* Isometric cube glyph for gcode previews (sized square, transparent background). */
lv_obj_t *ps_ui_cube(lv_obj_t *parent, int32_t size);

/* Segmented pill row (30 px) with exactly one active chip; callback user_data is the index. */
lv_obj_t *ps_ui_segment(lv_obj_t *parent, const char *const *labels, uint32_t count,
                        uint32_t active, lv_event_cb_t cb);
/* Lightweight segmented option bar for dense settings pages (no tab timers/icons). */
lv_obj_t *ps_ui_option_bar(lv_obj_t *parent, const char *const *labels, uint32_t count,
                           uint32_t active, lv_event_cb_t cb);
/* Distribute the available width equally across the segment's choices. */
void ps_ui_segment_fill(lv_obj_t *bar);
/* Access an individual tab for event bindings and toggle its enabled state. */
lv_obj_t *ps_ui_segment_item(lv_obj_t *bar, uint32_t index);
void ps_ui_segment_set_disabled(lv_obj_t *bar, uint32_t index, bool disabled);
/* Select a tab and animate its indicator when motion is enabled. */
void ps_ui_segment_select(lv_obj_t *bar, uint32_t previous, uint32_t active);
/* Animate a newly displayed tab pane according to the model motion setting. */
void ps_ui_tab_transition(lv_obj_t *pane);

/* Content-width toolbar variant. Callback user_data is the tab index. */
lv_obj_t *ps_ui_segment_compact(lv_obj_t *parent, const char *const *labels, uint8_t count,
                                uint8_t selected, lv_event_cb_t cb);

/* Pill chip label with token colours (no click behaviour). */
lv_obj_t *ps_ui_chip(lv_obj_t *parent, const char *text, ps_ui_m3_role_t bg_role,
                     ps_ui_m3_role_t fg_role);
/* Small non-interactive text tag with a token-coloured container. */
lv_obj_t *ps_ui_text_tag(lv_obj_t *parent, const char *text, ps_ui_m3_role_t bg_role,
                         ps_ui_m3_role_t fg_role);
/* Material status dot or count. The widget owns its template state. */
lv_obj_t *ps_ui_status_badge(lv_obj_t *parent, bool dot, uint32_t count);

/* Module guards: a zero mask means "unspecified" and keeps the module enabled. */
bool ps_ui_module_enabled(const ps_ui_model *model, ps_module_id id);
bool ps_ui_queue_available(const ps_ui_model *model);
bool ps_ui_history_available(const ps_ui_model *model);

/* Shared bounded RGB565A8 thumbnail cache (initialised lazily on first use). */
ps_thumb_cache *ps_ui_thumb_cache(void);

/* Rounded single-row box with role background and optional outline. */
lv_obj_t *ps_ui_surface_box(lv_obj_t *parent, int32_t height, ps_ui_m3_role_t bg, bool outline);
/* Template-backed divider, surface container, and compact key-value list row. */
lv_obj_t *ps_ui_m3_divider(lv_obj_t *parent, bool vertical, float inset_dp);
lv_obj_t *ps_ui_m3_surface(lv_obj_t *parent, ps_ui_m3_role_t bg, int32_t radius_dp,
                           int32_t padding_dp, bool outlined);
lv_obj_t *ps_ui_m3_kv_item(lv_obj_t *parent, const char *key, const char *value);

/* Thumbnail image from the shared cache, or a monochrome file icon fallback. */
lv_obj_t *ps_ui_thumb(lv_obj_t *parent, const char *key, int32_t size);
void ps_ui_job_thumb_key(char *key, size_t capacity, const char *host, uint16_t port,
                         const char *filename);
/* Centred contain thumbnail, or NULL when the cached image cannot be shown. */
lv_obj_t *ps_ui_thumb_image_box(lv_obj_t *parent, const char *key, int32_t width, int32_t height);
/* Arbitrary width x height centred contain thumbnail; empty key falls back to a cube. */
lv_obj_t *ps_ui_thumb_box(lv_obj_t *parent, const char *key, int32_t width, int32_t height);
/* Finished part thumbnail with a tier- and setting-gated active layer reveal. */
lv_obj_t *ps_ui_print_preview(lv_obj_t *parent, const ps_ui_model *model, int32_t size);

/* Shared M3 accent seed presets mirrored by the reference palette swatches. */
typedef struct ps_seed_preset {
    const char *name;
    uint8_t r;
    uint8_t g;
    uint8_t b;
} ps_seed_preset;
const ps_seed_preset *ps_ui_seed_presets(size_t *count);

#endif /* PS_UI_UTIL_H */
