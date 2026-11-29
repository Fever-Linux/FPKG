#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "fpkg/sha256.h"

static const uint32_t K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
    0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
    0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
    0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
    0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

#define ROTR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void transform(sha256_ctx_t *c, const unsigned char data[64]) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)data[i*4] << 24) | ((uint32_t)data[i*4+1] << 16) |
               ((uint32_t)data[i*4+2] << 8) | (uint32_t)data[i*4+3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROTR(w[i-15], 7) ^ ROTR(w[i-15], 18) ^ (w[i-15] >> 3);
        uint32_t s1 = ROTR(w[i-2], 17) ^ ROTR(w[i-2], 19) ^ (w[i-2] >> 10);
        w[i] = w[i-16] + s0 + w[i-7] + s1;
    }
    uint32_t a = c->state[0], b = c->state[1], cc = c->state[2], dd = c->state[3];
    uint32_t e = c->state[4], f = c->state[5], g = c->state[6], h = c->state[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = ROTR(e, 6) ^ ROTR(e, 11) ^ ROTR(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + S1 + ch + K[i] + w[i];
        uint32_t S0 = ROTR(a, 2) ^ ROTR(a, 13) ^ ROTR(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = dd + t1; dd = cc; cc = b; b = a; a = t1 + t2;
    }
    c->state[0] += a; c->state[1] += b; c->state[2] += cc; c->state[3] += dd;
    c->state[4] += e; c->state[5] += f; c->state[6] += g; c->state[7] += h;
}

void sha256_init(sha256_ctx_t *c) {
    memset(c, 0, sizeof(*c));
    c->state[0] = 0x6a09e667; c->state[1] = 0xbb67ae85;
    c->state[2] = 0x3c6ef372; c->state[3] = 0xa54ff53a;
    c->state[4] = 0x510e527f; c->state[5] = 0x9b05688c;
    c->state[6] = 0x1f83d9ab; c->state[7] = 0x5be0cd19;
}

void sha256_update(sha256_ctx_t *c, const void *data, size_t len) {
    const unsigned char *p = data;
    while (len > 0) {
        size_t room = 64 - c->datalen;
        size_t take = len < room ? len : room;
        memcpy(c->data + c->datalen, p, take);
        c->datalen += (unsigned int)take;
        c->bitlen += (unsigned long long)take * 8;
        p += take;
        len -= take;
        if (c->datalen == 64) {
            transform(c, c->data);
            c->datalen = 0;
        }
    }
}

void sha256_final(sha256_ctx_t *c, unsigned char hash[32]) {
    unsigned long long totalbits = c->bitlen;
    unsigned char pad[120];
    memset(pad, 0, sizeof(pad));
    pad[0] = 0x80;
    size_t need = c->datalen < 56 ? 56 - c->datalen : 120 - c->datalen;
    sha256_update(c, pad, need);

    unsigned char lenb[8];
    for (int i = 0; i < 8; i++)
        lenb[7 - i] = (unsigned char)(totalbits >> (i * 8));
    sha256_update(c, lenb, 8);

    for (int i = 0; i < 8; i++) {
        hash[i*4]   = (unsigned char)(c->state[i] >> 24);
        hash[i*4+1] = (unsigned char)(c->state[i] >> 16);
        hash[i*4+2] = (unsigned char)(c->state[i] >> 8);
        hash[i*4+3] = (unsigned char)(c->state[i]);
    }
}

void sha256_hex(const unsigned char hash[32], char out[65]) {
    for (int i = 0; i < 32; i++)
        snprintf(out + i * 2, 3, "%02x", hash[i]);
}

int sha256_file(const char *path, char out[65]) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    sha256_ctx_t c;
    sha256_init(&c);
    unsigned char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
        sha256_update(&c, buf, n);
    fclose(f);
    unsigned char h[32];
    sha256_final(&c, h);
    sha256_hex(h, out);
    return 1;
}
