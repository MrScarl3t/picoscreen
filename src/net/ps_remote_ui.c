/*
 * Purpose: Bounded non-blocking HTTP control UI on the single poll() loop.
 * Ownership: Owns one listening socket and two fixed client slots.
 * Threading: Single poll() loop only; never blocks, spawns threads, or allocates.
 * Lifetime: Opened at app start, stepped each tick, closed on shutdown.
 * Related: net/ps_remote_ui.h, net/ps_remote_ui_page.c, app/ps_app_loop.c
 */
#include "net/ps_remote_ui.h"

#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

typedef struct resp_buf {
    char *data;
    size_t cap;
    size_t len;
    bool overflow;
} resp_buf;

static void client_reset(ps_remote_ui_client *client) {
    client->fd = -1;
    client->deadline_ms = 0;
    client->req_len = 0;
    client->out_len = 0;
    client->out_sent = 0;
    client->req[0] = '\0';
    client->out[0] = '\0';
}

static void client_close(ps_remote_ui_client *client) {
    if (client->fd >= 0) {
        (void)close(client->fd);
    }
    client_reset(client);
}

static void rb_append(resp_buf *buf, const char *text) {
    size_t length;
    if (buf->overflow || text == NULL) {
        return;
    }
    length = strlen(text);
    if (length > buf->cap - buf->len) {
        buf->overflow = true;
        return;
    }
    memcpy(buf->data + buf->len, text, length);
    buf->len += length;
}

static void rb_printf(resp_buf *buf, const char *format, ...) {
    va_list args;
    int written;
    size_t room;
    if (buf->overflow) {
        return;
    }
    if (buf->len >= buf->cap) {
        buf->overflow = true;
        return;
    }
    room = buf->cap - buf->len;
    va_start(args, format);
    written = vsnprintf(buf->data + buf->len, room, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= room) {
        buf->overflow = true;
        return;
    }
    buf->len += (size_t)written;
}

static void render_http(ps_remote_ui_client *client, int status, const char *reason,
                        const char *type, const char *body, size_t body_len) {
    static const char fallback[] = "HTTP/1.1 500 Internal Server Error\r\n"
                                   "Content-Type: text/plain\r\n"
                                   "Content-Length: 6\r\n"
                                   "Connection: close\r\n\r\n"
                                   "error\n";
    resp_buf buf = {client->out, sizeof(client->out), 0, false};
    rb_printf(&buf, "HTTP/1.1 %d %s\r\n", status, reason);
    rb_printf(&buf, "Content-Type: %s\r\n", type);
    rb_printf(&buf, "Content-Length: %zu\r\n", body_len);
    rb_append(&buf, "Cache-Control: no-store\r\n");
    rb_append(&buf, "X-Content-Type-Options: nosniff\r\n");
    rb_append(&buf, "Content-Security-Policy: default-src 'self'; "
                    "script-src 'unsafe-inline'; style-src 'unsafe-inline'; "
                    "connect-src 'self'\r\n");
    rb_append(&buf, "Connection: close\r\n\r\n");
    if (body_len > 0 && !buf.overflow) {
        if (body_len > buf.cap - buf.len) {
            buf.overflow = true;
        } else {
            memcpy(buf.data + buf.len, body, body_len);
            buf.len += body_len;
        }
    }
    if (buf.overflow) {
        memcpy(client->out, fallback, sizeof(fallback) - 1);
        client->out_len = sizeof(fallback) - 1;
    } else {
        client->out_len = buf.len;
    }
    client->out_sent = 0;
}

static void render_text(ps_remote_ui_client *client, int status, const char *reason,
                        const char *text) {
    render_http(client, status, reason, "text/plain; charset=utf-8", text, strlen(text));
}

static size_t find_header_end(const char *req, size_t len) {
    size_t index;
    if (len < 4) {
        return 0;
    }
    for (index = 0; index + 4 <= len; index++) {
        if (req[index] == '\r' && req[index + 1] == '\n' && req[index + 2] == '\r' &&
            req[index + 3] == '\n') {
            return index + 4;
        }
    }
    return 0;
}

