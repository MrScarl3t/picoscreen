/*
 * Purpose: Entry point for the production picoscreen binary.
 * Ownership: Owns no state; hands parsed options to the runtime coordinator.
 * Threading: Installs signal handlers that only latch shutdown.
 * Lifetime: Process lifetime; all resources closed by ps_app_run.
 * Related: app/ps_app_cli.h, app/ps_app.h.
 */
#include "app/ps_app.h"

#include <signal.h>
#include <stdio.h>
#include <string.h>

#include "app/ps_app_cli.h"
#include "core/ps_err.h"

static void on_signal(int signal_number) {
    (void)signal_number;
    ps_app_request_stop();
}

static void install_signals(void) {
    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = on_signal;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT, &action, NULL);
    sigaction(SIGTERM, &action, NULL);
}

int main(int argc, char **argv) {
    ps_app_options options;
    ps_err_t result = ps_app_cli_parse(argc, argv, &options);
    if (result != PS_OK) {
        fprintf(stderr, "picoscreen: invalid arguments\n");
        ps_app_cli_usage(argv[0]);
        return 1;
    }
    if (options.help) {
        ps_app_cli_usage(argv[0]);
        return 0;
    }
    install_signals();
    result = ps_app_run(&options);
    if (result != PS_OK) {
        fprintf(stderr, "picoscreen: %s\n", ps_err_name(result));
        return 1;
    }
    return 0;
}
