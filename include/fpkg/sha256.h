#ifndef FPKG_SHA256_H
#define FPKG_SHA256_H

#include <stddef.h>

typedef struct {
    unsigned char data[64];
    unsigned int datalen;
    unsigned long long bitlen;
    unsigned int state[8];
} sha256_ctx_t;

void sha256_init(sha256_ctx_t *ctx);
void sha256_update(sha256_ctx_t *ctx, const void *data, size_t len);
void sha256_final(sha256_ctx_t *ctx, unsigned char hash[32]);
void sha256_hex(const unsigned char hash[32], char out[65]);
int sha256_file(const char *path, char out[65]);

#endif
