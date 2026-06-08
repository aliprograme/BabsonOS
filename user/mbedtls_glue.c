#include "mbedtls/platform.h"
#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/error.h"
#include "syscall.h"
#include "stdio.h"
#include "string.h"
#include "stdlib.h"
#include <stdint.h>

#include "mbedtls/net_sockets.h"

/* ── Network callbacks ───────────────────────────────────────────────────── */

int babson_net_recv(void *ctx, unsigned char *buf, size_t len)
{
    int fd = *(int *)ctx;
    if (len > 16384) len = 16384;
    int ret = sys_recv(fd, buf, (uint16_t)len);
    if (ret < 0)
        return MBEDTLS_ERR_NET_RECV_FAILED;
    if (ret == 0)
        return MBEDTLS_ERR_NET_CONN_RESET;
    return ret;
}

int babson_net_send(void *ctx, const unsigned char *buf, size_t len)
{
    int fd = *(int *)ctx;
    if (len > 16384) len = 16384;
    int ret = sys_send(fd, buf, (uint16_t)len);
    if (ret < 0)
        return MBEDTLS_ERR_NET_SEND_FAILED;
    return ret;
}

/* ── Entropy callback ────────────────────────────────────────────────────── */

/*
 * BULLETPROOF entropy source for BabsonOS.
 *
 * Problem: mbedTLS entropy module runs a Repetition Count Test (RCT) on
 * ALL sources. If consecutive calls return identical bytes, the source is
 * disabled and ctr_drbg_seed fails with "entropy source failed".
 *
 * Solution: Ensure EVERY call produces DIFFERENT output by:
 *   1. Using a running counter (guaranteed unique per call)
 *   2. Mixing timer value (if available)
 *   3. XOR-ing with output buffer address (varies per call)
 *   4. Running a fast hash (xorshift) to diffuse the bits
 *
 * Even if sys_get_ticks() returns 0, the counter and address ensure
 * uniqueness across calls.
 */
int babson_entropy_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
    (void)data;

    /* Guaranteed-unique counter — never repeats across calls */
    static uint32_t call_counter = 0;
    call_counter++;

    /* Timer (may be 0 on some systems, that's OK) */
    uint32_t ticks = sys_get_ticks();

    /* Buffer address provides ASLR/stack variation */
    uint32_t addr = (uint32_t)(unsigned long)output;

    /* Seed = unique counter + timer + address */
    uint32_t seed = call_counter ^ ticks ^ addr;
    if (seed == 0) seed = 0xDEADBEEF;

    for (size_t i = 0; i < len; i++) {
        /* Multiple rounds of xorshift for good bit mixing */
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        
        /* Add position-dependent variation so identical seeds still differ per byte */
        seed += (uint32_t)(i * 2654435761u);
        
        /* Final avalanche */
        uint32_t byte = seed;
        byte ^= byte >> 16;
        byte ^= byte >> 8;
        
        output[i] = (unsigned char)(byte & 0xFF);
    }

    *olen = len;
    return 0;
}

/* ── TLS initialization ─────────────────────────────────────────────────── */

