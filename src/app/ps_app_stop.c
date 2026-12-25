/* Purpose: Signal-safe stop latch and nonblocking wake pipe. */
/* Ownership: Owns the latch; pipe descriptors live in ps_app. */
/* Threading: The signal handler only sets the latch and writes the pipe. */
/* Lifetime: Open and close the wake pipe around one app run. */
/* Related: app/ps_app.c and app/ps_app_loop.c. */
#include "app/ps_app_internal.h"

#include <fcntl.h>
#include <signal.h>
#include <unistd.h>

static volatile sig_atomic_t s_wake_fd = -1;
static volatile sig_atomic_t s_stop_requested = 0;

bool ps_app_stop_requested(void) {
    return s_stop_requested != 0;
}

void ps_app_request_stop(void) {
    ssize_t ignored;
    s_stop_requested = 1;
    if (s_wake_fd >= 0) {
        ignored = write(s_wake_fd, "x", 1);
        (void)ignored;
    }
}

bool ps_app_stop_open_pipe(ps_app *app) {
    if (pipe(app->wake_fds) != 0) {
        return false;
    }
    if (fcntl(app->wake_fds[0], F_SETFL, O_NONBLOCK) != 0 ||
        fcntl(app->wake_fds[1], F_SETFL, O_NONBLOCK) != 0 ||
        fcntl(app->wake_fds[0], F_SETFD, FD_CLOEXEC) != 0 ||
        fcntl(app->wake_fds[1], F_SETFD, FD_CLOEXEC) != 0) {
        close(app->wake_fds[0]);
        close(app->wake_fds[1]);
        app->wake_fds[0] = -1;
        app->wake_fds[1] = -1;
        return false;
    }
    s_wake_fd = app->wake_fds[1];
    return true;
}

void ps_app_stop_close_pipe(ps_app *app) {
    s_wake_fd = -1;
    s_stop_requested = 0;
    if (app->wake_fds[0] >= 0) {
        close(app->wake_fds[0]);
    }
    if (app->wake_fds[1] >= 0) {
        close(app->wake_fds[1]);
    }
    app->wake_fds[0] = -1;
    app->wake_fds[1] = -1;
}
