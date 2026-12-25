#include "app/ps_app_self_update_flow.h"

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

#include "net/ps_http_async.h"

#define SAMPLE_TIMEOUT_MS 1300
#define LAUNCH_ACK_MS 8000
#define DETACHED_WAIT_MS 120000

struct ps_app_update_flow {
    ps_http_async http;
    ps_http_response response;
    ps_app_update_offer offer;
    ps_app_update_confirmation confirmation;
    ps_app_update_progress progress;
    int64_t request_ms;
    int64_t stage_deadline;
    pid_t child;
    int32_t attempt_id;
    bool allow_unknown;
};

static void set_progress(ps_app_update_flow *flow, ps_app_update_stage stage, ps_err_t error) {
    flow->progress = (ps_app_update_progress){
        .stage = stage,
        .error = error,
        .offer_id = stage == PS_APP_UPDATE_CONFIRMATION ? flow->attempt_id : 0,
        .requires_unknown_consent =
            stage == PS_APP_UPDATE_CONFIRMATION && flow->confirmation.requires_unknown_consent};
}

static ps_err_t begin_sample(ps_app_update_flow *flow, ps_app_update_stage stage, int64_t now) {
    const ps_url url = {.host = "127.0.0.1", .port = flow->offer.port};
    const ps_http_timeouts timeouts = {.connect_ms = SAMPLE_TIMEOUT_MS,
                                       .write_ms = SAMPLE_TIMEOUT_MS,
                                       .read_ms = SAMPLE_TIMEOUT_MS,
                                       .total_ms = SAMPLE_TIMEOUT_MS};
    ps_err_t error =
        ps_http_async_begin(&flow->http, &url, PS_APP_UPDATE_PRINT_QUERY, NULL, &timeouts);
    if (error == PS_OK) {
        flow->request_ms = now;
        set_progress(flow, stage, PS_ERR_INCOMPLETE);
    } else {
        set_progress(flow, PS_APP_UPDATE_FAILED, error);
    }
    return error;
}

ps_err_t ps_app_update_flow_request(ps_app_update_flow **flow, const ps_app_update_offer *offer,
                                    int64_t now) {
    if (!flow || !offer || !offer->port || now <= 0) {
        return PS_ERR_INVALID;
    }
    if (!offer->policy_allowed || !ps_app_update_policy_path_valid(offer->policy_path)) {
        return PS_ERR_READ_ONLY;
    }
    if (!*flow) {
        *flow = calloc(1, sizeof(**flow));
        if (!*flow) {
            return PS_ERR_NOMEM;
        }
        ps_http_async_reset(&(*flow)->http);
    }
    ps_app_update_flow *job = *flow;
    if (job->child || job->progress.stage == PS_APP_UPDATE_ACCEPTED ||
        ps_http_async_active(&job->http)) {
        return PS_ERR_BUSY;
    }
    if (job->attempt_id == INT32_MAX) {
        return PS_ERR_UNSUPPORTED;
    }
    ++job->attempt_id;
    job->confirmation.pending = false;
    job->allow_unknown = false;
    job->offer = *offer;
    return begin_sample(job, PS_APP_UPDATE_PREPARING, now);
}

ps_err_t ps_app_update_flow_accept(ps_app_update_flow *flow, const ps_app_update_offer *offer,
                                   int32_t offer_id, int64_t now, bool allow_unknown) {
    if (!flow || flow->progress.stage != PS_APP_UPDATE_CONFIRMATION ||
        offer_id != flow->progress.offer_id) {
        return PS_ERR_STALE;
    }
    if (!ps_app_update_offer_same(&flow->offer, offer) || now < flow->confirmation.opened_ms ||
        now > flow->stage_deadline) {
        flow->confirmation.pending = false;
        set_progress(flow, PS_APP_UPDATE_FAILED, PS_ERR_STALE);
        return PS_ERR_STALE;
    }
    if (flow->confirmation.requires_unknown_consent && !allow_unknown) {
        return PS_ERR_CONFIRM_REQUIRED;
    }
    flow->allow_unknown = allow_unknown;
    return begin_sample(flow, PS_APP_UPDATE_CONFIRMING, now);
}

bool ps_app_update_flow_cancel(ps_app_update_flow *flow, int32_t offer_id) {
    if (!flow || flow->progress.stage != PS_APP_UPDATE_CONFIRMATION ||
        offer_id != flow->progress.offer_id) {
        return false;
    }
    flow->confirmation.pending = false;
    set_progress(flow, PS_APP_UPDATE_IDLE, PS_OK);
    return true;
}

ps_app_update_progress ps_app_update_flow_progress(const ps_app_update_flow *flow) {
    return flow ? flow->progress : (ps_app_update_progress){0};
}

int ps_app_update_flow_fd(const ps_app_update_flow *flow) {
    return flow && ps_http_async_active(&flow->http) ? flow->http.fd : -1;
}

short ps_app_update_flow_events(const ps_app_update_flow *flow) {
    return flow ? ps_http_async_events(&flow->http) : 0;
}

