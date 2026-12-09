/*
 * test_net_delay.c  Two GekkoNet sessions in one process, over a made-up network on a made-up clock (no game, no
 * sockets), paced as the PC's front paces netplay (net_pace) or as a front at a fixed rate does (net_slow). It checks
 * that both sides confirm the same inputs, that each side's rollbacks follow its own input delay alone (latency L
 * frames and delays Da, Db: A settles Db - Da frames ahead of B, and plays L - Da frames on a guess, B L - Db), and
 * what a delay changed in the middle of a session does. A table for each part; exits 1 on a failed check. The same
 * seed (the first argument, 1 by default) gives the same output. From port/, with MSYS2's mingw32 or any gcc:
 *
 *   gcc -O2 -Wall -DGEKKONET_STATIC -Iext/gekkonet/include -c net/test_net_delay.c -o test_net_delay.o
 *   g++ -std=c++20 -O2 -w -DNDEBUG -DGEKKONET_STATIC -DGEKKONET_NO_ASIO -Iext/gekkonet/include
 *       -Iext/gekkonet/include/private -Iext/gekkonet/thirdparty -include net/test_net_clock.h
 *       ext/gekkonet/src/?*.cpp test_net_delay.o -o test_net_delay
 *
 * or the CMake target test_net_delay (a netplay build).
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "gekkonet.h"

#define FRAME_US 16683          /* a frame at 59.94 Hz */
#define POLL_US 500             /* the PC's polls while it waits for a frame's time */
#define RETRY_US 1000           /* and a frame tried again after a wait for the other side's input */
#define INPUT_SIZE 4
#define WINDOW 8                /* net_prediction's default */
#define FRAMES_MOST 4096
#define SETTLE 400              /* the first frames, left out of the averages */
#define PACKETS_MOST 8192

long long test_net_now_us;      /* the clock, for GekkoNet too (test_net_clock.h) */

static int failed;

#define FAIL(...) \
    do { \
        printf("  FAILED: "); \
        printf(__VA_ARGS__); \
        printf("\n"); \
        failed = 1; \
    } while (0)

static uint64_t mix(uint64_t h, uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    h *= 0xBF58476D1CE4E5B9ull;
    return h ^ (h >> 31);
}

/* ---- the network: packets held till their time ---- */

typedef struct {
    long long due;
    int to, from, n;
    char* data;
} PACKET;

static PACKET wire[PACKETS_MOST];
static int nwire;
static int cur;                 /* the side whose session is called */
static uint64_t rng, seed = 1;
static int lat_us, jitter_us, loss;

static uint64_t rnd(void) {
    rng ^= rng >> 12;
    rng ^= rng << 25;
    rng ^= rng >> 27;
    return rng * 0x2545F4914F6CDD1Dull;
}

static void net_send(GekkoNetAddress* addr, const char* data, int n) {
    PACKET* p;
    if (loss > 0 && (int)(rnd() % 1000) < loss) {
        return;
    }
    if (nwire == PACKETS_MOST) {
        FAIL("the network is full");
        return;
    }
    p = &wire[nwire++];
    p->due = test_net_now_us + lat_us + (jitter_us > 0 ? (long long)(rnd() % (uint64_t)(jitter_us + 1)) : 0);
    p->to = ((const char*)addr->data)[0] - 'A';
    p->from = cur;
    p->n = n;
    p->data = malloc((size_t)n);
    memcpy(p->data, data, (size_t)n);
}

static GekkoNetResult* got[PACKETS_MOST];
static long long got_due[PACKETS_MOST];

