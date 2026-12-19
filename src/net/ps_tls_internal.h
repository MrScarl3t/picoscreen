/*
 * Purpose: Shares private per-connection TLS transport state.
 * Ownership: Connection owns this state; socket descriptor remains caller-owned.
 * Threading: Single-threaded poll loop.
 * Lifetime: Allocated once per active connection and freed by ps_tls_close.
 * Related: net/ps_tls.c, net/ps_tls_io.c.
 */
#ifndef PS_TLS_INTERNAL_H
#define PS_TLS_INTERNAL_H

#include "net/ps_tls.h"
#include "ps_build_config.h"

#if PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS
#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509_crt.h>

typedef struct ps_tls_session {
    int fd;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config conf;
    mbedtls_x509_crt ca;
    mbedtls_ctr_drbg_context ctr_drbg;
    mbedtls_entropy_context entropy;
} ps_tls_session;
#endif /* PS_TIER_ALLOWS_TLS && PS_HAVE_MBEDTLS */

#endif /* PS_TLS_INTERNAL_H */
