/*
 * test_net_attack.c  A hostile network for netplay's test (tools/maint/net_attack.sh), on Linux:
 *
 *   spray SECONDS ADDR...           junk at games' ports from 127.0.0.2-9: every size, each packet type cut short,
 *                                   hellos and readys that must be refused, floods
 *   relay SECONDS RELAY PLACE       at a relay's hosts' port and a host's place (ip:port or its room code), from
 *                                   127.0.0.2-65: junk, places taken and kept till the relay is full, forged
 *                                   secrets, sender floods
 *   middle SECONDS PORT HOST LEVEL  a hostile peer: the joining side joins 127.0.0.1:PORT, this joins HOST, and the
 *                                   game's packets pass through it, opened and sealed again. LEVEL 0 passes them as
 *                                   they are. 1 adds copies, stale ones, ones held back, and on the wire forged, cut,
 *                                   repeated and oversized packets, hostile shared colours and floods: the pair still finishes the same. 2
 *                                   also sends changed copies, and now and then changes a packet itself: the pair
 *                                   may stop, but must not crash or hang.
 *
 * ATTACK_BUILD: the game's code (game_id.h's CVS2_GAME_ID), for hellos a host reads further; ATTACK_SEED: a run's
 * random numbers again. Each stops at SECONDS or SIGINT or SIGTERM, saying what it sent. Built with
 * -fsanitize=address,undefined beside net_code.c and monocypher.c.
 */

#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "monocypher.h"
#include "net_code.h"

/* net_play.c's packets */
#define PROTO 14
enum { M_HELLO = 1, M_WELCOME, M_REFUSE, M_READY = 6, M_GO, M_DATA, M_FIND, M_HERE, M_PUNCH, M_STATS, M_SHARE, M_SHARE_GOT };
#define HELLO_SIZE 103
#define WELCOME_SIZE 103
#define WELCOME_MAC 87
#define READY_SIZE 108
#define READY_MAC 92
#define GO_SIZE 38
#define GO_MAC 22
#define FIND_SIZE 14
#define TOKEN_SIZE 8
#define SEAL_SIZE 32
#define PACKET_MOST 1400
#define UDP_MOST 65507

/* net_relay.h's */
enum { R_OPEN = 1, R_GIVEN, R_SEND, R_FROM, R_KEEP, R_LOCK, R_CLOSE };

typedef unsigned char u8;

static volatile sig_atomic_t stop;
static uint64_t rng_state;
static uint64_t build;

static uint64_t rnd64(void) {
    uint64_t x = rng_state;
    x ^= x << 13, x ^= x >> 7, x ^= x << 17;
    return rng_state = x;
}

static unsigned rnd(unsigned n) {
    return n == 0 ? 0 : (unsigned)(rnd64() % n);
}

static int chance(unsigned in_1000) {
    return rnd(1000) < in_1000;
}

static void fill(u8* p, int n) {
    while (n-- > 0) {
        *p++ = (u8)rnd64();
    }
}

static double now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
}

static void put64(u8* p, uint64_t v) {
    int i;
    for (i = 0; i < 8; i++) {
        p[i] = (u8)(v >> 8 * i);
    }
}

static uint64_t get64(const u8* p) {
    uint64_t v = 0;
    int i;
    for (i = 7; i >= 0; i--) {
        v = v << 8 | p[i];
    }
    return v;
}

static int address(const char* text, struct sockaddr_in* a) {
    char host[32];
    unsigned port;
    if (sscanf(text, "%31[0-9.]:%u", host, &port) != 2 || port == 0 || port > 65535) {
        return 0;
    }
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET;
    a->sin_port = htons((unsigned short)port);
    return inet_pton(AF_INET, host, &a->sin_addr) == 1;
}

/* a UDP socket at ip:port (port 0: any), without blocking */
static int udp_at(const char* ip, unsigned short port) {
    struct sockaddr_in a;
    int s = socket(AF_INET, SOCK_DGRAM, 0), big = 1 << 20;
    if (s < 0) {
        return -1;
    }
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    inet_pton(AF_INET, ip, &a.sin_addr);
    if (bind(s, (struct sockaddr*)&a, sizeof a) != 0) {
        close(s);
        return -1;
    }
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, &big, sizeof big);
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, &big, sizeof big);
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
    return s;
}

static unsigned long sent_n;

static void send_at(int s, const struct sockaddr_in* to, const u8* p, int n) {
    if (s >= 0 && sendto(s, p, (size_t)n, 0, (const struct sockaddr*)to, sizeof *to) == n) {
        sent_n++;
    }
}

/* whatever is waiting, read and dropped */
static void drain(int s) {
    static u8 b[UDP_MOST + 1];
    while (s >= 0 && recv(s, b, sizeof b, 0) >= 0) {
    }
}

