#include "app/ps_app_self_update_manifest.h"

#include <stdio.h>
#include <string.h>

#include "app/ps_app_self_update.h"
#include "yyjson.h"

#define ARCHIVE_MAX (64u * 1024u * 1024u)
#define URL_MAX 2048u
#define ALNUM "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"

static const char *select_name(const char *text, const char *const *names, size_t count) {
    for (size_t i = 0; text && i < count; ++i) {
        if (strcmp(text, names[i]) == 0) {
            return names[i];
        }
    }
    return NULL;
}

const char *ps_app_update_manifest_isa(const char *text) {
    static const char *const isas[] = {"armv7", "aarch64", "mipsel", "x86_64"};
    return select_name(text, isas, sizeof(isas) / sizeof(*isas));
}

const char *ps_app_update_manifest_tier(const char *text) {
    static const char *const tiers[] = {"ultra-eco", "eco",  "balanced",
                                        "pro",       "full", "full-custom"};
    return select_name(text, tiers, sizeof(tiers) / sizeof(*tiers));
}

static const char *json_text(yyjson_val *val, size_t max) {
    const char *s = yyjson_get_str(val);
    size_t length = yyjson_get_len(val);
    return s && length > 0 && length <= max && strlen(s) == length ? s : NULL;
}

/* Bound the walk as well as the downloaded bytes. Reject duplicates at every depth. */
static bool unique_keys(yyjson_val *val, unsigned depth) {
    yyjson_val *key, *child;
    size_t i, n;
    if (depth > 32) {
        return false;
    }
    yyjson_obj_foreach(val, i, n, key, child) {
        yyjson_obj_iter iter = yyjson_obj_iter_with(val);
        for (yyjson_val *other = yyjson_obj_iter_next(&iter); other && other != key;
             other = yyjson_obj_iter_next(&iter)) {
            if (yyjson_equals(key, other)) {
                return false;
            }
        }
        if (!unique_keys(child, depth + 1)) {
            return false;
        }
    }
    yyjson_arr_foreach(val, i, n, child) {
        if (!unique_keys(child, depth + 1)) {
            return false;
        }
    }
    return true;
}

static bool valid_port(const char *port, const char *end) {
    unsigned value = 0;
    for (; port < end; ++port) {
        if (*port < '0' || *port > '9') {
            return false;
        }
        value = value * 10 + (unsigned)(*port - '0');
        if (value > 65535) {
            return false;
        }
    }
    return value != 0;
}

bool ps_app_update_manifest_https_url(const char *url) {
    if (!url || strnlen(url, URL_MAX + 1) > URL_MAX || strncmp(url, "https://", 8) != 0) {
        return false;
    }
    for (const char *s = url; *s; ++s) {
        if ((unsigned char)*s <= 32 || (unsigned char)*s >= 127 || *s == '\\' || *s == '#') {
            return false;
        }
    }
    const char *host = url + 8;
    const char *end = host + strcspn(host, "/?");
    if (host == end || memchr(host, '@', (size_t)(end - host))) {
        return false;
    }
    if (*host == '[') {
        const char *close = memchr(host, ']', (size_t)(end - host));
        if (!close || close == host + 1) {
            return false;
        }
        ++close;
        return close == end || (*close == ':' && valid_port(close + 1, end));
    }
    const char *port = memchr(host, ':', (size_t)(end - host));
    return !port || (port != host && valid_port(port + 1, end));
}

static bool valid_tag(const char *tag) {
    return tag && strchr(ALNUM, *tag) && strspn(tag, ALNUM "._-") == strlen(tag);
}

static unsigned number(const char *s, size_t digits) {
    unsigned value = 0;
    for (size_t i = 0; i < digits; ++i) {
        if (s[i] < '0' || s[i] > '9') {
            return 10000;
        }
        value = value * 10 + (unsigned)(s[i] - '0');
    }
    return value;
}

static bool valid_timestamp(const char *date) {
    static const unsigned days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (!date || strlen(date) != 20 || date[4] != '-' || date[7] != '-' || date[10] != 'T' ||
        date[13] != ':' || date[16] != ':' || date[19] != 'Z') {
        return false;
    }
    unsigned year = number(date, 4), month = number(date + 5, 2), day = number(date + 8, 2);
    if (!year || year > 9999 || !month || month > 12 || !day) {
        return false;
    }
    bool leap = year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
    return day <= days[month - 1] + (month == 2 && leap) && number(date + 11, 2) <= 23 &&
           number(date + 14, 2) <= 59 && number(date + 17, 2) <= 59;
}

static bool digest(const char *text, size_t length) {
    return text && strlen(text) == length && strspn(text, "0123456789abcdef") == length;
}

