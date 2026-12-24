/*
 * lobby_turn.c  Both players' packets through a TURN service (lobby_turn.h): an adapter around net_udp.c's
 */

#include <stdio.h>
#include <string.h>

#include "lobby_turn.h"
#include "net_turn.h"

#define PORT 3478
#define OTHER_PORT 443          /* the service has this one too: for networks that block the first, and for moving over */
#define SWAP_MS 2000            /* without an answer, the other port */
#define GIVE_UP_MS 9000
#define KEEP_MS 10000           /* quiet for this long: something sent, so that a router keeps the way open */
#define TELL_MS 250
#define MOVE_MS 40000           /* the most a move takes; then the next login tries again */
#define LATE_MS 3000            /* the old way still heard, for what was on it */
#define MOVE_SIZE 14            /* where this side moves to: MOVE, then the address and port */

static const unsigned char MOVE[8] = { 'D', 'L', 9, 'M', 'O', 'V', 'E', 0 };

typedef struct {
    TURN turn;
    char at[32];
    uint16_t port;
} WAY;

static GekkoNetAdapter* inner;
static WAY ways[2];
static int cur;                 /* the one in use; the other is the next, or the last */
static int moving, moves;
static double moving_at, told, late_until;
static uint32_t next_ip;        /* where the other side moves to */
static uint16_t next_port;
static char login[TWAY_LOGIN];
static char shown[32];          /* the service as the game sees it, the same whichever port is used */
static uint32_t ip;
static uint16_t shown_port;
static int over, answered, failed;
static double began, swapped, sent, now;

static void to_server(const WAY* v, const unsigned char* p, int n) {
    GekkoNetAddress a;
    if (n > 0) {
        a.data = (void*)v->at;
        a.size = (unsigned)strlen(v->at);
        inner->send_data(&a, (const char*)p, n);
        sent = now;
    }
}

static void to_other(const WAY* v, const void* data, int n) {
    unsigned char b[TURN_ROOM];
    to_server(v, b, turn_data(&v->turn, data, n, b));
}

static void way_send(GekkoNetAddress* to, const char* data, int n) {
    if (!over && to->size == strlen(shown) && memcmp(to->data, shown, to->size) == 0) {
        to_other(&ways[cur], data, n);
    }
}

static void end_way(WAY* v) {
    unsigned char b[TURN_ROOM];
    to_server(v, b, turn_close(&v->turn, b));
    memset(v, 0, sizeof *v);
}

/* the other side says where it moves to */
static void told_move(const unsigned char* p) {
    uint32_t to = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
    uint16_t to_port = (uint16_t)(p[4] << 8 | p[5]);
    if (to_port == 0 || (to == ways[cur].turn.peer_ip && to_port == ways[cur].turn.peer_port)) {
        return;                 /* one that was late: it's there already */
    }
    next_ip = to, next_port = to_port;
}

/* a packet of n bytes by way i: its size when it's the game's, which is then at the start of p */
static int heard(int i, unsigned char* p, int n) {
    const unsigned char* data;
    int size = turn_heard(&ways[i].turn, now, p, n, &data);
    answered = 1;
    if (size <= 0) {
        return 0;
    }
    if (i != cur && moving) {   /* the other side can use the new way, so this one does too */
        cur = i;
        moving = 0;
        moves++;
        next_port = 0;
        late_until = now + LATE_MS;
    }
    if (size == MOVE_SIZE && memcmp(data, MOVE, sizeof MOVE) == 0) {
        told_move(data + sizeof MOVE);
        return 0;
    }
    memmove(p, data, (size_t)size);
    return size;
}

static GekkoNetResult** way_receive(int* length) {
    int n, i, j, k = 0;
    GekkoNetResult** r = inner->receive_data(&n);
    for (i = 0; i < n; i++) {
        GekkoNetResult* p = r[i];
        int size = 0;
        for (j = 0; j < 2 && !over; j++) {
            if (ways[j].at[0] != 0 && p->addr.size == strlen(ways[j].at) && memcmp(p->addr.data, ways[j].at, p->addr.size) == 0) {
                size = heard(j, p->data, (int)p->data_len);
                break;
            }
        }
        if (size > 0) {
            p->data_len = (unsigned)size;
            p->addr.size = (unsigned)strlen(shown);     /* never longer than either */
            memcpy(p->addr.data, shown, p->addr.size);
            r[k++] = p;
            continue;
        }
        inner->free_data(p->addr.data);
        inner->free_data(p->data);
        inner->free_data(p);
    }
    *length = k;
    return r;
}

static void way_free(void* p) {
    inner->free_data(p);
}

static GekkoNetAdapter wrapped = { way_send, way_receive, way_free };

static int start(WAY* v, unsigned to) {
    char user[TWAY_LOGIN];
    char* pass;
    int ok;
    snprintf(user, sizeof user, "%s", login);
    pass = strchr(user, ' ');
    if (pass == NULL) {
        return 0;
    }
    *pass++ = 0;
    v->port = (uint16_t)to;
    snprintf(v->at, sizeof v->at, "%u.%u.%u.%u:%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255), (unsigned)(ip >> 8 & 255),
             (unsigned)(ip & 255), to);
    ok = pass[0] != 0 && turn_open(&v->turn, user, pass);
    memset(user, 0, sizeof user);
    return ok;
}