int64_t ps_app_update_flow_deadline(const ps_app_update_flow *flow, int64_t now) {
    if (!flow) {
        return 0;
    }
    if (flow->child) {
        return now + 100;
    }
    if (flow->progress.stage == PS_APP_UPDATE_CONFIRMATION ||
        flow->progress.stage == PS_APP_UPDATE_ACCEPTED) {
        return flow->stage_deadline;
    }
    return ps_http_async_deadline(&flow->http);
}

static bool finish_sample(ps_app_update_flow *flow, const ps_app_update_offer *offer, int64_t now) {
    if (!ps_http_async_step(&flow->http, &flow->response)) {
        return false;
    }
    ps_err_t error = ps_http_async_error(&flow->http);
    ps_http_async_abort(&flow->http);
    if (error == PS_OK && flow->response.status != 200) {
        error = PS_ERR_HTTP;
    }
    ps_app_update_print_sample sample;
    if (error == PS_OK &&
        !ps_app_update_print_sample_parse(flow->response.body, flow->response.body_length,
                                          offer->port, flow->request_ms, &sample)) {
        error = PS_ERR_BUSY;
    }
    if (error == PS_OK && flow->progress.stage == PS_APP_UPDATE_PREPARING) {
        error = ps_app_update_prepare(offer, &sample, now, &flow->confirmation);
        if (error == PS_OK) {
            flow->stage_deadline = offer->checked_ms + PS_APP_UPDATE_OFFER_MAX_AGE_MS;
            set_progress(flow, PS_APP_UPDATE_CONFIRMATION, PS_ERR_CONFIRM_REQUIRED);
            return true;
        }
    } else if (error == PS_OK) {
        error = ps_app_update_launch(&flow->confirmation, offer, &sample, now, flow->allow_unknown,
                                     &flow->child);
        if (error == PS_OK) {
            flow->stage_deadline = now + LAUNCH_ACK_MS;
            set_progress(flow, PS_APP_UPDATE_LAUNCHING, PS_ERR_INCOMPLETE);
            return true;
        }
    }
    flow->confirmation.pending = false;
    set_progress(flow, PS_APP_UPDATE_FAILED, error);
    return true;
}

static bool reap_launcher(ps_app_update_flow *flow, int64_t now) {
    int status;
    pid_t done = waitpid(flow->child, &status, WNOHANG);
    bool waiting = done == 0 || (done < 0 && errno == EINTR);
    if (!waiting) {
        flow->child = 0;
    }
    if (flow->progress.stage != PS_APP_UPDATE_LAUNCHING) {
        return false;
    }
    if (now >= flow->stage_deadline) {
        set_progress(flow, PS_APP_UPDATE_UNKNOWN, PS_ERR_TIMEOUT);
        return true;
    }
    if (waiting) {
        return false;
    }
    if (done > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0) {
        flow->stage_deadline = now + DETACHED_WAIT_MS;
        set_progress(flow, PS_APP_UPDATE_ACCEPTED, PS_ERR_INCOMPLETE);
    } else {
        set_progress(flow, PS_APP_UPDATE_UNKNOWN, PS_ERR_UNCERTAIN);
    }
    return true;
}

bool ps_app_update_flow_step(ps_app_update_flow *flow, const ps_app_update_offer *offer,
                             int64_t now) {
    if (!flow) {
        return false;
    }
    if (flow->child) {
        return reap_launcher(flow, now);
    }
    ps_app_update_stage stage = flow->progress.stage;
    if (stage == PS_APP_UPDATE_ACCEPTED && now >= flow->stage_deadline) {
        set_progress(flow, PS_APP_UPDATE_UNKNOWN, PS_ERR_TIMEOUT);
        return true;
    }
    if (stage != PS_APP_UPDATE_PREPARING && stage != PS_APP_UPDATE_CONFIRMATION &&
        stage != PS_APP_UPDATE_CONFIRMING) {
        return false;
    }
    if (!ps_app_update_offer_same(&flow->offer, offer) ||
        (stage == PS_APP_UPDATE_CONFIRMATION && now >= flow->stage_deadline)) {
        ps_http_async_abort(&flow->http);
        flow->confirmation.pending = false;
        set_progress(flow, PS_APP_UPDATE_FAILED, PS_ERR_STALE);
        return true;
    }
    return stage != PS_APP_UPDATE_CONFIRMATION && finish_sample(flow, offer, now);
}

void ps_app_update_flow_close(ps_app_update_flow **flow) {
    if (flow && *flow) {
        ps_app_update_flow *job = *flow;
        ps_http_async_abort(&job->http);
        if (job->child) {
            pid_t done;
            do {
                done = waitpid(job->child, NULL, WNOHANG);
            } while (done < 0 && errno == EINTR);
            if (done == 0) {
                /* The detached installer, if already forked, owns its transaction. */
                (void)kill(job->child, SIGKILL);
                while (waitpid(job->child, NULL, 0) < 0 && errno == EINTR) {
                }
            }
        }
        free(job);
        *flow = NULL;
    }
}
