/* Purpose: Resolve an advertised camera hostname without blocking the UI loop.
 * Ownership: One resolver worker holds a copied hostname and bounded result.
 * Threading: A single UI caller polls a mutex-protected worker mailbox.
 * Lifetime: Cancel releases the caller's ticket immediately, even during DNS.
 * Related: ps_camera_fetch.c, net/ps_url.h.
 */
#ifndef PS_CAMERA_DNS_H
#define PS_CAMERA_DNS_H

#include "net/ps_url.h"

#include <stdint.h>

uint32_t ps_camera_dns_start(const ps_url *url);
void ps_camera_dns_cancel(uint32_t ticket);
ps_err_t ps_camera_dns_poll(uint32_t ticket, ps_url *address);

#endif
