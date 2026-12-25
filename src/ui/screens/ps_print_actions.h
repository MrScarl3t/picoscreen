/*
 * Purpose: Shared Print/USB file actions, gating, metadata, media cards, delete confirmation.
 * Ownership: Module owns one static pending delete path; widgets are caller-owned.
 * Threading: Single UI thread only; callbacks fire from LVGL events.
 * Lifetime: Static bounded path lives until confirm/close; no heap state retained.
 * Related: ui/screens/ps_print_files.c, ps_print_usb.c, ui/ps_ui_intent.h
 */
#ifndef PS_PRINT_ACTIONS_H
#define PS_PRINT_ACTIONS_H

#include <stdbool.h>
#include <stddef.h>

#include "ui/ps_ui_types.h"
#include "ui/ps_ui_util.h"
#include "ui/widgets/ps_ui_widgets.h"

/* Builds "<root>/<relative>" after stripping leading '/' and a duplicate root prefix. */
bool ps_print_action_path(char *out, size_t cap, const char *root, const char *relative);
/* Builds root-prefixed "usb/<rel>" and "gcodes/<rel>" from one USB entry path. */
bool ps_print_action_copy_paths(char *source, size_t source_cap, char *dest, size_t dest_cap,
                                const char *relative);
bool ps_print_action_is_gcode(const char *path);
/* Live link, control permission, and fresh state (not stale). */
bool ps_print_action_can_control(const ps_ui_model *model);
/* Shared start eligibility: control, virtual SD card, idle, and a G-code target. */
bool ps_print_action_can_start(const ps_ui_model *model, const char *path);
/* Shared queue eligibility: control, queue capability, idle, and a G-code target. */
bool ps_print_action_can_queue(const ps_ui_model *model, const char *path);
/* Control is enabled, link is online, and deletion state is idle (not printing/paused). */
bool ps_print_action_can_delete(const ps_ui_model *model);
/* Control is enabled and link is online; copy is allowed even during a print. */
bool ps_print_action_can_copy(const ps_ui_model *model);
/* Control is enabled, link is online, and no active/paused print owns the drive. */
bool ps_print_action_can_eject(const ps_ui_model *model);
/* Compact action button with a single-line 10 px label; caller sizes and binds it. */
lv_obj_t *ps_print_action_button(lv_obj_t *parent, const char *label,
                                 ps_ui_m3_button_variant_t variant);
/* Same compact button with fixed size and a 4 px extended click target. */
lv_obj_t *ps_print_action_sized_button(lv_obj_t *parent, const char *label,
                                       ps_ui_m3_button_variant_t variant, int32_t width,
                                       int32_t height);
/* Shows the "Delete file?" confirmation and submits a pre-confirmed delete intent. */
void ps_print_action_confirm_delete(const char *relative_path, const char *display_name);
/* Creates the shared M3 media card: surface-container, outline hairline, 16 px radius. */
ps_card_parts ps_print_media_card(lv_obj_t *parent, int32_t inset);
/* Makes every descendant non-clickable and bubble taps to the enclosing tile card. */
void ps_print_media_bind(lv_obj_t *root);
/* Formats duration, grams, material, and size (or "Ready to print") for a UI file. */
void ps_print_action_meta_text(const ps_ui_file *file, char *out, size_t cap);

#endif /* PS_PRINT_ACTIONS_H */
