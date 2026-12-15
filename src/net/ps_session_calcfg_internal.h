/*
 * Purpose: Internal shared types/helpers for raw Klipper calibration INI parsing.
 * Ownership: Parsed values are written into a caller-owned ps_calibration.
 * Threading: Single session owner thread; no globals or allocation.
 * Lifetime: Values are copied immediately; no retained pointers.
 * Related: net/ps_session_calcfg.c, net/ps_session_calcfg_apply.c.
 */
#ifndef PS_SESSION_CALCFG_INTERNAL_H
#define PS_SESSION_CALCFG_INTERNAL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "net/ps_session_merge.h"

typedef struct ps_calcfg_pid {
    bool has_kp;
    bool has_ki;
    bool has_kd;
    float kp;
    float ki;
    float kd;
} ps_calcfg_pid;

typedef struct ps_calcfg_ctx {
    ps_calibration *cal;
    int section;
    char section_name[24];
    ps_calcfg_pid pid;
} ps_calcfg_ctx;

enum {
    PS_CALCFG_SEC_NONE = 0,
    PS_CALCFG_SEC_BED_MESH,
    PS_CALCFG_SEC_SHAPER,
    PS_CALCFG_SEC_PROBE,
    PS_CALCFG_SEC_EXTRUDER,
    PS_CALCFG_SEC_HEATER_BED
};

int ps_calcfg_section_for(const char *name);
void ps_calcfg_flush_pid(ps_calcfg_ctx *ctx);
void ps_calcfg_apply_bed_mesh(ps_calcfg_ctx *ctx, const char *key, const char *value);
void ps_calcfg_apply_shaper(ps_calcfg_ctx *ctx, const char *key, const char *value);
void ps_calcfg_apply_probe(ps_calcfg_ctx *ctx, const char *section, const char *key,
                           const char *value);
void ps_calcfg_apply_extruder(ps_calcfg_ctx *ctx, const char *key, const char *value);
void ps_calcfg_apply_heater(ps_calcfg_ctx *ctx, const char *key, const char *value);

#endif /* PS_SESSION_CALCFG_INTERNAL_H */
