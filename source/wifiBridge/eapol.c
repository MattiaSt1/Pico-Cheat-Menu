// SPDX-License-Identifier: Apache-2.0
//
// WPA/WPA2-PSK supplicant key handshakes. See eapol.h.
// From gen4-wpa by John Adler (arm7/src/eapol.c).

#include <string.h>

#include "crypto.h"
#include "eapol.h"

// EAPOL header + EAPOL-Key descriptor layout (all multi-byte fields are
// big endian).
#define EAPOL_VERSION      0
#define EAPOL_TYPE         1
#define EAPOL_BODY_LEN     2
#define KEY_DESC_TYPE      4
#define KEY_INFO           5
#define KEY_LENGTH         7
#define KEY_REPLAY         9
#define KEY_NONCE          17
#define KEY_IV             49
#define KEY_RSC            65
#define KEY_ID             73
#define KEY_MIC            81
#define KEY_DATA_LEN       97
#define KEY_DATA           99

#define EAPOL_TYPE_KEY     3
#define DESC_TYPE_RSN      2
#define DESC_TYPE_WPA      254

#define KI_VERSION_MASK    0x0007
#define KI_VERSION_MD5_RC4 1
#define KI_VERSION_SHA_AES 2
#define KI_PAIRWISE        0x0008
#define KI_INDEX_MASK      0x0030
#define KI_INDEX_SHIFT     4
#define KI_INSTALL         0x0040
#define KI_ACK             0x0080
#define KI_MIC             0x0100
#define KI_SECURE          0x0200
#define KI_ERROR           0x0400
#define KI_REQUEST         0x0800
#define KI_ENCR_DATA       0x1000

static uint16_t be16(const uint8_t *p)
{
    return (uint16_t)((p[0] << 8) | p[1]);
}

static void put_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static size_t tk_len(uint8_t cipher)
{
    switch (cipher)
    {
        case CIPHER_TKIP:
            return 32;
        case CIPHER_CCMP:
            return 16;
        case CIPHER_WEP40:
            return 5;
        case CIPHER_WEP104:
            return 13;
        default:
            return 0;
    }
}

void eapol_start(eapol_ctx *ctx, const uint8_t pmk[32],
                 const uint8_t own_mac[6], const uint8_t ap_mac[6],
                 uint8_t proto, uint8_t pairwise, uint8_t group)
{
    memset(ctx, 0, sizeof(*ctx));
    memcpy(ctx->pmk, pmk, 32);
    memcpy(ctx->own_mac, own_mac, 6);
    memcpy(ctx->ap_mac, ap_mac, 6);
    ctx->proto = proto;
    ctx->pairwise = pairwise;
    ctx->group = group;
}

void eapol_set_ie(eapol_ctx *ctx, const uint8_t *ie, size_t len)
{
    if (len < 2 || len > sizeof(ctx->ie) || (size_t)ie[1] + 2 != len)
        return;
    memcpy(ctx->ie, ie, len);
    ctx->ie_len = (uint8_t)len;
}

size_t eapol_build_ie(const eapol_ctx *ctx, uint8_t *out)
{
    if (ctx->ie_len)
    {
        memcpy(out, ctx->ie, ctx->ie_len);
        return ctx->ie_len;
    }

    if (ctx->proto == EAPOL_PROTO_RSN)
    {
        static const uint8_t tmpl[22] = {
            0x30, 20,                   // RSN element, length
            0x01, 0x00,                 // version 1
            0x00, 0x0F, 0xAC, 0x00,     // group cipher (patched)
            0x01, 0x00,                 // 1 pairwise cipher
            0x00, 0x0F, 0xAC, 0x00,     // pairwise cipher (patched)
            0x01, 0x00,                 // 1 AKM
            0x00, 0x0F, 0xAC, 0x02,     // PSK
            0x00, 0x00,                 // RSN capabilities
        };
        memcpy(out, tmpl, sizeof(tmpl));
        out[7] = ctx->group;
        out[13] = ctx->pairwise;
        return sizeof(tmpl);
    }
    else
    {
        static const uint8_t tmpl[24] = {
            0xDD, 22,                   // vendor specific element, length
            0x00, 0x50, 0xF2, 0x01,     // WPA OUI + type 1
            0x01, 0x00,                 // version 1
            0x00, 0x50, 0xF2, 0x00,     // multicast cipher (patched)
            0x01, 0x00,                 // 1 unicast cipher
            0x00, 0x50, 0xF2, 0x00,     // unicast cipher (patched)
            0x01, 0x00,                 // 1 AKM
            0x00, 0x50, 0xF2, 0x02,     // PSK
        };
        memcpy(out, tmpl, sizeof(tmpl));
        out[11] = ctx->group;
        out[17] = ctx->pairwise;
        return sizeof(tmpl);
    }
}

