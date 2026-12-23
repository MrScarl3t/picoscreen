#include "config/ps_cfg.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define PS_CFG_LINE_MAX 256
#define PS_CFG_SECTION_MAX 24

_Static_assert(PS_COMMAND_NAME_MAX + sizeof(PS_COMMAND_USAGE_KEY_PREFIX) - 1 <= PS_SETTING_KEY_MAX,
               "Command usage keys must fit configuration diagnostics");

static const char *SECTIONS[] = {"theme",      "home",        "ui",     "features", "performance",
                                 "connection", "display",     "macros", "network",  "touch",
                                 "modules",    "maintenance", "updates"};

static bool is_section(const char *text) {
    size_t index;
    for (index = 0; index < sizeof(SECTIONS) / sizeof(SECTIONS[0]); index++) {
        if (strcmp(SECTIONS[index], text) == 0) {
            return true;
        }
    }
    return false;
}

/* Retired settings stay parseable so devices with an older picoscreen.cfg still
 * boot with their real values instead of falling back to defaults. The table is
 * fixed-size, so tolerating these keys adds no allocation and no unbounded state. */
static const char *const RETIRED_KEYS[][2] = {
    {"connection", "remote_ui_port"}, /* remote UI HTTP server removed */
};

static bool is_retired_key(const char *section, const char *key) {
    size_t index;
    for (index = 0; index < sizeof(RETIRED_KEYS) / sizeof(RETIRED_KEYS[0]); index++) {
        if (strcmp(RETIRED_KEYS[index][0], section) == 0 &&
            strcmp(RETIRED_KEYS[index][1], key) == 0) {
            return true;
        }
    }
    return false;
}

static void set_error(ps_cfg_error *error, uint32_t line, const char *key, const char *message) {
    if (error == NULL) {
        return;
    }
    error->line = line;
    if (key != NULL) {
        snprintf(error->key, sizeof(error->key), "%s", key);
    } else {
        error->key[0] = '\0';
    }
    if (message != NULL) {
        snprintf(error->message_text, sizeof(error->message_text), "%s", message);
        error->message = error->message_text;
    } else {
        error->message_text[0] = '\0';
        error->message = NULL;
    }
}

void ps_cfg_error_clear(ps_cfg_error *error) {
    if (error != NULL) {
        memset(error, 0, sizeof(*error));
    }
}

static char *trim(char *text) {
    char *end;
    while (*text != '\0' && isspace((unsigned char)*text)) {
        text++;
    }
    end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) {
        end--;
    }
    *end = '\0';
    return text;
}

static void lower(char *text) {
    while (*text != '\0') {
        *text = (char)tolower((unsigned char)*text);
        text++;
    }
}

static bool valid_key(const char *text) {
    if (*text == '\0') {
        return false;
    }
    while (*text != '\0') {
        if (!(islower((unsigned char)*text) || isdigit((unsigned char)*text) || *text == '_')) {
            return false;
        }
        text++;
    }
    return true;
}

static ps_err_t apply_setting(ps_settings *settings, bool *seen, const char *section, char *key,
                              const char *value, uint32_t line, ps_cfg_error *error) {
    ps_setting_id id = ps_setting_find(section, key);
    char why[96];
    if (id < PS_SET_COUNT) {
        if (seen[id]) {
            set_error(error, line, key, "duplicate setting");
            return PS_ERR_INVALID;
        }
        seen[id] = true;
        why[0] = '\0';
        if (ps_setting_parse_text(settings, id, value, why, sizeof(why)) != PS_OK) {
            set_error(error, line, key, why[0] != '\0' ? why : "invalid setting value");
            return PS_ERR_INVALID;
        }
        return PS_OK;
    }
    return PS_ERR_INVALID;
}

static ps_err_t apply_module(ps_settings *settings, bool *seen, const char *section, char *key,
                             const char *value, uint32_t line, ps_cfg_error *error) {
    ps_module_id id = ps_module_find(section, key);
    bool enabled;
    if (id >= PS_MODULE_COUNT) {
        set_error(error, line, key, "unknown module");
        return PS_ERR_INVALID;
    }
    if (seen[id]) {
        set_error(error, line, key, "duplicate module");
        return PS_ERR_INVALID;
    }
    if (strcmp(value, "true") == 0) {
        enabled = true;
    } else if (strcmp(value, "false") == 0) {
        enabled = false;
    } else {
        set_error(error, line, key, "expected true or false");
        return PS_ERR_INVALID;
    }
    seen[id] = true;
    (void)ps_module_set(settings, id, enabled);
    return PS_OK;
}

