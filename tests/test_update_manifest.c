#include "ps_build_config.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "app/ps_app_self_update.h"
#include "app/ps_app_self_update_install.h"
#include "app/ps_app_self_update_manifest.h"
#include "core/ps_time.h"

static char response[16385];
static size_t response_size;
static bool hold_downloader;

int __real_execve(const char *path, char *const argv[], char *const envp[]);

int __wrap_execve(const char *path, char *const argv[], char *const envp[]) {
    bool https_only = false, redirects_https_only = false;
    if (strcmp(path, "/usr/bin/sha256sum") == 0 || strcmp(path, "/bin/sha256sum") == 0) {
        return __real_execve(path, argv, envp);
    }
    if (strcmp(path, "/usr/bin/curl") != 0 || strcmp(argv[1], "-q") != 0 ||
        strcmp(envp[0], "PATH=/usr/bin:/bin") != 0 || strcmp(envp[1], "LC_ALL=C") != 0 ||
        envp[2] != NULL) {
        _exit(22);
    }
    for (size_t i = 1; argv[i] != NULL; ++i) {
        if (strcmp(argv[i], "-k") == 0 || strcmp(argv[i], "--insecure") == 0) {
            _exit(22);
        }
        if (strcmp(argv[i], "--proto") == 0 && argv[i + 1] && strcmp(argv[i + 1], "=https") == 0) {
            https_only = true;
        }
        if (strcmp(argv[i], "--proto-redir") == 0 && argv[i + 1] &&
            strcmp(argv[i + 1], "=https") == 0) {
            redirects_https_only = true;
        }
    }
    if (!https_only || !redirects_https_only) {
        _exit(22);
    }
    while (hold_downloader) {
        pause();
    }
    size_t written = 0;
    while (written < response_size) {
        ssize_t bytes = write(STDOUT_FILENO, response + written, response_size - written);
        if (bytes <= 0) {
            _exit(23);
        }
        written += (size_t)bytes;
    }
    _exit(0);
}

static ps_err_t run_check(ps_app_self_update_release *release, int64_t advance_ms,
                          bool invalidate) {
    ps_app_self_update_check *check = NULL;
    int64_t now = ps_now_ms();
    ps_err_t result =
        ps_app_self_update_begin(&check, PS_UPDATE_CHANNEL_STABLE,
                                 "https://example.com/stable.json", "armv7l", "balanced", now);
    if (result != PS_OK) {
        return result;
    }
    if (invalidate) {
        ps_app_self_update_invalidate(check);
    }
    for (int i = 0; i < 500; ++i) {
        result = ps_app_self_update_poll(&check, ps_now_ms() + advance_ms, release);
        if (result != PS_ERR_INCOMPLETE) {
            return result;
        }
        nanosleep(&(const struct timespec){.tv_nsec = 1000000}, NULL);
    }
    ps_app_self_update_cancel(&check);
    return PS_ERR_BUSY;
}

static ps_err_t parse_variant(const char *json, const char *from, const char *to,
                              ps_app_self_update_release *release) {
    char edited[16385];
    const char *where = strstr(json, from);
    if (!where) {
        return PS_ERR_INVALID;
    }
    int bytes = snprintf(edited, sizeof(edited), "%.*s%s%s", (int)(where - json), json, to,
                         where + strlen(from));
    if (bytes < 0 || (size_t)bytes >= sizeof(edited)) {
        return PS_ERR_INVALID;
    }
    return ps_app_self_update_parse(edited, (size_t)bytes, PS_UPDATE_CHANNEL_STABLE, "armv7",
                                    "balanced", release);
}

#define REQUIRE(expr)                                          \
    do {                                                       \
        if (!(expr)) {                                         \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr); \
            return 1;                                          \
        }                                                      \
    } while (0)

