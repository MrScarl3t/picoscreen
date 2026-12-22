/* One bounded resolver job keeps DNS off the UI thread, including on modal close. */
#include "ui/screens/ps_camera_dns.h"

#include <arpa/inet.h>
#include <netdb.h>
#include <pthread.h>
#include <string.h>

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static ps_url endpoint;
static ps_url resolved;
static uint32_t ticket_seq;
static uint32_t active;
static bool running;

static void *resolve(void *unused) {
    (void)unused;
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM};
    struct addrinfo *addresses = NULL;
    ps_url address = {.port = endpoint.port};
    if (getaddrinfo(endpoint.host, NULL, &hints, &addresses) == 0) {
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
    resolved = address;
    running = false;
    pthread_mutex_unlock(&lock);
    return NULL;
}

uint32_t ps_camera_dns_start(const ps_url *url) {
    uint32_t ticket = 0;
    pthread_mutex_lock(&lock);
    if (!running && !active) {
        pthread_attr_t attr;
        if (pthread_attr_init(&attr) == 0) {
            pthread_t thread;
            endpoint = *url;
            if (pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED) == 0 &&
                pthread_create(&thread, &attr, resolve, NULL) == 0) {
                running = true;
                if (++ticket_seq == 0)
                    ++ticket_seq;
                active = ticket = ticket_seq;
            }
            pthread_attr_destroy(&attr);
        }
    }
    pthread_mutex_unlock(&lock);
    return ticket;
}

void ps_camera_dns_cancel(uint32_t ticket) {
    pthread_mutex_lock(&lock);
    if (active == ticket)
        active = 0;
    pthread_mutex_unlock(&lock);
}

ps_err_t ps_camera_dns_poll(uint32_t ticket, ps_url *address) {
    ps_err_t error = PS_ERR_IO;
    pthread_mutex_lock(&lock);
    if (active == ticket) {
        if (running) {
            error = PS_ERR_INCOMPLETE;
        } else {
            *address = resolved;
            active = 0;
            if (resolved.host[0])
                error = PS_OK;
        }
    }
    pthread_mutex_unlock(&lock);
    return error;
}
