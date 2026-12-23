#include "ui/ps_shell.h"
#include "ui/ps_subjects.h"
#include "ui/ps_ui_internal.h"
#include "ui/screens/ps_console_terminal.h"
#include "ui/screens/ps_print_folders.h"
#include "ui/screens/ps_system_pages.h"
#include <string.h>
#if PS_TIER_ID >= 3
#include "ui/screens/ps_spools_filter.h"
#endif
#define PS_SCROLL_MAX 8
#define PS_UI_NAV_DEPTH 8
#define PS_UI_RETAP_MS 450u
typedef struct ps_scroll_snapshot {
    int32_t y[PS_SCROLL_MAX];
    uint8_t count;
    ps_console_direction console_direction;
} ps_scroll_snapshot;
typedef struct ps_tab_memory {
    int32_t subtab;
    bool subtab_valid;
    ps_scroll_snapshot scroll;
    bool scroll_valid;
} ps_tab_memory;
typedef struct ps_nav_frame {
    int32_t from_screen;
    int32_t from_subtab;
} ps_nav_frame;
typedef struct ps_retap_state {
    int32_t index;
    uint32_t tick;
    bool valid;
} ps_retap_state;
static ps_tab_memory s_tabs[PS_SCREEN_ID_COUNT];
static ps_nav_frame s_nav[PS_UI_NAV_DEPTH];
static int32_t s_nav_depth;
static bool s_nav_keep_next;
static ps_retap_state s_retap[PS_SCREEN_ID_COUNT];
static ps_scroll_snapshot s_pending_scroll;
static bool s_pending_scroll_valid;
static int32_t s_rendered_screen = -1;
static bool s_reset_scroll_on_rebuild;
static bool s_reset_scroll_on_refresh;
static void show_screen_internal(int32_t index, bool from_back);
static bool vertical_scrollable(lv_obj_t *obj) {
    if (!obj || !lv_obj_is_scrollable(obj) || lv_obj_get_child_count(obj) == 0)
        return false;
    return (lv_obj_get_scroll_dir(obj) & LV_DIR_VER) != 0 && !ps_console_terminal_follows(obj);
}
static void capture_scrolls(lv_obj_t *obj, ps_scroll_snapshot *snap) {
    if (!obj || !snap)
        return;
    if (vertical_scrollable(obj) && snap->count < PS_SCROLL_MAX)
        snap->y[snap->count++] = lv_obj_get_scroll_y(obj);
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        capture_scrolls(lv_obj_get_child(obj, (int32_t)i), snap);
}

static void restore_scrolls(lv_obj_t *obj, const ps_scroll_snapshot *snap, int32_t *index) {
    if (!obj || !snap || !index)
        return;
    if (vertical_scrollable(obj)) {
        if (*index < snap->count && snap->y[*index] != 0)
            lv_obj_scroll_to_y(obj, snap->y[*index], LV_ANIM_OFF);
        (*index)++;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(obj); i++)
        restore_scrolls(lv_obj_get_child(obj, (int32_t)i), snap, index);
}

static ps_scroll_snapshot capture_active_scroll(void) {
    ps_scroll_snapshot snap;
    memset(&snap, 0, sizeof(snap));
    lv_obj_t *content = ps_shell_content();
    if (!content)
        return snap;
    capture_scrolls(content, &snap);
    snap.console_direction = s_model.console_direction;
    return snap;
}

static int32_t default_subtab(int32_t screen) {
    return screen == PS_SCREEN_ID_system ? (int32_t)PS_SYS_COUNT : 0;
}

int32_t ps_ui_screen_subtab(int32_t screen) {
    if (screen < 0 || screen >= PS_SCREEN_ID_COUNT)
        return 0;
    if (!s_tabs[screen].subtab_valid)
        return default_subtab(screen);
    return s_tabs[screen].subtab;
}

