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

static bool read_text(const char *name, char *buffer, size_t capacity, size_t *length) {
    return ps_fixture_read(name, buffer, capacity, length);
}

static void test_path_safety(void) {
    PS_CHECK(ps_file_path_safe("Benchy.gcode"));
    PS_CHECK(ps_file_path_safe("calibration/Cube.gcode"));
    PS_CHECK(ps_file_path_safe(".thumbs/Benchy-32x32.png"));
    PS_CHECK(!ps_file_path_safe(""));
    PS_CHECK(!ps_file_path_safe("/etc/passwd"));
    PS_CHECK(!ps_file_path_safe("../escape.gcode"));
    PS_CHECK(!ps_file_path_safe("a/../b.gcode"));
    PS_CHECK(!ps_file_path_safe("C:evil.gcode"));
    PS_CHECK(!ps_file_path_safe("back\\slash.gcode"));
    PS_CHECK(!ps_file_path_safe("control\x01.gcode"));
}

static void test_encode(void) {
    char encoded[64];
    PS_CHECK(ps_files_encode("a b/c.png", encoded, sizeof(encoded)));
    PS_CHECK(strcmp(encoded, "a%20b%2Fc.png") == 0);
    PS_CHECK(ps_files_encode("plain-name_1.2~3", encoded, sizeof(encoded)));
    PS_CHECK(strcmp(encoded, "plain-name_1.2~3") == 0);
    PS_CHECK(!ps_files_encode("too long", encoded, 4));
}