/* the packets due, in the order they come */
static GekkoNetResult** net_receive(int* length) {
    int i, j = 0, k = 0;
    for (i = 0; i < nwire; i++) {
        PACKET* p = &wire[i];
        if (p->to == cur && p->due <= test_net_now_us) {
            GekkoNetResult* r = malloc(sizeof *r);
            int at = k++;
            r->addr.data = malloc(1);
            ((char*)r->addr.data)[0] = (char)('A' + p->from);
            r->addr.size = 1;
            r->data = p->data;
            r->data_len = (unsigned)p->n;
            while (at > 0 && got_due[at - 1] > p->due) {
                got[at] = got[at - 1];
                got_due[at] = got_due[at - 1];
                at--;
            }
            got[at] = r;
            got_due[at] = p->due;
        } else {
            wire[j++] = *p;
        }
    }
    nwire = j;
    *length = k;
    return got;
}

static void net_free(void* p) {
    free(p);
}

static GekkoNetAdapter adapter = { net_send, net_receive, net_free };

/* ---- a case and a side ---- */

typedef struct {
    const char* name;
    int lat;                    /* one-way latency, in frames */
    int jitter_us, loss;        /* loss in 1000 */
    int delay[2];
    int fixed;                  /* paced as a front at a fixed rate (net_slow), not as the PC's (net_pace) */
    int ppm[2];                 /* each side's clock this many millionths fast */
    int frames;
    int change_frame[2], change_delay[2];       /* A's delay changes */
} CASE;

typedef struct {
    GekkoSession* s;
    int me, local, delay, change;
    int started, seen;
    long long turn_at, next_at, poll_at, shown_at;
    double debt;
    int ticked;                 /* fixed rate: this frame's pace done */
    int next;                   /* the next frame to show */
    /* the made-up game: its frame and a hash of every frame's inputs, saved and loaded */
    int frame;
    uint64_t hash;
    /* each frame's inputs and hash as last run: have 1, 2 once both inputs are known */
    unsigned char conf[FRAMES_MOST][2 * INPUT_SIZE];
    uint64_t conf_hash[FRAMES_MOST];
    char have[FRAMES_MOST];
    int conf_upto;
    /* each frame shown: the frames then played on a guess, the clock offset (A's), any wait */
    signed char guess[FRAMES_MOST];
    float offset[FRAMES_MOST];
    char stalled[FRAMES_MOST];
    /* from SETTLE on */
    long loads, resim;
    long holds;
    int desyncs, errors;
} SIDE;

static SIDE side[2];

static void error(SIDE* sd, const char* what, int f) {
    if (sd->errors++ == 0) {
        FAIL("side %c: %s (frame %d)", 'A' + sd->me, what, f);
    }
}

static void session_events(SIDE* sd) {
    int n, i;
    GekkoSessionEvent** se = gekko_session_events(sd->s, &n);
    for (i = sd->seen; i < n; i++) {
        if (se[i]->type == GekkoSessionStarted) {
            sd->started = 1;
        } else if (se[i]->type == GekkoDesyncDetected) {
            sd->desyncs++;
        } else if (se[i]->type == GekkoPlayerDisconnected) {
            error(sd, "the other side was dropped", sd->next);
        }
    }
    sd->seen = n;
}

static void input_for(unsigned char* in, int me, int frame) {
    unsigned sample = (unsigned)frame + 1;      /* 0 is the delay's empty input */
    in[0] = (unsigned char)(me + 1);
    in[1] = (unsigned char)sample;
    in[2] = (unsigned char)(sample >> 8);
    in[3] = (unsigned char)mix(seed * 2 + (uint64_t)me, sample);
}

/* which of a side's frames a confirmed input was taken at, -1 for the delay's empty ones */
static int sample_of(const SIDE* sd, int f, int player) {
    const unsigned char* p = sd->conf[f] + player * INPUT_SIZE;
    return (p[1] | p[2] << 8) - 1;
}