static bool archive_url(const char *url, const char *version, const char *isa, const char *tier,
                        const char *suffix) {
    if (!ps_app_update_manifest_https_url(url)) {
        return false;
    }
    const char *path = url + 8 + strcspn(url + 8, "/?");
    if (*path != '/') {
        return false;
    }
    const char *end = path + strcspn(path, "?");
    const char *name = end;
    while (name > path && name[-1] != '/') {
        --name;
    }
    char expected[96];
    int bytes = version
                    ? snprintf(expected, sizeof(expected), "picoscreen-%s-%s-%s%s", version, isa,
                               tier, suffix)
                    : snprintf(expected, sizeof(expected), "picoscreen-%s-%s%s", isa, tier, suffix);
    return bytes > 0 && (size_t)bytes < sizeof(expected) && bytes == end - name &&
           memcmp(name, expected, (size_t)bytes) == 0;
}

static bool artifact_valid(yyjson_val *entry, const char *version, const char *isa,
                           const char *tier) {
    static const struct {
        const char *url, *suffix, *sha, *size;
    } types[] = {{"tar_url", ".tar.gz", "sha256", "size_bytes"},
                 {"zip_url", ".zip", "zip_sha256", "zip_size_bytes"}};
    for (size_t i = 0; i < sizeof(types) / sizeof(*types); ++i) {
        const char *url = json_text(yyjson_obj_get(entry, types[i].url), URL_MAX);
        const char *sha = json_text(yyjson_obj_get(entry, types[i].sha), 64);
        uint64_t size = yyjson_get_uint(yyjson_obj_get(entry, types[i].size));
        if (!archive_url(url, i == 0 ? version : NULL, isa, tier, types[i].suffix) ||
            !digest(sha, 64) || size == 0 || size > ARCHIVE_MAX) {
            return false;
        }
    }
    return true;
}

static bool artifacts_valid(yyjson_val *artifacts, const char *version) {
    yyjson_val *isa_key, *tiers, *tier_key, *entry;
    size_t i, n, j, m;
    if (!yyjson_is_obj(artifacts)) {
        return false;
    }
    yyjson_obj_foreach(artifacts, i, n, isa_key, tiers) {
        const char *isa = ps_app_update_manifest_isa(json_text(isa_key, 7));
        if (!isa || !yyjson_is_obj(tiers)) {
            return false;
        }
        yyjson_obj_foreach(tiers, j, m, tier_key, entry) {
            const char *tier = ps_app_update_manifest_tier(json_text(tier_key, 11));
            if (!tier || !artifact_valid(entry, version, isa, tier)) {
                return false;
            }
        }
    }
    return true;
}

ps_err_t ps_app_self_update_parse(const char *json, size_t size, ps_update_channel channel,
                                  const char *isa, const char *tier,
                                  ps_app_self_update_release *release) {
    const char *wanted = ps_update_channel_name(channel);
    if (release)
        *release = (ps_app_self_update_release){0};
    if (!json || !wanted || !isa || !tier || !release || size == 0) {
        return PS_ERR_INVALID;
    }
    if (size > PS_UPDATE_MANIFEST_MAX) {
        return PS_ERR_TOO_LARGE;
    }
    yyjson_doc *doc = yyjson_read(json, size, 0);
    if (!doc) {
        return PS_ERR_PROTOCOL;
    }
    yyjson_val *root = yyjson_doc_get_root(doc);
    const char *version = json_text(yyjson_obj_get(root, "version"), sizeof(release->version) - 1);
    const char *commit = json_text(yyjson_obj_get(root, "commit"), 40);
    yyjson_val *artifacts = yyjson_obj_get(root, "artifacts");
    yyjson_val *entry = yyjson_obj_get(yyjson_obj_get(artifacts, isa), tier);
    ps_err_t error = PS_ERR_PROTOCOL;
    if (yyjson_equals_str(yyjson_obj_get(root, "channel"), wanted) &&
        ps_update_version_compare(version, version) == 0 && digest(commit, 40) &&
        valid_tag(json_text(yyjson_obj_get(root, "tag"), 128)) &&
        valid_timestamp(json_text(yyjson_obj_get(root, "published_utc"), 20)) &&
        ps_app_update_manifest_https_url(
            json_text(yyjson_obj_get(root, "release_notes_url"), URL_MAX)) &&
        ps_app_update_manifest_https_url(
            json_text(yyjson_obj_get(root, "installer_url"), URL_MAX)) &&
        ps_app_update_manifest_https_url(
            json_text(yyjson_obj_get(root, "sha256sums_url"), URL_MAX)) &&
        entry && unique_keys(root, 0) && artifacts_valid(artifacts, version)) {
        snprintf(release->version, sizeof(release->version), "%s", version);
        memcpy(release->commit, commit, sizeof(release->commit));
        memcpy(release->tar_sha256, yyjson_get_str(yyjson_obj_get(entry, "sha256")),
               sizeof(release->tar_sha256));
        error = PS_OK;
    }
    yyjson_doc_free(doc);
    return error;
}
