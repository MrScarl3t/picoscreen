/* Purpose: Material Symbols Outlined glyphs for LVGL image slots.
 * Ownership: Caller owns the image object. The atlas is immutable.
 * Threading: Apply glyphs on the LVGL display thread.
 * Lifetime: The image follows its parent. Atlas data has static lifetime.
 * Related: m3_dp.h and docs/material_symbols_subset.md.
 */
#ifndef M3_MATERIAL_SYMBOLS_SUBSET_H
#define M3_MATERIAL_SYMBOLS_SUBSET_H

#include "m3_dp.h"
#include <lvgl/lvgl.h>
#include <stdbool.h>

typedef enum {
    M3_MATERIAL_SYMBOL_SEARCH = 0,
    M3_MATERIAL_SYMBOL_MORE_VERT,
    M3_MATERIAL_SYMBOL_FILTER_LIST,
    M3_MATERIAL_SYMBOL_CHECK,
    M3_MATERIAL_SYMBOL_CLOSE,
    M3_MATERIAL_SYMBOL_ADD,
    M3_MATERIAL_SYMBOL_REMOVE,
    M3_MATERIAL_SYMBOL_MENU,
    M3_MATERIAL_SYMBOL_ARROW_BACK,
    M3_MATERIAL_SYMBOL_ARROW_FORWARD,
    M3_MATERIAL_SYMBOL_ARROW_DROP_DOWN,
    M3_MATERIAL_SYMBOL_ARROW_DROP_UP,
    M3_MATERIAL_SYMBOL_KEYBOARD_ARROW_DOWN,
    M3_MATERIAL_SYMBOL_KEYBOARD_ARROW_UP,
    M3_MATERIAL_SYMBOL_CHEVRON_LEFT,
    M3_MATERIAL_SYMBOL_CHEVRON_RIGHT,
    M3_MATERIAL_SYMBOL_HOME,
    M3_MATERIAL_SYMBOL_HOME_FILLED,
    M3_MATERIAL_SYMBOL_MAIL,
    M3_MATERIAL_SYMBOL_BOOKMARK,
    M3_MATERIAL_SYMBOL_ARCHIVE,
    M3_MATERIAL_SYMBOL_SETTINGS,
    M3_MATERIAL_SYMBOL_FOLDER,
    M3_MATERIAL_SYMBOL_UPLOAD,
    M3_MATERIAL_SYMBOL_DESCRIPTION,
    M3_MATERIAL_SYMBOL_EDIT,
    M3_MATERIAL_SYMBOL_CONTENT_COPY,
    M3_MATERIAL_SYMBOL_STAR,
    M3_MATERIAL_SYMBOL_STAR_FILLED,
    M3_MATERIAL_SYMBOL_LIST,
    M3_MATERIAL_SYMBOL_GRID_VIEW,
    M3_MATERIAL_SYMBOL_IMAGE,
    M3_MATERIAL_SYMBOL_DOWNLOAD,
    M3_MATERIAL_SYMBOL_WARNING,
    M3_MATERIAL_SYMBOL_VISIBILITY,
    M3_MATERIAL_SYMBOL_VISIBILITY_OFF,
    M3_MATERIAL_SYMBOL_EXPAND_MORE,
    M3_MATERIAL_SYMBOL_EXPAND_LESS,
    M3_MATERIAL_SYMBOL_BACKSPACE,
    M3_MATERIAL_SYMBOL_COUNT
} m3_material_symbol_t;

/* Standard slots: 24 dp slot with a ~20 dp live glyph; compact controls use
 * the 18 dp slot. Button sizes scale the live glyph through 24/28/32/40 dp. */
enum {
    M3_MATERIAL_SYMBOL_SLOT_DP = 24,
    M3_MATERIAL_SYMBOL_LIVE_DP = 20,
    M3_MATERIAL_SYMBOL_COMPACT_DP = 18,
    M3_MATERIAL_SYMBOL_GAP_DP = 8,
};

/* Apply a 24 dp glyph to an lv_image object. Pass a foreground color role.
 * A null image, invalid glyph, or unrepresentable size returns false without changes.
 */
bool m3_material_symbol_apply(lv_obj_t *image, m3_material_symbol_t glyph, m3_density_t density,
                              lv_color_t foreground);

/* Apply a glyph at an explicit dp size while preserving tint and image flags. */
bool m3_material_symbol_apply_sized(lv_obj_t *image, m3_material_symbol_t glyph,
                                    m3_density_t density, lv_color_t foreground, float size_dp);

/* Size the image's parent as an icon slot, apply the live glyph size and center it. */
bool m3_material_symbol_apply_in_slot(lv_obj_t *image, m3_material_symbol_t glyph,
                                      m3_density_t density, lv_color_t foreground, float slot_dp,
                                      float live_dp);

/* Configure an icon-label flex row with an 8 dp gap and vertical centering. */
void m3_icon_label_row_init(lv_obj_t *row, m3_density_t density);

#endif