static int test_confirmation(void) {
    static const char idle[] = "{\"result\":{\"status\":{\"webhooks\":{\"state\":\"ready\"},"
                               "\"print_stats\":{\"state\":\"standby\"}}}}";
    static const char printing[] = "{\"result\":{\"status\":{\"webhooks\":{\"state\":\"ready\"},"
                                   "\"print_stats\":{\"state\":\"printing\"}}}}";
    static const char duplicate[] =
        "{\"result\":{\"status\":{\"webhooks\":{\"state\":\"ready\"},"
        "\"print_stats\":{\"state\":\"printing\",\"state\":\"standby\"}}}}";
    ps_app_update_print_sample sample;
    ps_app_update_confirmation confirm;
    ps_app_update_offer offer = {
        .release = {.version = "0.0.2",
                    .commit = "0123456789abcdef0123456789abcdef01234567",
                    .tar_sha256 =
                        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
                    .installed_version = "0.0.1",
                    .installed_commit = "1123456789abcdef0123456789abcdef01234567",
                    .isa = "armv7",
                    .tier = "balanced"},
        .generation = 1,
        .checked_ms = 1000,
        .channel = PS_UPDATE_CHANNEL_STABLE,
        .port = 7125,
        .policy_path = "/fixture/policy.cfg",
        .policy_allowed = true,
    };
    REQUIRE(!ps_app_update_print_sample_parse(printing, sizeof(printing) - 1, 7125, 1200, &sample));
    REQUIRE(ps_app_update_prepare(&offer, &sample, 1201, &confirm) == PS_ERR_BUSY);
    REQUIRE(
        !ps_app_update_print_sample_parse(duplicate, sizeof(duplicate) - 1, 7125, 1200, &sample));
    REQUIRE(ps_app_update_prepare(&offer, &sample, 1201, &confirm) == PS_ERR_BUSY);
    REQUIRE(ps_app_update_print_sample_parse(idle, sizeof(idle) - 1, 7125, 1200, &sample));
    REQUIRE(ps_app_update_prepare(&offer, &sample, 2800, &confirm) == PS_ERR_STALE);
    REQUIRE(ps_app_update_prepare(&offer, &sample, 1201, &confirm) == PS_OK);
    REQUIRE(ps_app_update_confirm(&confirm, &offer, &sample, 1202, false) == PS_ERR_STALE);
    REQUIRE(ps_app_update_print_sample_parse(idle, sizeof(idle) - 1, 7125, 1300, &sample));
    REQUIRE(ps_app_update_confirm(&confirm, &offer, &sample, 1301, false) == PS_OK);
    sample.port = 7126;
    REQUIRE(ps_app_update_confirm(&confirm, &offer, &sample, 1301, false) == PS_ERR_STALE);
    sample.port = 7125;
    offer.release.tar_sha256[0] = 'b';
    REQUIRE(ps_app_update_confirm(&confirm, &offer, &sample, 1301, false) == PS_ERR_STALE);
    REQUIRE(!confirm.pending);
    REQUIRE(ps_app_update_prepare(&offer, &sample, 1301, &confirm) == PS_OK);
    offer.channel = PS_UPDATE_CHANNEL_BETA;
    REQUIRE(ps_app_update_confirm(&confirm, &offer, &sample, 1301, false) == PS_ERR_STALE);
    offer.policy_allowed = false;
    REQUIRE(ps_app_update_prepare(&offer, &sample, 1301, &confirm) == PS_ERR_READ_ONLY);
    offer.policy_allowed = true;
    strcpy(offer.release.installed_version, "0.0.3");
    REQUIRE(ps_app_update_prepare(&offer, &sample, 1301, &confirm) == PS_ERR_UNSUPPORTED);
    offer.release.installed_version[0] = '\0';
    offer.release.installed_commit[0] = '\0';
    REQUIRE(ps_app_update_prepare(&offer, &sample, 1301, &confirm) == PS_OK);
    sample.request_ms = 1400;
    REQUIRE(ps_app_update_confirm(&confirm, &offer, &sample, 1401, false) ==
            PS_ERR_CONFIRM_REQUIRED);
    REQUIRE(ps_app_update_confirm(&confirm, &offer, &sample, 1401, true) == PS_OK);
    return 0;
}