/* a frame's turn, as net_play's frame_turn: the local input, the session's update, its events */
static int turn(SIDE* sd, const CASE* c) {
    unsigned char in[INPUT_SIZE];
    GekkoGameEvent** ev;
    int n, i, shown = 0;
    if (sd->me == 0 && sd->started && sd->change < 2 && c->change_frame[sd->change] > 0 &&
        sd->next == c->change_frame[sd->change]) {
        sd->delay = c->change_delay[sd->change++];
        gekko_set_local_delay(sd->s, sd->local, (unsigned char)sd->delay);
    }
    input_for(in, sd->me, sd->next);
    cur = sd->me;
    gekko_add_local_input(sd->s, sd->local, in);
    sd->seen = 0;
    ev = gekko_update_session(sd->s, &n);
    for (i = 0; i < n; i++) {
        GekkoGameEvent* e = ev[i];
        if (e->type == GekkoAdvanceEvent) {
            int f = e->data.adv.frame, k;
            if (f != sd->frame || e->data.adv.input_len != 2 * INPUT_SIZE || f >= FRAMES_MOST - 1) {
                error(sd, "a frame run out of turn", f);
                continue;
            }
            for (k = 0; k < 2 * INPUT_SIZE; k++) {
                sd->hash = mix(sd->hash, (uint64_t)f << 16 | e->data.adv.inputs[k] << 8 | k);
            }
            sd->frame = f + 1;
            /* a frame's last run is the one that stands: one played on a right guess isn't run again */
            if (sd->have[f] == 2 && (memcmp(sd->conf[f], e->data.adv.inputs, 2 * INPUT_SIZE) != 0 ||
                                     sd->conf_hash[f] != sd->hash)) {
                error(sd, "a confirmed frame run again differently", f);
            }
            memcpy(sd->conf[f], e->data.adv.inputs, 2 * INPUT_SIZE);
            sd->conf_hash[f] = sd->hash;
            sd->have[f] = sd->have[f] == 2 || !e->data.adv.predicted ? 2 : 1;
            if (!e->data.adv.predicted && f > sd->conf_upto) {
                /* both inputs known up to here: the frames before stand as last run */
                int g;
                for (g = sd->conf_upto + 1; g < f; g++) {
                    sd->have[g] = 2;
                }
                sd->conf_upto = f;
            }
            if (e->data.adv.rolling_back || e->data.adv.running_ahead) {
                sd->resim += sd->next >= SETTLE;
            } else {
                shown = 1;
                sd->next = f + 1;
            }
        } else if (e->type == GekkoSaveEvent) {
            memcpy(e->data.save.state, &sd->frame, 4);
            memcpy(e->data.save.state + 4, &sd->hash, 8);
            *e->data.save.state_len = 12;
            *e->data.save.checksum = (unsigned)(sd->hash ^ sd->hash >> 32);
            if (e->data.save.frame != sd->frame - 1) {
                error(sd, "a save of another frame", e->data.save.frame);
            }
        } else if (e->type == GekkoLoadEvent) {
            if (e->data.load.state_len != 12) {
                error(sd, "a load of no state", e->data.load.frame);
                continue;
            }
            memcpy(&sd->frame, e->data.load.state, 4);
            memcpy(&sd->hash, e->data.load.state + 4, 8);
            if (sd->frame != e->data.load.frame + 1) {
                error(sd, "a load of another frame", e->data.load.frame);
            }
            sd->loads += sd->next >= SETTLE;
        }
    }
    session_events(sd);
    if (shown) {
        int f = sd->next - 1;
        sd->guess[f] = (signed char)(f - sd->conf_upto);
        sd->shown_at = test_net_now_us;
    } else if (sd->started && sd->next < FRAMES_MOST) {
        sd->stalled[sd->next] = 1;
    }
    return shown;
}

static float ahead(SIDE* sd) {
    float a = gekko_frames_ahead(sd->s);
    return a > 4 ? 4 : a < -4 ? -4 : a;
}