void ps_ui_set_screen_subtab(int32_t screen, int32_t subtab) {
    if (screen < 0 || screen >= PS_SCREEN_ID_COUNT)
        return;
    s_tabs[screen].subtab = subtab;
    s_tabs[screen].subtab_valid = true;
}

static void reset_scroll_memory(void) {
    for (int32_t i = 0; i < PS_SCREEN_ID_COUNT; i++) {
        memset(&s_tabs[i].scroll, 0, sizeof(s_tabs[i].scroll));
        s_tabs[i].scroll_valid = false;
    }
    memset(&s_pending_scroll, 0, sizeof(s_pending_scroll));
    s_pending_scroll_valid = false;
    s_reset_scroll_on_refresh = false;
}

static void store_scroll(int32_t screen, const ps_scroll_snapshot *snap) {
    if (screen < 0 || screen >= PS_SCREEN_ID_COUNT || !snap)
        return;
    s_tabs[screen].scroll = *snap;
    s_tabs[screen].scroll_valid = snap->count > 0;
}

void ps_ui_nav_reset(void) {
    s_nav_depth = 0;
    s_nav_keep_next = false;
}

void ps_ui_nav_push(int32_t from_screen, int32_t from_subtab) {
    if (from_screen < 0 || from_screen >= PS_SCREEN_ID_COUNT)
        return;
    if (s_nav_depth >= PS_UI_NAV_DEPTH) {
        memmove(&s_nav[0], &s_nav[1], sizeof(s_nav[0]) * (PS_UI_NAV_DEPTH - 1));
        s_nav_depth = PS_UI_NAV_DEPTH - 1;
    }
    s_nav[s_nav_depth].from_screen = from_screen;
    s_nav[s_nav_depth].from_subtab = from_subtab;
    s_nav_depth++;
    s_nav_keep_next = true;
}

int32_t ps_ui_nav_depth(void) {
    return s_nav_depth;
}

bool ps_ui_nav_back(void) {
    ps_nav_frame frame;
    if (s_nav_depth <= 0)
        return false;
    s_nav_depth--;
    frame = s_nav[s_nav_depth];
    s_nav_keep_next = false;
    if (frame.from_screen < 0 || frame.from_screen >= ps_ui_screen_count())
        return false;
    ps_ui_set_screen_subtab(frame.from_screen, frame.from_subtab);
    show_screen_internal(frame.from_screen, true);
    return true;
}

void ps_ui_tab_root(int32_t screen) {
    if (screen < 0 || screen >= ps_ui_screen_count())
        return;
    ps_ui_set_screen_subtab(screen, default_subtab(screen));
    if (screen == PS_SCREEN_ID_print)
        ps_print_folders_sync(NULL);
#if PS_TIER_ID >= 3
    if (screen == PS_SCREEN_ID_spools)
        ps_spools_filter_reset();
#endif
    memset(&s_tabs[screen].scroll, 0, sizeof(s_tabs[screen].scroll));
    s_tabs[screen].scroll_valid = false;
    s_pending_scroll_valid = false;
    s_retap[screen].valid = false;
    ps_ui_nav_reset();
    if (s_model.active_screen != screen)
        return;
    s_reset_scroll_on_refresh = true;
    show_screen_internal(screen, true);
}

bool ps_ui_subtab_pressed(int32_t screen, int32_t subtab) {
    ps_retap_state *state;
    int32_t current;
    bool repeat;
    if (screen < 0 || screen >= PS_SCREEN_ID_COUNT)
        return false;
    state = &s_retap[screen];
    current = ps_ui_screen_subtab(screen);
    repeat = subtab == current && state->valid && state->index == subtab &&
             lv_tick_elaps(state->tick) <= PS_UI_RETAP_MS;
    if (repeat) {
        state->valid = false;
        ps_ui_tab_root(screen);
        return true;
    }
    state->index = subtab;
    state->tick = lv_tick_get();
    state->valid = true;
    return false;
}

static lv_obj_t *(*const k_factories[])(lv_obj_t *, const ps_ui_ctx *) = {
#define X(id, icon, title, symbol, guard, tier) ps_screen_##id,
#include "ui/screens.def"
#undef X
};