int main(int argc, char **argv) {
    char json[16385], duplicate[sizeof(json)];
    ps_app_self_update_release release;
    ps_app_update_identity identity;
    static const char build_info[] =
        "version=0.0.1\nisa=armv7\ntier=full-custom\n"
        "commit=0123456789abcdef0123456789abcdef01234567\n"
        "binary_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n";
    static const char hash_output[] =
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  /proc/1/exe\n";
    REQUIRE(test_confirmation() == 0);
    REQUIRE(ps_app_update_identity_parse(build_info, sizeof(build_info) - 1, "armv7", "full",
                                         &identity));
    REQUIRE(strcmp(identity.tier, "full-custom") == 0);
    REQUIRE(strcmp(identity.version, "0.0.1") == 0);
    REQUIRE(ps_app_update_identity_matches(&identity, hash_output, sizeof(hash_output) - 1));
    REQUIRE(!ps_app_update_identity_matches(&identity, hash_output + 1, sizeof(hash_output) - 2));
    REQUIRE(!ps_app_update_identity_parse(build_info, sizeof(build_info) - 1, "mipsel", "full",
                                          &identity));
    REQUIRE(!ps_app_update_identity_parse(build_info, sizeof(build_info) - 1, "armv7", "balanced",
                                          &identity));
    REQUIRE(argc == 2 || argc == 3);
    if (argc == 2) {
        REQUIRE(ps_app_update_identity_read(PS_BUILD_ISA, PS_BUILD_TIER, &identity));
        REQUIRE(!strcmp(identity.version, PS_VERSION));
        REQUIRE(!strcmp(identity.commit, PS_BUILD_COMMIT));
        REQUIRE(!strcmp(identity.isa, PS_BUILD_ISA));
        REQUIRE(!strcmp(identity.tier, PS_BUILD_TIER));
        REQUIRE(identity.binary_sha256[0] == '\0');
    }
    FILE *fixture = fopen(argv[1], "rb");
    REQUIRE(fixture);
    size_t size = fread(json, 1, sizeof(json) - 1, fixture);
    REQUIRE(!ferror(fixture) && feof(fixture));
    REQUIRE(fclose(fixture) == 0);
    json[size] = '\0';
    memcpy(response, json, size);
    response_size = size;
    REQUIRE(run_check(&release, 0, false) == PS_OK);
    REQUIRE(strcmp(release.version, "0.0.2") == 0);
    REQUIRE(strcmp(release.installed_version, argc == 3 ? argv[2] : PS_VERSION) == 0);
    if (argc == 2)
        REQUIRE(strcmp(release.installed_commit, PS_BUILD_COMMIT) == 0);
    response_size = sizeof(response);
    REQUIRE(run_check(&release, 0, false) == PS_ERR_TOO_LARGE);
    hold_downloader = true;
    if (argc == 2) {
        REQUIRE(run_check(&release, 60000, false) == PS_ERR_TIMEOUT);
    }
    REQUIRE(run_check(&release, 0, true) == PS_ERR_STALE);
    REQUIRE(ps_app_self_update_parse(json, size, PS_UPDATE_CHANNEL_STABLE, "armv7", "balanced",
                                     &release) == PS_OK);
    REQUIRE(strcmp(release.version, "0.0.2") == 0);
    REQUIRE(strcmp(release.commit, "0123456789abcdef0123456789abcdef01234567") == 0);
    REQUIRE(strlen(release.tar_sha256) == 64 && release.tar_sha256[0] == 'a');
    REQUIRE(parse_variant(json, "2026-01-01T00:00:00Z", "2026-02-29T00:00:00Z", &release) ==
            PS_ERR_PROTOCOL);
    REQUIRE(parse_variant(json, "2026-01-01T00:00:00Z", "2024-02-29T23:59:59Z", &release) == PS_OK);
    REQUIRE(parse_variant(json, "2026-01-01T00:00:00Z", "2024-02-29T24:00:00Z", &release) ==
            PS_ERR_PROTOCOL);
    REQUIRE(parse_variant(json, "armv7-balanced.tar.gz", "mipsel-balanced.tar.gz", &release) ==
            PS_ERR_PROTOCOL);
    REQUIRE(parse_variant(json, "armv7-balanced.zip", "armv7-eco.zip", &release) ==
            PS_ERR_PROTOCOL);
    REQUIRE(parse_variant(json, "picoscreen-armv7-balanced.zip",
                          "picoscreen-0.0.2-armv7-balanced.zip", &release) == PS_ERR_PROTOCOL);
    REQUIRE(parse_variant(json, "armv7-balanced.zip", "armv7-balanced.zip?download=1", &release) ==
            PS_OK);
    REQUIRE(parse_variant(json, "\"size_bytes\": 1234", "\"size_bytes\": 67108865", &release) ==
            PS_ERR_PROTOCOL);
    REQUIRE(parse_variant(json, "\"zip_size_bytes\": 2345", "\"zip_size_bytes\": 67108865",
                          &release) == PS_ERR_PROTOCOL);
    REQUIRE(parse_variant(json, "\"zip_size_bytes\": 2345", "\"zip_size_bytes\": 67108864",
                          &release) == PS_OK);
    REQUIRE(parse_variant(json, "\"zip_size_bytes\": 2345",
                          "\"zip_size_bytes\": 2345, \"unused\": {\"x\": 0, \"x\": 0}",
                          &release) == PS_ERR_PROTOCOL);
    REQUIRE(ps_app_self_update_parse(json, size, PS_UPDATE_CHANNEL_BETA, "armv7", "balanced",
                                     &release) == PS_ERR_PROTOCOL);
    REQUIRE(ps_app_self_update_parse(json, size, PS_UPDATE_CHANNEL_STABLE, "mipsel", "balanced",
                                     &release) == PS_ERR_PROTOCOL);
    REQUIRE(ps_app_self_update_parse(json, size, PS_UPDATE_CHANNEL_STABLE, "armv7", "eco",
                                     &release) == PS_ERR_PROTOCOL);
    int bytes = snprintf(duplicate, sizeof(duplicate), "{\"channel\":\"stable\",%s", json + 1);
    REQUIRE(bytes > 0 && (size_t)bytes < sizeof(duplicate));
    REQUIRE(ps_app_self_update_parse(duplicate, (size_t)bytes, PS_UPDATE_CHANNEL_STABLE, "armv7",
                                     "balanced", &release) == PS_ERR_PROTOCOL);
    REQUIRE(ps_app_self_update_parse(json, size / 2, PS_UPDATE_CHANNEL_STABLE, "armv7", "balanced",
                                     &release) == PS_ERR_PROTOCOL);
    char *checksum_url = strstr(json, "https://example.com/releases/v0.0.2/stable-SHA256SUMS");
    REQUIRE(checksum_url);
    checksum_url[0] = 'x';
    REQUIRE(ps_app_self_update_parse(json, size, PS_UPDATE_CHANNEL_STABLE, "armv7", "balanced",
                                     &release) == PS_ERR_PROTOCOL);
    REQUIRE(ps_app_self_update_parse(json, sizeof(json), PS_UPDATE_CHANNEL_STABLE, "armv7",
                                     "balanced", &release) == PS_ERR_TOO_LARGE);
    ps_app_self_update_check *check = NULL;
    REQUIRE(ps_app_self_update_begin(&check, PS_UPDATE_CHANNEL_STABLE, "http://example.com",
                                     "armv7", "balanced", 0) == PS_ERR_INVALID);
    REQUIRE(check == NULL);
    REQUIRE(ps_app_self_update_begin(&check, PS_UPDATE_CHANNEL_STABLE, NULL, "riscv64", "balanced",
                                     0) == PS_ERR_UNSUPPORTED);
    REQUIRE(check == NULL);
    return 0;
}