/* when the side's next turn is: net_pace and the PC's pace(), or net_slow at a fixed rate */
static void schedule(SIDE* sd, const CASE* c, int shown) {
    long long now = test_net_now_us;
    double step = FRAME_US / (1 + c->ppm[sd->me] * 1e-6);
    if (!c->fixed) {
        float a = ahead(sd);
        if (!shown) {
            sd->turn_at = now + RETRY_US;
            return;
        }
        step *= 1 + (a >= 0.25f || a <= -0.25f ? 0.025 * a : 0);
        if (sd->next_at == 0 || now > sd->next_at + step * 30) {
            sd->next_at = now;
        }
        sd->turn_at = now > sd->next_at ? now : sd->next_at;
        sd->next_at += (long long)step;
        return;
    }
    if (!shown && now + RETRY_US < sd->next_at) {
        sd->turn_at = now + RETRY_US;
        return;
    }
    while (sd->next_at <= now) {
        sd->next_at += (long long)step;
    }
    sd->turn_at = sd->next_at;
    sd->ticked = 0;
}

/* a fixed rate's frame left out: net_slow added up, a frame left out at each 1 */
static int held(SIDE* sd, const CASE* c) {
    float a;
    double s;
    if (!c->fixed || !sd->started || sd->ticked) {
        return 0;
    }
    sd->ticked = 1;
    a = ahead(sd);
    s = a >= 0.75f || a <= -0.75f ? 0.01 * a : 0;
    s = s > 0 ? s : 0;
    sd->debt = s != 0 ? sd->debt + s : 0;
    if (sd->debt < 1) {
        return 0;
    }
    sd->debt -= 1;
    sd->holds += sd->next >= SETTLE;
    schedule(sd, c, 1);
    return 1;
}

static void run(const CASE* c) {
    static const char* names[2] = { "A", "B" };
    GekkoConfig cfg;
    long long most = (long long)c->frames * FRAME_US * 3;
    int i;
    memset(side, 0, sizeof side);
    memset(&cfg, 0, sizeof cfg);
    cfg.num_players = 2;
    cfg.input_size = INPUT_SIZE;
    cfg.state_size = 16;
    cfg.max_input_prediction_window = WINDOW;
    cfg.desync_detection = true;
    rng = mix(seed, (uint64_t)(c->lat * 131 + c->delay[0] * 17 + c->delay[1] * 5 + c->jitter_us + c->loss)) | 1;
    lat_us = c->lat * FRAME_US;
    jitter_us = c->jitter_us;
    loss = c->loss;
    nwire = 0;
    test_net_now_us = 1000000;
    for (i = 0; i < 2; i++) {
        SIDE* sd = &side[i];
        GekkoNetAddress other;
        other.data = (void*)names[!i];
        other.size = 1;
        sd->me = i;
        sd->delay = c->delay[i];
        sd->conf_upto = -1;
        sd->frame = 0;
        sd->turn_at = test_net_now_us + i * 7000;   /* B starts a little later */
        gekko_create(&sd->s, GekkoGameSession);
        gekko_start(sd->s, &cfg);
        gekko_net_adapter_set(sd->s, &adapter);
        if (i == 0) {
            sd->local = gekko_add_actor(sd->s, GekkoLocalPlayer, NULL);
            gekko_add_actor(sd->s, GekkoRemotePlayer, &other);
        } else {
            gekko_add_actor(sd->s, GekkoRemotePlayer, &other);
            sd->local = gekko_add_actor(sd->s, GekkoLocalPlayer, NULL);
        }
        gekko_set_local_delay(sd->s, sd->local, (unsigned char)sd->delay);
        gekko_set_input_prediction_window(sd->s, WINDOW);
    }
    while (side[0].next < c->frames || side[1].next < c->frames) {
        long long t = side[0].turn_at < side[1].turn_at ? side[0].turn_at : side[1].turn_at;
        for (i = 0; i < 2; i++) {
            if (side[i].started && side[i].poll_at < t) {
                t = side[i].poll_at;
            }
        }
        if (t > most || side[0].errors || side[1].errors) {
            FAIL("%s: stopped at %.1f s, frames %d and %d", c->name, t / 1e6, side[0].next, side[1].next);
            break;
        }
        test_net_now_us = t;
        for (i = 0; i < 2; i++) {
            SIDE* sd = &side[i];
            if (sd->started && sd->poll_at <= t) {
                cur = i;
                gekko_network_poll(sd->s);
                session_events(sd);
                sd->poll_at = t + POLL_US;
            }
        }
        for (i = 0; i < 2; i++) {
            SIDE* sd = &side[i];
            if (sd->turn_at <= t && !held(sd, c)) {
                int was = sd->started, shown = turn(sd, c);
                if (!was && sd->started) {
                    sd->poll_at = t + POLL_US;
                }
                schedule(sd, c, shown);
                if (shown && i == 0) {
                    /* where B's clock is at A's frame: its frame and the part since */
                    SIDE* b = &side[1];
                    double part = (t - b->shown_at) / (double)FRAME_US;
                    part = part > 1 ? 1 : part;
                    sd->offset[sd->next - 1] = (float)((sd->next - 1) - (b->next - 1 + part));
                }
            }
        }
    }
    for (i = 0; i < 2; i++) {
        gekko_destroy(&side[i].s);
    }
    for (i = 0; i < nwire; i++) {
        free(wire[i].data);
    }
    nwire = 0;
}

