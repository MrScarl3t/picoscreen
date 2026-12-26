/* Purpose: Validates IPv4/IPv6 address literals, optionally with a CIDR prefix.
 * Ownership: Caller owns text; function uses only stack-local scratch buffers.
 * Threading: Pure and reentrant; safe from any single or multiple threads.
 * Lifetime: No heap or static state; results depend only on the input text.
 * Related: ps_addr.c, ui/screens/ps_system_network_config.c, tests/test_http.c
 */
#ifndef PS_ADDR_H
#define PS_ADDR_H

#include <stdbool.h>

bool ps_addr_literal_valid(const char *text, bool allow_prefix);

#endif /* PS_ADDR_H */