static size_t header_content_length(const char *req, size_t header_end) {
    size_t index;
    for (index = 0; index < header_end; index++) {
        size_t cursor;
        unsigned long value = 0;
        if (index != 0 && req[index - 1] != '\n') {
            continue;
        }
        if (header_end - index < 15 || strncasecmp(req + index, "content-length:", 15) != 0) {
            continue;
        }
        cursor = index + 15;
        while (cursor < header_end && (req[cursor] == ' ' || req[cursor] == '\t')) {
            cursor++;
        }
        if (cursor >= header_end || req[cursor] < '0' || req[cursor] > '9') {
            return 0;
        }
        while (cursor < header_end && req[cursor] >= '0' && req[cursor] <= '9') {
            value = value * 10u + (unsigned long)(req[cursor] - '0');
            if (value > PS_REMOTE_UI_REQ_MAX) {
                return (size_t)PS_REMOTE_UI_REQ_MAX + 1;
            }
            cursor++;
        }
        return (size_t)value;
    }
    return 0;
}

typedef enum req_status { REQ_MORE = 0, REQ_READY, REQ_TOO_LARGE } req_status;

static req_status request_ready(const char *req, size_t len) {
    size_t header_end = find_header_end(req, len);
    size_t body_len;
    if (header_end == 0) {
        return len >= PS_REMOTE_UI_REQ_MAX ? REQ_TOO_LARGE : REQ_MORE;
    }
    body_len = header_content_length(req, header_end);
    if (body_len > PS_REMOTE_UI_REQ_MAX || header_end > PS_REMOTE_UI_REQ_MAX - body_len) {
        return REQ_TOO_LARGE;
    }
    if (len < header_end + body_len) {
        return len >= PS_REMOTE_UI_REQ_MAX ? REQ_TOO_LARGE : REQ_MORE;
    }
    return REQ_READY;
}

static bool parse_request_line(const char *req, size_t len, char *method, size_t method_cap,
                               char *target, size_t target_cap) {
    size_t index = 0;
    size_t used = 0;
    while (index < len && req[index] != ' ' && req[index] != '\r' && req[index] != '\n' &&
           used + 1 < method_cap) {
        method[used++] = req[index++];
    }
    method[used] = '\0';
    while (index < len && req[index] == ' ') {
        index++;
    }
    used = 0;
    while (index < len && req[index] != ' ' && req[index] != '\r' && req[index] != '\n' &&
           used + 1 < target_cap) {
        target[used++] = req[index++];
    }
    target[used] = '\0';
    {
        char *query = strchr(target, '?');
        if (query != NULL) {
            *query = '\0';
        }
    }
    return method[0] != '\0' && target[0] != '\0';
}

static void json_escape(resp_buf *buf, const char *text) {
    const unsigned char *cursor = (const unsigned char *)text;
    char one[2] = {0, 0};
    for (; *cursor != '\0'; cursor++) {
        unsigned char ch = *cursor;
        if (ch == '"' || ch == '\\') {
            rb_printf(buf, "\\%c", ch);
        } else if (ch < 0x20 || ch == 0x7F) {
            rb_printf(buf, "\\u%04x", (unsigned)ch);
        } else {
            one[0] = (char)ch;
            rb_append(buf, one);
        }
    }
}

static double safe_float(float value) {
    if (!(value == value) || value < -10000.0f || value > 10000.0f) {
        return 0.0;
    }
    return (double)value;
}

