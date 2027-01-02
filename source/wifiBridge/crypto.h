// SPDX-License-Identifier: Apache-2.0
//
// From gen4-wpa by John Adler (arm7/src/crypto/crypto.h).
//
// Minimal, self-contained crypto primitives needed for the WPA/WPA2-PSK
// 4-way and group key handshakes. Written for size (ARM7 Thumb) rather than
// speed; the only hot path is the optional PBKDF2 fallback.

#pragma once
#include <stddef.h>
#include <stdint.h>

#define SHA1_DIGEST_LEN 20
#define MD5_DIGEST_LEN  16

typedef struct {
    uint32_t h[5];
    uint64_t len;
    uint8_t buf[64];
    uint32_t used;
} sha1_ctx;

void sha1_init(sha1_ctx *c);
void sha1_update(sha1_ctx *c, const void *data, size_t len);
void sha1_final(sha1_ctx *c, uint8_t out[SHA1_DIGEST_LEN]);

typedef struct {
    uint32_t h[4];
    uint64_t len;
    uint8_t buf[64];
    uint32_t used;
} md5_ctx;

void md5_init(md5_ctx *c);
void md5_update(md5_ctx *c, const void *data, size_t len);
void md5_final(md5_ctx *c, uint8_t out[MD5_DIGEST_LEN]);

// HMAC over a list of buffers (avoids temporary concatenation buffers).
void hmac_sha1_vec(const uint8_t *key, size_t key_len, size_t n,
                   const uint8_t *const *data, const size_t *len,
                   uint8_t out[SHA1_DIGEST_LEN]);
void hmac_sha1(const uint8_t *key, size_t key_len, const void *data,
               size_t data_len, uint8_t out[SHA1_DIGEST_LEN]);
void hmac_md5(const uint8_t *key, size_t key_len, const void *data,
              size_t data_len, uint8_t out[MD5_DIGEST_LEN]);

// PBKDF2-HMAC-SHA1 (IEEE 802.11i passphrase -> PMK uses 4096 iterations).
void pbkdf2_sha1(const uint8_t *pass, size_t pass_len, const uint8_t *salt,
                 size_t salt_len, uint32_t iterations, uint8_t *out,
                 size_t out_len);

// IEEE 802.11i PRF-n built on HMAC-SHA1. `label` is NUL-terminated; the NUL
// byte is part of the PRF input as required by the standard.
void prf_sha1(const uint8_t *key, size_t key_len, const char *label,
              const uint8_t *data, size_t data_len, uint8_t *out,
              size_t out_len);

// AES-128.
typedef struct {
    uint32_t rk[44];
} aes128_ctx;

void aes128_set_key(aes128_ctx *c, const uint8_t key[16]);
void aes128_encrypt_block(const aes128_ctx *c, const uint8_t in[16],
                          uint8_t out[16]);
void aes128_decrypt_block(const aes128_ctx *c, const uint8_t in[16],
                          uint8_t out[16]);

// RFC 3394 AES key unwrap. `in_len` is the wrapped length (multiple of 8,
// >= 24). Writes in_len - 8 bytes to `out`. Returns 0 on success, -1 if the
// integrity check fails.
int aes_key_unwrap(const uint8_t kek[16], const uint8_t *in, size_t in_len,
                   uint8_t *out);

// RC4 with N bytes of keystream discarded first (WPA-TKIP key data uses 256).
void rc4_skip(const uint8_t *key, size_t key_len, size_t skip, uint8_t *data,
              size_t data_len);

// Constant-time compare. Returns 0 if equal.
int ct_memcmp(const void *a, const void *b, size_t len);