bool eapol_is_complete(const eapol_ctx *ctx)
{
    return ctx->ptk_installed && ctx->gtk_installed;
}

// Lexicographic comparison helper for min/max of MACs and nonces.
static int memcmp_u8(const uint8_t *a, const uint8_t *b, size_t n)
{
    for (size_t i = 0; i < n; i++)
    {
        if (a[i] != b[i])
            return a[i] < b[i] ? -1 : 1;
    }
    return 0;
}

static void derive_ptk(eapol_ctx *ctx)
{
    uint8_t data[6 + 6 + 32 + 32];
    const uint8_t *aa = ctx->ap_mac, *spa = ctx->own_mac;

    if (memcmp_u8(aa, spa, 6) < 0)
    {
        memcpy(data, aa, 6);
        memcpy(data + 6, spa, 6);
    }
    else
    {
        memcpy(data, spa, 6);
        memcpy(data + 6, aa, 6);
    }

    if (memcmp_u8(ctx->anonce, ctx->snonce, 32) < 0)
    {
        memcpy(data + 12, ctx->anonce, 32);
        memcpy(data + 44, ctx->snonce, 32);
    }
    else
    {
        memcpy(data + 12, ctx->snonce, 32);
        memcpy(data + 44, ctx->anonce, 32);
    }

    size_t len = 32 + tk_len(ctx->pairwise);
    prf_sha1(ctx->pmk, 32, "Pairwise key expansion", data, sizeof(data),
             ctx->ptk, len);
    ctx->ptk_valid = true;
}

static void calc_mic(int version, const uint8_t *kck, const uint8_t *frame,
                     size_t len, uint8_t mic[16])
{
    if (version == KI_VERSION_MD5_RC4)
    {
        hmac_md5(kck, 16, frame, len, mic);
    }
    else
    {
        uint8_t full[SHA1_DIGEST_LEN];
        hmac_sha1(kck, 16, frame, len, full);
        memcpy(mic, full, 16);
    }
}

// Verifies the MIC of a received frame. `frame` is modified temporarily.
static bool verify_mic(const eapol_ctx *ctx, int version, uint8_t *frame,
                       size_t len)
{
    uint8_t rx_mic[16], calc[16];

    memcpy(rx_mic, frame + KEY_MIC, 16);
    memset(frame + KEY_MIC, 0, 16);
    calc_mic(version, ctx->ptk, frame, len, calc);
    memcpy(frame + KEY_MIC, rx_mic, 16);

    return ct_memcmp(rx_mic, calc, 16) == 0;
}

// Builds and sends an EAPOL-Key frame from us to the AP.
static void send_key(eapol_ctx *ctx, int version, uint16_t key_info,
                     uint8_t desc_type, const uint8_t *nonce,
                     const uint8_t *data, size_t data_len, uint8_t rx_version)
{
    uint8_t frame[KEY_DATA + 64];
    size_t len = KEY_DATA + data_len;

    if (data_len > 64)
        return;

    memset(frame, 0, sizeof(frame));
    frame[EAPOL_VERSION] = rx_version ? rx_version : 1;
    frame[EAPOL_TYPE] = EAPOL_TYPE_KEY;
    put_be16(frame + EAPOL_BODY_LEN, (uint16_t)(len - 4));
    frame[KEY_DESC_TYPE] = desc_type;
    put_be16(frame + KEY_INFO, key_info);
    // Key length is 0 in messages from the supplicant, except WPA1 msg 2/4
    // where some APs expect the pairwise key length.
    if (desc_type == DESC_TYPE_WPA && (key_info & KI_PAIRWISE))
        put_be16(frame + KEY_LENGTH, (uint16_t)tk_len(ctx->pairwise));
    memcpy(frame + KEY_REPLAY, ctx->replay, 8);
    if (nonce)
        memcpy(frame + KEY_NONCE, nonce, 32);
    put_be16(frame + KEY_DATA_LEN, (uint16_t)data_len);
    if (data_len)
        memcpy(frame + KEY_DATA, data, data_len);

    if (key_info & KI_MIC)
        calc_mic(version, ctx->ptk, frame, len, frame + KEY_MIC);

    eapol_platform_send(frame, len);
}