GekkoNetAdapter* tway_wrap(GekkoNetAdapter* under, const char* server, const char* in) {
    unsigned a, b, c, d, to;
    char end;
    if (sscanf(server, "%u.%u.%u.%u:%u%c", &a, &b, &c, &d, &to, &end) != 5 || (a | b | c | d) > 255 || to == 0 ||
        to > 65535 || strlen(in) >= sizeof login) {
        return NULL;
    }
    inner = under;
    ip = a << 24 | b << 16 | c << 8 | d;
    shown_port = (uint16_t)(to == PORT ? OTHER_PORT : to);
    snprintf(shown, sizeof shown, "%u.%u.%u.%u:%u", a, b, c, d, (unsigned)shown_port);
    snprintf(login, sizeof login, "%s", in);
    memset(ways, 0, sizeof ways);
    cur = moving = moves = over = answered = 0;
    next_port = 0;
    began = swapped = sent = now = told = late_until = 0;
    return start(&ways[0], to) ? &wrapped : NULL;
}

static void move_tick(void) {
    WAY* next = &ways[1 - cur];
    unsigned char b[TURN_ROOM], m[MOVE_SIZE];
    if (!moving) {
        if (next->at[0] != 0 && now > late_until) {
            end_way(next);
        }
        return;
    }
    if (next->turn.state == TURN_FAILED || now - moving_at > MOVE_MS) {
        moving = 0;
        next_port = 0;
        end_way(next);
        return;
    }
    if (next_port != 0 && (next->turn.peer_ip != next_ip || next->turn.peer_port != next_port)) {
        turn_peer(&next->turn, next_ip, next_port);
    }
    to_server(next, b, turn_next(&next->turn, now, b));
    if (next->turn.my_port != 0 && now - told >= TELL_MS) {
        told = now;
        memcpy(m, MOVE, sizeof MOVE);
        m[8] = (unsigned char)(next->turn.my_ip >> 24), m[9] = (unsigned char)(next->turn.my_ip >> 16);
        m[10] = (unsigned char)(next->turn.my_ip >> 8), m[11] = (unsigned char)next->turn.my_ip;
        m[12] = (unsigned char)(next->turn.my_port >> 8), m[13] = (unsigned char)next->turn.my_port;
        to_other(&ways[cur], m, MOVE_SIZE);
        to_other(next, m, MOVE_SIZE);       /* nothing is sent until it knows the other side */
    }
}

int tway_tick(double t) {
    unsigned char b[TURN_ROOM];
    TURN* turn = &ways[cur].turn;
    now = t;
    if (over) {
        return -1;
    }
    if (began == 0) {
        began = swapped = t;
    }
    if (turn->my_port == 0 && !answered && shown_port == OTHER_PORT && t - swapped > SWAP_MS) {
        swapped = t;
        start(&ways[cur], ways[cur].port == PORT ? OTHER_PORT : PORT);
    }
    to_server(&ways[cur], b, turn_next(turn, t, b));
    if (turn->my_port != 0) {       /* from here on nothing ends the match but netplay itself, which hears when it's gone */
        if (turn->bound && t - sent > KEEP_MS) {
            memset(b, 0, 4);
            b[0] = 0x40;            /* a packet of no bytes to the other side */
            to_server(&ways[cur], b, 4);
        }
        move_tick();
        return 1;
    }
    if (turn->state == TURN_FAILED || t - began > GIVE_UP_MS) {
        failed = over = 1;
        return -1;
    }
    return 0;
}

void tway_place(uint32_t* out_ip, uint16_t* out_port) {
    *out_ip = ip;
    *out_port = shown_port;
}

void tway_own(uint32_t* out_ip, uint16_t* out_port) {
    *out_ip = ways[cur].turn.my_ip;
    *out_port = ways[cur].turn.my_port;
}

void tway_peer(uint32_t peer_ip, uint16_t peer_port) {
    TURN* turn = &ways[cur].turn;
    if (peer_ip != turn->peer_ip || peer_port != turn->peer_port) {
        turn_peer(turn, peer_ip, peer_port);
    }
}

void tway_login(const char* user, const char* pass) {
    if (over || moving || shown_port != OTHER_PORT || !ways[cur].turn.bound ||
        strlen(user) + strlen(pass) + 1 >= sizeof login) {
        return;
    }
    if (ways[1 - cur].at[0] != 0) {
        end_way(&ways[1 - cur]);
    }
    snprintf(login, sizeof login, "%s %s", user, pass);
    if (start(&ways[1 - cur], ways[cur].port == PORT ? OTHER_PORT : PORT)) {
        moving = 1;
        moving_at = now;
        told = 0;
    }
}

int tway_wants(void) {
    return !over && !moving && next_port != 0;
}

int tway_moves(void) {
    return moves;
}

void tway_close(void) {
    int i;
    for (i = 0; i < 2 && !over; i++) {
        if (ways[i].at[0] != 0) {
            end_way(&ways[i]);
        }
    }
    over = 1;
    memset(ways, 0, sizeof ways);
    memset(login, 0, sizeof login);
}

int tway_works(void) {
    return !failed;
}
