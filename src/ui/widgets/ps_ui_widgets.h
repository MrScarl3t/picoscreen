/*
 * Purpose: first-party widget and token API umbrella for screens and tests.
 * Ownership: callers own returned LVGL objects; widgets own internal state.
 * Threading: single UI thread only; not reentrant.
 * Allocation/lifetime: LVGL tree owns widgets; state is freed on root deletion.
 * Related: ui/ps_ui_m3.h, ui/widgets, third_party/m3_factory/core/m3_core.h
 */
#ifndef PS_UI_WIDGETS_H
#define PS_UI_WIDGETS_H

#include "ui/ps_ui_m3.h"
#include "ui/widgets/ps_temp_dialog.h"
#include "ui/widgets/ps_ui_button.h"
#include "ui/widgets/ps_ui_card.h"
#include "ui/widgets/ps_ui_inputs.h"
#include "ui/widgets/ps_ui_modal.h"
#include "ui/widgets/ps_ui_nav.h"
#include "ui/widgets/ps_ui_viz.h"
#include "ui/widgets/ps_viz_mesh.h"
#include "ui/widgets/ps_viz_spool.h"

#endif /* PS_UI_WIDGETS_H */