/* ---- the handshake's pieces, as net_play.c makes them ---- */

typedef struct {
    u8 hj[32], jh[32], mac_hj[32], mac_jh[32];
} KEYS;

/* X25519 points of small order: each gives a shared secret of zeros */
static const u8 low_order[4][32] = {
    { 0 },
    { 1 },
    { 0xe0, 0xeb, 0x7a, 0x7c, 0x3b, 0x41, 0xb8, 0xae, 0x16, 0x56, 0xe3, 0xfa, 0xf1, 0x9f, 0xc4, 0x6a,
      0xda, 0x09, 0x8d, 0xeb, 0x9c, 0x32, 0xb1, 0xfd, 0x86, 0x62, 0x05, 0x16, 0x5f, 0x49, 0xb8, 0x00 },
    { 0x5f, 0x9c, 0x95, 0xbc, 0xa3, 0x50, 0x8c, 0x24, 0xb1, 0xd0, 0xb1, 0x55, 0x9c, 0x83, 0xef, 0x5b,
      0x04, 0x44, 0x5c, 0xc4, 0x58, 0x1c, 0x8e, 0x86, 0xd8, 0x22, 0x4e, 0xdd, 0xd0, 0x9f, 0x11, 0x57 },
};

static int header(u8* p, int type) {
    memcpy(p, "CVS2", 4);
    p[4] = (u8)type;
    return 5;
}

/* a hello's or a ready's tag over its fields and public key, under a room code's key (0: none) */
static void tag_put(u8* p, uint64_t k) {
    u8 b[30 + 32], kb[8];
    put64(kb, k);
    memcpy(b, p + 5, 30);
    memcpy(b + 30, p + 43, 32);
    crypto_blake2b_keyed(p + 35, 8, kb, 8, b, sizeof b);
}

static int keys_make(KEYS* k, const u8 secret[32], const u8 theirs[32], const u8 host_public[32],
                     const u8 join_public[32]) {
    u8 shared[32], b[4 + 96], kb[8], out[64], zero[32] = { 0 };
    crypto_x25519(shared, secret, theirs);
    if (crypto_verify32(shared, zero) == 0) {
        return 0;
    }
    put64(kb, 0);
    memcpy(b + 4, shared, 32);
    memcpy(b + 36, join_public, 32);
    memcpy(b + 68, host_public, 32);
    memcpy(b, "keys", 4);
    crypto_blake2b_keyed(out, 64, kb, 8, b, sizeof b);
    memcpy(k->hj, out, 32);
    memcpy(k->jh, out + 32, 32);
    memcpy(b, "macs", 4);
    crypto_blake2b_keyed(out, 64, kb, 8, b, sizeof b);
    memcpy(k->mac_hj, out, 32);
    memcpy(k->mac_jh, out + 32, 32);
    return 1;
}

static void mac_put(u8* p, int n, const u8 k[32]) {
    crypto_blake2b_keyed(p + n, 16, k, 32, p, (size_t)n);
}

static int mac_ok(const u8* p, int n, const u8 k[32]) {
    u8 m[16];
    crypto_blake2b_keyed(m, 16, k, 32, p, (size_t)n);
    return crypto_verify16(m, p + n) == 0;
}

/* a packet after the start: token, number, the bytes sealed */
static int seal(u8* out, const u8 token[8], uint64_t seq, const u8 key[32], const u8* data, int n) {
    u8 nonce[24] = { 0 };
    memcpy(out, token, TOKEN_SIZE);
    put64(out + TOKEN_SIZE, seq);
    put64(nonce, seq);
    crypto_aead_lock(out + 16, out + 16 + n, key, nonce, out, 16, data, (size_t)n);
    return n + SEAL_SIZE;
}

static int unseal(u8* out, const u8* p, int n, const u8 key[32]) {
    u8 nonce[24] = { 0 };
    int size = n - SEAL_SIZE;
    if (size <= 0) {
        return -1;
    }
    put64(nonce, get64(p + TOKEN_SIZE));
    return crypto_aead_unlock(out, p + 16 + size, key, nonce, p, 16, p + 16, (size_t)size) == 0 ? size : -1;
}

/* ---- junk ---- */

/* a hello or a ready that a host must refuse or drop: right build (when known), wrong in one field or more */
static int bad_hello(u8* p, int type) {
    int n = type == M_READY ? READY_SIZE : HELLO_SIZE;
    memset(p, 0, (size_t)n);
    header(p, type);
    p[5] = chance(900) ? PROTO : (u8)rnd(256);
    put64(p + 6, build != 0 && chance(900) ? build : rnd64());
    p[14] = (u8)rnd(3), p[15] = (u8)rnd(3), p[16] = (u8)rnd(20), p[17] = (u8)(chance(200) ? 255 : rnd(14));
    put64(p + 18, chance(500) ? 59940 : rnd64());
    p[22] = (u8)rnd(3);
    fill(p + 23, 12);
    if (chance(500)) {
        memcpy(p + 43, low_order[rnd(4)], 32);
    } else {
        fill(p + 43, 32);
    }
    tag_put(p, chance(800) ? 0 : rnd64() & ((1ULL << 35) - 1));
    if (type == M_READY) {
        fill(p + 75, 33);
        p[83] = (u8)rnd(14);
    }
    return chance(100) ? 1 + (int)rnd((unsigned)n) : n;
}

