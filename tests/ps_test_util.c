#include "ps_test_util.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static int FAILURES = 0;

void ps_test_fail(const char *file, int line, const char *expression) {
    fprintf(stderr, "FAIL %s:%d: %s\n", file, line, expression);
    FAILURES++;
}

int ps_test_report(const char *name) {
    if (FAILURES == 0) {
        printf("PASS %s\n", name);
        return 0;
    }
    printf("FAIL %s (%d checks)\n", name, FAILURES);
    return 1;
}

bool ps_fixture_read(const char *name, char *buffer, size_t capacity, size_t *length) {
    char path[512];
    FILE *file;
    size_t read;
    if (buffer == NULL || capacity == 0 || name == NULL) {
        return false;
    }
    snprintf(path, sizeof(path), "%s/%s", PS_FIXTURE_DIR, name);
    file = fopen(path, "rb");
    if (file == NULL) {
        return false;
    }
    read = fread(buffer, 1, capacity - 1, file);
    fclose(file);
    buffer[read] = '\0';
    if (length != NULL) {
        *length = read;
    }
    return true;
}

static void sleep_ms(uint32_t milliseconds) {
    struct timespec request;
    request.tv_sec = (time_t)(milliseconds / 1000u);
    request.tv_nsec = (long)(milliseconds % 1000u) * 1000000L;
    while (nanosleep(&request, &request) != 0 && errno == EINTR) {
    }
}

static void *serve(void *context) {
    ps_mock_server *server = (ps_mock_server *)context;
    int client = accept(server->listen_fd, NULL, NULL);
    char request[4096];
    size_t used = 0;
    if (client < 0) {
        close(server->listen_fd);
        return NULL;
    }
    while (used < sizeof(request)) {
        ssize_t received = recv(client, request + used, sizeof(request) - used, 0);
        if (received <= 0) {
            break;
        }
        used += (size_t)received;
        if (used >= 4 && memcmp(request + used - 4, "\r\n\r\n", 4) == 0) {
            break;
        }
    }
    if (server->delay_ms > 0) {
        sleep_ms(server->delay_ms);
    }
    {
        size_t offset = 0;
        size_t step = server->chunk_size == 0 ? server->response_length : server->chunk_size;
        while (offset < server->response_length) {
            size_t remaining = server->response_length - offset;
            size_t length = remaining < step ? remaining : step;
            ssize_t sent = send(client, server->response + offset, length, MSG_NOSIGNAL);
            if (sent <= 0) {
                break;
            }
            offset += (size_t)sent;
            if (server->chunk_size > 0 && offset < server->response_length) {
                sleep_ms(1);
            }
        }
    }
    close(client);
    close(server->listen_fd);
    return NULL;
}

ps_err_t ps_mock_start(ps_mock_server *server, const char *response, size_t response_length,
                       uint32_t delay_ms, size_t chunk_size) {
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    if (server == NULL || response == NULL) {
        return PS_ERR_INVALID;
    }
    memset(server, 0, sizeof(*server));
    server->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server->listen_fd < 0) {
        return PS_ERR_IO;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    if (bind(server->listen_fd, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(server->listen_fd, 1) != 0 ||
        getsockname(server->listen_fd, (struct sockaddr *)&address, &address_length) != 0) {
        close(server->listen_fd);
        return PS_ERR_IO;
    }
    server->port = ntohs(address.sin_port);
    server->response = response;
    server->response_length = response_length;
    server->delay_ms = delay_ms;
    server->chunk_size = chunk_size;
    if (pthread_create(&server->thread, NULL, serve, server) != 0) {
        close(server->listen_fd);
        return PS_ERR_IO;
    }
    server->started = true;
    return PS_OK;
}

void ps_mock_url(const ps_mock_server *server, char *buffer, size_t capacity) {
    if (server != NULL && buffer != NULL && capacity > 0) {
        snprintf(buffer, capacity, "http://127.0.0.1:%u", (unsigned)server->port);
    }
}

void ps_mock_stop(ps_mock_server *server) {
    if (server != NULL && server->started) {
        pthread_join(server->thread, NULL);
        server->started = false;
    }
}
