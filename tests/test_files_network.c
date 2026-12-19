#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "core/ps_files.h"
#include "net/ps_files_net.h"
#include "net/ps_session_internal.h"
#include "ps_test_util.h"

void test_dirty_events(void) {
    ps_session session;
    const char *files =
        "{\"method\":\"notify_filelist_changed\",\"params\":[{\"action\":\"create\"}]}";
    const char *queue = "{\"method\":\"notify_job_queue_changed\",\"params\":[{}]}";
    const char *history = "{\"method\":\"notify_history_changed\",\"params\":[{}]}";
    ps_session_init(&session);
    PS_CHECK(ps_session_take_dirty(&session) == 0);
    PS_CHECK(ps_session_handle_text(&session, (const uint8_t *)files, strlen(files), 1) == PS_OK);
    PS_CHECK(ps_session_take_dirty(&session) == PS_SESSION_DIRTY_FILES);
    PS_CHECK(ps_session_take_dirty(&session) == 0);
    PS_CHECK(ps_session_handle_text(&session, (const uint8_t *)queue, strlen(queue), 2) == PS_OK);
    PS_CHECK(ps_session_take_dirty(&session) == PS_SESSION_DIRTY_QUEUE);
    PS_CHECK(ps_session_handle_text(&session, (const uint8_t *)files, strlen(files), 3) == PS_OK);
    PS_CHECK(ps_session_handle_text(&session, (const uint8_t *)queue, strlen(queue), 4) == PS_OK);
    PS_CHECK(ps_session_handle_text(&session, (const uint8_t *)history, strlen(history), 5) ==
             PS_OK);
    PS_CHECK(ps_session_take_dirty(&session) ==
             (PS_SESSION_DIRTY_FILES | PS_SESSION_DIRTY_QUEUE | PS_SESSION_DIRTY_HISTORY));
}

void test_exclude_objects(void) {
    ps_session session;
    const char *update =
        "{\"method\":\"notify_status_update\",\"params\":[{\"exclude_object\":{\"objects\":"
        "[\"Benchy\",\"Cube\",\"bad\\u0001name\",\"\"],\"excluded_objects\":[\"Cube\"]}},1.0]}";
    const char *reset =
        "{\"method\":\"notify_status_update\",\"params\":[{\"exclude_object\":{\"objects\":[],"
        "\"excluded_objects\":[]}},2.0]}";
    char many[2048];
    size_t used;
    size_t index;
    ps_session_init(&session);
    PS_CHECK(ps_session_handle_text(&session, (const uint8_t *)update, strlen(update), 10) ==
             PS_OK);
    PS_CHECK(session.snapshot.object_count == 2);
    PS_CHECK(strcmp(session.snapshot.objects[0], "Benchy") == 0);
    PS_CHECK(strcmp(session.snapshot.objects[1], "Cube") == 0);
    PS_CHECK(session.snapshot.excluded_count == 1);
    PS_CHECK(strcmp(session.snapshot.excluded[0], "Cube") == 0);
    PS_CHECK(ps_session_handle_text(&session, (const uint8_t *)reset, strlen(reset), 20) == PS_OK);
    PS_CHECK(session.snapshot.object_count == 0);
    PS_CHECK(session.snapshot.excluded_count == 0);

    used = (size_t)snprintf(many, sizeof(many),
                            "{\"method\":\"notify_status_update\",\"params\":[{\"exclude_object\":{"
                            "\"objects\":[");
    for (index = 0; index < PS_SNAPSHOT_OBJECTS_MAX + 8 && used < sizeof(many); index++) {
        int written = snprintf(many + used, sizeof(many) - used, "%s\"part%02u\"",
                               index == 0 ? "" : ",", (unsigned)index);
        if (written < 0)
            break;
        used += (size_t)written;
    }
    if (used < sizeof(many)) {
        int written =
            snprintf(many + used, sizeof(many) - used, "],\"excluded_objects\":[]}},3.0]}");
        if (written > 0)
            used += (size_t)written;
    }
    PS_CHECK(used < sizeof(many));
    PS_CHECK(ps_session_handle_text(&session, (const uint8_t *)many, used, 30) == PS_OK);
    PS_CHECK(session.snapshot.object_count == PS_SNAPSHOT_OBJECTS_MAX);
    PS_CHECK(strcmp(session.snapshot.objects[PS_SNAPSHOT_OBJECTS_MAX - 1], "part31") == 0);
    PS_CHECK(session.snapshot.excluded_count == 0);
}

void test_token_validation(void) {
    ps_files_fetcher fetcher;
    char long_token[PS_HTTP_MAX_TOKEN + 1];
    ps_files_fetcher_init(&fetcher);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, "http://127.0.0.1:1", "valid-token", NULL) ==
             PS_OK);
    PS_CHECK(strcmp(fetcher.token, "valid-token") == 0);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, "http://127.0.0.1:1", "bad\r\nX: y", NULL) ==
             PS_ERR_INVALID);
    PS_CHECK(strcmp(fetcher.token, "valid-token") == 0);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, "http://127.0.0.1:1", "bad\nX: y", NULL) ==
             PS_ERR_INVALID);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, "http://127.0.0.1:1", "bad\rX: y", NULL) ==
             PS_ERR_INVALID);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, "http://127.0.0.1:1", NULL, NULL) == PS_OK);
    PS_CHECK(fetcher.token[0] == '\0');
    PS_CHECK(ps_files_fetcher_configure(&fetcher, "http://127.0.0.1:1", "", NULL) == PS_OK);
    PS_CHECK(fetcher.token[0] == '\0');
    memset(long_token, 'a', sizeof(long_token));
    long_token[PS_HTTP_MAX_TOKEN] = '\0';
    PS_CHECK(ps_files_fetcher_configure(&fetcher, "http://127.0.0.1:1", long_token, NULL) ==
             PS_ERR_INVALID);
    long_token[PS_HTTP_MAX_TOKEN - 1] = '\0';
    PS_CHECK(ps_files_fetcher_configure(&fetcher, "http://127.0.0.1:1", long_token, NULL) == PS_OK);
    PS_CHECK(strlen(fetcher.token) == PS_HTTP_MAX_TOKEN - 1);
}