/* ---- what a run shows ---- */

typedef struct {
    double guess, rb, loads100, lag, stalls;
    long holds;
} STATS;

static void stats(const SIDE* sd, int from, int to, STATS* s) {
    long g = 0, n = 0, lag = 0, ln = 0, st = 0;
    int f;
    for (f = from; f < to; f++) {
        g += sd->guess[f];
        n++;
        st += sd->stalled[f];
        if (side[0].have[f] && sample_of(&side[0], f, sd->me) >= 0) {
            lag += f - sample_of(&side[0], f, sd->me);
            ln++;
        }
    }
    s->guess = n ? (double)g / n : 0;
    s->rb = sd->loads ? (double)sd->resim / sd->loads : 0;
    s->loads100 = 100.0 * sd->loads / (sd->next - SETTLE);
    s->lag = ln ? (double)lag / ln : 0;
    s->stalls = st;
    s->holds = sd->holds;
}

static double mean_offset(int from, int to) {
    double o = 0;
    int f;
    for (f = from; f < to; f++) {
        o += side[0].offset[f];
    }
    return o / (to - from);
}

/* a player's inputs as the sides confirmed them, frames from..to: one taken twice (dup), one never used (drop) */
static void dups(int player, int from, int to, int* dup, int* drop, int* back) {
    int f;
    *dup = *drop = *back = 0;
    for (f = from + 1; f < to; f++) {
        int a = sample_of(&side[0], f - 1, player), b = sample_of(&side[0], f, player);
        if (a < 0 || b < 0) {
            continue;
        }
        if (b == a) {
            ++*dup;
        } else if (b > a + 1) {
            *drop += b - a - 1;
        } else if (b < a) {
            ++*back;
        }
    }
}

/* check 1: both sides confirmed the same inputs and the same state at every frame */
static int agree(const CASE* c) {
    int upto = side[0].conf_upto < side[1].conf_upto ? side[0].conf_upto : side[1].conf_upto, f;
    if (upto < c->frames - 30) {
        FAIL("%s: frames confirmed only up to %d", c->name, upto);
        return 0;
    }
    for (f = 0; f <= upto; f++) {
        if (!side[0].have[f] || !side[1].have[f]) {
            FAIL("%s: frame %d never confirmed", c->name, f);
            return 0;
        }
        if (memcmp(side[0].conf[f], side[1].conf[f], 2 * INPUT_SIZE) != 0 ||
            side[0].conf_hash[f] != side[1].conf_hash[f]) {
            FAIL("%s: the sides differ at frame %d", c->name, f);
            return 0;
        }
    }
    if (side[0].desyncs || side[1].desyncs) {
        FAIL("%s: GekkoNet found a desync", c->name);
        return 0;
    }
    return 1;
}