static size_t build_state_json(const ps_remote_ui_state *state, char *body, size_t cap) {
    resp_buf buf = {body, cap, 0, false};
    double progress = safe_float(state->progress);
    if (progress < 0.0) {
        progress = 0.0;
    } else if (progress > 1.0) {
        progress = 1.0;
    }
    rb_append(&buf, "{\"state\":\"");
    json_escape(&buf, state->state);
    rb_append(&buf, "\",\"filename\":\"");
    json_escape(&buf, state->filename);
    rb_printf(&buf, "\",\"progress\":%.3f,\"elapsed\":%u,\"remaining\":%u", progress,
              (unsigned)state->elapsed_s, (unsigned)state->remaining_s);
    rb_printf(&buf, ",\"nozzle_actual\":%.1f,\"nozzle_target\":%.1f",
              safe_float(state->nozzle_actual_c), safe_float(state->nozzle_target_c));
    rb_printf(&buf, ",\"bed_actual\":%.1f,\"bed_target\":%.1f", safe_float(state->bed_actual_c),
              safe_float(state->bed_target_c));
    rb_printf(&buf, ",\"host_temp\":%.1f,\"host_valid\":%s,\"mcu_temp\":%.1f,\"mcu_valid\":%s",
              safe_float(state->host_temp_c), state->host_temp_valid ? "true" : "false",
              safe_float(state->mcu_temp_c), state->mcu_temp_valid ? "true" : "false");
    rb_printf(&buf, ",\"light_on\":%s,\"light_valid\":%s,\"link\":%d}",
              state->light_on ? "true" : "false", state->light_valid ? "true" : "false",
              (int)state->link_state);
    if (buf.overflow) {
        return 0;
    }
    return buf.len;
}

static ps_remote_cmd parse_cmd(const char *name) {
    if (strcmp(name, "pause") == 0) {
        return PS_REMOTE_CMD_PAUSE;
    }
    if (strcmp(name, "resume") == 0) {
        return PS_REMOTE_CMD_RESUME;
    }
    if (strcmp(name, "cancel") == 0) {
        return PS_REMOTE_CMD_CANCEL;
    }
    if (strcmp(name, "light_on") == 0) {
        return PS_REMOTE_CMD_LIGHT_ON;
    }
    if (strcmp(name, "light_off") == 0) {
        return PS_REMOTE_CMD_LIGHT_OFF;
    }
    if (strcmp(name, "emergency_stop") == 0) {
        return PS_REMOTE_CMD_ESTOP;
    }
    return PS_REMOTE_CMD_NONE;
}

/* Accepts {"cmd":"pause"} and the compact cmd=pause form; bounded scan only. */
static bool extract_cmd(const char *body, size_t len, char *out, size_t cap) {
    static const char key[] = "\"cmd\"";
    size_t index = 0;
    size_t used = 0;
    while (index < len && (body[index] == ' ' || body[index] == '\t')) {
        index++;
    }
    if (len - index >= 4 && memcmp(body + index, "cmd=", 4) == 0) {
        size_t cursor = index + 4;
        while (cursor < len && body[cursor] != '&' && body[cursor] != ' ' && body[cursor] != '\r' &&
               body[cursor] != '\n' && used + 1 < cap) {
            out[used++] = body[cursor++];
        }
        out[used] = '\0';
        return used > 0;
    }
    for (index = 0; index + sizeof(key) - 1 <= len; index++) {
        size_t cursor;
        if (memcmp(body + index, key, sizeof(key) - 1) != 0) {
            continue;
        }
        cursor = index + sizeof(key) - 1;
        while (cursor < len && (body[cursor] == ' ' || body[cursor] == '\t')) {
            cursor++;
        }
        if (cursor >= len || body[cursor] != ':') {
            continue;
        }
        cursor++;
        while (cursor < len && (body[cursor] == ' ' || body[cursor] == '\t')) {
            cursor++;
        }
        if (cursor >= len || body[cursor] != '"') {
            return false;
        }
        cursor++;
        used = 0;
        while (cursor < len && body[cursor] != '"' && used + 1 < cap) {
            out[used++] = body[cursor++];
        }
        out[used] = '\0';
        return used > 0;
    }
    return false;
}

