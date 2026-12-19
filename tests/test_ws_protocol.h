/* Internal protocol and initialization tests for test_ws. */
#ifndef TEST_WS_PROTOCOL_H
#define TEST_WS_PROTOCOL_H
void test_accept_key(void);
void test_secure_handshake_keys(void);
void test_send_timeout_errors(void);
void test_tls_websocket_rejected(void);
void test_init_resets_metadata_only(void);
#endif
