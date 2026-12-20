/* See ps_self_update.h for the contract. */
#include "net/ps_self_update.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *ps_update_channel_name(ps_update_channel channel) {
    static const char *names[] = {"stable", "beta", "nightly"};
    return channel >= PS_UPDATE_CHANNEL_STABLE && channel <= PS_UPDATE_CHANNEL_NIGHTLY
               ? names[channel]
               : NULL;
}

bool ps_update_channel_parse(const char *text, ps_update_channel *out) {
    ps_update_channel channel;
    if (text == NULL || out == NULL)
        return false;
    for (channel = PS_UPDATE_CHANNEL_STABLE; channel <= PS_UPDATE_CHANNEL_NIGHTLY; channel++) {
        if (strcmp(text, ps_update_channel_name(channel)) == 0) {
            *out = channel;
            return true;
        }
    }
    return false;
}

static bool version_part(const char **cursor, unsigned long *value) {
    const char *p = *cursor;
    char *end;
    if (!isdigit((unsigned char)*p) || (*p == '0' && isdigit((unsigned char)p[1])))
        return false;
    *value = strtoul(p, &end, 10);
    if (end == p || *value > 999999UL)
        return false;
    *cursor = end;
    return true;
}

static bool parse_version(const char *text, unsigned long parts[3]) {
    const char *p = text;
    unsigned int i;
    if (text == NULL)
        return false;
    for (i = 0; i < 3; i++) {
        if (!version_part(&p, &parts[i]))
            return false;
        if (i < 2 && *p++ != '.')
            return false;
    }
    return *p == '\0';
}

int ps_update_version_compare(const char *left, const char *right) {
    unsigned long a[3], b[3];
    unsigned int i;
    if (!parse_version(left, a) || !parse_version(right, b))
        return 2;
    for (i = 0; i < 3; i++)
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    return 0;
}

static bool valid_commit(const char *commit) {
    size_t i;
    if (commit == NULL || strlen(commit) != 40)
        return false;
    for (i = 0; i < 40; i++) {
        if (!(isdigit((unsigned char)commit[i]) || (commit[i] >= 'a' && commit[i] <= 'f')))
            return false;
    }
    return true;
}

bool ps_update_identity_changed(const char *installed_version, const char *installed_commit,
                                const char *available_version, const char *available_commit) {
    int version = ps_update_version_compare(installed_version, available_version);
    if (version == 2 || version > 0)
        return false;
    if (version < 0)
        return valid_commit(installed_commit) && valid_commit(available_commit);
    return valid_commit(installed_commit) && valid_commit(available_commit) &&
           strcmp(installed_commit, available_commit) != 0;
}

bool ps_update_install_allowed(bool policy_allowed, bool printing, bool paused, bool state_known,
                               bool request_fresh, bool install_busy) {
    return policy_allowed && !printing && !paused && state_known && request_fresh && !install_busy;
}

bool ps_update_manifest_url(const char *base, ps_update_channel channel, char *out,
                            size_t out_size) {
    const char *name = ps_update_channel_name(channel);
    int written;
    if (base == NULL || out == NULL || out_size == 0 || name == NULL || base[0] == '\0')
        return false;
    if ((strncmp(base, "https://", 8) != 0 && strncmp(base, "http://", 7) != 0) ||
        base[strlen(base) - 1] != '/' || strpbrk(base, "\r\n") != NULL)
        return false;
    written = snprintf(out, out_size, "%s%s.json", base, name);
    return written > 0 && (size_t)written < out_size;
}