static void handle_cmd(ps_remote_ui_client *client, const char *body, size_t body_len,
                       ps_remote_ui_cmd_fn cmd, void *user_data) {
    static const char ok_body[] = "{\"ok\":true}";
    char name[24];
    ps_remote_cmd parsed;
    ps_err_t result;
    if (cmd == NULL) {
        render_text(client, 403, "Forbidden", "control disabled\n");
        return;
    }
    if (!extract_cmd(body, body_len, name, sizeof(name))) {
        render_text(client, 400, "Bad Request", "missing cmd\n");
        return;
    }
    parsed = parse_cmd(name);
    if (parsed == PS_REMOTE_CMD_NONE) {
        render_text(client, 400, "Bad Request", "unknown cmd\n");
        return;
    }
    result = cmd(parsed, user_data);
    if (result == PS_OK) {
        render_http(client, 200, "OK", "application/json", ok_body, sizeof(ok_body) - 1);
        return;
    }
    if (result == PS_ERR_READ_ONLY || result == PS_ERR_UNSUPPORTED ||
        result == PS_ERR_CONFIRM_REQUIRED || result == PS_ERR_INVALID) {
        render_text(client, 403, "Forbidden", "rejected\n");
        return;
    }
    render_text(client, 409, "Conflict", "unavailable\n");
}

static void handle_request(ps_remote_ui_client *client, const ps_remote_ui_state *state,
                           ps_remote_ui_cmd_fn cmd, void *user_data) {
    char method[8];
    char target[96];
    size_t header_end;
    size_t body_len;
    const char *body;
    if (!parse_request_line(client->req, client->req_len, method, sizeof(method), target,
                            sizeof(target))) {
        render_text(client, 400, "Bad Request", "bad request\n");
        return;
    }
    header_end = find_header_end(client->req, client->req_len);
    body_len = header_content_length(client->req, header_end);
    body = client->req + header_end;
    if (strcmp(method, "GET") != 0 && strcmp(method, "POST") != 0) {
        render_text(client, 405, "Method Not Allowed", "method not allowed\n");
        return;
    }
    if (strcmp(method, "GET") == 0) {
        if (strcmp(target, "/") == 0 || strcmp(target, "/index.html") == 0) {
            const char *page = ps_remote_ui_page();
            render_http(client, 200, "OK", "text/html; charset=utf-8", page, strlen(page));
            return;
        }
        if (strcmp(target, "/api/state") == 0) {
            char json[768];
            size_t length;
            if (state == NULL) {
                render_text(client, 503, "Service Unavailable", "offline\n");
                return;
            }
            length = build_state_json(state, json, sizeof(json));
            if (length == 0) {
                render_text(client, 500, "Internal Server Error", "state too large\n");
                return;
            }
            render_http(client, 200, "OK", "application/json", json, length);
            return;
        }
        render_text(client, 404, "Not Found", "not found\n");
        return;
    }
    if (strcmp(target, "/api/cmd") == 0) {
        handle_cmd(client, body, body_len, cmd, user_data);
        return;
    }
    render_text(client, 404, "Not Found", "not found\n");
}

static bool client_flush(ps_remote_ui_client *client) {
    while (client->out_sent < client->out_len) {
        ssize_t sent = send(client->fd, client->out + client->out_sent,
                            client->out_len - client->out_sent, MSG_NOSIGNAL);
        if (sent > 0) {
            client->out_sent += (size_t)sent;
        } else if (sent < 0 && errno == EINTR) {
            continue;
        } else if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return true;
        } else {
            return false;
        }
    }
    return true;
}

static bool client_set_nonblock(int fd) {
    if (fcntl(fd, F_SETFL, O_NONBLOCK) != 0) {
        return false;
    }
    if (fcntl(fd, F_SETFD, FD_CLOEXEC) != 0) {
        return false;
    }
    return true;
}

int ps_remote_ui_init(ps_remote_ui *ui, uint16_t port) {
    struct sockaddr_in address;
    int fd;
    int one = 1;
    size_t index;
    if (ui == NULL) {
        return -1;
    }
    memset(ui, 0, sizeof(*ui));
    ui->listen_fd = -1;
    ui->port = 0;
    for (index = 0; index < PS_REMOTE_UI_CLIENTS; index++) {
        client_reset(&ui->clients[index]);
    }
    if (port == 0) {
        return 0;
    }
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return -1;
    }
    if (!client_set_nonblock(fd)) {
        (void)close(fd);
        return -1;
    }
    (void)setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);
    if (bind(fd, (const struct sockaddr *)&address, sizeof(address)) != 0 || listen(fd, 4) != 0) {
        (void)close(fd);
        return -1;
    }
    ui->listen_fd = fd;
    ui->port = port;
    return 0;
}

