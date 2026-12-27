/*
 * Purpose: Bounded UI event log for Reliability & Recovery event history.
 * Ownership: Module owns a static 100-entry ring; callers copy snapshots out.
 * Threading: Single UI thread only; no locks or reentrancy guarantees.
 * Lifetime: Static storage, no heap; events remain until overwritten or cleared by reset.
 * Related: ui/ps_ui_types.h, ui/screens/ps_system_recovery.c, ui/ps_ui.c
 */
#ifndef PS_UI_EVENTS_H
#define PS_UI_EVENTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ui/ps_ui_types.h"

#define PS_UI_EVENTS_MAX 100
#define PS_UI_EVENT_TITLE_LEN 48
#define PS_UI_EVENT_DETAIL_LEN 96

typedef struct ps_ui_event {
    int64_t at_ms;
    char title[PS_UI_EVENT_TITLE_LEN];
    char detail[PS_UI_EVENT_DETAIL_LEN];
    bool acknowledged;
} ps_ui_event;

/* Records state transitions from the model; first call seeds previous state only. */
void ps_ui_events_observe(const ps_ui_model *model);

/* Appends an unacknowledged event, evicting the oldest when the ring is full. */
void ps_ui_events_record(const char *title, const char *detail);

/* Copies newest-first events into out up to max; returns the number written. */
size_t ps_ui_events_snapshot(ps_ui_event *out, size_t max);

/* Returns the newest-first event at index, or NULL if out of range.
 * Borrowed pointer stays valid until the next ps_ui_events_record call. */
const ps_ui_event *ps_ui_events_at(size_t index);

/* Marks every stored event acknowledged without clearing faults. */
void ps_ui_events_acknowledge_all(void);

/* Returns whether any stored event is unacknowledged. */
bool ps_ui_events_has_unread(void);

/* Returns the number of events currently stored in the ring. */
size_t ps_ui_events_count(void);

#endif /* PS_UI_EVENTS_H */
