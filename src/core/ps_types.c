#include "core/ps_types.h"

#include <string.h>

const char *ps_print_state_name(ps_print_state state) {
    switch (state) {
    case PS_PRINT_STANDBY:
        return "standby";
    case PS_PRINT_PRINTING:
        return "printing";
    case PS_PRINT_PAUSED:
        return "paused";
    case PS_PRINT_COMPLETE:
        return "complete";
    case PS_PRINT_ERROR:
        return "error";
    case PS_PRINT_CANCELLED:
        return "cancelled";
    case PS_PRINT_UNKNOWN:
    default:
        return "unknown";
    }
}

ps_print_state ps_print_state_from_string(const char *text) {
    if (text == NULL) {
        return PS_PRINT_UNKNOWN;
    }
    if (strcmp(text, "standby") == 0 || strcmp(text, "ready") == 0) {
        return PS_PRINT_STANDBY;
    }
    if (strcmp(text, "printing") == 0) {
        return PS_PRINT_PRINTING;
    }
    if (strcmp(text, "paused") == 0) {
        return PS_PRINT_PAUSED;
    }
    if (strcmp(text, "complete") == 0) {
        return PS_PRINT_COMPLETE;
    }
    if (strcmp(text, "error") == 0) {
        return PS_PRINT_ERROR;
    }
    if (strcmp(text, "cancelled") == 0 || strcmp(text, "canceled") == 0) {
        return PS_PRINT_CANCELLED;
    }
    return PS_PRINT_UNKNOWN;
}

bool ps_print_state_is_active(ps_print_state state) {
    return state == PS_PRINT_PRINTING || state == PS_PRINT_PAUSED;
}

const char *ps_firmware_name(ps_firmware firmware) {
    switch (firmware) {
    case PS_FIRMWARE_KLIPPER:
        return "Klipper";
    case PS_FIRMWARE_KALICO:
        return "Kalico";
    case PS_FIRMWARE_UNKNOWN:
    default:
        return "unknown";
    }
}
