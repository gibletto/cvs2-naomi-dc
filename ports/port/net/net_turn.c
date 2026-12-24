/*
 * net_turn.c  A TURN client over UDP (net_turn.h)
 */

#include <stdio.h>
#include <string.h>

#include "net_turn.h"
#include "net_udp.h"

#define COOKIE 0x2112A442u
#define CHANNEL 0x4000
#define RETRY_MS 500
#define TRIES 14            /* seven seconds without an answer */
#define REBIND_MS 240000    /* the server forgets the other side after five minutes */
enum { ALLOCATE = 0x003, REFRESH = 0x004, BIND = 0x009, OK = 0x100, REFUSED = 0x110, DATA_FROM = 0x017 };
enum { A_USER = 0x06, A_MAC = 0x08, A_ERROR = 0x09, A_CHANNEL = 0x0C, A_LIFETIME = 0x0D, A_PEER = 0x12, A_DATA = 0x13,
       A_REALM = 0x14, A_NONCE = 0x15, A_RELAYED = 0x16, A_TRANSPORT = 0x19 };

/* ---- the hashes TURN is built on ---- */

static uint32_t rol(uint32_t v, int n) {
    return v << n | v >> (32 - n);
}

/* n bytes and the padding both hashes end with; big: the length's byte order. The blocks' count */
static int blocks(const unsigned char* a, int an, const unsigned char* b, int bn, unsigned char* out, int big) {
    int n = an + bn, all = (n + 8) / 64 + 1, i;
    uint64_t bits = (uint64_t)n * 8;
    memset(out, 0, (size_t)all * 64);
    memcpy(out, a, (size_t)an);
    memcpy(out + an, b, (size_t)bn);
    out[n] = 0x80;
    for (i = 0; i < 8; i++) {
        out[all * 64 - 8 + i] = (unsigned char)(bits >> 8 * (big ? 7 - i : i));
    }
    return all;
}

static void sha1(const unsigned char* a, int an, const unsigned char* b, int bn, unsigned char out[20]) {
    unsigned char m[TURN_ROOM + 256];
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 }, w[80], v[5], f, k, x;
    int all = blocks(a, an, b, bn, m, 1), i, j;
    for (j = 0; j < all; j++) {
        for (i = 0; i < 16; i++) {
            const unsigned char* p = m + j * 64 + i * 4;
            w[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
        }
        for (; i < 80; i++) {
            w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }
        memcpy(v, h, sizeof v);
        for (i = 0; i < 80; i++) {
            if (i < 20) {
                f = (v[1] & v[2]) | (~v[1] & v[3]), k = 0x5A827999;
            } else if (i < 40) {
                f = v[1] ^ v[2] ^ v[3], k = 0x6ED9EBA1;
            } else if (i < 60) {
                f = (v[1] & v[2]) | (v[1] & v[3]) | (v[2] & v[3]), k = 0x8F1BBCDC;
            } else {
                f = v[1] ^ v[2] ^ v[3], k = 0xCA62C1D6;
            }
            x = rol(v[0], 5) + f + v[4] + k + w[i];
            v[4] = v[3], v[3] = v[2], v[2] = rol(v[1], 30), v[1] = v[0], v[0] = x;
        }
        for (i = 0; i < 5; i++) {
            h[i] += v[i];
        }
    }
    for (i = 0; i < 20; i++) {
        out[i] = (unsigned char)(h[i / 4] >> (24 - 8 * (i % 4)));
    }
}

void turn_hmac(const unsigned char* key, int key_n, const unsigned char* p, int n, unsigned char out[20]) {
    unsigned char in[64], ex[64], mid[20];
    int i;
    for (i = 0; i < 64; i++) {
        unsigned char k = i < key_n ? key[i] : 0;
        in[i] = k ^ 0x36, ex[i] = k ^ 0x5C;
    }
    sha1(in, 64, p, n, mid);
    sha1(ex, 64, mid, 20, out);
}

void turn_md5(const unsigned char* p, int n, unsigned char out[16]) {
    static const uint32_t K[64] = {
        0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
        0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
        0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
        0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
        0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
        0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
        0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
        0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391
    };
    static const int S[4][4] = { { 7, 12, 17, 22 }, { 5, 9, 14, 20 }, { 4, 11, 16, 23 }, { 6, 10, 15, 21 } };
    unsigned char m[TURN_ROOM];
    uint32_t h[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 }, v[4], w[16], f, x;
    int all = blocks(p, n, p, 0, m, 0), i, j, g;
    for (j = 0; j < all; j++) {
        for (i = 0; i < 16; i++) {
            const unsigned char* q = m + j * 64 + i * 4;
            w[i] = q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 | (uint32_t)q[3] << 24;
        }
        memcpy(v, h, sizeof v);
        for (i = 0; i < 64; i++) {
            if (i < 16) {
                f = (v[1] & v[2]) | (~v[1] & v[3]), g = i;
            } else if (i < 32) {
                f = (v[3] & v[1]) | (~v[3] & v[2]), g = (5 * i + 1) % 16;
            } else if (i < 48) {
                f = v[1] ^ v[2] ^ v[3], g = (3 * i + 5) % 16;
            } else {
                f = v[2] ^ (v[1] | ~v[3]), g = (7 * i) % 16;
            }
            x = v[0] + f + K[i] + w[g];
            v[0] = v[3], v[3] = v[2], v[2] = v[1];
            v[1] += rol(x, S[i / 16][i % 4]);
        }
        for (i = 0; i < 4; i++) {
            h[i] += v[i];
        }
    }
    for (i = 0; i < 16; i++) {
        out[i] = (unsigned char)(h[i / 4] >> 8 * (i % 4));
    }
}