static ps_err_t parse_line(ps_settings *settings, bool *seen_settings, bool *seen_modules,
                           char *section, char *line, uint32_t line_number, ps_cfg_error *error) {
    char *separator;
    char *key;
    char *value;
    char *text = trim(line);
    if (*text == '\0' || *text == '#' || *text == ';') {
        return PS_OK;
    }
    if (*text == '[') {
        char *close = strchr(text, ']');
        if (close == NULL) {
            set_error(error, line_number, NULL, "unterminated section");
            return PS_ERR_INVALID;
        }
        *close = '\0';
        close++;
        if (*trim(close) != '\0') {
            set_error(error, line_number, NULL, "trailing text after section");
            return PS_ERR_INVALID;
        }
        text++;
        lower(text);
        if (!valid_key(text) || !is_section(text)) {
            set_error(error, line_number, text, "unknown section");
            return PS_ERR_INVALID;
        }
        snprintf(section, PS_CFG_SECTION_MAX, "%s", text);
        return PS_OK;
    }
    if (section[0] == '\0') {
        set_error(error, line_number, NULL, "setting outside a section");
        return PS_ERR_INVALID;
    }
    separator = strpbrk(text, ":=");
    if (separator == NULL) {
        set_error(error, line_number, NULL, "missing ':' or '='");
        return PS_ERR_INVALID;
    }
    *separator = '\0';
    key = trim(text);
    value = trim(separator + 1);
    lower(key);
    if (!valid_key(key)) {
        set_error(error, line_number, key, "invalid key");
        return PS_ERR_INVALID;
    }
    if (is_retired_key(section, key)) {
        return PS_OK;
    }
    if (strcmp(section, "macros") == 0 &&
        strncmp(key, PS_COMMAND_USAGE_KEY_PREFIX, sizeof(PS_COMMAND_USAGE_KEY_PREFIX) - 1) == 0) {
        if (ps_command_usage_restore(&settings->command_usage,
                                     key + sizeof(PS_COMMAND_USAGE_KEY_PREFIX) - 1, value))
            return PS_OK;
        set_error(error, line_number, key, "invalid or duplicate command usage");
        return PS_ERR_INVALID;
    }
    if (strcmp(section, "modules") == 0) {
        return apply_module(settings, seen_modules, section, key, value, line_number, error);
    }
    if (ps_module_find(section, key) < PS_MODULE_COUNT) {
        return apply_module(settings, seen_modules, section, key, value, line_number, error);
    }
    if (apply_setting(settings, seen_settings, section, key, value, line_number, error) != PS_OK) {
        if (error != NULL && error->line == line_number && error->message != NULL) {
            return PS_ERR_INVALID;
        }
        set_error(error, line_number, key, "unknown setting");
        return PS_ERR_INVALID;
    }
    return PS_OK;
}

ps_err_t ps_cfg_parse(const char *text, size_t length, ps_settings *settings, ps_cfg_error *error) {
    bool seen_settings[PS_SET_COUNT] = {false};
    bool seen_modules[PS_MODULE_COUNT] = {false};
    char section[PS_CFG_SECTION_MAX] = "";
    char line[PS_CFG_LINE_MAX];
    size_t offset = 0;
    uint32_t line_number = 1;
    char why[96];
    ps_cfg_error_clear(error);
    if (text == NULL || settings == NULL) {
        set_error(error, 0, NULL, "null input");
        return PS_ERR_INVALID;
    }
    if (length > PS_CFG_MAX_BYTES) {
        set_error(error, 0, NULL, "configuration exceeds 64 KB");
        return PS_ERR_TOO_LARGE;
    }
    if (memchr(text, '\0', length) != NULL) {
        set_error(error, 0, NULL, "configuration contains a NUL byte");
        return PS_ERR_INVALID;
    }
    ps_settings_defaults(settings);
    while (offset < length) {
        size_t line_length = 0;
        while (offset < length && text[offset] != '\n' && line_length < PS_CFG_LINE_MAX - 1) {
            line[line_length++] = text[offset];
            offset++;
        }
        if (offset < length && text[offset] != '\n' && line_length == PS_CFG_LINE_MAX - 1) {
            set_error(error, line_number, NULL, "line exceeds 255 bytes");
            return PS_ERR_TOO_LARGE;
        }
        if (line_length > 0 && line[line_length - 1] == '\r') {
            line_length--;
        }
        line[line_length] = '\0';
        if (offset < length && text[offset] == '\n') {
            offset++;
        }
        ps_err_t parsed =
            parse_line(settings, seen_settings, seen_modules, section, line, line_number, error);
        if (parsed != PS_OK) {
            return parsed;
        }
        line_number++;
    }
    why[0] = '\0';
    if (ps_settings_validate(settings, why, sizeof(why)) != PS_OK) {
        set_error(error, line_number, NULL, why[0] != '\0' ? why : "validation failed");
        return PS_ERR_INVALID;
    }
    return PS_OK;
}
