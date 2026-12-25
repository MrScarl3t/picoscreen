#include "ps_build_config.h"
#include <fcntl.h>
#include <poll.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "app/ps_app_self_update.h"
#include "app/ps_app_self_update_install.h"
#include "app/ps_app_self_update_manifest.h"
#include "core/ps_time.h"

#define REQUIRE(expr)                                          \
    do {                                                       \
        if (!(expr)) {                                         \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr); \
            return 1;                                          \
        }                                                      \
    } while (0)

static char response[16385];
static size_t response_size;
static bool hold_downloader;
static bool reject_download;
static int download_notice = -1;
static int watched_fd = -1;
static unsigned reads;
static char executable_path[128];
static enum { REAL_HASH, FAIL_HASH, HOLD_HASH, WRONG_HASH, MATCH_HASH } hash_mode;

int __real_execve(const char *path, char *const argv[], char *const envp[]);
ssize_t __real_readlink(const char *path, char *buf, size_t size);
ssize_t __real_read(int fd, void *buf, size_t size);

ssize_t __wrap_readlink(const char *path, char *buf, size_t size) {
    if (executable_path[0] && strcmp(path, "/proc/self/exe") == 0) {
        size_t length = strlen(executable_path);
        if (length > size)
            length = size;
        memcpy(buf, executable_path, length);
        return (ssize_t)length;
    }
    return __real_readlink(path, buf, size);
}

ssize_t __wrap_read(int fd, void *buf, size_t size) {
    if (fd != watched_fd)
        return __real_read(fd, buf, size);
    ssize_t got = __real_read(fd, buf, size < 128 ? size : 128);
    reads += got > 0;
    return got;
}