/* one packet of junk for a game's port into p (UDP_MOST bytes): its size */
static int junk(u8* p) {
    int n;
    switch (rnd(12)) {
    case 0:
        n = (int)rnd(65);
        fill(p, n);
        return n;
    case 1:
        n = (int)rnd(PACKET_MOST + 100);
        fill(p, n);
        return n;
    case 2:
        n = chance(200) ? UDP_MOST : PACKET_MOST + 1 + (int)rnd(UDP_MOST - PACKET_MOST);
        fill(p, n);
        return n;
    case 3:
    case 4:
        /* each type, cut short or run long */
        n = 5 + (int)rnd(140);
        fill(p, n);
        header(p, chance(800) ? 1 + (int)rnd(12) : (int)rnd(256));
        if (n > 13 && chance(700)) {
            p[5] = PROTO;
            put64(p + 6, build);
        }
        return n;
    case 5:
    case 6:
        return bad_hello(p, M_HELLO);
    case 7:
        return bad_hello(p, M_READY);
    case 8:
        header(p, chance(500) ? M_FIND : M_HERE);
        p[5] = PROTO;
        put64(p + 6, build);
        return FIND_SIZE;
    case 9:
        /* a welcome, go or refusal, each at its size, to a side that isn't waiting for this sender */
        n = chance(333) ? WELCOME_SIZE : chance(500) ? GO_SIZE : 14;
        fill(p, n);
        header(p, n == WELCOME_SIZE ? M_WELCOME : n == GO_SIZE ? M_GO : M_REFUSE);
        p[5] = PROTO;
        put64(p + 6, build);
        return n;
    case 10:
        /* a relay's header */
        n = 5 + (int)rnd(40);
        fill(p, n);
        memcpy(p, "MV2R", 4);
        p[4] = (u8)(chance(800) ? 1 + rnd(7) : rnd(256));
        return n;
    default:
        /* a sealed packet's shape, with a token that isn't the session's */
        n = SEAL_SIZE + 1 + (int)rnd(PACKET_MOST - SEAL_SIZE);
        fill(p, n);
        if (p[0] == 'C') {
            p[0] = 'D';
        }
        return n;
    }
}

/* ---- spray ---- */

#define SPRAY_FROM 8

static int spray(double seconds, int nto, char** to_text) {
    static u8 p[UDP_MOST];
    struct sockaddr_in to[8];
    int from[SPRAY_FROM], i, k;
    double end = now_ms() + seconds * 1000, flood = now_ms() + 3000;
    if (nto > 8) {
        nto = 8;
    }
    for (i = 0; i < nto; i++) {
        if (!address(to_text[i], &to[i])) {
            fprintf(stderr, "spray: %s is not ip:port\n", to_text[i]);
            return 2;
        }
    }
    for (i = 0; i < SPRAY_FROM; i++) {
        char ip[24];
        snprintf(ip, sizeof ip, "127.0.0.%d", 2 + i);
        from[i] = udp_at(ip, 0);
        if (from[i] < 0) {
            from[i] = udp_at("0.0.0.0", 0);
        }
    }
    while (now_ms() < end && !stop) {
        /* about 2000 a second, and a flood of 5000 every 3 s */
        int burst = now_ms() >= flood ? 5000 : 4;
        if (burst > 4) {
            flood = now_ms() + 3000;
        }
        for (k = 0; k < burst; k++) {
            int n = junk(p);
            send_at(from[rnd(SPRAY_FROM)], &to[rnd((unsigned)nto)], p, n);
        }
        for (i = 0; i < SPRAY_FROM; i++) {
            drain(from[i]);
        }
        usleep(2000);
    }
    printf("spray: %lu packets sent\n", sent_n);
    return 0;
}

/* ---- relay ---- */

#define RELAY_FROM_N 64
#define PLACES_EACH 4

typedef struct {
    int fd;
    struct {
        u8 nonce[8], secret[8];
        struct sockaddr_in at;
        int given;
    } place[PLACES_EACH];
} RELAY_SENDER;