typedef struct capture_server {
    int listen_fd;
    uint16_t port;
    pthread_t thread;
    atomic_bool stop;
    bool started;
    const char *response;
    size_t response_length;
    char request[512];
} capture_server;

static void *capture_serve(void *context) {
    capture_server *server = (capture_server *)context;
    while (!atomic_load(&server->stop)) {
        struct pollfd item;
        int client;
        size_t used = 0;
        item.fd = server->listen_fd;
        item.events = POLLIN;
        item.revents = 0;
        if (poll(&item, 1, 20) <= 0) {
            continue;
        }
        client = accept(server->listen_fd, NULL, NULL);
        if (client < 0) {
            continue;
        }
        while (used + 1 < sizeof(server->request)) {
            ssize_t received =
                recv(client, server->request + used, sizeof(server->request) - 1 - used, 0);
            if (received <= 0) {
                break;
            }
            used += (size_t)received;
            server->request[used] = '\0';
            if (strstr(server->request, "\r\n\r\n") != NULL) {
                break;
            }
        }
        if (used == 0) {
            server->request[0] = '\0';
        }
        {
            size_t offset = 0;
            while (offset < server->response_length) {
                ssize_t sent = send(client, server->response + offset,
                                    server->response_length - offset, MSG_NOSIGNAL);
                if (sent <= 0) {
                    break;
                }
                offset += (size_t)sent;
            }
        }
        close(client);
        break;
    }
    close(server->listen_fd);
    return NULL;
}

static ps_err_t capture_start(capture_server *server, const char *response, size_t length) {
    struct sockaddr_in address;
    socklen_t address_length = sizeof(address);
    memset(server, 0, sizeof(*server));
    server->response = response;
    server->response_length = length;
    server->listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (server->listen_fd < 0) {
        return PS_ERR_IO;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(server->listen_fd, (struct sockaddr *)&address, sizeof(address)) != 0 ||
        listen(server->listen_fd, 1) != 0 ||
        getsockname(server->listen_fd, (struct sockaddr *)&address, &address_length) != 0) {
        close(server->listen_fd);
        return PS_ERR_IO;
    }
    server->port = ntohs(address.sin_port);
    if (pthread_create(&server->thread, NULL, capture_serve, server) != 0) {
        close(server->listen_fd);
        return PS_ERR_IO;
    }
    server->started = true;
    return PS_OK;
}

static void capture_stop(capture_server *server) {
    if (server->started) {
        atomic_store(&server->stop, true);
        pthread_join(server->thread, NULL);
        server->started = false;
    }
}

void test_thumbnail_path_and_fetch(void) {
    static const char *RESPONSE =
        "HTTP/1.1 200 OK\r\nContent-Type: image/png\r\nContent-Length: 9\r\n\r\nthumbdata";
    char path[PS_HTTP_MAX_PATH];
    char base[64];
    capture_server server;
    ps_files_fetcher fetcher;
    uint8_t output[32];
    size_t length = 0;
    PS_CHECK(ps_files_metadata_path("base+miffy+box_PLA_0.16mm_2h35m.gcode", path, sizeof(path)) ==
             PS_OK);
    PS_CHECK(strcmp(path, "/server/files/metadata?filename="
                          "base%2Bmiffy%2Bbox_PLA_0.16mm_2h35m.gcode") == 0);
    PS_CHECK(ps_files_thumbnail_path(".thumbs/base+miffy+box_PLA_0.16mm_2h35m-144x144.png", path,
                                     sizeof(path)) == PS_OK);
    PS_CHECK(strcmp(path, "/server/files/gcodes/.thumbs/"
                          "base%2Bmiffy%2Bbox_PLA_0.16mm_2h35m-144x144.png") == 0);
    PS_CHECK(ps_files_thumbnail_path("Benchy.gcode", path, sizeof(path)) == PS_OK);
    PS_CHECK(strcmp(path, "/server/files/gcodes/Benchy.gcode") == 0);
    PS_CHECK(ps_files_thumbnail_path("calibration/My Cube.gcode", path, sizeof(path)) == PS_OK);
    PS_CHECK(strcmp(path, "/server/files/gcodes/calibration/My%20Cube.gcode") == 0);
    PS_CHECK(capture_start(&server, RESPONSE, strlen(RESPONSE)) == PS_OK);
    snprintf(base, sizeof(base), "http://127.0.0.1:%u", (unsigned)server.port);
    ps_files_fetcher_init(&fetcher);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, base, "token", NULL) == PS_OK);
    PS_CHECK(ps_files_fetch_thumbnail(&fetcher, "calibration/My Cube.gcode", output, sizeof(output),
                                      &length) == PS_OK);
    PS_CHECK(length == 9);
    PS_CHECK(memcmp(output, "thumbdata", 9) == 0);
    capture_stop(&server);
    PS_CHECK(strstr(server.request,
                    "GET /server/files/gcodes/calibration/My%20Cube.gcode HTTP/1.1\r\n") != NULL);
    PS_CHECK(strstr(server.request, "%2F") == NULL);
}
