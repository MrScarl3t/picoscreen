#include "config/ps_printers_int.h"

#include <errno.h>
#include <string.h>
#include <sys/stat.h>

static ps_printers_store s_store;

ps_printers_store *ps_printers_state(void) {
    return &s_store;
}

static void clear_store(void) {
    memset(&s_store, 0, sizeof(s_store));
}

static bool duplicate_profile(size_t count, const char *host, int32_t port, size_t skip) {
    size_t index;
    for (index = 0; index < count; index++) {
        if (index == skip) {
            continue;
        }
        if (s_store.profiles[index].port == port &&
            strcmp(s_store.profiles[index].host, host) == 0) {
            return true;
        }
    }
    return false;
}

static void seed_store(const char *current_url, const char *default_name) {
    ps_printer_profile *profile = &s_store.profiles[0];
    memset(s_store.profiles, 0, sizeof(s_store.profiles));
    s_store.count = 1;
    s_store.active = 0;
    if (default_name != NULL && ps_printers_valid_name(default_name)) {
        (void)ps_printers_copy_text(profile->name, sizeof(profile->name), default_name);
    } else {
        (void)ps_printers_copy_text(profile->name, sizeof(profile->name), "Printer 1");
    }
    if (!ps_printers_parse_url_host_port(current_url, profile->host, sizeof(profile->host),
                                         &profile->port, &profile->tls)) {
        (void)ps_printers_copy_text(profile->host, sizeof(profile->host), "127.0.0.1");
        profile->port = 7125;
    }
    ps_printer_caps_default(&profile->caps);
}

ps_err_t ps_printers_init(const char *config_path, const char *current_url,
                          const char *default_name) {
    clear_store();
    if (!ps_printers_derive_path(config_path, s_store.path, sizeof(s_store.path))) {
        clear_store();
        return PS_ERR_INVALID;
    }
    if (ps_printers_load()) {
        return PS_OK;
    }
    struct stat state;
    if (lstat(s_store.path, &state) == 0 || errno != ENOENT) {
        clear_store();
        return PS_ERR_IO;
    }
    seed_store(current_url, default_name);
    return ps_printers_save();
}

size_t ps_printers_count(void) {
    return s_store.count;
}

const ps_printer_profile *ps_printers_at(size_t index) {
    if (index >= s_store.count) {
        return NULL;
    }
    return &s_store.profiles[index];
}

size_t ps_printers_active(void) {
    return s_store.active;
}

ps_err_t ps_printers_add(const char *name, const char *host, int32_t port) {
    ps_printer_profile *slot;
    ps_err_t result;
    if (!ps_printers_valid_name(name) || !ps_printers_valid_host(host) ||
        !ps_printers_valid_port(port)) {
        return PS_ERR_INVALID;
    }
    if (s_store.count >= PS_PRINTERS_MAX) {
        return PS_ERR_TOO_LARGE;
    }
    if (duplicate_profile(s_store.count, host, port, PS_PRINTERS_MAX)) {
        return PS_ERR_INVALID;
    }
    slot = &s_store.profiles[s_store.count];
    memset(slot, 0, sizeof(*slot));
    (void)ps_printers_copy_text(slot->name, sizeof(slot->name), name);
    (void)ps_printers_copy_text(slot->host, sizeof(slot->host), host);
    slot->port = port;
    ps_printer_caps_default(&slot->caps);
    s_store.count++;
    result = ps_printers_save();
    if (result != PS_OK) {
        s_store.count--;
        memset(slot, 0, sizeof(*slot));
        return result;
    }
    return PS_OK;
}

