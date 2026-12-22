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
#include <sys/stat.h>
#include <unistd.h>

void ps_policy_state_defaults(ps_policy_state *state) {
    memset(state, 0, sizeof(*state));
    for (size_t i = 0; i < PS_POLICY_FLAG_COUNT; i++)
        state->flags[i] = true;
}

ps_setting_id ps_policy_resolve_token(const char *token) {
    const char *dot = token != NULL ? strchr(token, '.') : NULL;
    if (token == NULL || token[0] == '\0')
        return PS_SET_COUNT;
    if (dot != NULL) {
        char section[24];
        size_t section_len = (size_t)(dot - token);
        if (section_len == 0 || section_len >= sizeof(section))
            return PS_SET_COUNT;
        if (strlen(dot + 1) == 0 || strlen(dot + 1) >= PS_SETTING_KEY_MAX)
            return PS_SET_COUNT;
        memcpy(section, token, section_len);
        section[section_len] = '\0';
        return ps_setting_find(section, dot + 1);
    }
    for (int32_t id = 0; id < (int32_t)PS_SET_COUNT; id++) {
        const ps_setting_meta *meta = ps_setting_meta_at((ps_setting_id)id);
        if (meta == NULL)
            continue;
        if (strcmp(meta->key, token) == 0 ||
            (meta->alias[0] != '\0' && strcmp(meta->alias, token) == 0))
            return meta->id;
    }
    return PS_SET_COUNT;
}

ps_module_id ps_policy_resolve_module(const char *token) {
    if (token == NULL)
        return PS_MODULE_COUNT;
    const char *dot = strchr(token, '.');
    for (ps_module_id id = 0; id < PS_MODULE_COUNT; id++) {
        const ps_module_meta *meta = ps_module_meta_at(id);
        if (dot == NULL) {
            if (strcmp(meta->key, token) == 0)
                return id;
        } else if ((((size_t)(dot - token) == strlen(meta->section) &&
                     strncmp(meta->section, token, (size_t)(dot - token)) == 0) ||
                    ((size_t)(dot - token) == strlen("modules") &&
                     strncmp(token, "modules", strlen("modules")) == 0)) &&
                   strcmp(meta->key, dot + 1) == 0) {
            return id;
        }
    }
    return PS_MODULE_COUNT;
}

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

static ps_err_t parse_lock_list(ps_policy_state *state, char *value) {
    char *cursor = value;
    while (cursor != NULL) {
        char *comma = strchr(cursor, ',');
        char *item;
        if (comma != NULL)
            *comma = '\0';
        item = trim(cursor);
        if (item[0] != '\0') {
            ps_setting_id id = ps_policy_resolve_token(item);
            if (id < PS_SET_COUNT) {
                state->locked[id] = true;
            } else {
                ps_module_id module = ps_policy_resolve_module(item);
                if (module >= PS_MODULE_COUNT)
                    return PS_ERR_INVALID;
                state->modules_locked[module] = true;
            }
        }
        cursor = comma != NULL ? comma + 1 : NULL;
    }
    return PS_OK;
}

static ps_err_t parse_line(ps_policy_state *state, const char *raw, bool *in_policy) {
    char line[PS_POLICY_MAX_LINE + 1];
    char *work;
    char *sep;
    char *colon;
    char *key;
    char *value;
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
    if (!*in_policy)
        return PS_OK;
    for (size_t i = 0; i < (size_t)PS_POLICY_FLAG_COUNT; i++) {
        if (strcmp(key, k_keys[i]) != 0)
            continue;
        return parse_bool(value, &state->flags[i]) ? PS_OK : PS_ERR_INVALID;
    }
    return strcmp(key, "lock_settings") == 0 ? parse_lock_list(state, value) : PS_ERR_INVALID;
}

ps_err_t ps_policy_parse_text(ps_policy_state *state, const char *text, size_t length) {
    size_t pos = 0;
    bool in_policy = false;
    bool saw_policy = false;
    if (state == NULL || (text == NULL && length > 0) || length > PS_POLICY_MAX_BYTES)
        return length > PS_POLICY_MAX_BYTES ? PS_ERR_TOO_LARGE : PS_ERR_INVALID;
    if (length > 0 && memchr(text, '\0', length) != NULL)
        return PS_ERR_INVALID;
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
        saw_policy = saw_policy || in_policy;
    }
    return saw_policy ? PS_OK : PS_ERR_INVALID;
}

ps_err_t ps_policy_read_file(const char *path, ps_policy_state *state, ps_policy_status *status) {
    char text[PS_POLICY_MAX_BYTES + 1];
    struct stat info;
    size_t used = 0;
    ssize_t got;
    int fd;
    if (path == NULL || state == NULL || status == NULL)
        return PS_ERR_INVALID;
    fd = open(path, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) {
        *status = errno == ENOENT ? PS_POLICY_STATUS_MISSING : PS_POLICY_STATUS_IO_ERROR;
        return errno == ENOENT ? PS_OK : PS_ERR_IO;
    }
    if (fstat(fd, &info) != 0 || !S_ISREG(info.st_mode))
        goto io_error;
    while (used < sizeof(text)) {
        got = read(fd, text + used, sizeof(text) - used);
        if (got < 0) {
            if (errno == EINTR)
                continue;
            goto io_error;
        }
        if (got == 0)
            break;
        used += (size_t)got;
    }
    if (close(fd) != 0) {
        *status = PS_POLICY_STATUS_IO_ERROR;
        return PS_ERR_IO;
    }
    ps_err_t result = ps_policy_parse_text(state, text, used);
    *status = result == PS_OK ? PS_POLICY_STATUS_LOADED : PS_POLICY_STATUS_INVALID;
    return result;

io_error:
    (void)close(fd);
    *status = PS_POLICY_STATUS_IO_ERROR;
    return PS_ERR_IO;
}