static void row(const CASE* c, STATS* s, double off) {
    printf("%-14s %2d %2d %2d  | %5.2f %5.2f %5.1f %4.1f %3.0f %3ld | %5.2f %5.2f %5.1f %4.1f %3.0f %3ld | %5.2f\n",
           c->name, c->lat, c->delay[0], c->delay[1], s[0].guess, s[0].rb, s[0].loads100, s[0].lag, s[0].stalls,
           s[0].holds, s[1].guess, s[1].rb, s[1].loads100, s[1].lag, s[1].stalls, s[1].holds, off);
}

static void header(void) {
    printf("%-14s %2s %2s %2s  | %-30s | %-30s | %s\n", "case", "L", "Da", "Db", "A: guess  rb  rb%  lag wt hld",
           "B: guess  rb  rb%  lag wt hld", "A-B");
}

/* check 2: each side's frames on a guess near L - its own delay, whatever the other's */
#define GUESS_LOW 0.0           /* below L - delay */
#define GUESS_HIGH 1.0          /* above it: a packet waits up to a frame for the turn that uses it */

static double grid_b[8][8];

static void grid(void) {
    static const int lats[3] = { 2, 4, 6 };
    static const int delays[5][2] = { { 0, 0 }, { 0, 3 }, { 3, 0 }, { 2, 2 }, { 1, 4 } };
    int l, d, i;
    printf("\nPer-player delay. guess: frames played on a guess, after each frame; rb: frames run again a rollback;\n"
           "rb%%: rollbacks a 100 frames; lag: own input's frames to its use; wt: waits; hld: frames left out;\n"
           "A-B: A's clock ahead of B's (Db - Da in theory). Expected guess: L - own delay (at least 0).\n\n");
    header();
    for (l = 0; l < 3; l++) {
        for (d = 0; d < 5; d++) {
            CASE c;
            STATS s[2];
            double off;
            char name[32];
            memset(&c, 0, sizeof c);
            snprintf(name, sizeof name, "pc %dms", (lats[l] * FRAME_US + 500) / 1000);
            c.name = name;
            c.lat = lats[l];
            c.delay[0] = delays[d][0];
            c.delay[1] = delays[d][1];
            c.frames = 2400;
            run(&c);
            for (i = 0; i < 2; i++) {
                stats(&side[i], SETTLE, c.frames - 10, &s[i]);
            }
            off = mean_offset(SETTLE, c.frames - 10);
            row(&c, s, off);
            agree(&c);
            for (i = 0; i < 2; i++) {
                double want = c.lat - c.delay[i];
                want = want < 0 ? 0 : want;
                if (s[i].guess < want - GUESS_LOW - 0.01 || s[i].guess > want + GUESS_HIGH + 0.01) {
                    FAIL("side %c guesses %.2f frames, not %.0f", 'A' + i, s[i].guess, want);
                }
                if (fabs(s[i].lag - c.delay[i]) > 0.01) {
                    FAIL("side %c's input is used %.2f frames late, not %d", 'A' + i, s[i].lag, c.delay[i]);
                }
            }
            if (fabs(off - (c.delay[1] - c.delay[0])) > 1.0) {
                FAIL("A is %.2f frames ahead of B, not %d", off, c.delay[1] - c.delay[0]);
            }
            grid_b[l][d] = s[1].guess;
        }
        /* the key check: A's delay changes nothing for B */
        if (fabs(grid_b[l][2] - grid_b[l][0]) > 0.25) {
            FAIL("B's guesses at L %d: %.2f with Da 3, %.2f with Da 0", lats[l], grid_b[l][2], grid_b[l][0]);
        }
    }
}

