#pragma once
// Minimal, dependency-free crypto used to protect the stored texts:
// SHA-256, HMAC-SHA256, PBKDF2-HMAC-SHA256 and ChaCha20.
// Mirrored in tools/gen_config.py (build side).
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint32_t h[8];
    uint64_t len;
    uint8_t buf[64];
    size_t fill;
} sha256_ctx;

void sha256_init(sha256_ctx *c);
void sha256_update(sha256_ctx *c, const void *data, size_t len);
void sha256_final(sha256_ctx *c, uint8_t out[32]);

void hmac_sha256(const uint8_t *key, size_t klen, const uint8_t *msg, size_t mlen, uint8_t out[32]);
// HMAC over the concatenation of n parts, without copying them together.
void hmac_sha256_parts(const uint8_t *key, size_t klen, const uint8_t *const parts[],
                       const size_t lens[], int n, uint8_t out[32]);

// `progress` (may be NULL) is called every 256 iterations, e.g. to keep USB alive.
void pbkdf2_hmac_sha256(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen,
                        uint32_t iterations, uint8_t *out, size_t outlen, void (*progress)(void));

// XOR `len` bytes of buf with the ChaCha20 keystream (RFC 8439 variant).
void chacha20_xor(const uint8_t key[32], const uint8_t nonce[12], uint32_t counter,
                  uint8_t *buf, size_t len);

bool ct_equal(const uint8_t *a, const uint8_t *b, size_t len);
void secure_zero(void *p, size_t len);