/* ---- its messages ---- */

static void put16(unsigned char* p, unsigned v) {
    p[0] = (unsigned char)(v >> 8), p[1] = (unsigned char)v;
}

static void put32(unsigned char* p, uint32_t v) {
    put16(p, v >> 16), put16(p + 2, v & 0xFFFF);
}

static unsigned get16(const unsigned char* p) {
    return (unsigned)p[0] << 8 | p[1];
}

static uint32_t get32(const unsigned char* p) {
    return (uint32_t)get16(p) << 16 | get16(p + 2);
}

static int add(unsigned char* m, int n, int type, const void* p, int size) {
    int pad = (4 - size % 4) % 4;
    put16(m + n, (unsigned)type), put16(m + n + 2, (unsigned)size);
    memcpy(m + n + 4, p, (size_t)size);
    memset(m + n + 4 + size, 0, (size_t)pad);
    return n + 4 + size + pad;
}

/* the message up to its MAC attribute at n, its length counting that attribute, as the MAC is made */
static void mac_of(const TURN* t, const unsigned char* m, int n, unsigned char out[20]) {
    unsigned char b[TURN_ROOM];
    memcpy(b, m, (size_t)n);
    put16(b + 2, (unsigned)(n + 24 - 20));
    turn_hmac(t->key, 16, b, n, out);
}

static int add_peer(const TURN* t, unsigned char* m, int n) {
    unsigned char a[8] = { 0, 1 };
    put16(a + 2, t->peer_port ^ (COOKIE >> 16));
    put32(a + 4, t->peer_ip ^ COOKIE);
    return add(m, n, A_PEER, a, 8);
}

static int request(TURN* t, int type, int lifetime, unsigned char* m) {
    unsigned char v[4] = { 0 }, mac[20];
    int n = 20;
    put16(m, (unsigned)type);
    put32(m + 4, COOKIE);
    memcpy(m + 8, t->id, 12);
    if (type == ALLOCATE) {
        v[0] = 17;              /* UDP */
        n = add(m, n, A_TRANSPORT, v, 4);
    } else if (type == REFRESH) {
        put32(v, (uint32_t)lifetime);
        n = add(m, n, A_LIFETIME, v, 4);
    } else {
        put16(v, CHANNEL);
        n = add(m, n, A_CHANNEL, v, 4);
        n = add_peer(t, m, n);
    }
    if (t->nonce[0] != 0) {
        n = add(m, n, A_USER, t->user, (int)strlen(t->user));
        n = add(m, n, A_REALM, t->realm, (int)strlen(t->realm));
        n = add(m, n, A_NONCE, t->nonce, (int)strlen(t->nonce));
        mac_of(t, m, n, mac);
        n = add(m, n, A_MAC, mac, 20);
    }
    put16(m + 2, (unsigned)(n - 20));
    return n;
}

/* attribute type of the message, inside its n bytes; its size, or -1 */
static int find(const unsigned char* m, int n, int type, const unsigned char** at) {
    int i, size;
    for (i = 20; i + 4 <= n; i += 4 + (size + 3) / 4 * 4) {
        size = (int)get16(m + i + 2);
        if (i + 4 + size > n) {
            return -1;
        }
        if ((int)get16(m + i) == type) {
            *at = m + i + 4;
            return size;
        }
    }
    return -1;
}

static int find_address(const unsigned char* m, int n, int type, uint32_t* ip, uint16_t* port) {
    const unsigned char* a;
    if (find(m, n, type, &a) != 8 || a[1] != 1) {
        return 0;
    }
    *port = (uint16_t)(get16(a + 2) ^ (COOKIE >> 16));
    *ip = get32(a + 4) ^ COOKIE;
    return 1;
}

static int find_text(const unsigned char* m, int n, int type, char* out, int most) {
    const unsigned char* a;
    int size = find(m, n, type, &a);
    if (size <= 0 || size >= most || memchr(a, 0, (size_t)size) != NULL) {
        return 0;
    }
    memcpy(out, a, (size_t)size);
    out[size] = 0;
    return 1;
}

/* ---- the player's side ---- */

