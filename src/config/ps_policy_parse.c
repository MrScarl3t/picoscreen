/*
 * Purpose: Bounded parser and read-only file reader for OEM policy.cfg.
 * Ownership: Fills caller-owned ps_policy_state; never allocates or writes files.
 * Threading: Single startup thread; no shared mutable state.
 * Lifetime: Stack line buffer bounded by PS_POLICY_MAX_LINE; text copied into state only.
 * Related: config/ps_policy_internal.h, config/ps_policy.c, config/ps_settings.h.
 */
#include "config/ps_policy_internal.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

static const char *const k_keys[PS_POLICY_FLAG_COUNT] = {
    "allow_dev_mode",      "allow_config_ui",           "allow_theme_edit", "allow_network_edit",
    "allow_printers_edit", "allow_updates_ui",          "allow_wizard",     "allow_terminal",
    "allow_calibration",   "allow_update_channel_edit",
};

static char *trim(char *text) {
    char *end;
    while (*text != '\0' && isspace((unsigned char)*text))
        text++;
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1]))
        end--;
    *end = '\0';
    return text;
}

static bool parse_bool(const char *text, bool *out) {
    if (strcmp(text, "true") == 0) {
        *out = true;
        return true;
    }
    if (strcmp(text, "false") == 0) {
        *out = false;
        return true;
    }
    return false;
}

static void parse_lock_list(ps_policy_state *state, char *value) {
    char *cursor = value;
    while (cursor != NULL) {
        char *comma = strchr(cursor, ',');
        char *item;
        if (comma != NULL)
            *comma = '\0';
        item = trim(cursor);
        if (item[0] != '\0') {
            ps_setting_id id = ps_policy_resolve_token(item);
            if (id < PS_SET_COUNT)
                state->locked[id] = true;
        }
        cursor = comma != NULL ? comma + 1 : NULL;
    }
}

static ps_err_t parse_line(ps_policy_state *state, const char *raw, bool *in_policy) {
    char line[PS_POLICY_MAX_LINE + 1];
    char *work;
    char *sep;
    char *colon;
    char *key;
    char *value;
    bool matched = false;
    size_t length = strlen(raw);
    if (length > PS_POLICY_MAX_LINE)
        return PS_ERR_TOO_LARGE;
    memcpy(line, raw, length + 1);
    work = trim(line);
    if (work[0] == '\0' || work[0] == '#' || work[0] == ';')
        return PS_OK;
    if (work[0] == '[') {
        char *close = strchr(work, ']');
        if (close == NULL || trim(close + 1)[0] != '\0')
            return PS_ERR_INVALID;
        *close = '\0';
        *in_policy = strcmp(trim(work + 1), "policy") == 0;
        return PS_OK;
    }
    sep = strchr(work, '=');
    colon = strchr(work, ':');
    if (sep == NULL || (colon != NULL && colon < sep))
        sep = colon;
    if (sep == NULL)
        return PS_ERR_INVALID;
    *sep = '\0';
    key = trim(work);
    value = trim(sep + 1);
    if (key[0] == '\0' || !*in_policy)
        return PS_OK;
    for (size_t i = 0; i < (size_t)PS_POLICY_FLAG_COUNT; i++) {
        if (strcmp(key, k_keys[i]) != 0)
            continue;
        if (!parse_bool(value, &state->flags[i]))
            return PS_ERR_INVALID;
        matched = true;
        break;
    }
    if (!matched && strcmp(key, "lock_settings") == 0)
        parse_lock_list(state, value);
    return PS_OK;
}

ps_err_t ps_policy_parse_text(ps_policy_state *state, const char *text, size_t length) {
    size_t pos = 0;
    bool in_policy = false;
    if (state == NULL || (text == NULL && length > 0) || length > PS_POLICY_MAX_BYTES)
        return length > PS_POLICY_MAX_BYTES ? PS_ERR_TOO_LARGE : PS_ERR_INVALID;
    ps_policy_state_defaults(state);
    while (pos < length) {
        size_t start = pos;
        size_t len;
        char line[PS_POLICY_MAX_LINE + 1];
        ps_err_t result;
        while (pos < length && text[pos] != '\n' && text[pos] != '\r') {
            if (pos - start >= PS_POLICY_MAX_LINE)
                return PS_ERR_TOO_LARGE;
            pos++;
        }
        len = pos - start;
        memcpy(line, text + start, len);
        line[len] = '\0';
        if (pos < length && text[pos] == '\r')
            pos++;
        if (pos < length && text[pos] == '\n')
            pos++;
        result = parse_line(state, line, &in_policy);
        if (result != PS_OK)
            return result;
    }
    return PS_OK;
}

ps_err_t ps_policy_read_file(const char *path, ps_policy_state *state, ps_policy_status *status) {
    char text[PS_POLICY_MAX_BYTES + 1];
    size_t used = 0;
    ssize_t got;
    int fd;
    int saved_errno;
    if (path == NULL || state == NULL || status == NULL)
        return PS_ERR_INVALID;
    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        ps_policy_state_defaults(state);
        *status = errno == ENOENT ? PS_POLICY_STATUS_MISSING : PS_POLICY_STATUS_IO_ERROR;
        return errno == ENOENT ? PS_OK : PS_ERR_IO;
    }
    while (used < PS_POLICY_MAX_BYTES) {
        got = read(fd, text + used, PS_POLICY_MAX_BYTES - used);
        if (got < 0) {
            if (errno == EINTR)
                continue;
            saved_errno = errno;
            (void)close(fd);
            (void)saved_errno;
            ps_policy_state_defaults(state);
            *status = PS_POLICY_STATUS_IO_ERROR;
            return PS_ERR_IO;
        }
        if (got == 0)
            break;
        used += (size_t)got;
    }
    if (used == PS_POLICY_MAX_BYTES) {
        char extra = 0;
        do {
            got = read(fd, &extra, 1);
        } while (got < 0 && errno == EINTR);
        if (got > 0) {
            (void)close(fd);
            ps_policy_state_defaults(state);
            *status = PS_POLICY_STATUS_INVALID;
            return PS_ERR_TOO_LARGE;
        }
    }
    (void)close(fd);
    {
        ps_err_t result = ps_policy_parse_text(state, text, used);
        if (result != PS_OK) {
            ps_policy_state_defaults(state);
            *status = PS_POLICY_STATUS_INVALID;
            return result;
        }
    }
    *status = PS_POLICY_STATUS_LOADED;
    return PS_OK;
}