static int relay_attack(double seconds, const char* relay_text, const char* place_text) {
    static u8 p[UDP_MOST];
    static RELAY_SENDER s[RELAY_FROM_N];
    struct sockaddr_in relay, place;
    double end = now_ms() + seconds * 1000, flood = now_ms() + 3000, keep = 0;
    unsigned long given = 0;
    int i, k;
    uint32_t ip;
    uint16_t port;
    if (!address(relay_text, &relay)) {
        fprintf(stderr, "relay: %s is not ip:port\n", relay_text);
        return 2;
    }
    if (!address(place_text, &place)) {
        if (!code_read(place_text, &ip, &port, NULL)) {
            fprintf(stderr, "relay: %s is not ip:port or a code\n", place_text);
            return 2;
        }
        memset(&place, 0, sizeof place);
        place.sin_family = AF_INET;
        place.sin_addr.s_addr = htonl(ip);
        place.sin_port = htons(port);
    }
    for (i = 0; i < RELAY_FROM_N; i++) {
        char ip[24];
        snprintf(ip, sizeof ip, "127.0.0.%d", 2 + i);
        s[i].fd = udp_at(ip, 0);
        for (k = 0; k < PLACES_EACH; k++) {
            fill(s[i].place[k].nonce, 8);
        }
    }
    while (now_ms() < end && !stop) {
        double t = now_ms();
        int burst = t >= flood ? 3000 : 6;
        if (burst > 6) {
            flood = t + 3000;
        }
        /* places asked for and kept: the relay fills, and stays full */
        if (t - keep > 2000) {
            for (i = 0; i < RELAY_FROM_N; i++) {
                for (k = 0; k < PLACES_EACH; k++) {
                    memset(p, 0, 32);
                    memcpy(p, "MV2R", 4);
                    if (!s[i].place[k].given) {
                        p[4] = R_OPEN, p[5] = 1;
                        memcpy(p + 6, s[i].place[k].nonce, 8);
                        send_at(s[i].fd, &relay, p, 32);
                    } else {
                        p[4] = R_KEEP;
                        memcpy(p + 5, s[i].place[k].secret, 8);
                        send_at(s[i].fd, &relay, p, 13);
                    }
                }
            }
            keep = t;
        }
        for (k = 0; k < burst; k++) {
            RELAY_SENDER* r = &s[rnd(RELAY_FROM_N)];
            int n, w = (int)rnd(10);
            memcpy(p, "MV2R", 4);
            if (w < 3) {
                /* junk at the hosts' port: each type, any size, a forged secret */
                n = chance(30) ? PACKET_MOST + (int)rnd(UDP_MOST - PACKET_MOST) : (int)rnd(60);
                fill(p, n);
                if (n >= 5 && chance(800)) {
                    memcpy(p, "MV2R", 4);
                    p[4] = (u8)(chance(900) ? 1 + rnd(8) : rnd(256));
                }
                send_at(r->fd, &relay, p, n);
            } else if (w < 6) {
                /* at the host's place: any sender, any size */
                n = chance(30) ? PACKET_MOST + (int)rnd(UDP_MOST - PACKET_MOST) : (int)rnd(PACKET_MOST + 1);
                fill(p, n);
                send_at(r->fd, &place, p, n);
            } else {
                /* through this sender's own places: SEND to ids that are and aren't there, LOCK, CLOSE now and
                   then, and packets at the place's port */
                int q = (int)rnd(PLACES_EACH);
                if (!r->place[q].given) {
                    continue;
                }
                if (w == 6) {
                    n = 15 + (int)rnd(200);
                    fill(p + 4, n - 4);
                    p[4] = R_SEND;
                    memcpy(p + 5, r->place[q].secret, 8);
                    send_at(r->fd, &relay, p, n);
                } else if (w == 7) {
                    p[4] = chance(900) ? R_LOCK : R_CLOSE;
                    memcpy(p + 5, r->place[q].secret, 8);
                    fill(p + 13, 2);
                    send_at(r->fd, &relay, p, p[4] == R_LOCK ? 15 : 13);
                    if (p[4] == R_CLOSE) {
                        r->place[q].given = 0;
                        fill(r->place[q].nonce, 8);
                    }
                } else {
                    n = 1 + (int)rnd(PACKET_MOST);
                    fill(p, n);
                    send_at(s[rnd(RELAY_FROM_N)].fd, &r->place[q].at, p, n);
                }
            }
        }
        /* the relay's answers: the places given */
        for (i = 0; i < RELAY_FROM_N; i++) {
            int n;
            while (s[i].fd >= 0 && (n = (int)recv(s[i].fd, p, UDP_MOST, 0)) >= 0) {
                if (n == 24 && memcmp(p, "MV2R", 4) == 0 && p[4] == R_GIVEN) {
                    for (k = 0; k < PLACES_EACH; k++) {
                        if (!s[i].place[k].given && memcmp(s[i].place[k].nonce, p + 6, 8) == 0) {
                            s[i].place[k].given = 1;
                            memcpy(s[i].place[k].secret, p + 16, 8);
                            s[i].place[k].at = relay;
                            s[i].place[k].at.sin_port = htons((unsigned short)(p[14] << 8 | p[15]));
                            given++;
                        }
                    }
                }
            }
        }
        usleep(2000);
    }
    printf("relay: %lu packets sent, %lu places given\n", sent_n, given);
    return 0;
}

