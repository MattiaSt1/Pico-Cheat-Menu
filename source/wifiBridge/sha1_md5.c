// SPDX-License-Identifier: Apache-2.0
//
// From gen4-wpa by John Adler (arm7/src/crypto/sha1_md5.c).
//
// SHA-1 (FIPS 180-4) and MD5 (RFC 1321), plus HMAC (RFC 2104).

#include <string.h>

#include "crypto.h"

static inline uint32_t rol32(uint32_t x, int n)
{
    return (x << n) | (x >> (32 - n));
}

static inline uint32_t load_be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static inline uint32_t load_le32(const uint8_t *p)
{
    return ((uint32_t)p[3] << 24) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[1] << 8) | (uint32_t)p[0];
}

// ---------------------------------------------------------------------------
// SHA-1
// ---------------------------------------------------------------------------

// Four loops with a fixed round function instead of a range test per round:
// PBKDF2 (4096 iterations) spends nearly all its time here on the ARM7.
#define SHA1_ROUND(f, k)                                              \
    do                                                                \
    {                                                                 \
        uint32_t t_ = rol32(a, 5) + (f) + e + (k) + w[i & 15];        \
        e = d;                                                        \
        d = c;                                                        \
        c = rol32(b, 30);                                             \
        b = a;                                                        \
        a = t_;                                                       \
    } while (0)
#define SHA1_SCHED()                                                  \
    (w[i & 15] = rol32(w[(i + 13) & 15] ^ w[(i + 8) & 15] ^            \
                       w[(i + 2) & 15] ^ w[i & 15], 1))

static void sha1_block(uint32_t h[5], const uint8_t *p)
{
    uint32_t w[16];
    for (int i = 0; i < 16; i++)
        w[i] = load_be32(p + 4 * i);

    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    int i = 0;

    for (; i < 16; i++)
        SHA1_ROUND((b & c) | (~b & d), 0x5A827999);
    for (; i < 20; i++)
    {
        SHA1_SCHED();
        SHA1_ROUND((b & c) | (~b & d), 0x5A827999);
    }
    for (; i < 40; i++)
    {
        SHA1_SCHED();
        SHA1_ROUND(b ^ c ^ d, 0x6ED9EBA1);
    }
    for (; i < 60; i++)
    {
        SHA1_SCHED();
        SHA1_ROUND((b & c) | (b & d) | (c & d), 0x8F1BBCDC);
    }
    for (; i < 80; i++)
    {
        SHA1_SCHED();
        SHA1_ROUND(b ^ c ^ d, 0xCA62C1D6);
    }

    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
}

static void sha1_store(const uint32_t h[5], uint8_t out[SHA1_DIGEST_LEN])
{
    for (int i = 0; i < 5; i++)
    {
        out[4 * i + 0] = (uint8_t)(h[i] >> 24);
        out[4 * i + 1] = (uint8_t)(h[i] >> 16);
        out[4 * i + 2] = (uint8_t)(h[i] >> 8);
        out[4 * i + 3] = (uint8_t)(h[i]);
    }
}

void sha1_init(sha1_ctx *c)
{
    c->h[0] = 0x67452301;
    c->h[1] = 0xEFCDAB89;
    c->h[2] = 0x98BADCFE;
    c->h[3] = 0x10325476;
    c->h[4] = 0xC3D2E1F0;
    c->len = 0;
    c->used = 0;
}

void sha1_update(sha1_ctx *c, const void *data, size_t len)
{
    const uint8_t *p = data;
    c->len += len;
    while (len > 0)
    {
        size_t n = 64 - c->used;
        if (n > len)
            n = len;
        memcpy(c->buf + c->used, p, n);
        c->used += n;
        p += n;
        len -= n;
        if (c->used == 64)
        {
            sha1_block(c->h, c->buf);
            c->used = 0;
        }
    }
}

void sha1_final(sha1_ctx *c, uint8_t out[SHA1_DIGEST_LEN])
{
    uint64_t bits = c->len * 8;
    c->buf[c->used++] = 0x80;
    if (c->used > 56)
    {
        memset(c->buf + c->used, 0, 64 - c->used);
        sha1_block(c->h, c->buf);
        c->used = 0;
    }
    memset(c->buf + c->used, 0, 56 - c->used);
    for (int i = 0; i < 8; i++)
        c->buf[56 + i] = (uint8_t)(bits >> (56 - 8 * i));
    sha1_block(c->h, c->buf);
    c->used = 0;
    sha1_store(c->h, out);
}

// ---------------------------------------------------------------------------
// MD5
// ---------------------------------------------------------------------------

static const uint8_t md5_r[64] = {
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21,
};

