/*
 * Purpose: Implements a bounded recursive-descent hw_guard parser and stack evaluator.
 * Ownership: Writes only into the caller's ps_guard; no globals mutated.
 * Threading: Reentrant; each call uses only its own storage.
 * Lifetime: No allocation; all programs are <= PS_GUARD_MAX_OPS tokens.
 * Related: layout/ps_hw_guard.h, layout/ps_layout.c
 */
#include "layout/ps_hw_guard.h"

#include <string.h>

enum { OP_ALWAYS = 1, OP_HAS, OP_NOT, OP_ALL, OP_ANY, OP_TOOLHEADS_GE, OP_FIRMWARE_EQ };

typedef struct guard_parser {
    ps_guard *guard;
    const char *cursor;
    bool ok;
} guard_parser;

static const struct {
    const char *name;
    uint32_t flag;
} k_has_flags[] = {
    {"extruder", PS_CAP_EXTRUDER},
    {"bed", PS_CAP_HEATER_BED},
    {"chamber", PS_CAP_CHAMBER},
    {"probe", PS_CAP_PROBE},
    {"bed_mesh", PS_CAP_BED_MESH},
    {"input_shaper", PS_CAP_INPUT_SHAPER},
    {"mpc", PS_CAP_MPC},
    {"filament_sensor", PS_CAP_FILAMENT_SENSOR},
    {"mmu", PS_CAP_MMU},
    {"afc", PS_CAP_AFC},
    {"camera", PS_CAP_CAMERA},
    {"spoolman", PS_CAP_SPOOLMAN},
    {"toolhead", PS_CAP_TOOLHEAD},
    {"gcode_move", PS_CAP_GCODE_MOVE},
    {"print_stats", PS_CAP_PRINT_STATS},
    {"virtual_sdcard", PS_CAP_VIRTUAL_SDCARD},
    {"exclude_object", PS_CAP_EXCLUDE_OBJECT},
};

static bool emit(guard_parser *p, uint8_t op, uint8_t arg) {
    if (!p->guard || p->guard->count >= PS_GUARD_MAX_OPS) {
        p->ok = false;
        return false;
    }
    p->guard->ops[p->guard->count] = op;
    p->guard->args[p->guard->count] = arg;
    p->guard->count++;
    return true;
}

static void skip_ws(guard_parser *p) {
    while (*p->cursor == ' ' || *p->cursor == '\t')
        p->cursor++;
}

static bool accept(guard_parser *p, const char *text) {
    size_t n = strlen(text);
    if (strncmp(p->cursor, text, n) != 0)
        return false;
    p->cursor += n;
    return true;
}

static bool parse_expr(guard_parser *p, uint8_t depth);

static bool parse_name(guard_parser *p, char *out, size_t cap) {
    size_t n = 0;
    skip_ws(p);
    while ((*p->cursor >= 'a' && *p->cursor <= 'z') || *p->cursor == '_') {
        if (n + 1 >= cap)
            return false;
        out[n++] = *p->cursor++;
    }
    out[n] = '\0';
    return n > 0;
}

static bool parse_has(guard_parser *p) {
    char name[24];
    if (!parse_name(p, name, sizeof(name)))
        return false;
    skip_ws(p);
    if (*p->cursor != ')')
        return false;
    p->cursor++;
    for (size_t i = 0; i < sizeof(k_has_flags) / sizeof(k_has_flags[0]); i++) {
        if (strcmp(name, k_has_flags[i].name) == 0)
            return emit(p, OP_HAS, (uint8_t)i);
    }
    return false;
}

static bool parse_list(guard_parser *p, uint8_t op, uint8_t depth) {
    uint8_t count = 0;
    skip_ws(p);
    if (*p->cursor == ')')
        return false;
    for (;;) {
        if (!parse_expr(p, (uint8_t)(depth + 1)))
            return false;
        count++;
        skip_ws(p);
        if (*p->cursor == ',') {
            p->cursor++;
            continue;
        }
        if (*p->cursor == ')') {
            p->cursor++;
            return emit(p, op, count);
        }
        return false;
    }
}