/* ---- middle ---- */

#define RING 64
#define HELD_MOST 256

typedef struct {
    int fd;
    struct sockaddr_in at;
    u8 token[8];
    KEYS keys;
    uint64_t seq;       /* this side's next */
    const u8* key_in;   /* the bytes it sends: this key opens them */
    const u8* key_out;  /* the bytes to it */
    u8 ring[RING][PACKET_MOST];
    int ring_n[RING], ring_at, ring_full;
    u8 wire[RING][PACKET_MOST];     /* sealed packets as sent to it */
    int wire_n[RING], wire_at, wire_full;
    unsigned long in, out, bad, held, stale, dup, forged, changed;
} SIDE;

static struct {
    double due;
    SIDE* to;
    int n;
    u8 data[PACKET_MOST];
} held[HELD_MOST];
static int nheld;
static int level;

static void wire_send(SIDE* s, const u8* b, int n) {
    send_at(s->fd, &s->at, b, n);
    memcpy(s->wire[s->wire_at], b, (size_t)n);
    s->wire_n[s->wire_at] = n;
    s->wire_at = (s->wire_at + 1) % RING;
    s->wire_full |= s->wire_at == 0;
}

static void sealed_send(SIDE* s, const u8* data, int n) {
    u8 b[PACKET_MOST];
    if (n <= 0 || n > PACKET_MOST - SEAL_SIZE) {
        return;
    }
    wire_send(s, b, seal(b, s->token, s->seq++, s->key_out, data, n));
    s->out++;
}

/* the hostile packets beside a real one, level 1: none of them may change what the side plays */
static void forge(SIDE* s) {
    static u8 b[UDP_MOST];
    int n, w = (int)rnd(8), old;
    if (!s->wire_full && s->wire_at == 0) {
        return;
    }
    old = (int)rnd(s->wire_full ? RING : (unsigned)s->wire_at);
    s->forged++;
    switch (w) {
    case 0:     /* a packet sent before, again */
        send_at(s->fd, &s->at, s->wire[old], s->wire_n[old]);
        break;
    case 1:     /* cut short */
        send_at(s->fd, &s->at, s->wire[old], (int)rnd((unsigned)s->wire_n[old]));
        break;
    case 2:     /* a byte changed: the MAC fails */
        n = s->wire_n[old];
        memcpy(b, s->wire[old], (size_t)n);
        b[16 + rnd((unsigned)(n - 16))] ^= (u8)(1 + rnd(255));
        send_at(s->fd, &s->at, b, n);
        break;
    case 3:     /* a number far ahead, unsealed: the side's window must not move */
        n = s->wire_n[old];
        memcpy(b, s->wire[old], (size_t)n);
        put64(b + TOKEN_SIZE, chance(500) ? ~0ULL : s->seq + 1000000 + rnd(1000000));
        send_at(s->fd, &s->at, b, n);
        break;
    case 4: {   /* sealed under another session's key */
        u8 k[32], d[64];
        fill(k, 32);
        fill(d, sizeof d);
        n = seal(b, s->token, s->seq + rnd(4), k, d, 1 + (int)rnd(sizeof d));
        send_at(s->fd, &s->at, b, n);
        break;
    }
    case 5:     /* another token */
        n = s->wire_n[old];
        memcpy(b, s->wire[old], (size_t)n);
        b[rnd(TOKEN_SIZE)] ^= 0x40;
        send_at(s->fd, &s->at, b, n);
        break;
    case 6:     /* too large to be anyone's */
        n = PACKET_MOST + 1 + (int)rnd(UDP_MOST - PACKET_MOST);
        memcpy(b, s->token, TOKEN_SIZE);
        fill(b + TOKEN_SIZE, n - TOKEN_SIZE);
        send_at(s->fd, &s->at, b, n);
        break;
    default:    /* junk from the peer's own address: handshake packets after the start among it */
        n = junk(b);
        if (n >= 5 && memcmp(b, "CVS2", 4) == 0 && b[4] == M_REFUSE) {
            b[4] = M_HERE;      /* a refusal is the host's right */
        }
        send_at(s->fd, &s->at, b, n);
        break;
    }
}

