/*
 * Purpose: Checks that switching printers resets owned background requests.
 * Ownership: This test owns its app, local socket pairs, and loopback listeners.
 * Threading: Single-threaded and offline.
 * Lifetime: Every test descriptor and app allocation is released before exit.
 * Related: app/ps_app_session.c, net/ps_http_async.c.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "app/ps_app_internal.h"
#include "core/ps_time.h"
#include "ps_test_util.h"
#include "ui/ps_ui_intent.h"
#include "ui/ps_ui_util.h"

ps_err_t ps_app_session_switch(ps_app *app, const char *url);

#include "test_app_switch_internal.h"

int listen_loopback(char *url, size_t capacity) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    socklen_t len = sizeof(addr);
    if (fd < 0)
        return -1;
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(fd, 8) != 0 ||
        getsockname(fd, (struct sockaddr *)&addr, &len) != 0) {
        close(fd);
        return -1;
    }
    snprintf(url, capacity, "http://127.0.0.1:%u", (unsigned)ntohs(addr.sin_port));
    return fd;
}

unsigned descriptor_count(void) {
    unsigned count = 0;
    DIR *dir = opendir("/proc/self/fd");
    PS_CHECK(dir != NULL);
    if (dir != NULL) {
        while (readdir(dir) != NULL)
            ++count;
        closedir(dir);
    }
    return count;
}

void init_app(ps_app *app) {
    ps_settings_defaults(&app->options.settings);
    ps_http_async_reset(&app->seed_job);
    ps_app_files_init(&app->files, &app->options, false, &app->startup_resp);
    ps_app_usb_init(&app->usb, &app->options, false, &app->startup_resp);
#if PS_TIER_ID >= 3
    ps_app_spools_init(&app->spools, &app->options, false, &app->startup_resp);
    ps_app_updates_init(&app->updates, &app->options, false, &app->startup_resp);
#endif
}
