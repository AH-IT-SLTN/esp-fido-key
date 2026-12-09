#include "crypto.h"
#include <string.h>

// ---------------------------------------------------------------- SHA-256
static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha256_block(uint32_t h[8], const uint8_t *p) {
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = hh + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        uint32_t t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
}

void sha256_init(sha256_ctx *c) {
    static const uint32_t iv[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(c->h, iv, sizeof iv);
    c->len = 0;
    c->fill = 0;
}

void sha256_update(sha256_ctx *c, const void *data, size_t len) {
    const uint8_t *p = data;
    c->len += len;
    while (len) {
        size_t n = 64 - c->fill;
        if (n > len) n = len;
        memcpy(c->buf + c->fill, p, n);
        c->fill += n; p += n; len -= n;
        if (c->fill == 64) { sha256_block(c->h, c->buf); c->fill = 0; }
    }
}

void sha256_final(sha256_ctx *c, uint8_t out[32]) {
    uint64_t bits = c->len * 8;
    uint8_t pad = 0x80;
    sha256_update(c, &pad, 1);
    pad = 0;
    while (c->fill != 56) sha256_update(c, &pad, 1);
    uint8_t lb[8];
    for (int i = 0; i < 8; i++) lb[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha256_update(c, lb, 8);
    for (int i = 0; i < 8; i++) {
        out[4 * i] = (uint8_t)(c->h[i] >> 24); out[4 * i + 1] = (uint8_t)(c->h[i] >> 16);
        out[4 * i + 2] = (uint8_t)(c->h[i] >> 8); out[4 * i + 3] = (uint8_t)c->h[i];
    }
}

// ---------------------------------------------------------------- HMAC
typedef struct { sha256_ctx inner, outer; } hmac_ctx;

static void hmac_init(hmac_ctx *m, const uint8_t *key, size_t klen) {
    uint8_t k[64] = {0}, pad[64];
    if (klen > 64) {
        sha256_ctx t; sha256_init(&t); sha256_update(&t, key, klen); sha256_final(&t, k);
    } else {
        memcpy(k, key, klen);
    }
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x36;
    sha256_init(&m->inner); sha256_update(&m->inner, pad, 64);
    for (int i = 0; i < 64; i++) pad[i] = k[i] ^ 0x5c;
    sha256_init(&m->outer); sha256_update(&m->outer, pad, 64);
    secure_zero(k, sizeof k);
    secure_zero(pad, sizeof pad);
}

// Finish HMAC of msg using a copy of the precomputed pad states.
static void hmac_run(const hmac_ctx *m, const uint8_t *msg, size_t mlen, uint8_t out[32]) {
    sha256_ctx c = m->inner;
    uint8_t ih[32];
    sha256_update(&c, msg, mlen);
    sha256_final(&c, ih);
    c = m->outer;
    sha256_update(&c, ih, 32);
    sha256_final(&c, out);
}

void hmac_sha256(const uint8_t *key, size_t klen, const uint8_t *msg, size_t mlen, uint8_t out[32]) {
    hmac_ctx m;
    hmac_init(&m, key, klen);
    hmac_run(&m, msg, mlen, out);
    secure_zero(&m, sizeof m);
}

void hmac_sha256_parts(const uint8_t *key, size_t klen, const uint8_t *const parts[],
                       const size_t lens[], int n, uint8_t out[32]) {
    hmac_ctx m;
    uint8_t ih[32];
    hmac_init(&m, key, klen);
    for (int i = 0; i < n; i++) sha256_update(&m.inner, parts[i], lens[i]);
    sha256_final(&m.inner, ih);
    sha256_update(&m.outer, ih, 32);
    sha256_final(&m.outer, out);
    secure_zero(&m, sizeof m);
}

// ---------------------------------------------------------------- PBKDF2
void pbkdf2_hmac_sha256(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen,
                        uint32_t iterations, uint8_t *out, size_t outlen, void (*progress)(void)) {
    hmac_ctx m;
    hmac_init(&m, pw, pwlen);
    for (uint32_t block = 1; outlen; block++) {
        uint8_t u[32], t[32], cnt[4] = {block >> 24, block >> 16, block >> 8, block};
        sha256_ctx c = m.inner;                  // U1 = HMAC(pw, salt || INT(block))
        uint8_t ih[32];
        sha256_update(&c, salt, slen);
        sha256_update(&c, cnt, 4);
        sha256_final(&c, ih);
        c = m.outer;
        sha256_update(&c, ih, 32);
        sha256_final(&c, u);
        memcpy(t, u, 32);
        for (uint32_t i = 1; i < iterations; i++) {
            hmac_run(&m, u, 32, u);
            for (int j = 0; j < 32; j++) t[j] ^= u[j];
            if (progress && (i & 0xFF) == 0) progress();
        }
        size_t n = outlen < 32 ? outlen : 32;
        memcpy(out, t, n);
        out += n; outlen -= n;
        secure_zero(u, sizeof u);
        secure_zero(t, sizeof t);
    }
    secure_zero(&m, sizeof m);
}

// ---------------------------------------------------------------- ChaCha20
#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define QR(a, b, c, d) \
    a += b; d ^= a; d = ROL(d, 16); c += d; b ^= c; b = ROL(b, 12); \
    a += b; d ^= a; d = ROL(d, 8);  c += d; b ^= c; b = ROL(b, 7)

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

void chacha20_xor(const uint8_t key[32], const uint8_t nonce[12], uint32_t counter,
                  uint8_t *buf, size_t len) {
    uint32_t s[16], x[16];
    s[0] = 0x61707865; s[1] = 0x3320646e; s[2] = 0x79622d32; s[3] = 0x6b206574;
    for (int i = 0; i < 8; i++) s[4 + i] = le32(key + 4 * i);
    s[12] = counter;
    for (int i = 0; i < 3; i++) s[13 + i] = le32(nonce + 4 * i);
    while (len) {
        memcpy(x, s, sizeof x);
        for (int i = 0; i < 10; i++) {
            QR(x[0], x[4], x[8], x[12]); QR(x[1], x[5], x[9], x[13]);
            QR(x[2], x[6], x[10], x[14]); QR(x[3], x[7], x[11], x[15]);
            QR(x[0], x[5], x[10], x[15]); QR(x[1], x[6], x[11], x[12]);
            QR(x[2], x[7], x[8], x[13]); QR(x[3], x[4], x[9], x[14]);
        }
        uint8_t ks[64];
        for (int i = 0; i < 16; i++) {
            uint32_t v = x[i] + s[i];
            ks[4 * i] = (uint8_t)v; ks[4 * i + 1] = (uint8_t)(v >> 8);
            ks[4 * i + 2] = (uint8_t)(v >> 16); ks[4 * i + 3] = (uint8_t)(v >> 24);
        }
        size_t n = len < 64 ? len : 64;
        for (size_t i = 0; i < n; i++) buf[i] ^= ks[i];
        buf += n; len -= n;
        s[12]++;
        secure_zero(ks, sizeof ks);
    }
    secure_zero(x, sizeof x);
    secure_zero(s, sizeof s);
}

bool ct_equal(const uint8_t *a, const uint8_t *b, size_t len) {
    uint8_t d = 0;
    for (size_t i = 0; i < len; i++) d |= a[i] ^ b[i];
    return d == 0;
}

void secure_zero(void *p, size_t len) {
    volatile uint8_t *v = p;
    while (len--) *v++ = 0;
}