/* a packet's bytes changed, level 2 */
static int mutate(u8* d, int n) {
    int i, k = 1 + (int)rnd(4);
    switch (rnd(6)) {
    case 0:
        for (i = 0; i < k; i++) {
            d[rnd((unsigned)n)] ^= (u8)(1 << rnd(8));
        }
        return n;
    case 1:
        return 1 + (int)rnd((unsigned)n);
    case 2:
        i = n + 1 + (int)rnd(64);
        i = i > PACKET_MOST - SEAL_SIZE ? PACKET_MOST - SEAL_SIZE : i;
        fill(d + n, i - n);
        return i;
    case 3: {
        static const u8 edge[] = { 0, 1, 0x7F, 0x80, 0xFE, 0xFF };
        for (i = 0; i < k; i++) {
            int at = (int)rnd((unsigned)n), j;
            for (j = at; j < n && j < at + 4; j++) {
                d[j] = edge[rnd(sizeof edge)];
            }
        }
        return n;
    }
    case 4:
        n = 1 + (int)rnd(PACKET_MOST - SEAL_SIZE);
        fill(d, n);
        return n;
    default:
        for (i = 0; i < n; i++) {
            d[i] = (u8)rnd(2) * 0xFF;
        }
        return n;
    }
}

/* a game's packet from one side, to the other */
static void pass(SIDE* from, SIDE* to, const u8* p, int n) {
    u8 d[PACKET_MOST];
    int size = unseal(d, p, n, from->key_in);
    if (size < 0) {
        from->bad++;
        return;
    }
    from->in++;
    memcpy(to->ring[to->ring_at], d, (size_t)size);
    to->ring_n[to->ring_at] = size;
    to->ring_at = (to->ring_at + 1) % RING;
    to->ring_full |= to->ring_at == 0;
    if (level >= 2 && chance(300)) {
        /* a changed copy of this one or a stale one beside it; not of a checksum (GekkoNet's type 6): a wrong one
           is a desync, which ends the match, as a peer may always say */
        u8 m[PACKET_MOST];
        int old = (int)rnd(to->ring_full ? RING : (unsigned)to->ring_at);
        const u8* src = chance(500) ? d : to->ring[old];
        int k = src == d ? size : to->ring_n[old];
        if (src[0] != 6) {
            memcpy(m, src, (size_t)k);
            sealed_send(to, m, mutate(m, k));
            to->changed++;
        }
    }
    if (level >= 2 && chance(5)) {
        size = mutate(d, size);
        to->changed++;
    }
    if (level >= 1 && chance(30) && nheld < HELD_MOST) {
        /* held back 10-80 ms: the ones after it overtake it */
        held[nheld].due = now_ms() + 10 + rnd(70);
        held[nheld].to = to;
        held[nheld].n = size;
        memcpy(held[nheld].data, d, (size_t)size);
        nheld++;
        to->held++;
    } else {
        sealed_send(to, d, size);
    }
    if (level >= 1 && chance(30)) {
        sealed_send(to, d, size);
        to->dup++;
    }
    if (level >= 1 && chance(30)) {
        int old = (int)rnd(to->ring_full ? RING : (unsigned)to->ring_at);
        sealed_send(to, to->ring[old], to->ring_n[old]);
        to->stale++;
    }
    if (level >= 1 && chance(60)) {
        forge(to);
    }
}

/* a piece of the players' shared colours as a hostile player could send it: any slot, number, size and bytes */
static void bad_share(SIDE* to) {
    u8 b[5 + 400];
    int n = chance(500) ? 7 + 3 + 30 * (int)rnd(7) : 5 + (int)rnd(400);
    memcpy(b, "CVS2", 4);
    b[4] = chance(900) ? M_SHARE : M_SHARE_GOT;
    fill(b + 5, n - 5);
    b[5] = chance(900) ? b[5] % 4 : b[5];
    if (n >= 10 && chance(800)) {
        b[7] %= 48, b[8] %= 8, b[9] = (u8)((1 << (n - 10) / 30) - 1);
    }
    sealed_send(to, b, n);
}