static bool parse_primary(guard_parser *p, uint8_t depth) {
    skip_ws(p);
    if (accept(p, "always"))
        return emit(p, OP_ALWAYS, 0);
    if (accept(p, "has("))
        return parse_has(p);
    if (accept(p, "not(")) {
        if (!parse_expr(p, (uint8_t)(depth + 1)))
            return false;
        skip_ws(p);
        if (*p->cursor != ')')
            return false;
        p->cursor++;
        return emit(p, OP_NOT, 0);
    }
    if (accept(p, "all("))
        return parse_list(p, OP_ALL, depth);
    if (accept(p, "any("))
        return parse_list(p, OP_ANY, depth);
    if (accept(p, "toolheads>=")) {
        skip_ws(p);
        int32_t value = 0;
        if (*p->cursor < '0' || *p->cursor > '9')
            return false;
        while (*p->cursor >= '0' && *p->cursor <= '9') {
            value = value * 10 + (*p->cursor - '0');
            if (value > 99)
                return false;
            p->cursor++;
        }
        return emit(p, OP_TOOLHEADS_GE, (uint8_t)value);
    }
    if (accept(p, "firmware==")) {
        skip_ws(p);
        if (accept(p, "kalico"))
            return emit(p, OP_FIRMWARE_EQ, PS_FIRMWARE_KALICO);
        if (accept(p, "klipper"))
            return emit(p, OP_FIRMWARE_EQ, PS_FIRMWARE_KLIPPER);
        return false;
    }
    return false;
}

static bool parse_expr(guard_parser *p, uint8_t depth) {
    if (depth > 8) {
        p->ok = false;
        return false;
    }
    return parse_primary(p, depth);
}

bool ps_guard_parse(ps_guard *guard, const char *text) {
    guard_parser p = {guard, text, false};
    if (!guard || !text)
        return false;
    guard->count = 0;
    guard->valid = false;
    p.ok = true;
    if (!parse_expr(&p, 0)) {
        guard->count = 0;
        return false;
    }
    skip_ws(&p);
    if (*p.cursor != '\0' || !p.ok) {
        guard->count = 0;
        return false;
    }
    guard->valid = true;
    return true;
}

static bool eval_has(uint8_t index, const ps_guard_ctx *ctx) {
    if (index >= sizeof(k_has_flags) / sizeof(k_has_flags[0]))
        return false;
    if (k_has_flags[index].flag == PS_CAP_TOOLHEAD)
        return (ctx->caps & PS_CAP_TOOLHEAD) != 0 || ctx->toolheads > 1;
    return (ctx->caps & k_has_flags[index].flag) != 0;
}

bool ps_guard_eval(const ps_guard *guard, const ps_guard_ctx *ctx) {
    if (!guard || !ctx || !guard->valid)
        return false;
    bool stack[PS_GUARD_MAX_STACK];
    uint8_t sp = 0;
    for (uint8_t i = 0; i < guard->count; i++) {
        uint8_t op = guard->ops[i];
        uint8_t arg = guard->args[i];
        if (op == OP_ALWAYS) {
            if (sp >= PS_GUARD_MAX_STACK)
                return false;
            stack[sp++] = true;
        } else if (op == OP_HAS || op == OP_TOOLHEADS_GE || op == OP_FIRMWARE_EQ) {
            if (sp >= PS_GUARD_MAX_STACK)
                return false;
            if (op == OP_HAS)
                stack[sp++] = eval_has(arg, ctx);
            else if (op == OP_TOOLHEADS_GE)
                stack[sp++] = ctx->toolheads >= arg;
            else
                stack[sp++] = ctx->firmware == (ps_firmware)arg;
        } else if (op == OP_NOT) {
            if (sp < 1)
                return false;
            stack[sp - 1] = !stack[sp - 1];
        } else if (op == OP_ALL || op == OP_ANY) {
            if (sp < arg || arg == 0)
                return false;
            bool acc = op == OP_ALL;
            for (uint8_t k = 0; k < arg; k++) {
                bool v = stack[sp - arg + k];
                acc = op == OP_ALL ? (acc && v) : (acc || v);
            }
            sp = (uint8_t)(sp - arg + 1);
            stack[sp - 1] = acc;
        } else {
            return false;
        }
    }
    return sp == 1 && stack[0];
}

bool ps_guard_text_eval(const char *text, const ps_guard_ctx *ctx) {
    ps_guard guard;
    return ps_guard_parse(&guard, text) && ps_guard_eval(&guard, ctx);
}
