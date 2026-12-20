#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "app/ps_app_self_update_flow.h"
#include "net/ps_http_async.h"

#define REQUIRE(expr)                                          \
    do {                                                       \
        if (!(expr)) {                                         \
            fprintf(stderr, "line %d: %s\n", __LINE__, #expr); \
            return 1;                                          \
        }                                                      \
    } while (0)

static const char standby[] = "{\"result\":{\"status\":{\"webhooks\":{\"state\":\"ready\"},"
                              "\"print_stats\":{\"state\":\"standby\"}}}}";
static const char paused[] = "{\"result\":{\"status\":{\"webhooks\":{\"state\":\"ready\"},"
                             "\"print_stats\":{\"state\":\"paused\"}}}}";

static const char *response_body;
static unsigned queries, launches, reaps;
static bool http_ready, child_exit, child_failed;
static bool launch_live_child;
static pid_t live_child;

void ps_http_async_reset(ps_http_async *job) {
    job->fd = -1;
    job->state = PS_HTTP_ASYNC_IDLE;
}

ps_err_t ps_http_async_begin(ps_http_async *job, const ps_url *url, const char *path,
                             const char *token, const ps_http_timeouts *timeouts) {
    if (strcmp(url->host, "127.0.0.1") || url->tls || url->port != 7125 ||
        strcmp(path, PS_APP_UPDATE_PRINT_QUERY) || token || timeouts->total_ms > 1500) {
        return PS_ERR_INVALID;
    }
    ++queries;
    job->fd = 3;
    job->state = PS_HTTP_ASYNC_RECEIVING;
    return PS_OK;
}

short ps_http_async_events(const ps_http_async *job) {
    return ps_http_async_active(job) ? 1 : 0;
}

int64_t ps_http_async_deadline(const ps_http_async *job) {
    return ps_http_async_active(job) ? 2500 : 0;
}

bool ps_http_async_active(const ps_http_async *job) {
    return job->state != PS_HTTP_ASYNC_IDLE;
}

bool ps_http_async_step(ps_http_async *job, ps_http_response *response) {
    if (!ps_http_async_active(job) || !http_ready) {
        return false;
    }
    response->status = 200;
    response->body_length = strlen(response_body);
    memcpy(response->body, response_body, response->body_length);
    return true;
}

ps_err_t ps_http_async_error(const ps_http_async *job) {
    (void)job;
    return PS_OK;
}

void ps_http_async_abort(ps_http_async *job) {
    ps_http_async_reset(job);
}

ps_err_t __wrap_ps_app_update_launch(ps_app_update_confirmation *confirmation,
                                     const ps_app_update_offer *offer,
                                     const ps_app_update_print_sample *fresh, int64_t now,
                                     bool allow_unknown, pid_t *child) {
    ps_err_t error = ps_app_update_confirm(confirmation, offer, fresh, now, allow_unknown);
    if (error == PS_OK) {
        if (strcmp(offer->policy_path, "/fixture/policy.cfg")) {
            return PS_ERR_INVALID;
        }
        ++launches;
        *child = 7;
        if (launch_live_child) {
            live_child = fork();
            if (live_child < 0) {
                *child = 0;
                return PS_ERR_IO;
            }
            if (live_child == 0) {
                alarm(3);
                for (;;) {
                    pause();
                }
            }
            *child = live_child;
        }
        confirmation->pending = false;
    }
    return error;
}

pid_t __real_waitpid(pid_t pid, int *status, int options);

pid_t __wrap_waitpid(pid_t pid, int *status, int options) {
    if (live_child > 0 && pid == live_child) {
        return __real_waitpid(pid, status, options);
    }
    if (pid != 7 || options != WNOHANG) {
        return -1;
    }
    ++reaps;
    if (child_exit && status) {
        *status = child_failed ? 1 << 8 : 0;
    }
    return child_exit ? pid : 0;
}

int main(void) {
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
    ps_app_update_flow *flow = NULL;
    ps_app_update_offer bad_policy = offer;
    bad_policy.policy_path[0] = '\0';
    REQUIRE(ps_app_update_flow_request(&flow, &bad_policy, 1200) == PS_ERR_READ_ONLY);
    strcpy(bad_policy.policy_path, "policy.cfg");
    REQUIRE(ps_app_update_flow_request(&flow, &bad_policy, 1200) == PS_ERR_READ_ONLY);
    REQUIRE(!flow && queries == 0);
    REQUIRE(ps_app_update_flow_request(&flow, &offer, 1200) == PS_OK);
    REQUIRE(queries == 1 && ps_app_update_flow_fd(flow) == 3);
    REQUIRE(ps_app_update_flow_deadline(flow, 1200) == 2500);
    REQUIRE(!ps_app_update_flow_step(flow, &offer, 1201));
    response_body = standby;
    http_ready = true;
    REQUIRE(ps_app_update_flow_step(flow, &offer, 1202));
    REQUIRE(ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_CONFIRMATION);
    int32_t first_id = ps_app_update_flow_progress(flow).offer_id;
    REQUIRE(first_id > 0);
    REQUIRE(ps_app_update_flow_accept(flow, &offer, first_id, 1203, false) == PS_OK);
    REQUIRE(queries == 2 && launches == 0);
    response_body = paused;
    REQUIRE(ps_app_update_flow_step(flow, &offer, 1204));
    REQUIRE(ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_FAILED);
    REQUIRE(ps_app_update_flow_progress(flow).error == PS_ERR_BUSY && launches == 0);

    response_body = standby;
    REQUIRE(ps_app_update_flow_request(&flow, &offer, 1300) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 1301));
    int32_t second_id = ps_app_update_flow_progress(flow).offer_id;
    REQUIRE(second_id > first_id);
    REQUIRE(!ps_app_update_flow_cancel(flow, first_id));
    REQUIRE(ps_app_update_flow_accept(flow, &offer, first_id, 1302, false) == PS_ERR_STALE);
    REQUIRE(ps_app_update_flow_accept(flow, &offer, second_id, 1302, false) == PS_OK);
    strcpy(offer.policy_path, "/different/policy.cfg");
    REQUIRE(ps_app_update_flow_step(flow, &offer, 1303));
    REQUIRE(queries == 4 && launches == 0);
    REQUIRE(ps_app_update_flow_progress(flow).error == PS_ERR_STALE);

    strcpy(offer.policy_path, "/fixture/policy.cfg");
    REQUIRE(ps_app_update_flow_request(&flow, &offer, 1400) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 1401));
    REQUIRE(ps_app_update_flow_accept(flow, &offer, ps_app_update_flow_progress(flow).offer_id,
                                      1402, false) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 1403));
    REQUIRE(queries == 6 && launches == 1);
    REQUIRE(ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_LAUNCHING);
    REQUIRE(!ps_app_update_flow_step(flow, &offer, 1404));
    REQUIRE(ps_app_update_flow_request(&flow, &offer, 1404) == PS_ERR_BUSY);
    child_exit = true;
    REQUIRE(ps_app_update_flow_step(flow, &offer, 1405));
    REQUIRE(reaps == 2 && ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_ACCEPTED);
    REQUIRE(ps_app_update_flow_request(&flow, &offer, 1406) == PS_ERR_BUSY);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 121405));
    REQUIRE(ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_UNKNOWN);
    REQUIRE(ps_app_update_flow_progress(flow).error == PS_ERR_TIMEOUT);

    offer.checked_ms = 122000;
    ++offer.generation;
    REQUIRE(ps_app_update_flow_request(&flow, &offer, 122001) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 122002));
    REQUIRE(ps_app_update_flow_accept(flow, &offer, ps_app_update_flow_progress(flow).offer_id,
                                      122003, false) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 122004));
    child_failed = true;
    REQUIRE(ps_app_update_flow_step(flow, &offer, 122005));
    REQUIRE(ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_UNKNOWN);
    REQUIRE(ps_app_update_flow_progress(flow).error == PS_ERR_UNCERTAIN);

    REQUIRE(ps_app_update_flow_request(&flow, &offer, 122006) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 122007));
    int32_t final_id = ps_app_update_flow_progress(flow).offer_id;
    REQUIRE(ps_app_update_flow_cancel(flow, final_id));
    REQUIRE(ps_app_update_flow_accept(flow, &offer, final_id, 122008, false) == PS_ERR_STALE);
    REQUIRE(ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_IDLE && launches == 2);

    child_exit = false;
    child_failed = false;
    REQUIRE(ps_app_update_flow_request(&flow, &offer, 122009) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 122010));
    REQUIRE(ps_app_update_flow_accept(flow, &offer, ps_app_update_flow_progress(flow).offer_id,
                                      122011, false) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 122012));
    REQUIRE(ps_app_update_flow_step(flow, &offer, 130012));
    REQUIRE(ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_UNKNOWN);
    REQUIRE(ps_app_update_flow_progress(flow).error == PS_ERR_TIMEOUT);
    REQUIRE(ps_app_update_flow_request(&flow, &offer, 130013) == PS_ERR_BUSY);
    child_exit = true;
    REQUIRE(!ps_app_update_flow_step(flow, &offer, 130013));
    REQUIRE(ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_UNKNOWN);
    REQUIRE(ps_app_update_flow_progress(flow).error == PS_ERR_TIMEOUT);

    offer.checked_ms = 131000;
    ++offer.generation;
    launch_live_child = true;
    REQUIRE(ps_app_update_flow_request(&flow, &offer, 131001) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 131002));
    REQUIRE(ps_app_update_flow_accept(flow, &offer, ps_app_update_flow_progress(flow).offer_id,
                                      131003, false) == PS_OK);
    REQUIRE(ps_app_update_flow_step(flow, &offer, 131004));
    REQUIRE(live_child > 0 && ps_app_update_flow_progress(flow).stage == PS_APP_UPDATE_LAUNCHING);
    ps_app_update_flow_close(&flow);
    REQUIRE(!flow);
    REQUIRE(__real_waitpid(live_child, NULL, WNOHANG) == -1 && errno == ECHILD);
    return 0;
}