static void show_screen_internal(int32_t index, bool from_back) {
    if (!ps_ui_parent || index < 0 || index >= ps_ui_screen_count())
        return;
    index = ps_ui_allowed_screen(index);
    int32_t previous = s_rendered_screen;
    bool same = index == previous;
    if (!same && !from_back && !s_nav_keep_next)
        ps_ui_nav_reset();
    s_nav_keep_next = false;
    ps_scroll_snapshot saved;
    memset(&saved, 0, sizeof(saved));
    if (s_pending_scroll_valid) {
        store_scroll(previous, &s_pending_scroll);
        if (s_tabs[index].scroll_valid)
            saved = s_tabs[index].scroll;
        s_pending_scroll_valid = false;
    } else if (same) {
        if (!s_reset_scroll_on_refresh) {
            saved = capture_active_scroll();
            store_scroll(previous, &saved);
        }
        s_reset_scroll_on_refresh = false;
    } else {
        if (previous >= 0) {
            ps_scroll_snapshot leaving = capture_active_scroll();
            store_scroll(previous, &leaving);
        }
        if (index >= 0 && index < PS_SCREEN_ID_COUNT && s_tabs[index].scroll_valid)
            saved = s_tabs[index].scroll;
    }
    s_model.active_screen = index;
    lv_subject_set_int(ps_subj_screen, index);
    ps_shell_set_selected(index);
    lv_obj_t *content = ps_shell_content();
    if (!content)
        return;
    /* Keep status/transient at 0..1 and the optional USB strip slot at 2. */
    uint32_t fixed = ps_shell_usb_slot() ? 3u : 2u;
    while (lv_obj_get_child_count(content) > fixed) {
        lv_obj_t *child = lv_obj_get_child(content, (int32_t)fixed);
        lv_obj_delete(child);
    }
    lv_obj_t *page = k_factories[index](content, &ps_ui_context);
    s_rendered_screen = index;
    if (page) {
        lv_obj_set_width(page, LV_PCT(100));
        lv_obj_set_flex_grow(page, 1);
    }
    if (index == PS_SCREEN_ID_console && saved.console_direction != s_model.console_direction)
        return;

    for (int32_t i = 0; i < saved.count; i++) {
        if (saved.y[i] != 0) {
            lv_obj_update_layout(content);
            int32_t scroll_index = 0;
            restore_scrolls(content, &saved, &scroll_index);
            break;
        }
    }
}
void ps_ui_show_screen(int32_t index) {
    show_screen_internal(index, false);
}

void ps_ui_refresh_screen(void) {
    /* Rebuild only the active page, preserving the shell. */
    ps_ui_context.bp = ps_ui_resolve_breakpoint();
    show_screen_internal(s_model.active_screen, true);
}

void ps_ui_nav_init_memory(void) {
    memset(s_tabs, 0, sizeof(s_tabs));
    ps_ui_nav_reset();
    reset_scroll_memory();
    memset(s_retap, 0, sizeof(s_retap));
}
void ps_ui_nav_start_build(void) {
    ps_ui_nav_reset();
    reset_scroll_memory();
    memset(s_retap, 0, sizeof(s_retap));
    s_reset_scroll_on_rebuild = true;
}
void ps_ui_nav_prepare_rebuild(void) {
    if (s_reset_scroll_on_rebuild) {
        memset(&s_pending_scroll, 0, sizeof(s_pending_scroll));
        s_pending_scroll_valid = false;
        s_reset_scroll_on_rebuild = false;
        s_rendered_screen = -1;
    } else if (s_rendered_screen >= 0) {
        s_pending_scroll = capture_active_scroll();
        s_pending_scroll_valid = true;
    }
}
int32_t ps_ui_rendered_screen(void) {
    return s_rendered_screen;
}
void ps_ui_nav_clear_rendered(void) {
    s_rendered_screen = -1;
}