static int middle(double seconds, unsigned short port, const char* host_text) {
    static u8 p[UDP_MOST + 1];
    static SIDE j, h;       /* the joining side, which joins this; the host, which this joins */
    u8 sec_j[32], pub_j[32], sec_h[32], pub_h[32];     /* this side's keys toward each */
    u8 hello[HELLO_SIZE], welcome[WELCOME_SIZE], go[GO_SIZE];
    int have_hello = 0, have_welcome = 0, have_go = 0, i;
    double end = now_ms() + seconds * 1000, flood = 0, last_hello = 0, quiet = 0;
    struct pollfd fds[2];
    j.fd = udp_at("127.0.0.1", port);
    h.fd = udp_at("127.0.0.1", 0);
    if (j.fd < 0 || h.fd < 0 || !address(host_text, &h.at)) {
        fprintf(stderr, "middle: port %u or the host %s won't do\n", port, host_text);
        return 2;
    }
    fill(sec_j, 32);
    fill(sec_h, 32);
    crypto_x25519_public_key(pub_j, sec_j);
    crypto_x25519_public_key(pub_h, sec_h);
    fill(j.token, 8);
    j.token[0] = j.token[0] == 'C' ? 'D' : j.token[0];
    j.key_in = j.keys.jh, j.key_out = j.keys.hj;    /* this is the joining side's host */
    h.key_in = h.keys.hj, h.key_out = h.keys.jh;    /* and the host's joining side */
    fds[0].fd = j.fd, fds[1].fd = h.fd;
    fds[0].events = fds[1].events = POLLIN;
    while (now_ms() < end && !stop) {
        double t = now_ms();
        poll(fds, 2, 1);
        t = now_ms();
        for (i = 0; i < nheld;) {
            if (held[i].due <= t) {
                sealed_send(held[i].to, held[i].data, held[i].n);
                held[i] = held[--nheld];
            } else {
                i++;
            }
        }
        if (have_go && level >= 1 && t >= flood) {
            /* a flood of forged packets at both sides */
            int k;
            for (k = 0; k < 2000; k++) {
                forge(chance(500) ? &j : &h);
            }
            for (k = 0; k < 200; k++) {
                bad_share(chance(500) ? &j : &h);
            }
            flood = t + 4000;
        }
        if (have_hello && !have_welcome && t - last_hello > 300) {
            send_at(h.fd, &h.at, hello, HELLO_SIZE);
            last_hello = t;
        }
        /* from the joining side */
        for (;;) {
            struct sockaddr_in from;
            socklen_t size = sizeof from;
            int n = (int)recvfrom(j.fd, p, sizeof p, 0, (struct sockaddr*)&from, &size);
            if (n < 0) {
                break;
            }
            quiet = t;
            if (n == HELLO_SIZE && memcmp(p, "CVS2", 4) == 0 && p[4] == M_HELLO) {
                j.at = from;
                if (!have_hello) {
                    /* its fields, nonce and time in this side's hello to the host, with this side's key */
                    memcpy(hello, p, HELLO_SIZE);
                    memcpy(hello + 43, pub_h, 32);
                    tag_put(hello, 0);
                    have_hello = 1;
                    if (!keys_make(&j.keys, sec_j, p + 43, pub_j, p + 43)) {
                        fprintf(stderr, "middle: the joining side's key gives no secret\n");
                        return 1;
                    }
                }
                if (have_welcome) {
                    if (level >= 1) {
                        /* a welcome with a wrong MAC, and one for another hello: both ignored */
                        u8 w[WELCOME_SIZE];
                        memcpy(w, welcome, WELCOME_SIZE);
                        w[87 + rnd(16)] ^= 1;
                        send_at(j.fd, &j.at, w, WELCOME_SIZE);
                        memcpy(w, welcome, WELCOME_SIZE);
                        w[38] ^= 1;
                        mac_put(w, WELCOME_MAC, j.keys.mac_hj);
                        send_at(j.fd, &j.at, w, WELCOME_SIZE);
                    }
                    send_at(j.fd, &j.at, welcome, WELCOME_SIZE);
                }
            } else if (n == READY_SIZE && memcmp(p, "CVS2", 4) == 0 && p[4] == M_READY && have_welcome) {
                /* this side's ready to the host: its hello's fields, the host's cookie, the joining side's delay
                   and image */
                u8 r[READY_SIZE];
                if (!mac_ok(p, READY_MAC, j.keys.mac_jh)) {
                    continue;
                }
                memcpy(r, hello, HELLO_SIZE < READY_SIZE ? HELLO_SIZE : READY_SIZE);
                r[4] = M_READY;
                memcpy(r + 75, h.token, 8);
                memcpy(r + 83, p + 83, 9);
                if (level >= 1 && !have_go) {
                    u8 bad[READY_SIZE];
                    memcpy(bad, r, READY_SIZE);
                    mac_put(bad, READY_MAC, h.keys.mac_jh);
                    bad[READY_MAC + rnd(16)] ^= 1;
                    send_at(h.fd, &h.at, bad, READY_SIZE);
                }
                mac_put(r, READY_MAC, h.keys.mac_jh);
                send_at(h.fd, &h.at, r, READY_SIZE);
                if (have_go) {
                    send_at(j.fd, &j.at, go, GO_SIZE);
                }
            } else if (n > SEAL_SIZE && n <= PACKET_MOST && have_go && memcmp(p, j.token, 8) == 0) {
                pass(&j, &h, p, n);
            }
        }
        /* from the host */
        for (;;) {
            struct sockaddr_in from;
            socklen_t size = sizeof from;
            int n = (int)recvfrom(h.fd, p, sizeof p, 0, (struct sockaddr*)&from, &size);
            if (n < 0) {
                break;
            }
            quiet = t;
            if (from.sin_addr.s_addr != h.at.sin_addr.s_addr || from.sin_port != h.at.sin_port) {
                continue;
            }
            if (n == WELCOME_SIZE && memcmp(p, "CVS2", 4) == 0 && p[4] == M_WELCOME && !have_welcome && have_hello) {
                if (!keys_make(&h.keys, sec_h, p + 55, p + 55, pub_h) || !mac_ok(p, WELCOME_MAC, h.keys.mac_hj)) {
                    continue;
                }
                memcpy(h.token, p + 46, 8);
                /* the host's welcome to the joining side, with this side's token and key */
                memcpy(welcome, p, WELCOME_SIZE);
                memcpy(welcome + 46, j.token, 8);
                memcpy(welcome + 55, pub_j, 32);
                mac_put(welcome, WELCOME_MAC, j.keys.mac_hj);
                send_at(j.fd, &j.at, welcome, WELCOME_SIZE);
                have_welcome = 1;
                printf("middle: welcomed by the host\n");
            } else if (n == GO_SIZE && memcmp(p, "CVS2", 4) == 0 && p[4] == M_GO && have_welcome) {
                if (!mac_ok(p, GO_MAC, h.keys.mac_hj)) {
                    continue;
                }
                header(go, M_GO);
                memcpy(go + 5, j.token, 8);
                memcpy(go + 13, p + 13, 9);
                if (level >= 1 && !have_go) {
                    /* a go with a wrong MAC, and one with another token: both ignored */
                    u8 g[GO_SIZE];
                    memcpy(g, go, GO_SIZE);
                    mac_put(g, GO_MAC, j.keys.mac_hj);
                    g[GO_MAC + rnd(16)] ^= 1;
                    send_at(j.fd, &j.at, g, GO_SIZE);
                    memcpy(g, go, GO_SIZE);
                    g[5] ^= 1;
                    mac_put(g, GO_MAC, j.keys.mac_hj);
                    send_at(j.fd, &j.at, g, GO_SIZE);
                }
                mac_put(go, GO_MAC, j.keys.mac_hj);
                send_at(j.fd, &j.at, go, GO_SIZE);
                if (!have_go) {
                    printf("middle: the session starts\n");
                }
                have_go = 1;
            } else if (n > SEAL_SIZE && n <= PACKET_MOST && have_go && memcmp(p, h.token, 8) == 0) {
                pass(&h, &j, p, n);
            } else if (n >= 5 && memcmp(p, "CVS2", 4) == 0 && p[4] == M_REFUSE) {
                printf("middle: the host refused (%d)\n", n > 5 ? p[5] : -1);
            }
        }
        if (have_go && t - quiet > 15000) {
            break;      /* both sides gone */
        }
        fflush(stdout);
    }
    printf("middle: the joining side's %lu packets passed (%lu not opened), the host's %lu (%lu); to the joining "
           "side %lu sent, %lu held back, %lu copies, %lu stale, %lu forged, %lu changed; to the host %lu, %lu, %lu, "
           "%lu, %lu, %lu\n", j.in, j.bad, h.in, h.bad, j.out, j.held, j.dup, j.stale, j.forged, j.changed, h.out,
           h.held, h.dup, h.stale, h.forged, h.changed);
    return have_go && j.in > 0 && h.in > 0 ? 0 : 1;
}