int __wrap_execve(const char *path, char *const argv[], char *const envp[]) {
    bool https_only = false, redirects_https_only = false;
    if (strcmp(path, "/bin/sh") == 0)
        return __real_execve(path, argv, envp);
    if (strcmp(path, "/usr/bin/sha256sum") == 0 || strcmp(path, "/bin/sha256sum") == 0) {
        if (hash_mode == FAIL_HASH)
            _exit(1);
        if (hash_mode == WRONG_HASH || hash_mode == MATCH_HASH) {
            char output[72];
            memset(output, hash_mode == MATCH_HASH ? 'a' : 'f', 64);
            memcpy(output + 64, "  exe\n", 6);
            if (write(STDOUT_FILENO, output, 70) != 70)
                _exit(1);
            _exit(0);
        }
        while (hash_mode == HOLD_HASH)
            pause();
        return __real_execve(path, argv, envp);
    }
    if (reject_download) {
        if (write(download_notice, "x", 1) != 1)
            _exit(23);
        _exit(22);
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

static int test_worker_fixture(void) {
    char prefix[] = "/tmp/pico-update-test-XXXXXX";
    char bin[128], info[128], helper[128], linked_info[128];
    static const char installed_info[] =
        "version=0.0.1\nisa=armv7\ntier=balanced\n"
        "commit=0123456789abcdef0123456789abcdef01234567\n"
        "binary_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n";
    ps_app_self_update_release release;
    REQUIRE(mkdtemp(prefix));
    snprintf(bin, sizeof(bin), "%s/bin", prefix);
    snprintf(info, sizeof(info), "%s/bin/BUILD-INFO", prefix);
    snprintf(helper, sizeof(helper), "%s/bin/picoscreen-self-update.sh", prefix);
    snprintf(linked_info, sizeof(linked_info), "%s/bin/linked-info", prefix);
    snprintf(executable_path, sizeof(executable_path), "%s/bin/picoscreen", prefix);
    REQUIRE(mkdir(bin, 0700) == 0);
    FILE *file = fopen(linked_info, "w");
    REQUIRE(file && fputs(installed_info, file) >= 0 && fclose(file) == 0);
    REQUIRE(symlink("linked-info", info) == 0);
    hash_mode = FAIL_HASH;
    REQUIRE(run_check(&release, 0, false) == PS_OK);
    REQUIRE(!strcmp(release.installed_version, PS_VERSION) && !release.installed_commit[0]);
    REQUIRE(unlink(info) == 0 && unlink(linked_info) == 0);
    REQUIRE(!ps_app_update_identity_restart_required("armv7", "balanced"));
    static const char identity_template[] =
        "version=%s\nisa=armv7\ntier=balanced\ncommit=%s\n"
        "binary_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n";
    if (strlen(PS_BUILD_COMMIT) == 40) {
        file = fopen(info, "w");
        REQUIRE(file && fprintf(file, identity_template, PS_VERSION, PS_BUILD_COMMIT) > 0 &&
                fclose(file) == 0);
        REQUIRE(!ps_app_update_identity_restart_required("armv7", "balanced"));
        file = fopen(info, "w");
        REQUIRE(file && fprintf(file, identity_template, "255.255.255", PS_BUILD_COMMIT) > 0 &&
                fclose(file) == 0);
        REQUIRE(ps_app_update_identity_restart_required("armv7", "balanced"));
    }
    file = fopen(info, "w");
    REQUIRE(file && fputs(installed_info, file) >= 0 && fclose(file) == 0);
    REQUIRE(ps_app_update_identity_restart_required("armv7", "balanced"));
    hash_mode = REAL_HASH;
    file = fopen(info, "w");
    REQUIRE(file && fputs("invalid metadata\n", file) >= 0 && fclose(file) == 0);
    REQUIRE(!ps_app_update_identity_restart_required("armv7", "balanced"));
    REQUIRE(run_check(&release, 0, false) == PS_OK);
    REQUIRE(!strcmp(release.installed_version, PS_VERSION) && !release.installed_commit[0]);

    ps_app_self_update_check *check = NULL;
    int64_t now = ps_now_ms();
    REQUIRE(ps_app_self_update_begin(&check, PS_UPDATE_CHANNEL_STABLE, NULL, "armv7", "balanced",
                                     now) == PS_OK);
    REQUIRE(ps_app_self_update_deadline(check) > now);
    watched_fd = ps_app_self_update_fd(check);
    REQUIRE(watched_fd >= 0);
    struct pollfd ready = {.fd = watched_fd, .events = POLLIN};
    REQUIRE(poll(&ready, 1, 2000) > 0 && (ready.revents & POLLIN));
    ps_err_t step = ps_app_self_update_poll(&check, ps_now_ms(), &release);
    watched_fd = -1;
    REQUIRE((step == PS_OK || step == PS_ERR_INCOMPLETE) && reads > 1);
    ps_app_self_update_cancel(&check);
    REQUIRE(ps_app_self_update_fd(check) == -1 && ps_app_self_update_deadline(check) == 0);

    file = fopen(info, "w");
    REQUIRE(file && fputs(installed_info, file) >= 0 && fclose(file) == 0);
    int notices[2];
    REQUIRE(pipe(notices) == 0);
    download_notice = notices[1];
    reject_download = true;
    hash_mode = FAIL_HASH;
    REQUIRE(run_check(&release, 0, false) == PS_ERR_HTTP);
    REQUIRE(close(notices[1]) == 0);
    char notice = 0;
    REQUIRE(read(notices[0], &notice, 1) == 1 && notice == 'x');
    REQUIRE(read(notices[0], &notice, 1) == 0 && close(notices[0]) == 0);
    reject_download = false;
    hash_mode = WRONG_HASH;
    REQUIRE(run_check(&release, 0, false) == PS_OK);
    REQUIRE(!strcmp(release.installed_version, PS_VERSION) && !release.installed_commit[0]);
    if (strlen(PS_BUILD_COMMIT) == 40) {
        file = fopen(info, "w");
        REQUIRE(
            file &&
            fprintf(
                file,
                "version=%s\nisa=armv7\ntier=balanced\ncommit=%s\n"
                "binary_sha256=aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa\n",
                PS_VERSION, PS_BUILD_COMMIT) > 0 &&
            fclose(file) == 0);
        hash_mode = FAIL_HASH;
        REQUIRE(run_check(&release, 0, false) == PS_ERR_IO);
        hash_mode = HOLD_HASH;
        REQUIRE(run_check(&release, 6000, false) == PS_ERR_TIMEOUT);
        hash_mode = WRONG_HASH;
        REQUIRE(run_check(&release, 0, false) == PS_ERR_PROTOCOL);
        hash_mode = MATCH_HASH;
        REQUIRE(run_check(&release, 0, false) == PS_OK);
        REQUIRE(!strcmp(release.installed_version, PS_VERSION) &&
                !strcmp(release.installed_commit, PS_BUILD_COMMIT));
    }
    hash_mode = REAL_HASH;
    REQUIRE(unlink(info) == 0);

    ps_app_update_offer offer = {
        .release = {.version = "0.0.2",
                    .commit = "0123456789abcdef0123456789abcdef01234567",
                    .tar_sha256 =
                        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",
                    .installed_version = "0.0.1",
                    .isa = "armv7",
                    .tier = "balanced"},
        .generation = 1,
        .checked_ms = 1000,
        .channel = PS_UPDATE_CHANNEL_STABLE,
        .port = 7125,
        .policy_path = "/fixture/policy.cfg",
        .policy_allowed = true,
    };
    ps_app_update_print_sample sample = {.request_ms = 1200, .port = 7125, .idle = true};
    ps_app_update_confirmation confirm;
    pid_t pid = 0;
    REQUIRE(ps_app_update_prepare(&offer, &sample, 1200, &confirm) == PS_OK);
    REQUIRE(symlink("/bin/true", helper) == 0);
    REQUIRE(ps_app_update_launch(&confirm, &offer, &sample, 1200, true, &pid) ==
            PS_ERR_UNSUPPORTED);
    REQUIRE(unlink(helper) == 0);
    file = fopen(helper, "w");
    REQUIRE(file &&
            fputs("#!/bin/sh\n"
                  "test \"$0\" = \"$2/bin/picoscreen-self-update.sh\" && "
                  "test \"$1\" = --launch && test \"$#\" = 13\n",
                  file) >= 0 &&
            fclose(file) == 0);
    REQUIRE(chmod(helper, 0700) == 0 && chmod(bin, 0770) == 0);
    REQUIRE(ps_app_update_launch(&confirm, &offer, &sample, 1200, true, &pid) ==
            PS_ERR_UNSUPPORTED);
    REQUIRE(chmod(bin, 0700) == 0);
    REQUIRE(ps_app_update_launch(&confirm, &offer, &sample, 1200, true, &pid) == PS_OK);
    int status;
    REQUIRE(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    REQUIRE(unlink(helper) == 0 && rmdir(bin) == 0 && rmdir(prefix) == 0);
    executable_path[0] = '\0';
    return 0;
}

int test_update_worker(const char *json, size_t size, const char *installed) {
    ps_app_self_update_release release;
    memcpy(response, json, size);
    response_size = size;
    REQUIRE(run_check(&release, 0, false) == PS_OK);
    REQUIRE(strcmp(release.version, "0.0.2") == 0);
    REQUIRE(strcmp(release.installed_version, installed ? installed : PS_VERSION) == 0);
    if (!installed) {
        REQUIRE(!release.installed_commit[0]);
        REQUIRE(test_worker_fixture() == 0);
    }
    response_size = sizeof(response);
    REQUIRE(run_check(&release, 0, false) == PS_ERR_TOO_LARGE);
    hold_downloader = true;
    if (!installed) {
        REQUIRE(run_check(&release, 60000, false) == PS_ERR_TIMEOUT);
    }
    REQUIRE(run_check(&release, 0, true) == PS_ERR_STALE);
    return 0;
}