ps_err_t ps_printers_update(size_t index, const char *name, const char *host, int32_t port) {
    ps_printer_profile previous;
    ps_err_t result;
    if (index >= s_store.count || !ps_printers_valid_name(name) || !ps_printers_valid_host(host) ||
        !ps_printers_valid_port(port)) {
        return PS_ERR_INVALID;
    }
    if (duplicate_profile(s_store.count, host, port, index)) {
        return PS_ERR_INVALID;
    }
    previous = s_store.profiles[index];
    memset(&s_store.profiles[index], 0, sizeof(s_store.profiles[index]));
    (void)ps_printers_copy_text(s_store.profiles[index].name, sizeof(s_store.profiles[index].name),
                                name);
    (void)ps_printers_copy_text(s_store.profiles[index].host, sizeof(s_store.profiles[index].host),
                                host);
    s_store.profiles[index].port = port;
    s_store.profiles[index].tls = previous.tls;
    if (strcmp(previous.host, host) == 0 && previous.port == port) {
        s_store.profiles[index].caps = previous.caps;
    } else {
        ps_printer_caps_default(&s_store.profiles[index].caps);
    }
    result = ps_printers_save();
    if (result != PS_OK) {
        s_store.profiles[index] = previous;
        return result;
    }
    return PS_OK;
}

ps_err_t ps_printers_remove(size_t index) {
    ps_printer_profile previous[PS_PRINTERS_MAX];
    size_t previous_active;
    size_t previous_count;
    ps_err_t result;
    size_t cursor;
    if (index >= s_store.count || s_store.count <= 1) {
        return PS_ERR_INVALID;
    }
    memcpy(previous, s_store.profiles, sizeof(previous));
    previous_active = s_store.active;
    previous_count = s_store.count;
    for (cursor = index; cursor + 1u < s_store.count; cursor++) {
        s_store.profiles[cursor] = s_store.profiles[cursor + 1u];
    }
    s_store.count--;
    memset(&s_store.profiles[s_store.count], 0, sizeof(s_store.profiles[s_store.count]));
    if (s_store.active > index) {
        s_store.active--;
    } else if (s_store.active >= s_store.count) {
        s_store.active = s_store.count - 1u;
    }
    result = ps_printers_save();
    if (result != PS_OK) {
        memcpy(s_store.profiles, previous, sizeof(previous));
        s_store.active = previous_active;
        s_store.count = previous_count;
        return result;
    }
    return PS_OK;
}

bool ps_printers_url(size_t index, char *out, size_t cap) {
    if (index >= s_store.count) {
        return false;
    }
    return ps_printers_format_url(&s_store.profiles[index], out, cap);
}

ps_err_t ps_printers_activate(size_t index, char *url_out, size_t url_cap) {
    char url[PS_PRINTER_HOST_MAX + 32];
    size_t previous;
    size_t length;
    ps_err_t result;
    if (index >= s_store.count || url_out == NULL || url_cap == 0) {
        return PS_ERR_INVALID;
    }
    if (!ps_printers_format_url(&s_store.profiles[index], url, sizeof(url))) {
        return PS_ERR_INVALID;
    }
    length = strlen(url);
    if (length + 1u > url_cap) {
        return PS_ERR_TOO_LARGE;
    }
    previous = s_store.active;
    s_store.active = index;
    result = ps_printers_save();
    if (result != PS_OK) {
        s_store.active = previous;
        return result;
    }
    memcpy(url_out, url, length + 1u);
    return PS_OK;
}

ps_err_t ps_printers_set_caps(size_t index, const ps_printer_caps_cache *caps) {
    ps_printer_caps_cache previous;
    ps_err_t result;
    if (index >= s_store.count || !ps_printers_caps_valid(caps)) {
        return PS_ERR_INVALID;
    }
    previous = s_store.profiles[index].caps;
    s_store.profiles[index].caps = *caps;
    result = ps_printers_save();
    if (result != PS_OK) {
        s_store.profiles[index].caps = previous;
        return result;
    }
    return PS_OK;
}

bool ps_printers_caps(size_t index, ps_printer_caps_cache *out) {
    if (index >= s_store.count || out == NULL) {
        return false;
    }
    *out = s_store.profiles[index].caps;
    return true;
}