int turn_open(TURN* t, const char* user, const char* pass) {
    memset(t, 0, sizeof *t);
    if (user[0] == 0 || strlen(user) >= sizeof t->user || strlen(pass) >= sizeof t->pass) {
        return 0;
    }
    strcpy(t->user, user);
    strcpy(t->pass, pass);
    return 1;
}

void turn_peer(TURN* t, uint32_t ip, uint16_t port) {
    t->peer_ip = ip, t->peer_port = port;
    t->bound = 0, t->rebind = 0;
}

int turn_next(TURN* t, double now, unsigned char* out) {
    if (t->state == TURN_FAILED || (t->asked != 0 && now - t->sent < RETRY_MS)) {
        return 0;
    }
    if (t->asked == 0) {
        t->asked = t->state == TURN_ASKING ? ALLOCATE : t->peer_port != 0 && now >= t->rebind ? BIND :
                   now >= t->renew ? REFRESH : 0;
        if (t->asked == 0) {
            return 0;
        }
        t->tries = 0;
        if (!net_udp_random(t->id, 12)) {
            t->state = TURN_FAILED;
            return 0;
        }
    }
    if (t->tries++ >= TRIES) {
        t->state = TURN_FAILED;
        return 0;
    }
    t->sent = now;
    return request(t, t->asked, 600, out);
}

int turn_data(const TURN* t, const void* data, int n, unsigned char* out) {
    if (!t->bound || n <= 0 || n > TURN_MOST) {
        return 0;
    }
    put16(out, CHANNEL), put16(out + 2, (unsigned)n);
    memcpy(out + 4, data, (size_t)n);
    return n + 4;
}

/* the server's answer to the request that's out: anyone could send one in its name, so a yes must carry its MAC */
static void answer(TURN* t, double now, const unsigned char* p, int n) {
    const unsigned char* a;
    unsigned char mac[20], diff = 0;
    int type = (int)get16(p), i, code;
    if (type == (t->asked | REFUSED)) {
        code = find(p, n, A_ERROR, &a) >= 4 ? (a[2] & 7) * 100 + a[3] : 0;
        if ((code == 401 && t->nonce[0] == 0) || code == 438) {     /* it wants a name, or its nonce ran out */
            char both[sizeof t->user + sizeof t->realm + sizeof t->pass + 2];
            if (find_text(p, n, A_REALM, t->realm, sizeof t->realm) && find_text(p, n, A_NONCE, t->nonce, sizeof t->nonce)) {
                snprintf(both, sizeof both, "%s:%s:%s", t->user, t->realm, t->pass);
                turn_md5((const unsigned char*)both, (int)strlen(both), t->key);
                t->asked = 0;
                return;
            }
        }
        t->error = code;
        t->state = TURN_FAILED;
        return;
    }
    if (type != (t->asked | OK) || find(p, n, A_MAC, &a) != 20) {
        return;
    }
    mac_of(t, p, (int)(a - 4 - p), mac);
    for (i = 0; i < 20; i++) {
        diff |= mac[i] ^ a[i];
    }
    if (diff != 0) {
        return;
    }
    n = (int)(a - 4 - p);       /* nothing after the MAC counts */
    if (t->asked == BIND) {
        t->bound = 1, t->rebind = now + REBIND_MS;
    } else {
        uint32_t life = find(p, n, A_LIFETIME, &a) == 4 ? get32(a) : 600;
        if (t->asked == ALLOCATE && !find_address(p, n, A_RELAYED, &t->my_ip, &t->my_port)) {
            t->state = TURN_FAILED;
            return;
        }
        t->state = TURN_READY;
        t->renew = now + (life < 60 ? 30 : life > 3600 ? 1800 : life / 2) * 1000.0;
    }
    t->asked = 0;
}

int turn_heard(TURN* t, double now, const unsigned char* p, int n, const unsigned char** data) {
    uint32_t ip;
    uint16_t port;
    int size;
    if (n >= 4 && get16(p) == CHANNEL) {
        size = (int)get16(p + 2);
        *data = p + 4;
        return t->peer_port != 0 && size <= n - 4 && size <= TURN_MOST ? size : 0;
    }
    if (n < 20 || n > TURN_ROOM || get32(p + 4) != COOKIE || (int)get16(p + 2) + 20 != n) {
        return 0;
    }
    if (get16(p) == DATA_FROM) {            /* before the channel's set */
        size = find(p, n, A_DATA, data);
        return t->peer_port != 0 && size > 0 && size <= TURN_MOST && find_address(p, n, A_PEER, &ip, &port) &&
               ip == t->peer_ip && port == t->peer_port ? size : 0;
    }
    if (t->asked != 0 && memcmp(p + 8, t->id, 12) == 0) {
        answer(t, now, p, n);
    }
    return 0;
}

int turn_close(TURN* t, unsigned char* out) {
    int n = t->state == TURN_READY && net_udp_random(t->id, 12) ? request(t, REFRESH, 0, out) : 0;
    memset(t, 0, sizeof *t);
    t->state = TURN_FAILED;
    return n;
}
