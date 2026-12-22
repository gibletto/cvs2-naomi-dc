/*
 * lobby_relay.c  Both players' packets through the lobby's relay (lobby_relay.h): an adapter around net_udp.c's
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lobby_relay.h"

#define TICKET_SIZE (LANE_TICKET / 2)
#define HELLO_SIZE 48
#define PROOF_SIZE 8
#define ASK_MS 300
#define ASK_MOST 30         /* nine seconds without being let in */
#define PROOFS 4            /* then HELLO again */
#define KEEP_MS 5000
#define SURE_MS 1000        /* let in again this lately: AGAIN is late, or not the relay's */
enum { HELLO = 1, PROVE, PROOF, READY, DATA, BYE, AGAIN, KEEP };

static GekkoNetAdapter* inner;
static char relay_at[32];
static uint32_t relay_ip;
static uint16_t relay_port;
static unsigned char ticket[TICKET_SIZE], proof[PROOF_SIZE];
static int in, over, asks, proofs;      /* proofs: left to send before HELLO again */
static int known;               /* let in once: its proof is good for as long as the relay remembers this side */
static double last, now, in_at;

static void to_relay(int type, const void* body, int n) {
    unsigned char b[3 + LANE_MOST];
    GekkoNetAddress a;
    b[0] = 'D', b[1] = 'L', b[2] = (unsigned char)type;
    memcpy(b + 3, body, (size_t)n);
    a.data = relay_at;
    a.size = (unsigned)strlen(relay_at);
    inner->send_data(&a, (const char*)b, 3 + n);
}

static void lane_send(GekkoNetAddress* to, const char* data, int n) {
    if (in && !over && n > 0 && n <= LANE_MOST && to->size == strlen(relay_at) &&
        memcmp(to->data, relay_at, to->size) == 0) {
        to_relay(DATA, data, n);
    }
}

static void drop(GekkoNetResult* r) {
    inner->free_data(r->addr.data);
    inner->free_data(r->data);
    inner->free_data(r);
}

/* the relay's own packets, which the game doesn't see. Anyone could send these in its name, so once let in none of them
   ends the match: at worst this side asks again, and netplay itself notices a relay that's gone */
static void heard(const unsigned char* d, unsigned n) {
    if (d[2] == PROVE && n == 3 + PROOF_SIZE && !in) {
        memcpy(proof, d + 3, PROOF_SIZE);
        proofs = PROOFS;
        last = -1e9;
    } else if (d[2] == READY && !in && (proofs > 0 || known)) {
        in = known = 1;
        in_at = now;
        asks = proofs = 0;
    } else if (d[2] == AGAIN && in && now - in_at >= SURE_MS) {
        in = 0;
        last = -1e9;
    } else if (d[2] == BYE && !known) {
        over = 1;
    }
}

static GekkoNetResult** lane_receive(int* length) {
    int n, i, k = 0;
    GekkoNetResult** r = inner->receive_data(&n);
    for (i = 0; i < n; i++) {
        GekkoNetResult* p = r[i];
        const unsigned char* d = p->data;
        if (p->addr.size == strlen(relay_at) && memcmp(p->addr.data, relay_at, p->addr.size) == 0 &&
            p->data_len >= 3 && d[0] == 'D' && d[1] == 'L') {
            if (d[2] == DATA && p->data_len > 3) {
                p->data_len -= 3;
                memmove(p->data, d + 3, p->data_len);
                r[k++] = p;
                continue;
            }
            heard(d, p->data_len);
        }
        drop(p);
    }
    *length = k;
    return r;
}

static void lane_free(void* p) {
    inner->free_data(p);
}

static GekkoNetAdapter wrapped = { lane_send, lane_receive, lane_free };

GekkoNetAdapter* lane_wrap(GekkoNetAdapter* under, const char* relay, const char* hex) {
    unsigned a, b, c, d, port, v;
    int i;
    char end;
    if (sscanf(relay, "%u.%u.%u.%u:%u%c", &a, &b, &c, &d, &port, &end) != 5 || (a | b | c | d) > 255 || port == 0 ||
        port > 65535 || strlen(hex) != LANE_TICKET || strspn(hex, "0123456789abcdef") != LANE_TICKET) {
        return NULL;
    }
    for (i = 0; i < TICKET_SIZE; i++) {
        sscanf(hex + 2 * i, "%2x", &v);
        ticket[i] = (unsigned char)v;
    }
    inner = under;
    relay_ip = a << 24 | b << 16 | c << 8 | d;
    relay_port = (uint16_t)port;
    snprintf(relay_at, sizeof relay_at, "%u.%u.%u.%u:%u", a, b, c, d, port);
    in = over = asks = proofs = known = 0;
    now = in_at = 0;
    last = -1e9;
    return &wrapped;
}

int lane_tick(double t) {
    unsigned char b[HELLO_SIZE - 3] = { 1 };
    now = t;
    if (over) {
        return -1;
    }
    if (in) {
        if (t - last >= KEEP_MS) {
            to_relay(KEEP, b + 1, 1);
            last = t;
        }
        return 1;
    }
    if (t - last < ASK_MS) {
        return 0;
    }
    if (asks++ >= ASK_MOST) {
        return -1;
    }
    last = t;
    if (proofs > 1) {
        memcpy(b, proof, PROOF_SIZE);
        b[PROOF_SIZE] = 0;
        to_relay(PROOF, b, PROOF_SIZE + 1);
        proofs--;
    } else {
        memcpy(b + 1, ticket, TICKET_SIZE);
        to_relay(HELLO, b, sizeof b);
        if (known) {        /* if it still knows this side, it hears only this */
            memcpy(b, proof, PROOF_SIZE);
            b[PROOF_SIZE] = 0;
            to_relay(PROOF, b, PROOF_SIZE + 1);
        }
    }
    return 0;
}

void lane_place(uint32_t* ip, uint16_t* port) {
    *ip = relay_ip;
    *port = relay_port;
}

void lane_close(void) {
    if (in && !over) {
        to_relay(BYE, "", 0);
    }
    over = 1;
    memset(ticket, 0, sizeof ticket);
    memset(proof, 0, sizeof proof);
}
