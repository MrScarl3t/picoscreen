/*
 * Purpose: Bridges cached printer capabilities between profiles, session, and UI model.
 * Ownership: Mutates only the caller-owned ps_app and the printer profile cache store.
 * Threading: Single-threaded app/UI owner; no synchronization and no heap allocations.
 * Lifetime: Copies bounded strings; profile cache saves through config/ps_printers.h.
 * Related: app/ps_app_caps.h, config/ps_printers.h, net/ps_session_merge.h.
 */
#include "app/ps_app_caps.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "app/ps_app_internal.h"
#include "config/ps_printers.h"
#include "core/ps_types.h"
#include "net/ps_session_merge.h"

static bool text_equal_ci(const char *left, const char *right) {
    if (left == NULL || right == NULL) {
        return false;
    }
    for (;; left++, right++) {
        int a = tolower((unsigned char)*left);
        int b = tolower((unsigned char)*right);
        if (a != b) {
            return false;
        }
        if (a == '\0') {
            return true;
        }
    }
}

static bool empty_or_unknown(const char *text) {
    return text == NULL || text[0] == '\0' || text_equal_ci(text, "unknown");
}

static ps_firmware firmware_from_cache(const char *name) {
    if (text_equal_ci(name, "Klipper")) {
        return PS_FIRMWARE_KLIPPER;
    }
    if (text_equal_ci(name, "Kalico")) {
        return PS_FIRMWARE_KALICO;
    }
    return PS_FIRMWARE_UNKNOWN;
}

static uint32_t cached_flags(const ps_printer_caps_cache *caps) {
    uint32_t flags = 0;
    if (caps == NULL) {
        return 0;
    }
    if (caps->job_queue) {
        flags |= PS_CAP_JOB_QUEUE;
    }
    if (caps->history) {
        flags |= PS_CAP_HISTORY;
    }
    if (caps->spoolman) {
        flags |= PS_CAP_SPOOLMAN;
    }
    if (caps->update_manager) {
        flags |= PS_CAP_UPDATE;
    }
    if (caps->chamber) {
        flags |= PS_CAP_CHAMBER;
    }
    if (caps->webcam) {
        flags |= PS_CAP_CAMERA;
    }
    if (caps->extruder_mpc || caps->bed_mpc) {
        flags |= PS_CAP_MPC;
    }
    return flags;
}

static void active_caps(ps_printer_caps_cache *out) {
    if (ps_printers_count() > 0 && ps_printers_caps(ps_printers_active(), out)) {
        return;
    }
    ps_printer_caps_default(out);
}

static bool caps_equal(const ps_printer_caps_cache *left, const ps_printer_caps_cache *right) {
    return strcmp(left->firmware, right->firmware) == 0 &&
           strcmp(left->kinematics, right->kinematics) == 0 &&
           left->job_queue == right->job_queue && left->history == right->history &&
           left->spoolman == right->spoolman && left->update_manager == right->update_manager &&
           left->chamber == right->chamber && left->webcam == right->webcam &&
           left->extruder_mpc == right->extruder_mpc && left->bed_mpc == right->bed_mpc;
}

void ps_app_caps_apply_model(struct ps_app *app) {
    ps_printer_caps_cache caps;
    if (app == NULL) {
        return;
    }
    active_caps(&caps);
    app->model.caps.flags = cached_flags(&caps);
    app->model.caps.object_count = 0;
    app->model.caps.truncated = false;
    app->model.firmware = firmware_from_cache(caps.firmware);
    if (!empty_or_unknown(caps.kinematics)) {
        (void)snprintf(app->model.kinematics, sizeof(app->model.kinematics), "%.*s",
                       (int)(sizeof(app->model.kinematics) - 1u), caps.kinematics);
    } else {
        app->model.kinematics[0] = '\0';
    }
}

void ps_app_caps_seed_session(struct ps_app *app) {
    ps_printer_caps_cache caps;
    if (app == NULL) {
        return;
    }
    active_caps(&caps);
    app->session.capabilities.flags = cached_flags(&caps);
    app->session.server.has_job_queue = caps.job_queue;
    app->session.server.has_history = caps.history;
    app->session.server.has_spoolman = caps.spoolman;
    app->session.server.has_update = caps.update_manager;
    app->session.server.has_camera = caps.webcam;
    app->session.server.firmware = firmware_from_cache(caps.firmware);
    app->session.kinematics[0] = '\0';
    if (!empty_or_unknown(caps.kinematics)) {
        (void)snprintf(app->session.kinematics, sizeof(app->session.kinematics), "%.*s",
                       (int)(sizeof(app->session.kinematics) - 1u), caps.kinematics);
    }
}

bool ps_app_caps_persist(struct ps_app *app, bool live) {
    ps_printer_caps_cache previous;
    ps_printer_caps_cache next;
    const ps_calibration *cal;
    size_t active;
    uint32_t flags;
    if (app == NULL || !live || !app->session_ready || ps_printers_count() == 0) {
        return false;
    }
    active = ps_printers_active();
    if (!ps_printers_caps(active, &previous)) {
        return false;
    }
    next = previous;
    if (app->session.server.firmware != PS_FIRMWARE_UNKNOWN) {
        (void)snprintf(next.firmware, sizeof(next.firmware), "%s",
                       ps_firmware_name(app->session.server.firmware));
    }
    if (!empty_or_unknown(app->session.kinematics)) {
        (void)snprintf(next.kinematics, sizeof(next.kinematics), "%s", app->session.kinematics);
    }
    flags = app->session.capabilities.flags;
    next.job_queue = app->session.server.has_job_queue;
    next.history = app->session.server.has_history;
    next.spoolman = app->session.server.has_spoolman || (flags & PS_CAP_SPOOLMAN) != 0;
    next.update_manager = app->session.server.has_update || (flags & PS_CAP_UPDATE) != 0;
    next.chamber = (flags & PS_CAP_CHAMBER) != 0;
    next.webcam = app->session.server.has_camera || (flags & PS_CAP_CAMERA) != 0;
    cal = ps_session_calibration_get(&app->session);
    if (cal != NULL && cal->seen) {
        if (cal->extruder_control[0] != '\0') {
            next.extruder_mpc = text_equal_ci(cal->extruder_control, "mpc");
        }
        if (cal->bed_control[0] != '\0') {
            next.bed_mpc = text_equal_ci(cal->bed_control, "mpc");
        }
    }
    if (!caps_equal(&previous, &next)) {
        return ps_printers_set_caps(active, &next) == PS_OK;
    }
    return true;
}