void ps_remote_ui_close(ps_remote_ui *ui) {
    size_t index;
    if (ui == NULL) {
        return;
    }
    if (ui->listen_fd >= 0) {
        (void)close(ui->listen_fd);
    }
    ui->listen_fd = -1;
    ui->port = 0;
    for (index = 0; index < PS_REMOTE_UI_CLIENTS; index++) {
        client_close(&ui->clients[index]);
    }
}

int ps_remote_ui_fd(const ps_remote_ui *ui) {
    return ui == NULL ? -1 : ui->listen_fd;
}

short ps_remote_ui_events(const ps_remote_ui *ui) {
    return ps_remote_ui_fd(ui) >= 0 ? POLLIN : 0;
}

void ps_remote_ui_step(ps_remote_ui *ui, const ps_remote_ui_state *state, ps_remote_ui_cmd_fn cmd,
                       void *user_data, int64_t now_ms) {
    size_t index;
    if (ui == NULL) {
        return;
    }
    for (index = 0; index < PS_REMOTE_UI_CLIENTS; index++) {
        ps_remote_ui_client *client = &ui->clients[index];
        if (client->fd < 0 || client->out_len == 0) {
            continue;
        }
        if (now_ms >= client->deadline_ms && client->out_sent < client->out_len) {
            client_close(client);
            continue;
        }
        if (!client_flush(client) || client->out_sent == client->out_len) {
            client_close(client);
        }
    }
    if (ui->listen_fd >= 0) {
        for (;;) {
            int fd = accept(ui->listen_fd, NULL, NULL);
            size_t slot;
            if (fd < 0) {
                if (errno == EINTR) {
                    continue;
                }
                if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EMFILE || errno == ENFILE ||
                    errno == ENOBUFS || errno == ENOMEM) {
                    break;
                }
                (void)close(ui->listen_fd);
                ui->listen_fd = -1;
                ui->port = 0;
                break;
            }
            if (!client_set_nonblock(fd)) {
                (void)close(fd);
                continue;
            }
            for (slot = 0; slot < PS_REMOTE_UI_CLIENTS; slot++) {
                if (ui->clients[slot].fd < 0) {
                    break;
                }
            }
            if (slot == PS_REMOTE_UI_CLIENTS) {
                (void)close(fd);
                continue;
            }
            client_reset(&ui->clients[slot]);
            ui->clients[slot].fd = fd;
            ui->clients[slot].deadline_ms = now_ms + PS_REMOTE_UI_DEADLINE_MS;
        }
    }
    for (index = 0; index < PS_REMOTE_UI_CLIENTS; index++) {
        ps_remote_ui_client *client = &ui->clients[index];
        ssize_t got;
        req_status status;
        if (client->fd < 0 || client->out_len > 0) {
            continue;
        }
        if (now_ms >= client->deadline_ms) {
            render_text(client, 408, "Request Timeout", "timeout\n");
            if (!client_flush(client) || client->out_sent == client->out_len) {
                client_close(client);
            }
            continue;
        }
        got = recv(client->fd, client->req + client->req_len,
                   sizeof(client->req) - 1 - client->req_len, 0);
        if (got > 0) {
            client->req_len += (size_t)got;
            client->req[client->req_len] = '\0';
            status = request_ready(client->req, client->req_len);
            if (status == REQ_TOO_LARGE) {
                render_text(client, 413, "Payload Too Large", "request too large\n");
            } else if (status == REQ_READY) {
                handle_request(client, state, cmd, user_data);
            } else if (client->req_len >= PS_REMOTE_UI_REQ_MAX) {
                render_text(client, 413, "Payload Too Large", "request too large\n");
            }
            if (client->out_len > 0) {
                if (!client_flush(client) || client->out_sent == client->out_len) {
                    client_close(client);
                }
            }
        } else if (got == 0) {
            client_close(client);
        } else if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            client_close(client);
        }
    }
}
