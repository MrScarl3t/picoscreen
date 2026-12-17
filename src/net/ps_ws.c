/*
 * Purpose: Implements RFC 6455 frame parsing, fragmentation reassembly, and entropy.
 * Ownership: The ps_ws value owns its socket and all fixed buffers.
 * Threading: Non-blocking; one owner drives reads and writes from one thread.
 * Lifetime: No allocation; events alias internal buffers until the next read.
 * Related: net/ps_ws.h, net/ps_ws_handshake.c, net/ps_ws_send.c.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "net/ps_ws.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <unistd.h>

#include "core/ps_time.h"
#include "net/ps_http_internal.h"
#include "net/ps_ws_internal.h"

static ps_err_t urandom_bytes(uint8_t *out, size_t length) {
    int fd;
    size_t offset = 0;
    do {
        fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    } while (fd < 0 && errno == EINTR);
    if (fd < 0) {
        return PS_ERR_IO;
    }
    while (offset < length) {
        ssize_t received = read(fd, out + offset, length - offset);
        if (received > 0) {
            offset += (size_t)received;
            continue;
        }
        if (received < 0 && errno == EINTR) {
            continue;
        }
        close(fd);
        return PS_ERR_IO;
    }
    close(fd);
    return PS_OK;
}

ps_err_t ps_ws_random_bytes(uint8_t *out, size_t length) {
    size_t offset = 0;
    if (out == NULL && length > 0) {
        return PS_ERR_INVALID;
    }
    if (length == 0) {
        return PS_OK;
    }
    while (offset < length) {
        ssize_t received = getrandom(out + offset, length - offset, 0);
        if (received > 0) {
            offset += (size_t)received;
            continue;
        }
        if (received < 0 && errno == EINTR) {
            continue;
        }
        break;
    }
    if (offset == length) {
        return PS_OK;
    }
    return urandom_bytes(out + offset, length - offset);
}

static void reset_frame(ps_ws *ws) {
    ws->header_have = 0;
    ws->header_need = 2;
    ws->header_done = false;
    ws->payload_len = 0;
    ws->payload_have = 0;
    ws->opcode = 0;
    ws->fin = false;
}

static bool is_control(uint8_t opcode) {
    return opcode >= 0x8u;
}

static ps_err_t parse_header(ps_ws *ws) {
    uint8_t first = ws->header[0];
    uint8_t second = ws->header[1];
    uint8_t length7 = second & 0x7Fu;
    size_t index;
    if ((first & 0x70u) != 0 || (second & 0x80u) != 0) {
        return PS_ERR_PROTOCOL;
    }
    ws->fin = (first & 0x80u) != 0;
    ws->opcode = first & 0x0Fu;
    if (length7 == 126u) {
        ws->header_need = 4;
        if (ws->header_have < 4) {
            return PS_OK;
        }
        ws->payload_len = ((uint64_t)ws->header[2] << 8) | ws->header[3];
        if (ws->payload_len < 126u) {
            return PS_ERR_PROTOCOL;
        }
    } else if (length7 == 127u) {
        ws->header_need = 10;
        if (ws->header_have < 10) {
            return PS_OK;
        }
        if ((ws->header[2] & 0x80u) != 0) {
            return PS_ERR_TOO_LARGE;
        }
        ws->payload_len = 0;
        for (index = 2; index < 10; index++) {
            ws->payload_len = (ws->payload_len << 8) | ws->header[index];
        }
        if (ws->payload_len < 65536u) {
            return PS_ERR_PROTOCOL;
        }
        if (ws->payload_len > PS_WS_MAX_MESSAGE) {
            return PS_ERR_TOO_LARGE;
        }
    } else {
        ws->header_need = 2;
        ws->payload_len = length7;
    }
    if (ws->payload_len > PS_WS_MAX_MESSAGE) {
        return PS_ERR_TOO_LARGE;
    }
    if (is_control(ws->opcode)) {
        if (!ws->fin || ws->payload_len > PS_WS_MAX_CONTROL ||
            (ws->opcode != 0x8u && ws->opcode != 0x9u && ws->opcode != 0xAu)) {
            return PS_ERR_PROTOCOL;
        }
        return PS_OK;
    }
    if (ws->opcode == 0x0u) {
        if (!ws->fragmented) {
            return PS_ERR_PROTOCOL;
        }
    } else if (ws->opcode == 0x1u || ws->opcode == 0x2u) {
        if (ws->fragmented) {
            return PS_ERR_PROTOCOL;
        }
        ws->fragmented = !ws->fin;
        ws->fragment_opcode = ws->opcode;
    } else {
        return PS_ERR_PROTOCOL;
    }
    if (ws->message_len + ws->payload_len > PS_WS_MAX_MESSAGE) {
        return PS_ERR_TOO_LARGE;
    }
    return PS_OK;
}

static bool valid_close_code(uint16_t code) {
    if (code < 1000u || code >= 5000u) {
        return false;
    }
    if (code == 1004u || code == 1005u || code == 1006u || code == 1015u) {
        return false;
    }
    return code <= 1014u || code >= 3000u;
}

static ps_err_t make_event(ps_ws *ws, ps_ws_event *event) {
    if (is_control(ws->opcode)) {
        event->length = ws->control_len;
        event->data = ws->control;
        event->close_code = 0;
        if (ws->opcode == 0x9u) {
            event->type = PS_WS_EVENT_PING;
        } else if (ws->opcode == 0xAu) {
            event->type = PS_WS_EVENT_PONG;
        } else {
            event->type = PS_WS_EVENT_CLOSE;
            if (ws->control_len == 1) {
                return PS_ERR_PROTOCOL;
            }
            if (ws->control_len >= 2) {
                event->close_code = (uint16_t)(((uint16_t)ws->control[0] << 8) | ws->control[1]);
                if (!valid_close_code(event->close_code)) {
                    return PS_ERR_PROTOCOL;
                }
            }
        }
        ws->control_len = 0;
        return PS_OK;
    }
    if (!ws->fin) {
        return PS_ERR_INCOMPLETE;
    }
    event->type = ws->fragment_opcode == 0x2u ? PS_WS_EVENT_BINARY : PS_WS_EVENT_TEXT;
    event->data = ws->message;
    event->length = ws->message_len;
    event->close_code = 0;
    ws->message_len = 0;
    ws->fragmented = false;
    return PS_OK;
}

static ps_err_t consume(ps_ws *ws, ps_ws_event *event, bool *ready) {
    *ready = false;
    while (ws->rx_pos < ws->rx_len) {
        if (!ws->header_done) {
            size_t want = ws->header_need - ws->header_have;
            size_t available = ws->rx_len - ws->rx_pos;
            size_t take = want < available ? want : available;
            memcpy(ws->header + ws->header_have, ws->rx + ws->rx_pos, take);
            ws->header_have += take;
            ws->rx_pos += take;
            if (ws->header_have < ws->header_need) {
                continue;
            }
            {
                ps_err_t error = parse_header(ws);
                if (error != PS_OK) {
                    return error;
                }
            }
            if (ws->header_have < ws->header_need) {
                continue;
            }
            ws->header_done = true;
        }
        if (ws->payload_have < ws->payload_len) {
            size_t base = is_control(ws->opcode) ? ws->control_len : ws->message_len;
            uint8_t *target = is_control(ws->opcode) ? ws->control + base : ws->message + base;
            size_t want = (size_t)(ws->payload_len - ws->payload_have);
            size_t available = ws->rx_len - ws->rx_pos;
            size_t take = want < available ? want : available;
            memcpy(target + (size_t)ws->payload_have, ws->rx + ws->rx_pos, take);
            ws->payload_have += take;
            ws->rx_pos += take;
            if (ws->payload_have < ws->payload_len) {
                continue;
            }
        }
        if (is_control(ws->opcode)) {
            ws->control_len = (size_t)ws->payload_len;
        } else {
            ws->message_len += (size_t)ws->payload_len;
        }
        ws->frames_in++;
        {
            ps_err_t error = make_event(ws, event);
            bool fragmented_continues = ws->fragmented;
            reset_frame(ws);
            if (error == PS_OK) {
                *ready = true;
                return PS_OK;
            }
            if (error != PS_ERR_INCOMPLETE || !fragmented_continues) {
                return error;
            }
        }
    }
    return PS_OK;
}

void ps_ws_init(ps_ws *ws) {
    if (ws == NULL) {
        return;
    }
    ws->fd = -1;
    ws->state = PS_WS_CLOSED;
    ws->rx_len = 0;
    ws->rx_pos = 0;
    reset_frame(ws);
    ws->fragmented = false;
    ws->fragment_opcode = 0;
    ws->message_len = 0;
    ws->control_len = 0;
    ws->tx_len = 0;
    ws->tx_pos = 0;
    ws->header_rx_len = 0;
    ws->request_len = 0;
    ws->request_sent = 0;
    ws->timeouts.connect_ms = 0;
    ws->timeouts.write_ms = 0;
    ws->timeouts.read_ms = 0;
    ws->timeouts.total_ms = 0;
    ws->handshake_deadline_ms = 0;
    ws->stage_deadline_ms = 0;
    ws->read_stage = false;
    ws->frames_in = 0;
    ws->frames_out = 0;
    ws->bytes_in = 0;
    ws->bytes_out = 0;
}

void ps_ws_destroy(ps_ws *ws) {
    if (ws == NULL) {
        return;
    }
    if (ws->fd >= 0) {
        close(ws->fd);
    }
    ps_ws_init(ws);
}

bool ps_ws_is_open(const ps_ws *ws) {
    return ws != NULL && ws->state == PS_WS_OPEN && ws->fd >= 0;
}

ps_err_t ps_ws_read(ps_ws *ws, ps_ws_event *event) {
    if (ws == NULL || event == NULL) {
        return PS_ERR_INVALID;
    }
    memset(event, 0, sizeof(*event));
    if (!ps_ws_is_open(ws)) {
        return PS_ERR_IO;
    }
    for (;;) {
        bool ready = false;
        ps_err_t error = consume(ws, event, &ready);
        if (error != PS_OK) {
            ws->state = PS_WS_FAILED;
            return error;
        }
        if (ready) {
            return PS_OK;
        }
        {
            ssize_t received = recv(ws->fd, ws->rx, sizeof(ws->rx), 0);
            if (received > 0) {
                ws->rx_len = (size_t)received;
                ws->rx_pos = 0;
                ws->bytes_in += (uint64_t)received;
                continue;
            }
            if (received == 0) {
                ws->state = PS_WS_FAILED;
                return PS_ERR_IO;
            }
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return PS_ERR_INCOMPLETE;
            }
            ws->state = PS_WS_FAILED;
            return PS_ERR_IO;
        }
    }
}