/* the same with a rough network, a fixed rate's pace and a clock off */
static void others(void) {
    static CASE cases[] = {
        { "jitter 8ms", 4, 8000, 0, { 0, 3 }, 0, { 0, 0 }, 2400, { 0, 0 }, { 0, 0 } },
        { "jitter 8ms", 4, 8000, 0, { 3, 0 }, 0, { 0, 0 }, 2400, { 0, 0 }, { 0, 0 } },
        { "loss 3%", 4, 0, 30, { 1, 2 }, 0, { 0, 0 }, 2400, { 0, 0 }, { 0, 0 } },
        { "B +500ppm", 4, 0, 0, { 3, 0 }, 0, { 0, 500 }, 2400, { 0, 0 }, { 0, 0 } },
        { "fixed", 4, 0, 0, { 0, 3 }, 1, { 0, 0 }, 2400, { 0, 0 }, { 0, 0 } },
        { "fixed", 4, 0, 0, { 3, 0 }, 1, { 0, 0 }, 2400, { 0, 0 }, { 0, 0 } },
        { "fixed B +500", 4, 0, 0, { 3, 0 }, 1, { 0, 500 }, 2400, { 0, 0 }, { 0, 0 } },
    };
    int k, i;
    printf("\nThe same on a rougher network, at a fixed rate (net_slow), and with B's clock fast (checked: the\n"
           "sides agree)\n\n");
    header();
    for (k = 0; k < (int)(sizeof cases / sizeof cases[0]); k++) {
        STATS s[2];
        run(&cases[k]);
        for (i = 0; i < 2; i++) {
            stats(&side[i], SETTLE, cases[k].frames - 10, &s[i]);
        }
        row(&cases[k], s, mean_offset(SETTLE, cases[k].frames - 10));
        agree(&cases[k]);
    }
}

/* the mean of v over [from, to) */
static double mean(const float* v, int from, int to) {
    double sum = 0;
    int f;
    for (f = from; f < to; f++) {
        sum += v[f];
    }
    return sum / (to - from);
}

/* frames after `from` till v stays within 0.5 of `level` up to `to` */
static int settled(const float* v, int from, int to, double level) {
    int f, last = from;
    for (f = from; f < to; f++) {
        if (fabs(v[f] - level) > 0.5) {
            last = f + 1;
        }
    }
    return last - from;
}

/* check 3: A's delay changed in the middle, as a game does at a round's start */
#define SETTLE_MOST 300

