#include "net/ps_ws.h"
#include <unistd.h>

void ps_ws_init(ps_ws *ws) {
    if (ws == NULL) {
        return;
    }
    ws->fd = -1;
    ws->state = PS_WS_CLOSED;
    ws->rx_len = 0;
    ws->rx_pos = 0;
    ws->header_have = 0;
    ws->header_need = 2;
    ws->header_done = false;
    ws->payload_len = 0;
    ws->payload_have = 0;
    ws->opcode = 0;
    ws->fin = false;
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
