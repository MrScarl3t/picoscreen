/*
 * Purpose: Persists up to eight fixed-size Moonraker printer profiles and the active index.
 * Ownership: Profiles/paths live in static module storage; returned pointers are borrowed.
 * Threading: Single-threaded app/UI owner; no synchronization and no heap allocation.
 * Lifetime: State lives for the process lifetime; profile pointers stay valid until mutation.
 * Related: config/ps_cfg.h, app/ps_app_session.c, ui/screens/ps_system_printers.c.
 */
#ifndef PS_PRINTERS_H
#define PS_PRINTERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "core/ps_err.h"

#define PS_PRINTERS_MAX 8
#define PS_PRINTER_NAME_MAX 48
#define PS_PRINTER_HOST_MAX 96
#define PS_PRINTER_FIRMWARE_MAX 24
#define PS_PRINTER_KINEMATICS_MAX 32

typedef struct ps_printer_caps_cache {
    char firmware[PS_PRINTER_FIRMWARE_MAX];
    char kinematics[PS_PRINTER_KINEMATICS_MAX];
    bool job_queue;
    bool history;
    bool spoolman;
    bool update_manager;
    bool chamber;
    bool webcam;
    bool extruder_mpc;
    bool bed_mpc;
} ps_printer_caps_cache;

typedef struct ps_printer_profile {
    char name[PS_PRINTER_NAME_MAX];
    char host[PS_PRINTER_HOST_MAX];
    int32_t port;
    bool tls;
    ps_printer_caps_cache caps;
} ps_printer_profile;

ps_err_t ps_printers_init(const char *config_path, const char *current_url,
                          const char *default_name);
size_t ps_printers_count(void);
const ps_printer_profile *ps_printers_at(size_t index);
size_t ps_printers_active(void);
ps_err_t ps_printers_add(const char *name, const char *host, int32_t port);
ps_err_t ps_printers_update(size_t index, const char *name, const char *host, int32_t port);
ps_err_t ps_printers_remove(size_t index);
bool ps_printers_url(size_t index, char *out, size_t cap);
ps_err_t ps_printers_activate(size_t index, char *url_out, size_t url_cap);
void ps_printer_caps_default(ps_printer_caps_cache *caps);
ps_err_t ps_printers_set_caps(size_t index, const ps_printer_caps_cache *caps);
bool ps_printers_caps(size_t index, ps_printer_caps_cache *out);

#endif
