/* One bounded resolver job keeps DNS off the UI thread, including on modal close. */
#include "ui/screens/ps_camera_dns.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <pthread.h>
#include <string.h>

#define PS_CAMERA_DNS_SLOTS 4u

typedef struct {
    ps_url endpoint;
    ps_url result;
    uint32_t ticket;
    bool in_use;
    bool done;
    bool abandoned;
} dns_job;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static dns_job jobs[PS_CAMERA_DNS_SLOTS];
static uint32_t ticket_seq;
static uint32_t active;

static bool job_reapable(const dns_job *job) {
    return job && job->in_use && job->done && (job->abandoned || job->ticket != active);
}

static void reap_jobs(void) {
    for (unsigned i = 0; i < PS_CAMERA_DNS_SLOTS; i++) {
        if (job_reapable(&jobs[i])) {
            jobs[i].in_use = false;
            jobs[i].ticket = 0;
            jobs[i].result = (ps_url){0};
        }
    }
}

static void *resolve(void *user_data) {
    dns_job *job = user_data;
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo *addresses = NULL;
    ps_url address = {.port = job->endpoint.port};
    if (getaddrinfo(job->endpoint.host, NULL, &hints, &addresses) == 0) {
        for (const struct addrinfo *it = addresses; it; it = it->ai_next) {
            if (getnameinfo(it->ai_addr, it->ai_addrlen, address.host, sizeof(address.host), NULL,
                            0, NI_NUMERICHOST) == 0 &&
                ps_url_supported_host(address.host))
                break;
            address.host[0] = '\0';
        }
        freeaddrinfo(addresses);
    }
    pthread_mutex_lock(&lock);
    job->result = address;
    job->done = true;
    pthread_mutex_unlock(&lock);
    return NULL;
}

uint32_t ps_camera_dns_start(const ps_url *url) {
    uint32_t ticket = 0;
    if (!url || !url->host[0])
        return 0;
    pthread_mutex_lock(&lock);
    reap_jobs();
    unsigned slot = PS_CAMERA_DNS_SLOTS;
    for (unsigned i = 0; i < PS_CAMERA_DNS_SLOTS; i++) {
        if (!jobs[i].in_use) {
            slot = i;
            break;
        }
    }
    if (slot < PS_CAMERA_DNS_SLOTS) {
        pthread_attr_t attr;
        if (active != 0) {
            for (unsigned i = 0; i < PS_CAMERA_DNS_SLOTS; i++)
                if (jobs[i].in_use && jobs[i].ticket == active)
                    jobs[i].abandoned = true;
            active = 0;
        }
        jobs[slot] = (dns_job){0};
        jobs[slot].endpoint = *url;
        jobs[slot].in_use = true;
        jobs[slot].done = false;
        jobs[slot].abandoned = false;
        if (++ticket_seq == 0)
            ++ticket_seq;
        ticket = ticket_seq;
        jobs[slot].ticket = ticket;
        active = ticket;
        if (pthread_attr_init(&attr) == 0) {
            pthread_t thread;
            if (pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED) != 0 ||
                pthread_create(&thread, &attr, resolve, &jobs[slot]) != 0) {
                jobs[slot].in_use = false;
                jobs[slot].ticket = 0;
                active = 0;
                ticket = 0;
            }
            pthread_attr_destroy(&attr);
        } else {
            jobs[slot].in_use = false;
            jobs[slot].ticket = 0;
            active = 0;
            ticket = 0;
        }
    }
    pthread_mutex_unlock(&lock);
    return ticket;
}

void ps_camera_dns_cancel(uint32_t ticket) {
    if (ticket == 0)
        return;
    pthread_mutex_lock(&lock);
    if (active == ticket)
        active = 0;
    for (unsigned i = 0; i < PS_CAMERA_DNS_SLOTS; i++) {
        if (jobs[i].in_use && jobs[i].ticket == ticket) {
            jobs[i].abandoned = true;
            jobs[i].result = (ps_url){0};
            if (jobs[i].done) {
                jobs[i].in_use = false;
                jobs[i].ticket = 0;
            }
        }
    }
    pthread_mutex_unlock(&lock);
}

ps_err_t ps_camera_dns_poll(uint32_t ticket, ps_url *address) {
    ps_err_t error = PS_ERR_IO;
    if (!address || ticket == 0)
        return PS_ERR_INVALID;
    pthread_mutex_lock(&lock);
    if (active == ticket) {
        dns_job *job = NULL;
        for (unsigned i = 0; i < PS_CAMERA_DNS_SLOTS; i++) {
            if (jobs[i].in_use && jobs[i].ticket == ticket) {
                job = &jobs[i];
                break;
            }
        }
        if (!job) {
            active = 0;
        } else if (!job->done) {
            error = PS_ERR_INCOMPLETE;
        } else {
            *address = job->result;
            active = 0;
            job->in_use = false;
            job->ticket = 0;
            job->result = (ps_url){0};
            error = address->host[0] ? PS_OK : PS_ERR_IO;
        }
    }
    pthread_mutex_unlock(&lock);
    return error;
}