static void change(void) {
    static float ga[FRAMES_MOST], gb[FRAMES_MOST];
    CASE c = { "change", 4, 0, 0, { 1, 1 }, 0, { 0, 0 }, 3000, { 1000, 2000 }, { 3, 0 } };
    static const int from[3] = { SETTLE, 1000, 2000 }, to[3] = { 1000, 2000, 3000 }, da[3] = { 1, 3, 0 };
    int p, f, upto;
    printf("\nA's delay changed mid-session: 1, then 3 at frame 1000, 0 at frame 2000; B's 1; L 4 (67 ms).\n"
           "guess and A-B: their means over the last 400 frames, the most and least in the 300 after a change;\n"
           "settled: frames till A-B stays within 0.5 of its mean; dup, drop: A's inputs taken twice or dropped\n\n");
    run(&c);
    agree(&c);
    upto = side[0].conf_upto < side[1].conf_upto ? side[0].conf_upto : side[1].conf_upto;
    for (f = 0; f < c.frames; f++) {
        ga[f] = side[0].guess[f];
        gb[f] = side[1].guess[f];
    }
    if (getenv("TEST_NET_DELAY_TRACE") != NULL) {
        /* each frame: A's and B's frames on a guess, A's clock ahead of B's, any wait */
        FILE* t = fopen(getenv("TEST_NET_DELAY_TRACE"), "w");
        for (f = 0; t != NULL && f < c.frames; f++) {
            fprintf(t, "%d %d %d %.2f %d %d\n", f, side[0].guess[f], side[1].guess[f], side[0].offset[f],
                    side[0].stalled[f], side[1].stalled[f]);
        }
        if (t != NULL) {
            fclose(t);
        }
    }
    printf("frames     Da | A guess  most | B guess  most | A-B   least  most settled | waits | dup drop\n");
    for (p = 0; p < 3; p++) {
        double la = mean(ga, to[p] - 400, to[p] - 10), lb = mean(gb, to[p] - 400, to[p] - 10);
        double lo = mean(side[0].offset, to[p] - 400, to[p] - 10), lo_least = 99, lo_most = -99;
        double want_a = c.lat - da[p] < 0 ? 0 : c.lat - da[p], want_b = c.lat - c.delay[1];
        int ma = 0, mb = 0, waits = 0, so = settled(side[0].offset, from[p], to[p] - 10, lo);
        int dup, drop, back;
        for (f = from[p]; f < from[p] + SETTLE_MOST; f++) {
            ma = ga[f] > ma ? (int)ga[f] : ma;
            mb = gb[f] > mb ? (int)gb[f] : mb;
            lo_least = side[0].offset[f] < lo_least ? side[0].offset[f] : lo_least;
            lo_most = side[0].offset[f] > lo_most ? side[0].offset[f] : lo_most;
        }
        for (f = from[p]; f < to[p]; f++) {
            waits += side[0].stalled[f] + side[1].stalled[f];
        }
        dups(0, p ? from[p] - 10 : 1, p ? from[p] + 30 : to[p] - 10, &dup, &drop, &back);
        printf("%4d-%-4d %2d | %7.2f %5d | %7.2f %5d | %5.2f %5.2f %5.2f %7d | %5d | %3d %4d\n", from[p], to[p],
               da[p], la, ma, lb, mb, lo, lo_least, lo_most, so, waits, dup, drop);
        if (la < want_a - 0.01 || la > want_a + 1.01 || lb < want_b - 0.01 || lb > want_b + 1.01) {
            FAIL("frames %d-%d: guesses %.2f and %.2f, not %.0f and %.0f", from[p], to[p], la, lb, want_a, want_b);
        }
        if (fabs(lo - (c.delay[1] - da[p])) > 0.6) {
            FAIL("frames %d-%d: A %.2f frames ahead of B, not %d", from[p], to[p], lo, c.delay[1] - da[p]);
        }
        if (p > 0 && so > SETTLE_MOST) {
            FAIL("frames %d-%d: not settled in %d frames", from[p], to[p], SETTLE_MOST);
        }
        if (waits || ma >= WINDOW || mb >= WINDOW) {
            FAIL("frames %d-%d: a wait for the other side", from[p], to[p]);
        }
        if (back) {
            FAIL("frames %d-%d: A's inputs out of order", from[p], to[p]);
        }
        if (p == 0 && (dup || drop)) {
            FAIL("A's inputs taken twice or dropped with no change");
        }
        if (p == 1 && (dup != 3 - 1 || drop != 0)) {
            FAIL("a delay raised from 1 to 3 took %d inputs twice and dropped %d (should be 2 and 0)", dup, drop);
        }
        if (p == 2 && (dup != 0 || drop != 3)) {
            FAIL("a delay lowered from 3 to 0 took %d inputs twice and dropped %d (should be 0 and 3)", dup, drop);
        }
    }
    {
        int dup, drop, back;
        dups(1, 1, upto, &dup, &drop, &back);
        printf("B's inputs over the run: %d taken twice, %d dropped\n", dup, drop);
        if (dup || drop || back) {
            FAIL("B's inputs changed by A's delay");
        }
    }
}

int main(int argc, char** argv) {
    if (argc > 1) {
        seed = strtoull(argv[1], NULL, 10);
    }
    printf("test_net_delay, seed %llu: frames %d us, polls each %d us, prediction %d\n", (unsigned long long)seed,
           FRAME_US, POLL_US, WINDOW);
    grid();
    others();
    change();
    printf("\n%s\n", failed ? "FAILED" : "all passed");
    return failed;
}