// Decrypts the Key Data field in place. Returns plaintext length or -1.
static int decrypt_key_data(const eapol_ctx *ctx, int version, uint8_t *frame,
                            uint8_t *out, size_t data_len)
{
    const uint8_t *kek = ctx->ptk + 16;
    const uint8_t *data = frame + KEY_DATA;

    if (version == KI_VERSION_SHA_AES)
    {
        if (data_len < 24 || (data_len & 7))
            return -1;
        if (aes_key_unwrap(kek, data, data_len, out) != 0)
            return -1;
        return (int)data_len - 8;
    }
    else
    {
        // RC4 keyed with EAPOL-Key IV | KEK, first 256 bytes discarded.
        uint8_t key[32];
        memcpy(key, frame + KEY_IV, 16);
        memcpy(key + 16, kek, 16);
        memcpy(out, data, data_len);
        rc4_skip(key, sizeof(key), 256, out, data_len);
        memset(key, 0, sizeof(key));
        return (int)data_len;
    }
}

// Looks for a GTK KDE (DD len 00-0F-AC-01) in RSN key data.
static const uint8_t *find_gtk_kde(const uint8_t *p, size_t len, size_t *gtk_len,
                                   uint8_t *idx)
{
    size_t i = 0;
    while (i + 2 <= len)
    {
        uint8_t id = p[i], l = p[i + 1];
        if (id == 0xDD && l == 0 && i + 2 == len)
            break; // padding
        if (i + 2 + l > len)
            break;
        if (id == 0xDD && l >= 6 && p[i + 2] == 0x00 && p[i + 3] == 0x0F &&
            p[i + 4] == 0xAC && p[i + 5] == 0x01)
        {
            *idx = p[i + 6] & 3;
            *gtk_len = l - 6;
            return p + i + 8;
        }
        i += 2 + (size_t)l;
    }
    return NULL;
}

static bool replay_ok(const eapol_ctx *ctx, const uint8_t *replay)
{
    if (!ctx->replay_valid)
        return true;
    return memcmp_u8(replay, ctx->replay, 8) > 0;
}

static int rx_pairwise_msg1(eapol_ctx *ctx, int version, uint8_t *frame,
                            uint8_t desc_type)
{
    uint8_t ie[40];

    memcpy(ctx->replay, frame + KEY_REPLAY, 8);
    ctx->replay_valid = true;

    // A retransmitted message 1 with the same ANonce must reuse the SNonce so
    // the AP can still validate a delayed message 2.
    if (!ctx->ptk_valid || memcmp(ctx->anonce, frame + KEY_NONCE, 32) != 0)
    {
        memcpy(ctx->anonce, frame + KEY_NONCE, 32);
        eapol_platform_random(ctx->snonce, 32);
        derive_ptk(ctx);
    }

    size_t ie_len = eapol_build_ie(ctx, ie);
    send_key(ctx, version, (uint16_t)(version | KI_PAIRWISE | KI_MIC),
             desc_type, ctx->snonce, ie, ie_len, frame[EAPOL_VERSION]);
    return 0;
}

static int rx_pairwise_msg3(eapol_ctx *ctx, int version, uint8_t *frame,
                            size_t len, uint16_t key_info, uint8_t desc_type)
{
    if (!ctx->ptk_valid)
        return -1;
    if (memcmp(ctx->anonce, frame + KEY_NONCE, 32) != 0)
        return -1;
    if (!verify_mic(ctx, version, frame, len))
        return -1;

    memcpy(ctx->replay, frame + KEY_REPLAY, 8);

    uint16_t data_len = be16(frame + KEY_DATA_LEN);
    const uint8_t *gtk = NULL;
    size_t gtk_len = 0;
    uint8_t gtk_idx = 0;
    uint8_t plain[256];

    if (desc_type == DESC_TYPE_RSN && data_len > 0)
    {
        if (data_len > sizeof(plain) + 8)
            return -1;
        int n;
        if (key_info & KI_ENCR_DATA)
            n = decrypt_key_data(ctx, version, frame, plain, data_len);
        else
        {
            memcpy(plain, frame + KEY_DATA, data_len);
            n = data_len;
        }
        if (n < 0)
            return -1;
        gtk = find_gtk_kde(plain, (size_t)n, &gtk_len, &gtk_idx);
    }

    uint16_t reply = (uint16_t)(version | KI_PAIRWISE | KI_MIC);
    if (desc_type == DESC_TYPE_RSN)
        reply |= KI_SECURE;
    send_key(ctx, version, reply, desc_type, NULL, NULL, 0,
             frame[EAPOL_VERSION]);

    if (key_info & KI_INSTALL)
    {
        eapol_platform_install_key(false, 0, ctx->pairwise, ctx->ptk + 32,
                                   tk_len(ctx->pairwise), NULL);
        ctx->ptk_installed = true;
    }

    if (gtk && gtk_len == tk_len(ctx->group))
    {
        eapol_platform_install_key(true, gtk_idx, ctx->group, gtk, gtk_len,
                                   frame + KEY_RSC);
        ctx->gtk_installed = true;
        ctx->gtk_idx = gtk_idx;
    }

    memset(plain, 0, sizeof(plain));
    return 0;
}