static void test_list_parse_sort(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_file_list list;
    PS_CHECK(read_text("files_list.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_file_list(json, length, &list) == PS_OK);
    PS_CHECK(list.count == 4);
    PS_CHECK(list.truncated == false);
    PS_CHECK(strcmp(list.entries[0].name, "Benchy_0.2mm_PLA.gcode") == 0);
    PS_CHECK(list.entries[0].size == 482304u);
    PS_CHECK(list.entries[1].modified == 1700000100);

    ps_files_apply(&list, NULL, PS_FILE_SORT_NEWEST);
    PS_CHECK(strcmp(ps_files_at(&list, 0)->name, "Voron_StealthBurner_Main.gcode") == 0);
    PS_CHECK(strcmp(ps_files_at(&list, 3)->name, "Cube.gcode") == 0);

    ps_files_apply(&list, NULL, PS_FILE_SORT_NAME);
    PS_CHECK(strcmp(ps_files_at(&list, 0)->name, "Benchy_0.2mm_PLA.gcode") == 0);
    PS_CHECK(strcmp(ps_files_at(&list, 1)->name, "Cube.gcode") == 0);
    PS_CHECK(strcmp(ps_files_at(&list, 2)->name, "Gridfinity_2x3_Bin.gcode") == 0);

    ps_files_apply(&list, NULL, PS_FILE_SORT_SIZE);
    PS_CHECK(strcmp(ps_files_at(&list, 0)->name, "Voron_StealthBurner_Main.gcode") == 0);
    PS_CHECK(strcmp(ps_files_at(&list, 3)->name, "Cube.gcode") == 0);

    ps_files_apply(&list, "CUBE", PS_FILE_SORT_NEWEST);
    PS_CHECK(list.visible_count == 1);
    PS_CHECK(strcmp(ps_files_at(&list, 0)->path, "calibration/Cube.gcode") == 0);

    ps_files_apply(&list, "missing", PS_FILE_SORT_NEWEST);
    PS_CHECK(list.visible_count == 0);
    PS_CHECK(ps_files_at(&list, 0) == NULL);
}

static void test_metadata(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_file_entry entry;
    memset(&entry, 0, sizeof(entry));
    PS_CHECK(read_text("file_metadata.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_file_metadata(json, length, &entry) == PS_OK);
    PS_CHECK(entry.estimated_s == 3600u);
    PS_CHECK(entry.filament_mm > 12345.0f && entry.filament_mm < 12346.0f);
    PS_CHECK(entry.filament_g > 36.7f && entry.filament_g < 36.9f);
    PS_CHECK(strcmp(entry.filament_type, "PLA") == 0);
    PS_CHECK(strcmp(entry.thumbnail, ".thumbs/Benchy-300x300.png") == 0);
    memset(&entry, 0, sizeof(entry));
    PS_CHECK(read_text("file_metadata_array.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_file_metadata(json, length, &entry) == PS_OK);
    PS_CHECK(strcmp(entry.filament_type, "PETG") == 0);
    {
        const char *extreme = "{\"result\":{\"estimated_time\":1e300,\"size\":1e300,"
                              "\"modified\":-1e300,\"filament_type\":\"PLA\"}}";
        PS_CHECK(ps_parse_file_metadata((char *)extreme, strlen(extreme), &entry) == PS_OK);
        PS_CHECK(entry.size == 9000000000000000000ull);
        PS_CHECK(entry.modified == -9000000000000000000ll);
        PS_CHECK(entry.estimated_s == UINT32_MAX);
    }
    {
        const char *plus_meta =
            "{\"result\":{\"filename\":\"base+miffy+box_PLA_0.16mm_2h35m.gcode\","
            "\"size\":14574327,\"thumbnails\":["
            "{\"width\":32,\"height\":32,\"size\":1270,"
            "\"relative_path\":\".thumbs/base+miffy+box_PLA_0.16mm_2h35m-32x32.png\"},"
            "{\"width\":144,\"height\":144,\"size\":4489,"
            "\"relative_path\":\".thumbs/base+miffy+box_PLA_0.16mm_2h35m-144x144.png\"},"
            "{\"width\":300,\"height\":300,\"size\":12000,"
            "\"relative_path\":\".thumbs/base+miffy+box_PLA_0.16mm_2h35m-300x300.png\"}]}}";
        memset(&entry, 0, sizeof(entry));
        PS_CHECK(ps_parse_file_metadata((char *)plus_meta, strlen(plus_meta), &entry) == PS_OK);
        PS_CHECK(entry.size == 14574327u);
        PS_CHECK(strcmp(entry.thumbnail, ".thumbs/base+miffy+box_PLA_0.16mm_2h35m-300x300.png") ==
                 0);
    }
    {
        const char *oversized = "{\"result\":{\"thumbnails\":["
                                "{\"width\":32,\"height\":32,\"size\":1000,"
                                "\"relative_path\":\".thumbs/a-32x32.png\"},"
                                "{\"width\":300,\"height\":300,\"size\":40000,"
                                "\"relative_path\":\".thumbs/a-300x300.png\"},"
                                "{\"width\":144,\"height\":144,\"size\":8000,"
                                "\"relative_path\":\".thumbs/a-144x144.png\"}]}}";
        memset(&entry, 0, sizeof(entry));
        PS_CHECK(ps_parse_file_metadata((char *)oversized, strlen(oversized), &entry) == PS_OK);
        PS_CHECK(strcmp(entry.thumbnail, ".thumbs/a-144x144.png") == 0);
    }
    {
        const char *fallback = "{\"result\":{\"thumbnails\":["
                               "{\"width\":800,\"height\":800,\"size\":30000,"
                               "\"relative_path\":\".thumbs/b-800x800.png\"},"
                               "{\"width\":600,\"height\":600,\"size\":20000,"
                               "\"relative_path\":\".thumbs/b-600x600.png\"}]}}";
        memset(&entry, 0, sizeof(entry));
        PS_CHECK(ps_parse_file_metadata((char *)fallback, strlen(fallback), &entry) == PS_OK);
        PS_CHECK(strcmp(entry.thumbnail, ".thumbs/b-600x600.png") == 0);
    }
    {
        const char *missing = "{\"result\":{\"thumbnails\":["
                              "{\"relative_path\":\".thumbs/c-missing.png\"},"
                              "{\"width\":144,\"height\":144,"
                              "\"relative_path\":\".thumbs/c-144x144.png\"}]}}";
        memset(&entry, 0, sizeof(entry));
        PS_CHECK(ps_parse_file_metadata((char *)missing, strlen(missing), &entry) == PS_OK);
        PS_CHECK(strcmp(entry.thumbnail, ".thumbs/c-144x144.png") == 0);
    }
    {
        const char *unknown_only = "{\"result\":{\"thumbnails\":[{\"size\":500,"
                                   "\"relative_path\":\".thumbs/d-unknown.png\"}]}}";
        memset(&entry, 0, sizeof(entry));
        PS_CHECK(ps_parse_file_metadata((char *)unknown_only, strlen(unknown_only), &entry) ==
                 PS_OK);
        PS_CHECK(strcmp(entry.thumbnail, ".thumbs/d-unknown.png") == 0);
    }
}

static void test_queue_history(void) {
    char json[PS_HTTP_MAX_BODY];
    size_t length = 0;
    ps_job_queue queue;
    ps_history history;
    PS_CHECK(read_text("job_queue.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_job_queue(json, length, &queue) == PS_OK);
    PS_CHECK(queue.available);
    PS_CHECK(queue.count == 2);
    PS_CHECK(strcmp(queue.entries[0].name, "second.gcode") == 0);
    PS_CHECK(queue.entries[0].estimated_s == 1800u);
    PS_CHECK(read_text("history.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_history(json, length, &history) == PS_OK);
    PS_CHECK(history.available);
    PS_CHECK(history.count == 2);
    PS_CHECK(strcmp(history.entries[0].name, "old.gcode") == 0);
    PS_CHECK(strcmp(history.entries[0].status, "completed") == 0);
    PS_CHECK(history.entries[0].duration_s == 3600u);
    PS_CHECK(history.entries[1].filament_mm > 299.0f && history.entries[1].filament_mm < 301.0f);
    PS_CHECK(ps_parse_job_queue((char *)"{", 1, &queue) != PS_OK);
    PS_CHECK(queue.available == false);
    PS_CHECK(read_text("job_queue_truncated.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_job_queue(json, length, &queue) == PS_OK);
    PS_CHECK(queue.count == PS_QUEUE_MAX && queue.truncated);
    PS_CHECK(read_text("job_queue.json", json, sizeof(json), &length));
    PS_CHECK(ps_parse_job_queue(json, length, &queue) == PS_OK);
    PS_CHECK(queue.count == 2 && !queue.truncated);
    PS_CHECK(ps_parse_history((char *)"not-json", 8, &history) != PS_OK);
    PS_CHECK(history.available == false);
    queue.dirty = true;
    ps_job_queue_clear(&queue);
    PS_CHECK(queue.count == 0);
    PS_CHECK(!queue.dirty && !queue.available && !queue.truncated);
    PS_CHECK(queue.entries[0].name[0] == '\0');
    history.dirty = true;
    ps_history_clear(&history);
    PS_CHECK(history.count == 0);
    PS_CHECK(!history.dirty && !history.available && !history.truncated);
    PS_CHECK(history.entries[0].name[0] == '\0');
}

static void test_missing_capability(void) {
    const char *response = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";
    ps_mock_server server;
    ps_files_fetcher fetcher;
    ps_job_queue queue;
    ps_history history;
    char base[64];
    memset(&queue, 1, sizeof(queue));
    memset(&history, 1, sizeof(history));
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    ps_files_fetcher_init(&fetcher);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_files_fetch_queue(&fetcher, &queue) == PS_ERR_UNSUPPORTED);
    PS_CHECK(queue.available == false);
    ps_mock_stop(&server);
    PS_CHECK(ps_mock_start(&server, response, strlen(response), 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    PS_CHECK(ps_files_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_files_fetch_history(&fetcher, 10, &history) == PS_ERR_UNSUPPORTED);
    PS_CHECK(history.available == false);
    ps_mock_stop(&server);
}

static void test_fetch_list(void) {
    char json[PS_HTTP_MAX_BODY];
    char response[PS_HTTP_MAX_BODY + 256];
    size_t length = 0;
    int response_length;
    ps_mock_server server;
    ps_files_fetcher fetcher;
    ps_file_list list;
    char base[64];
    PS_CHECK(read_text("files_list.json", json, sizeof(json), &length));
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                               "Content-Length: %zu\r\n\r\n%s",
                               length, json);
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    ps_files_fetcher_init(&fetcher);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_files_fetch_list(&fetcher, &list) == PS_OK);
    PS_CHECK(list.count == 4);
    ps_mock_stop(&server);
}

static void test_fetch_queue(void) {
    char json[PS_HTTP_MAX_BODY];
    char response[PS_HTTP_MAX_BODY + 256];
    size_t length = 0;
    int response_length;
    ps_mock_server server;
    ps_files_fetcher fetcher;
    ps_job_queue queue;
    char base[64];
    PS_CHECK(read_text("job_queue.json", json, sizeof(json), &length));
    response_length = snprintf(response, sizeof(response),
                               "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                               "Content-Length: %zu\r\n\r\n%s",
                               length, json);
    PS_CHECK(ps_mock_start(&server, response, (size_t)response_length, 0, 0) == PS_OK);
    ps_mock_url(&server, base, sizeof(base));
    ps_files_fetcher_init(&fetcher);
    PS_CHECK(ps_files_fetcher_configure(&fetcher, base, NULL, NULL) == PS_OK);
    PS_CHECK(ps_files_fetch_queue(&fetcher, &queue) == PS_OK);
    PS_CHECK(queue.available && queue.count == 2);
    PS_CHECK(strcmp(queue.entries[0].name, "second.gcode") == 0);
    ps_mock_stop(&server);
}

static void test_dirty_events(void) {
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

static void test_exclude_objects(void) {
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

static void test_token_validation(void) {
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

static void test_thumbnail_path_and_fetch(void) {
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

int main(void) {
    test_path_safety();
    test_encode();
    test_list_parse_sort();
    test_metadata();
    test_queue_history();
    test_missing_capability();
    test_fetch_list();
    test_fetch_queue();
    test_dirty_events();
    test_exclude_objects();
    test_token_validation();
    test_thumbnail_path_and_fetch();
    return ps_test_report("files");
}