static const uint32_t md5_k[64] = {
    0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a,
    0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be,
    0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340,
    0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
    0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8,
    0x676f02d9, 0x8d2a4c8a, 0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c,
    0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa,
    0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
    0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92,
    0xffeff47d, 0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1,
    0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
};

static void md5_block(uint32_t h[4], const uint8_t *p)
{
    uint32_t w[16];
    for (int i = 0; i < 16; i++)
        w[i] = load_le32(p + 4 * i);

    uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
    for (int i = 0; i < 64; i++)
    {
        uint32_t f;
        int g;
        if (i < 16)
        {
            f = (b & c) | (~b & d);
            g = i;
        }
        else if (i < 32)
        {
            f = (d & b) | (~d & c);
            g = (5 * i + 1) & 15;
        }
        else if (i < 48)
        {
            f = b ^ c ^ d;
            g = (3 * i + 5) & 15;
        }
        else
        {
            f = c ^ (b | ~d);
            g = (7 * i) & 15;
        }
        uint32_t t = d;
        d = c;
        c = b;
        b = b + rol32(a + f + md5_k[i] + w[g], md5_r[i]);
        a = t;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
}

void md5_init(md5_ctx *c)
{
    c->h[0] = 0x67452301;
    c->h[1] = 0xefcdab89;
    c->h[2] = 0x98badcfe;
    c->h[3] = 0x10325476;
    c->len = 0;
    c->used = 0;
}

void md5_update(md5_ctx *c, const void *data, size_t len)
{
    const uint8_t *p = data;
    c->len += len;
    while (len > 0)
    {
        size_t n = 64 - c->used;
        if (n > len)
            n = len;
        memcpy(c->buf + c->used, p, n);
        c->used += n;
        p += n;
        len -= n;
        if (c->used == 64)
        {
            md5_block(c->h, c->buf);
            c->used = 0;
        }
    }
}

void md5_final(md5_ctx *c, uint8_t out[MD5_DIGEST_LEN])
{
    uint64_t bits = c->len * 8;
    uint8_t pad = 0x80;
    md5_update(c, &pad, 1);
    pad = 0;
    while (c->used != 56)
        md5_update(c, &pad, 1);
    uint8_t lenbuf[8];
    for (int i = 0; i < 8; i++)
        lenbuf[i] = (uint8_t)(bits >> (8 * i));
    md5_update(c, lenbuf, 8);
    for (int i = 0; i < 4; i++)
    {
        out[4 * i + 0] = (uint8_t)(c->h[i]);
        out[4 * i + 1] = (uint8_t)(c->h[i] >> 8);
        out[4 * i + 2] = (uint8_t)(c->h[i] >> 16);
        out[4 * i + 3] = (uint8_t)(c->h[i] >> 24);
    }
}

// ---------------------------------------------------------------------------
// HMAC
// ---------------------------------------------------------------------------

void hmac_sha1_vec(const uint8_t *key, size_t key_len, size_t n,
                   const uint8_t *const *data, const size_t *len,
                   uint8_t out[SHA1_DIGEST_LEN])
{
    uint8_t k[64];
    uint8_t tk[SHA1_DIGEST_LEN];
    sha1_ctx c;

    if (key_len > 64)
    {
        sha1_init(&c);
        sha1_update(&c, key, key_len);
        sha1_final(&c, tk);
        key = tk;
        key_len = SHA1_DIGEST_LEN;
    }

    memset(k, 0, sizeof(k));
    memcpy(k, key, key_len);
    for (int i = 0; i < 64; i++)
        k[i] ^= 0x36;

    sha1_init(&c);
    sha1_update(&c, k, 64);
    for (size_t i = 0; i < n; i++)
        sha1_update(&c, data[i], len[i]);
    sha1_final(&c, out);

    for (int i = 0; i < 64; i++)
        k[i] ^= 0x36 ^ 0x5c;

    sha1_init(&c);
    sha1_update(&c, k, 64);
    sha1_update(&c, out, SHA1_DIGEST_LEN);
    sha1_final(&c, out);

    memset(k, 0, sizeof(k));
}

void hmac_sha1(const uint8_t *key, size_t key_len, const void *data,
               size_t data_len, uint8_t out[SHA1_DIGEST_LEN])
{
    const uint8_t *d = data;
    hmac_sha1_vec(key, key_len, 1, &d, &data_len, out);
}

void hmac_md5(const uint8_t *key, size_t key_len, const void *data,
              size_t data_len, uint8_t out[MD5_DIGEST_LEN])
{
    uint8_t k[64];
    uint8_t tk[MD5_DIGEST_LEN];
    md5_ctx c;

    if (key_len > 64)
    {
        md5_init(&c);
        md5_update(&c, key, key_len);
        md5_final(&c, tk);
        key = tk;
        key_len = MD5_DIGEST_LEN;
    }

    memset(k, 0, sizeof(k));
    memcpy(k, key, key_len);
    for (int i = 0; i < 64; i++)
        k[i] ^= 0x36;

    md5_init(&c);
    md5_update(&c, k, 64);
    md5_update(&c, data, data_len);
    md5_final(&c, out);

    for (int i = 0; i < 64; i++)
        k[i] ^= 0x36 ^ 0x5c;

    md5_init(&c);
    md5_update(&c, k, 64);
    md5_update(&c, out, MD5_DIGEST_LEN);
    md5_final(&c, out);

    memset(k, 0, sizeof(k));
}

// ---------------------------------------------------------------------------
// PBKDF2 / PRF
// ---------------------------------------------------------------------------

void pbkdf2_sha1(const uint8_t *pass, size_t pass_len, const uint8_t *salt,
                 size_t salt_len, uint32_t iterations, uint8_t *out,
                 size_t out_len)
{
    // HMAC-SHA1 with the key's inner and outer pad blocks compressed once:
    // every further iteration hashes a 20-byte message after one 64-byte
    // block, so it is exactly one compression from each saved state, on a
    // block whose padding never changes. Half the work of plain HMAC.
    uint8_t k[64], tk[SHA1_DIGEST_LEN];
    uint32_t ist[5], ost[5], h[5];
    uint8_t blk[64];
    sha1_ctx c;

    if (pass_len > 64)
    {
        sha1_init(&c);
        sha1_update(&c, pass, pass_len);
        sha1_final(&c, tk);
        pass = tk;
        pass_len = SHA1_DIGEST_LEN;
    }
    memset(k, 0, sizeof(k));
    memcpy(k, pass, pass_len);
    for (int i = 0; i < 64; i++)
        k[i] ^= 0x36;
    sha1_init(&c);
    memcpy(ist, c.h, sizeof(ist));
    sha1_block(ist, k);
    for (int i = 0; i < 64; i++)
        k[i] ^= 0x36 ^ 0x5c;
    memcpy(ost, c.h, sizeof(ost));
    sha1_block(ost, k);
    memset(k, 0, sizeof(k));

    // 20-byte message after one block: 0x80, zeros, length 84 * 8 bits.
    memset(blk, 0, sizeof(blk));
    blk[SHA1_DIGEST_LEN] = 0x80;
    blk[62] = (uint8_t)((84 * 8) >> 8);
    blk[63] = (uint8_t)(84 * 8);

    uint32_t block = 1;
    while (out_len > 0)
    {
        uint8_t cnt[4] = {
            (uint8_t)(block >> 24), (uint8_t)(block >> 16),
            (uint8_t)(block >> 8), (uint8_t)block
        };
        const uint8_t *vec[2] = { salt, cnt };
        size_t vlen[2] = { salt_len, 4 };
        uint8_t u[SHA1_DIGEST_LEN], t[SHA1_DIGEST_LEN];

        hmac_sha1_vec(pass, pass_len, 2, vec, vlen, u);
        memcpy(t, u, sizeof(t));
        for (uint32_t i = 1; i < iterations; i++)
        {
            memcpy(blk, u, SHA1_DIGEST_LEN);
            memcpy(h, ist, sizeof(h));
            sha1_block(h, blk);
            sha1_store(h, blk);
            memcpy(h, ost, sizeof(h));
            sha1_block(h, blk);
            sha1_store(h, u);
            for (int j = 0; j < SHA1_DIGEST_LEN; j++)
                t[j] ^= u[j];
        }

        size_t n = out_len < SHA1_DIGEST_LEN ? out_len : SHA1_DIGEST_LEN;
        memcpy(out, t, n);
        out += n;
        out_len -= n;
        block++;
    }
    memset(tk, 0, sizeof(tk));
    memset(blk, 0, sizeof(blk));
}

void prf_sha1(const uint8_t *key, size_t key_len, const char *label,
              const uint8_t *data, size_t data_len, uint8_t *out,
              size_t out_len)
{
    uint8_t counter = 0;
    const uint8_t *vec[3] = { (const uint8_t *)label, data, &counter };
    size_t vlen[3] = { strlen(label) + 1, data_len, 1 };
    uint8_t hash[SHA1_DIGEST_LEN];

    while (out_len > 0)
    {
        hmac_sha1_vec(key, key_len, 3, vec, vlen, hash);
        size_t n = out_len < SHA1_DIGEST_LEN ? out_len : SHA1_DIGEST_LEN;
        memcpy(out, hash, n);
        out += n;
        out_len -= n;
        counter++;
    }
}

int ct_memcmp(const void *a, const void *b, size_t len)
{
    const uint8_t *x = a, *y = b;
    uint8_t r = 0;
    for (size_t i = 0; i < len; i++)
        r |= x[i] ^ y[i];
    return r;
}