static int rx_group_msg1(eapol_ctx *ctx, int version, uint8_t *frame,
                         size_t len, uint16_t key_info, uint8_t desc_type)
{
    if (!ctx->ptk_valid)
        return -1;
    if (!verify_mic(ctx, version, frame, len))
        return -1;

    memcpy(ctx->replay, frame + KEY_REPLAY, 8);

    uint16_t data_len = be16(frame + KEY_DATA_LEN);
    uint8_t plain[256];
    const uint8_t *gtk = NULL;
    size_t gtk_len = 0;
    uint8_t gtk_idx = 0;

    if (data_len == 0 || data_len > sizeof(plain) + 8)
        return -1;

    int n = decrypt_key_data(ctx, version, frame, plain, data_len);
    if (n < 0)
        return -1;

    if (desc_type == DESC_TYPE_RSN)
    {
        gtk = find_gtk_kde(plain, (size_t)n, &gtk_len, &gtk_idx);
    }
    else
    {
        // WPA1: the key data is the raw GTK; length is in Key Length.
        gtk = plain;
        gtk_len = be16(frame + KEY_LENGTH);
        if (gtk_len > (size_t)n)
            return -1;
        gtk_idx = (uint8_t)((key_info & KI_INDEX_MASK) >> KI_INDEX_SHIFT);
    }

    uint16_t reply = (uint16_t)(version | KI_MIC | KI_SECURE);
    if (desc_type == DESC_TYPE_WPA)
        reply |= (uint16_t)(key_info & KI_INDEX_MASK);
    send_key(ctx, version, reply, desc_type, NULL, NULL, 0,
             frame[EAPOL_VERSION]);

    if (gtk && gtk_len == tk_len(ctx->group))
    {
        eapol_platform_install_key(true, gtk_idx, ctx->group, gtk, gtk_len,
                                   frame + KEY_RSC);
        ctx->gtk_installed = true;
        ctx->gtk_idx = gtk_idx;
    }

    memset(plain, 0, sizeof(plain));
    return 0;
}

int eapol_rx(eapol_ctx *ctx, const uint8_t *in, size_t len)
{
    uint8_t frame[KEY_DATA + 264];

    if (len < KEY_DATA || len > sizeof(frame))
        return -1;
    if (in[EAPOL_TYPE] != EAPOL_TYPE_KEY)
        return -1;

    // Work on a copy so the caller's receive buffer is not modified.
    memcpy(frame, in, len);

    size_t body = 4 + be16(frame + EAPOL_BODY_LEN);
    if (body > len)
        return -1;
    len = body; // ignore any trailing padding
    if (KEY_DATA + (size_t)be16(frame + KEY_DATA_LEN) > len)
        return -1;

    uint8_t desc_type = frame[KEY_DESC_TYPE];
    if (desc_type != DESC_TYPE_RSN && desc_type != DESC_TYPE_WPA)
        return -1;

    uint16_t key_info = be16(frame + KEY_INFO);
    int version = key_info & KI_VERSION_MASK;
    if (version != KI_VERSION_MD5_RC4 && version != KI_VERSION_SHA_AES)
        return -1;

    if (!(key_info & KI_ACK) || (key_info & (KI_REQUEST | KI_ERROR)))
        return -1;

    if (!replay_ok(ctx, frame + KEY_REPLAY))
        return -1;

    if (key_info & KI_PAIRWISE)
    {
        if (key_info & KI_MIC)
            return rx_pairwise_msg3(ctx, version, frame, len, key_info,
                                    desc_type);
        return rx_pairwise_msg1(ctx, version, frame, desc_type);
    }

    if (key_info & KI_MIC)
        return rx_group_msg1(ctx, version, frame, len, key_info, desc_type);

    return -1;
}
