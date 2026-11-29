#ifndef GVR_SHA256_H
#define GVR_SHA256_H

#include <stddef.h>
#include <stdint.h>

typedef struct gvr_sha256 {
    uint32_t state[8];
    uint64_t length;
    uint8_t  block[64];
    size_t   used;
} gvr_sha256;

void gvr_sha256_init(gvr_sha256 *ctx);
void gvr_sha256_update(gvr_sha256 *ctx, const void *data, size_t size);
void gvr_sha256_final(gvr_sha256 *ctx, uint8_t out[32]);

/* Lower-case hex of a 32-byte digest into out (65 bytes incl. terminator). */
void gvr_sha256_hex(const uint8_t digest[32], char out[65]);

#endif
