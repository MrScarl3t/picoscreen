/*
 * Purpose: 5-point touch calibration overlay fitting raw device bounds to screen pixels.
 * Ownership: Overlay root and bounded sample state live on ps_ui_layer(); callers only query/feed.
 * Thread/reentrancy: Single UI thread only; feed is driven by the app touch dispatch path.
 * Allocation/lifetime: No heap; delete callback resets statics so layer clean is safe.
 * Related: ui/ps_ui.h, ui/ps_ui_intent.h, ui/screens/ps_system_display.c, tests/test_ui.c
 */
#ifndef PS_CALIBRATION_H
#define PS_CALIBRATION_H

#include <stdbool.h>
#include <stdint.h>

/* Opens/replaces the full-screen overlay; Cancel closes without saving. */
void ps_calibration_open(void);
/* Removes the overlay and clears progress; safe when already inactive. */
void ps_calibration_close(void);
/* True while the overlay is mounted on ps_ui_layer(). */
bool ps_calibration_active(void);
/* Feeds raw unrotated device coordinates; samples on press edge only.
 * Targets (TL, TR, BR, BL, center) use percentages 15/85/85/15/50 in x and
 * 15/15/85/85/50 in y with lx = (layer_w - 1) * pct / 100 and ly likewise.
 * Rotation 90/180/270 maps logical targets to unrotated physical coordinates
 * before the least-squares raw min/max fit and config save. */
void ps_calibration_feed(int32_t raw_x, int32_t raw_y, bool pressed);

#endif /* PS_CALIBRATION_H */