static void on_signal(int s) {
    (void)s;
    stop = 1;
}

int main(int argc, char** argv) {
    const char* e = getenv("ATTACK_SEED");
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    setvbuf(stdout, NULL, _IOLBF, 0);
    double seconds = argc > 2 ? atof(argv[2]) : 0;
    rng_state = e != NULL ? strtoull(e, NULL, 0) : (uint64_t)time(NULL) * 2654435761u ^ (uint64_t)getpid();
    rng_state = rng_state == 0 ? 1 : rng_state;
    printf("test_net_attack: seed %llu\n", (unsigned long long)rng_state);
    e = getenv("ATTACK_BUILD");
    build = e != NULL ? strtoull(e, NULL, 0) : 0;
    if (argc >= 4 && strcmp(argv[1], "spray") == 0) {
        return spray(seconds, argc - 3, argv + 3);
    }
    if (argc == 5 && strcmp(argv[1], "relay") == 0) {
        return relay_attack(seconds, argv[3], argv[4]);
    }
    if (argc == 6 && strcmp(argv[1], "middle") == 0) {
        level = atoi(argv[5]);
        return middle(seconds, (unsigned short)atoi(argv[3]), argv[4]);
    }
    fprintf(stderr, "usage: test_net_attack spray SECONDS ADDR... | relay SECONDS RELAY PLACE | "
                    "middle SECONDS PORT HOST LEVEL\n");
    return 2;
}
