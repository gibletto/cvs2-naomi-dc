/*
 * net_play.c  Two players over UDP with rollback, on GekkoNet: the game's frames saved, loaded and run again as the
 * session says, only the newest drawn; and GekkoNet's stress session, which goes back and runs frames again each
 * frame, comparing their checksums. Any front end's: it gives its clock, screen and events (NET_FRONT).
 *
 *   cvs2 --host PORT | --join IP:PORT    or cvs2.cfg's net_host / net_join; net_delay (frames of input delay, auto,
 *                                        auto_delay, auto_rollback or 0 to 10: in rollback each side's own),
 *                                        net_delay_most (auto's most, 2),
 *                                        net_prediction (frames played ahead of the other side's input, 8), net_port
 *                                        (the joining side's own, any by default)
 *   CVS2_NET_STRESS=N                    the check: each frame, the last N run again and their checksums compared
 *   CVS2_NET_STRESS_SUMS=N               the check's checksums only each Nth frame's, as a session's health checks
 *   CVS2_NET_LAG=ms,jitter,loss          tests: each packet sent ms late (and up to jitter more), loss in 100 lost
 *   CVS2_NET_HOLD=frame,frames           tests: nothing sent from that frame for that many, so that the other side
 *                                        rolls back over what this side did then
 *   CVS2_NET_DELAY_FIXED=1               tests: delay-based play's delay as set, never raised from the ping (a slow
 *                                        start under qemu-user measures a long one)
 *   CVS2_NET_DELAY_MOST=N                as net_delay_most
 *   CVS2_NET_TEST_DELAYS=d,d,...         tests: rollback's delay at each round's set-up, in turn, in place of auto's
 *   CVS2_NET_SUMS=N                      tests, set alike on both sides: the checksum compared each Nth frame (16)
 *   CVS2_NET_SUM_PARTS=N                 tests, set alike on both sides: delay-based play's checksum hashes main RAM
 *                                        and the names in N parts, one a frame (256: 128 KB of the arcade's)
 *   CVS2_NET_SAVE_ALL=1                  tests: every frame's state kept (else only those a rollback can go back to)
 *   CVS2_NET_SAVES_CHECK=1               tests: a load that finds no state kept stops the program (abort), not the match
 *   CVS2_NET_TEST_UNKEPT=frame           tests: no state kept from that frame on (but the checksums'), to see a load
 *                                        that finds none end the match
 *   CVS2_NET_LOG=file                    each saved frame's checksum (each 16th frame's, 0 for the rest; with full
 *                                        saving, as the frame's own sum is finished, over the 16 frames after it)
 *   CVS2_NET_FRAMES=file                 each call's time (ms), frame shown or 0, frames run again, frames ahead, and
 *                                        the frames shown on a guess at the other side's input
 *   CVS2_NET_POLL_THREAD=1               the polls between frames on a thread of their own (Linux; on CPU
 *                                        CVS2_NET_POLL_CPU), the session behind a lock
 *   CVS2_NET_LIMITED=0                   or cvs2.cfg's net_saving = full: save every frame. By default only frames
 *                                        with both inputs known are saved, and rollback replays from the last one
 *                                        (on some hosts a save costs more than replaying a frame). If either side
 *                                        wants limited saving, both use it
 *
 * Both sides start from the game's defaults, with no saves read or written, and the host's game (the arcade disc, or
 * the Dreamcast's language), unlock, free play, country and clock.
 * Each side plays with its own player 1 controls, the host as player 1; in a test run, with its player's half of the
 * press list.
 *
 * What the other side can send: the handshake's few fixed fields (each checked: a wrong one refuses), each frame's
 * inputs (masked to a player's buttons, their service button, and a coin), and checksums. The handshake agrees keys
 * (X25519, the room code's key mixed in), and every packet after it is encrypted and authenticated
 * (XChaCha20-Poly1305). Nothing it sends is loaded as the game's state or handed to the game's own code to read,
 * and packets from anyone but the other player are dropped before GekkoNet reads them. The game's C runs natively
 * with its RAM at a fixed address, so a peer able to steer the game's own pointers could write the host's memory:
 * that is why only inputs reach it.
 */

#ifdef __linux__
#define _GNU_SOURCE     /* CPU_SET */
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#endif

#include "gekkonet.h"
#include "monocypher.h"
#include "naomi_host.h"
#include "naomi_state.h"
#include "net_play.h"
#include "net_udp.h"
#include "net_code.h"
#include "net_relay.h"
#include "lobby_relay.h"
#include "lobby_turn.h"
#include "game_id.h"

#define INPUT_SIZE 4
#define PROTO 14
#define LATE_MOST 512
#define HELLO_FIELDS 35       /* then a tag (the room code's key's), and the joining side's public key */
#define HELLO_BODY 75
#define HELLO_SIZE 103        /* as long as the welcome, the end zeros */
#define WELCOME_SIZE 103
#define WELCOME_MAC 87
#define READY_SIZE 108
#define READY_MAC 92
#define GO_SIZE 38
#define GO_MAC 22
#define REFUSE_SIZE 14        /* the code and the hello's nonce */
#define TOKEN_SIZE 8
#define SEAL_SIZE 32          /* a packet after the start: the token, its number, then the bytes and their MAC */
#define DELAY_AUTO 255        /* a hello's delay: net_delay = auto */
#define PACKET_MOST 1400        /* net_udp.c's */
#define RATE_LO 50000           /* frame rates in mHz */
#define RATE_HI 65000
#define IMAGE_MOST (256u << 20)
#define DIFFERENT "The two sides run different versions of the game: both need the same release."
#define CLOCK_LO 946684800LL    /* 2000-01-01 */
#define CLOCK_HI 2147483647LL   /* 2038-01-19, the last second a 32-bit time_t holds */
#define START_MOST 60000        /* ms: a session not started by then is over (the other side may unpack first), */
#define SILENT_MOST 10000       /* and one that shows no frame for this long */
/* the service button too: the game stores it in the fighter's input history (Flycast sends it). Only test mode acts
   on it */
#define PLAYER_BITS (JVS_START | JVS_UP | JVS_DOWN | JVS_LEFT | JVS_RIGHT | JVS_B1 | JVS_B2 | JVS_B3 | JVS_B4 | \
                     JVS_B5 | JVS_B6 | JVS_SERVICE)

enum { OFF, HOST, JOIN, STRESS };
enum { M_HELLO = 1, M_WELCOME, M_REFUSE, M_READY = 6, M_GO, M_DATA, M_FIND, M_HERE, M_PUNCH, M_STATS,
       M_SHARE, M_SHARE_GOT };
enum { R_FULL = 1, R_VERSION, R_SETTINGS, R_DATA, R_TERMS, R_CODE, R_MOST = R_CODE };     /* a refusal's reason */
static const char* const reasons[] = {
    "The other side refused.", "That game already has its second player.", DIFFERENT,
    "The other side's settings could not be read.", "The other side doesn't have the version you play.",
    "The two sides' netplay settings don't fit together.",
    "That code is old or not this game's: ask the host for its code again.",
};
#define FIND_SIZE 14            /* M_FIND and M_HERE: the protocol and the game's code */
#define LAN_PORT 7000
#define STUN_DEFAULT "stun.l.google.com:19302"
#define STUN_TRIES 6
static const char magic[4] = { 'C', 'V', 'S', '2' };

static const NET_FRONT* front;
static int role = OFF;
static int cfg_off;         /* --net off: cvs2.cfg's net_host and net_join left alone */
static char link_code[41];  /* from a cvs2://join/CODE link */
static int test;
static unsigned short port, own_port;
static char peer[96];       /* the other side, as "ip:port" */
static int delay = 1, window = 8, stress_n, stress_sums = 1, sums_every = 16, save_all;
static int sum_parts = 256;     /* delay-based play's checksum: main RAM and the names in this many parts, one a frame */
static STATE* unsaved;      /* a frame's state not kept yet: kept at the next frame's start if its input is a guess */
static int unsaved_frame, saves_check, test_unkept;
static int delay_auto;      /* net_delay = auto: the delay from the ping (delay is then the least, 1) */
/* rollback: each side plays with its own delay, which only changes its own rollbacks (GekkoNet's frames ahead count
   each side's delay, so the side with less runs that much ahead). With auto, it's picked again from the ping once
   the ping is known and at each round's set-up, up to delay_most */
static int delay_most = 2;  /* net_delay_most: auto's most (3 on a screen of 120 Hz or more) */
static int delay_lean;      /* auto_delay 1 (up to 6: fewer corrections), auto_rollback -1 (up to 1), auto 0 */
static int round_over = -1; /* the round's over flag at the last turn, -1 not read yet */
static int auto_lower;      /* round set-ups in a row that wanted a lower delay */
static int auto_first;      /* the first pick from the session's own ping is done */
static const char* test_delays; /* CVS2_NET_TEST_DELAYS=d,d,...: each round's pick, in place of the ping's */
static int limited;         /* GekkoNet's limited saving, as both sides agreed */
static int want_limited;    /* this side's wish */
static int lockstep;        /* no rollback: each frame waits for the other side's input (a prediction window of 0) */
static double ping_ms = -1;
static int finding;         /* joining "lan": the first host on this network that answers */
static int other_version;   /* a game or a player on this network runs another version (which, never said) */
static unsigned short lan_port = LAN_PORT;
static unsigned short near_port;   /* a code joined as CODE/PORT: the host's own port, asked for on this network too */

/* the room code: this side's public address, as a STUN server sees the game's socket; and the other side's code
   that a host may be given (net_peer), to open its own router's way first */
static char stun_to[32], code_text[CODE_SIZE], punch_to[32];
static char peer_too[32];   /* the host at another port of its code's address (got_punch), or "" */
static unsigned char stun_id[12];
static int stun_tries;
static double stun_last;
static uint32_t rolling_sum;    /* delay-based play's checksum, as of the last frame run */
static int peer_catches_up; /* the other side makes up the frames it runs late (NET_FRONT's catches_up) */
static uint64_t build;      /* the game's code (port/tools/game_id.py): the same on every host from one tree */
static GekkoSession* gs;
static GekkoNetAdapter* sock;
static int local, booted, started, over;
static int test_desync;     /* CVS2_NET_TEST_DESYNC=frame: left held on this side alone, to test the ending */
static unsigned next;       /* the session's next frame */
static unsigned coin_for = (unsigned)-1;    /* the frame whose input the session took last */
static int coin_left;       /* a coin read on a turn the session took no input from, for the next that it does */
/* and buttons pressed then (not held from before), so a tap in a held frame or a wait comes a frame late, not never.
   Not the lever: a lost frame of it seldom matters, but added to the next it could cancel that one's */
#define PRESS_BITS (JVS_START | JVS_B1 | JVS_B2 | JVS_B3 | JVS_B4 | JVS_B5 | JVS_B6)
static uint32_t press_left, press_given;    /* the presses kept; the buttons in the last input given */
static int test_turn;       /* the last turn was a test run's: its press list has each frame's input, none kept */
static FILE* log_file;
static FILE* frames_file;  /* CVS2_NET_FRAMES */

/* what the host sends: its settings */
static struct {
    uint8_t game, unlock, freeplay, limited, country, match_type;
    int64_t clock;
    uint8_t window, delay;  /* the lower prediction window and the longer delay of the two sides' */
    uint8_t auto_delay;     /* either side's net_delay = auto */
    uint32_t rate;          /* the frame rate both keep, in mHz: the slower side's */
} shared;

/* this side's frame rate in mHz: a front's fixed one, else cvs2.cfg's */
static uint32_t own_rate(void) {
    double hz = front->rate > 0 ? front->rate : config_rate();
    uint32_t r = hz > 0 ? (uint32_t)(hz * 1000.0 + 0.5) : 59940;
    return r < RATE_LO ? RATE_LO : r > RATE_HI ? RATE_HI : r;
}

/* delay-based play on a side whose display's fixed rate is faster than the agreed one: it leaves a frame out now and
   then, so the other side's input comes at any point of its frame, a frame later at most: one frame more */
static int rate_slack(void) {
    const char* e = getenv("CVS2_NET_DELAY_FIXED");
    return shared.window == 0 && front->rate > 0 && own_rate() > shared.rate && (e == NULL || atoi(e) != 1);
}

/* the least delay from the ping. Delay-based: the other side's input in before its frame, with 4 ms to spare and 8
   more for a packet that comes late (Wi-Fi's often do), as each one late pauses both sides; none on a LAN, where
   net_delay decides. Rollback: each side's own (auto_delay). */
static int ping_delay(void) {
    double frame_ms = 1000000.0 / (shared.rate ? shared.rate : 59940), trip = ping_ms / 2 + 4;
    int d;
    if (ping_ms < 0) {
        return 0;
    }
    if (shared.window == 0) {
        const char* e = getenv("CVS2_NET_DELAY_FIXED");
        if (trip <= frame_ms / 2 || (e != NULL && atoi(e) == 1)) {
            return rate_slack();
        }
        d = (int)((trip + 8) / frame_ms) + 1 + rate_slack();
        return d > 10 ? 10 : d;
    }
    return 0;   /* rollback: each side's own (auto_delay) */
}

/* net_delay = auto in rollback: enough frames for the other side's input to come in before its frame (the trip of a
   ping a spread worse than usual, and 4 ms to spare), from 1 to delay_most; what's past that is rolled back */
static int auto_delay(double ping, double spread) {
    double frame_ms = 1000000.0 / (shared.rate ? shared.rate : 59940);
    int d = (int)(((ping + spread) / 2 + 4) / frame_ms) + 1;
    return d > delay_most ? delay_most : d < 1 ? 1 : d;
}

/* auto's pings: GekkoNet's last, each quarter second from 2 s in (before that, the two sides are starting up), the
   last 16 s of them. GekkoNet's own average is of its last 10, well under a second */
#define PINGS 64
static uint16_t pings[PINGS];
static unsigned pings_n, pings_at = (unsigned)-1;

static void ping_take(void) {
    GekkoNetworkStats ns;
    if (next < 120 || next % 15 != 0 || next == pings_at) {
        return;
    }
    pings_at = next;
    gekko_network_stats(gs, local == 0 ? 1 : 0, &ns);
    if (ns.last_ping > 0) {
        pings[pings_n++ % PINGS] = (uint16_t)(ns.last_ping < 65535 ? ns.last_ping : 65535);
    }
}

static int ping_order(const void* a, const void* b) {
    return (int)*(const uint16_t*)a - (int)*(const uint16_t*)b;
}

/* the middle one of the pings kept, and how far they stray from it on average; 0 with too few */
static int ping_spread(double* ping, double* spread) {
    uint16_t s[PINGS];
    unsigned n = pings_n < PINGS ? pings_n : PINGS, i;
    double sum = 0;
    if (n < 16) {
        return 0;
    }
    memcpy(s, pings, n * sizeof s[0]);
    qsort(s, n, sizeof s[0], ping_order);
    *ping = s[n / 2];
    for (i = 0; i < n; i++) {
        sum += s[i] > *ping ? s[i] - *ping : *ping - s[i];
    }
    *spread = sum / n;
    return 1;
}

/* the handshake. The host gives each hello a cookie, a keyed hash of its address and fields, and keeps nothing; a
   ready that carries the cookie back can only come from a side that got the welcome at that address. The cookie is
   then the session's token, at the front of every packet after the start, so no one off the path can send as the
   other side. */
static int welcomed, ready, go;
static char refused[256];
/* a refusal we can't verify (from an older release or another build): anyone could fake it, so it only counts if
   no real welcome arrives within 3 s */
static char refused_maybe[256];
static double refused_maybe_at;
static unsigned char key[16];      /* the host's, for its cookies */
static unsigned char nonce[8];      /* the joining side's, which the welcome echoes */
static unsigned char token[TOKEN_SIZE];
static int have_token;
static uint32_t time_base;          /* the hello's time from here, not from the machine's start */
static uint32_t welcome_time;       /* the welcomed hello's, which the ready repeats */
static uint64_t room_key;           /* this side's code's: new each run */
static uint64_t join_key;           /* the code joined's, 0 when joining by address or on the LAN */
static unsigned char own_secret[32], own_public[32];    /* X25519, new each run */
typedef struct {
    unsigned char hj[32], jh[32], mac_hj[32], mac_jh[32];  /* host to joining side and back: packets, handshake */
} KEYS;
static KEYS keys;                   /* the session's */
static uint64_t seq_out, seq_top, seq_seen;     /* the numbers sent, and the newest and the 64 before it got */
static int seq_any;
static int relayed;                 /* the host's game through a relay (net_relay) */
static char lane_at[64], lane_ticket[TWAY_LOGIN];     /* the lobby's relay for the next session, or "" */
static int laned;                   /* both sides through it */
static int way_lost;                /* net_start ended as the TURN service failed */
static int turned;                  /* it's a TURN service: laned is set too */
static int lane_said;
static int open_door;               /* net_open = on: a hello from the internet needs no key */
static double session_at, shown_at; /* for the watchdog */
static double started_at;           /* holds in the first seconds are the two sides starting, not counted */
static int stop_newest = -1;        /* the other side's newest input's frame, and when it came */
static double stop_since;

/* what the two sides agree from a hello */
typedef struct {
    uint8_t limited, catches_up, window, delay, auto_delay;
    uint32_t rate;
} TERMS;

/* after the start: each side's data (game_data_id), sent until each has the other's */
#define DATA_SIZE 14
#define STATS_SIZE 7            /* and each side's delay and rollback, twice a second, for the players to see */
#define STATS_EACH 500
#define LEAVE_MS 450
static uint64_t data_mine, data_theirs;
static int data_have, data_acked, data_owed, data_agreed;
static double data_last;
static int back_now, back_most;     /* frames shown on a guess: the most in this half second, and in the last */
static int their_delay = -1, their_back = -1;
static double stats_last;
static char over_text[160];

/* net_share's pieces: a slot and a number, which counts the slot's pieces, then the bytes. The other side answers with
   the slot and the number. One goes out every SHARE_EACH ms at most, and one never answered is given up */
#define SHARE_HEAD 7
#define SHARE_EACH 60
#define SHARE_AGAIN 250
#define SHARE_TRIES 60
static struct {
    unsigned char out[SHARE_MOST], in[SHARE_MOST];
    int out_size, in_size, tries, fresh;
    unsigned char out_no, in_no;
    double sent;
} shares[SHARE_SLOTS];
static double share_last;
static int share_begun;

static struct {
    unsigned frames, resim, loads, saves, desyncs, sent, lost, stalls, sums, sums_new;
    unsigned holds, cut;    /* the other side's input late 0.1 s or more; packets a test's cut dropped */
    unsigned delay_changes; /* auto's */
    unsigned stops;         /* rollback: the other side's new inputs 3 frames or more apart */
    double stop_most;
    double guess_sum;               /* rollback: frames shown on a guess at the other side's input */
    unsigned guess_n, guess_most;
    double hold_at, hold_most;
    double first_ms, last_ms;       /* the session's first frame shown and its last */
    int first_desync, saved_top;
    double save_ms, load_ms, resim_ms, save_most, load_most, sum_ms, sum_most, sum_new_ms, sum_new_most, sum_first;
    double step_ms, step_most;      /* the later checksums' shares at each save */
    unsigned saves_left, saves_late;    /* states not kept (the next frame's inputs known), kept at the next frame */
    double late_ms, late_most;
    double ahead_sum, ahead_most, behind_most;
    unsigned ahead_n;
    double own_ms, update_ms, poll_ms;  /* a frame's time outside the game's frames (they present); the update; polls */
    unsigned turns, polls;
    double send_ms, read_ms, seal_ms;   /* the socket's sends and reads (each read until none is left), the crypto */
    unsigned sends, reads, got;
    double lock_ms;                     /* the game's thread's waits for the poll thread's lock */
    unsigned lock_waits;
    NET_UDP_COUNTS calls_at;            /* the socket's calls when the session started */
} st = { .first_desync = -1, .saved_top = -2 };

static double now_ms(void) {
    return front->now_ms();
}

/* the frame being run, while it runs for the first time; a kept one's mark is made at the end of its work */
static int running = -1;
static int ahead_on = 1;    /* CVS2_NET_AHEAD=0: made at the save instead */

/* CVS2_NET_POLL_THREAD=1: the polls between frames on a thread of their own. The game's thread holds the session's
   lock for its own calls, but not while a frame runs (it presents, and the polls ask then); the lock passes on its
   priority, so a poll it waits for finishes at the game's */
#ifdef __linux__
static int poll_thread;
static pthread_mutex_t gk;
static pthread_cond_t poll_cv = PTHREAD_COND_INITIALIZER;
static pthread_t poller;
static int poll_cpu = -1, poll_asked, poll_stop, poll_made;
#endif

static void poll_begin(void);
static void poll_end(void);

static void gk_take(void) {
#ifdef __linux__
    if (poll_thread && pthread_mutex_trylock(&gk) != 0) {
        double t = now_ms();
        pthread_mutex_lock(&gk);
        st.lock_ms += now_ms() - t;
        st.lock_waits++;
    }
#endif
}

static void gk_give(void) {
#ifdef __linux__
    if (poll_thread) {
        pthread_mutex_unlock(&gk);
    }
#endif
}

static void put32(unsigned char* p, uint32_t v) {
    p[0] = (unsigned char)v, p[1] = (unsigned char)(v >> 8), p[2] = (unsigned char)(v >> 16), p[3] = (unsigned char)(v >> 24);
}

static uint32_t get32(const unsigned char* p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put64(unsigned char* p, uint64_t v) {
    put32(p, (uint32_t)v);
    put32(p + 4, (uint32_t)(v >> 32));
}

static uint64_t get64(const unsigned char* p) {
    return get32(p) | (uint64_t)get32(p + 4) << 32;
}

/* ---- the packets, sent late or lost for tests ---- */

static double lag, jitter, loss;
static double cut_every, cut_for, cut_from;   /* CVS2_NET_CUT: a lag switch's silences */
static unsigned hold_at, hold_for, adv_frame;   /* CVS2_NET_HOLD, and the last frame run */
static struct {
    double due;
    GekkoNetAddress to;
    char* data;
    int n;
} late[LATE_MOST];
static int nlate;
static uint32_t rng = 0x9E3779B9u;

static double rnd(void) {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return (double)(rng & 0xFFFFFF) / 16777216.0;
}

static void send_now(GekkoNetAddress* to, const char* data, int n) {
    double t = now_ms();
    sock->send_data(to, data, n);
    st.send_ms += now_ms() - t;
    st.sends++;
}

static void flush_late(void) {
    double t = now_ms();
    int i = 0;
    while (i < nlate) {
        if (late[i].due <= t) {
            send_now(&late[i].to, late[i].data, late[i].n);
            free(late[i].to.data);
            free(late[i].data);
            late[i] = late[--nlate];
        } else {
            i++;
        }
    }
}

static void shim_send(GekkoNetAddress* to, const char* data, int n) {
    st.sent++;
    if (hold_for > 0 && adv_frame >= hold_at && adv_frame < hold_at + hold_for) {
        st.cut++;
        return;
    }
    if (cut_every > 0 && started) {
        double t = now_ms();
        cut_from = cut_from == 0 ? t + cut_every : cut_from;
        if (t >= cut_from + cut_for) {
            cut_from += cut_every;
        }
        if (t >= cut_from) {
            st.cut++;
            return;
        }
    }
    if (loss > 0 && rnd() * 100 < loss) {
        st.lost++;
        return;
    }
    if ((lag <= 0 && jitter <= 0) || nlate == LATE_MOST) {
        send_now(to, data, n);
        return;
    }
    late[nlate].due = now_ms() + lag + rnd() * jitter;
    late[nlate].to.size = to->size;
    late[nlate].to.data = malloc(to->size);
    late[nlate].data = malloc((size_t)n);
    late[nlate].n = n;
    if (late[nlate].to.data == NULL || late[nlate].data == NULL) {
        free(late[nlate].to.data);
        free(late[nlate].data);
        send_now(to, data, n);
        return;
    }
    memcpy(late[nlate].to.data, to->data, to->size);
    memcpy(late[nlate].data, data, (size_t)n);
    nlate++;
    flush_late();
}

static void send_to(const char* addr, const unsigned char* p, int n) {
    GekkoNetAddress a;
    a.data = (void*)addr;
    a.size = (unsigned)strlen(addr);
    shim_send(&a, (const char*)p, n);
}

static int header(unsigned char* p, int type) {
    memcpy(p, magic, 4);
    p[4] = (unsigned char)type;
    return 5;
}

/* answers to anyone not yet the peer: four a second to one address, and for refusals twenty a second in all, so that
   spoofed packets can't turn the game into a flood. Welcomes and LAN answers have no cap in all (each is no longer
   than its question, and the host keeps nothing), so a flood can't keep a real one out. */
typedef struct {
    struct {
        char at[24];
        double last;
    } seen[16];
    double second;
    int in_second, most;
} ANSWERS;

static ANSWERS welcomes = { .most = 0 }, refusals = { .most = 20 }, heres = { .most = 0 };

static int answer_ok(ANSWERS* a, const char* to) {
    double t = now_ms();
    int i, old = 0;
    if (t - a->second >= 1000) {
        a->second = t;
        a->in_second = 0;
    }
    if (a->most > 0 && a->in_second >= a->most) {
        return 0;
    }
    for (i = 0; i < 16 && strcmp(a->seen[i].at, to) != 0; i++) {
        old = a->seen[i].last < a->seen[old].last ? i : old;
    }
    if (i < 16 && t - a->seen[i].last < 250) {
        return 0;
    }
    i = i < 16 ? i : old;
    snprintf(a->seen[i].at, sizeof a->seen[i].at, "%s", to);
    a->seen[i].last = t;
    a->in_second++;
    return 1;
}

/* a reason's code and the hello's nonce (zeros if it had none): the words are each side's own */
static void refuse(const char* to, int why, const unsigned char* hello, int n) {
    static int logged;
    unsigned char p[REFUSE_SIZE];
    if (n < REFUSE_SIZE || !answer_ok(&refusals, to)) {    /* no answer larger than the question */
        return;
    }
    p[header(p, M_REFUSE)] = (unsigned char)why;
    memset(p + 6, 0, 8);
    if (hello != NULL && n >= HELLO_FIELDS) {
        memcpy(p + 6, hello + 27, 8);
    }
    send_to(to, p, REFUSE_SIZE);
    if (logged++ < 20) {
        host_log("netplay: %s refused: %s", to, reasons[why]);
    }
}

/* SipHash-2-4 */
static uint64_t rotl(uint64_t x, int b) {
    return x << b | x >> (64 - b);
}

static void sip_rounds(uint64_t v[4], int n) {
    while (n-- > 0) {
        v[0] += v[1], v[1] = rotl(v[1], 13), v[1] ^= v[0], v[0] = rotl(v[0], 32);
        v[2] += v[3], v[3] = rotl(v[3], 16), v[3] ^= v[2];
        v[0] += v[3], v[3] = rotl(v[3], 21), v[3] ^= v[0];
        v[2] += v[1], v[1] = rotl(v[1], 17), v[1] ^= v[2], v[2] = rotl(v[2], 32);
    }
}

static uint64_t siphash(const unsigned char k[16], const unsigned char* in, size_t n) {
    uint64_t k0 = get64(k), k1 = get64(k + 8), m = (uint64_t)n << 56;
    uint64_t v[4];
    size_t i;
    v[0] = 0x736F6D6570736575ULL ^ k0, v[1] = 0x646F72616E646F6DULL ^ k1;
    v[2] = 0x6C7967656E657261ULL ^ k0, v[3] = 0x7465646279746573ULL ^ k1;
    for (i = 0; i + 8 <= n; i += 8) {
        uint64_t w = get64(in + i);
        v[3] ^= w, sip_rounds(v, 2), v[0] ^= w;
    }
    for (; i < n; i++) {
        m |= (uint64_t)in[i] << 8 * (i & 7);
    }
    v[3] ^= m, sip_rounds(v, 2), v[0] ^= m;
    v[2] ^= 0xFF, sip_rounds(v, 4);
    return v[0] ^ v[1] ^ v[2] ^ v[3];
}

/* the host's cookie for a hello (or the ready that repeats it) from this address; its first byte never 'M', so a
   packet the token starts is never read as a handshake one */
static uint64_t cookie(const char* from, const unsigned char* hello) {
    unsigned char b[64 + HELLO_BODY];
    size_t n = strlen(from);
    uint64_t c;
    n = n < 64 ? n : 64;
    memcpy(b, from, n);
    memcpy(b + n, hello + 5, HELLO_BODY - 5);
    c = siphash(key, b, n + HELLO_BODY - 5);
    return (c & 0xFF) == (unsigned char)magic[0] ? c ^ 1 : c;
}

/* a hello's tag: its fields and public key, hashed under the room code's key (0 for none) */
static void hello_tag(unsigned char out[8], const unsigned char* p, uint64_t k) {
    unsigned char b[HELLO_FIELDS - 5 + 32], kb[8];
    put64(kb, k);
    memcpy(b, p + 5, HELLO_FIELDS - 5);
    memcpy(b + HELLO_FIELDS - 5, p + 43, 32);
    crypto_blake2b_keyed(out, 8, kb, 8, b, sizeof b);
}

static int tag_is(const unsigned char* p, uint64_t k) {
    unsigned char t[8];
    hello_tag(t, p, k);
    return memcmp(t, p + 35, 8) == 0;
}

/* the session's keys from this side's secret and the other's public key, the room code's key mixed in: 0 for a
   public key that gives no secret (a low-order point) */
static int keys_make(KEYS* k, const unsigned char host_public[32], const unsigned char join_public[32], uint64_t code) {
    unsigned char shared_key[32], b[4 + 96], kb[8], out[64], zero[32] = { 0 };
    crypto_x25519(shared_key, own_secret, role == HOST ? join_public : host_public);
    if (crypto_verify32(shared_key, zero) == 0) {
        return 0;
    }
    put64(kb, code);
    memcpy(b + 4, shared_key, 32);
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
    crypto_wipe(shared_key, sizeof shared_key);
    crypto_wipe(b, sizeof b);
    crypto_wipe(out, sizeof out);
    return 1;
}

/* a handshake packet's MAC, its last 16 bytes, over the n before them */
static void mac_put(unsigned char* p, int n, const unsigned char k[32]) {
    crypto_blake2b_keyed(p + n, 16, k, 32, p, (size_t)n);
}

static int mac_ok(const unsigned char* p, int n, const unsigned char k[32]) {
    unsigned char m[16];
    crypto_blake2b_keyed(m, 16, k, 32, p, (size_t)n);
    return crypto_verify16(m, p + n) == 0;
}

/* a packet after the start: the token and its number in the clear (and authenticated), the bytes encrypted */
static void seal_send(GekkoNetAddress* to, const unsigned char* data, int n) {
    unsigned char b[PACKET_MOST], nonce24[24] = { 0 };
    double t;
    if (n <= 0 || n > PACKET_MOST - SEAL_SIZE) {
        return;
    }
    memcpy(b, token, TOKEN_SIZE);
    put64(b + TOKEN_SIZE, seq_out);
    put64(nonce24, seq_out++);
    t = now_ms();
    crypto_aead_lock(b + 16, b + 16 + n, role == HOST ? keys.hj : keys.jh, nonce24, b, 16, data, (size_t)n);
    st.seal_ms += now_ms() - t;
    shim_send(to, (const char*)b, n + SEAL_SIZE);
}

static void seal_to(const char* addr, const unsigned char* data, int n) {
    GekkoNetAddress a;
    a.data = (void*)addr;
    a.size = (unsigned)strlen(addr);
    seal_send(&a, data, n);
}

/* the bytes of a sealed packet into out (as large as p): their size, or -1 for a forged, damaged or repeated one */
static int seal_open(unsigned char* out, const unsigned char* p, int n) {
    unsigned char nonce24[24] = { 0 };
    int size = n - SEAL_SIZE, ok;
    uint64_t s;
    double t;
    if (size <= 0) {
        return -1;
    }
    s = get64(p + TOKEN_SIZE);
    if (seq_any && s <= seq_top && (seq_top - s >= 64 || (seq_seen >> (seq_top - s) & 1))) {
        return -1;
    }
    put64(nonce24, s);
    t = now_ms();
    ok = crypto_aead_unlock(out, p + 16 + size, role == HOST ? keys.jh : keys.hj, nonce24, p, 16, p + 16,
                            (size_t)size) == 0;
    st.seal_ms += now_ms() - t;
    if (!ok) {
        return -1;
    }
    if (!seq_any || s > seq_top) {
        seq_seen = !seq_any || s - seq_top >= 64 ? 1 : seq_seen << (s - seq_top) | 1;
        seq_top = s;
        seq_any = 1;
    } else {
        seq_seen |= 1ULL << (seq_top - s);
    }
    return size;
}

/* "a.b.c.d:port"'s address, 0 if none */
static uint32_t text_ip(const char* text) {
    unsigned a, b, c, d;
    if (sscanf(text, "%u.%u.%u.%u", &a, &b, &c, &d) != 4 || (a | b | c | d) > 255) {
        return 0;
    }
    return a << 24 | b << 16 | c << 8 | d;
}

/* each side's executable's place, where a number in the state may be a pointer there (state_checksum) */
static int put_image(unsigned char* p) {
    uint32_t lo, hi;
    state_image(&lo, &hi);
    put32(p, lo);
    put32(p + 4, hi);
    return 8;
}

static int got_image(const unsigned char* p) {
    uint32_t lo = get32(p), hi = get32(p + 4);
    if (hi < lo || hi - lo > IMAGE_MOST) {
        return 0;
    }
    state_peer_image(lo, hi);
    return 1;
}

/* the hello, or the ready that repeats it: protocol and game, the joining side's settings, its time (for the ping)
   and its nonce */
static void hello_make(unsigned char* p, int type, uint32_t time) {
    int k = header(p, type);
    p[k++] = PROTO;
    put64(p + k, build), k += 8;
    p[k++] = (unsigned char)want_limited;
    p[k++] = front->catches_up != 0;
    p[k++] = (unsigned char)window;
    p[k++] = (unsigned char)(delay_auto ? DELAY_AUTO : delay);
    put32(p + k, own_rate()), k += 4;
    p[k++] = (unsigned char)lockstep;
    put32(p + k, time), k += 4;
    memcpy(p + k, nonce, 8);
    memcpy(p + 43, own_public, 32);
    hello_tag(p + 35, p, join_key);
    memset(p + HELLO_BODY, 0, HELLO_SIZE - HELLO_BODY);
}

/* a hello's settings, checked, and what both sides then play with: the lower window (0, delay-based, if either side
   can't roll back), the longer delay (an auto side's least is 1), the slower frame rate */
static int hello_terms(const unsigned char* p, TERMS* t) {
    uint32_t rate = get32(p + 18);
    int theirs = p[17] == DELAY_AUTO ? 1 : p[17];
    if (p[14] > 1 || p[15] > 1 || p[16] > 16 || theirs > 10 || rate < RATE_LO || rate > RATE_HI || p[22] > 1) {
        return 0;
    }
    t->limited = (uint8_t)(want_limited || p[14]);
    t->catches_up = p[15];
    t->window = (uint8_t)(p[22] || lockstep ? 0 : p[16] < window ? p[16] : window);
    t->delay = (uint8_t)(theirs > delay ? theirs : delay);
    t->auto_delay = (uint8_t)(p[17] == DELAY_AUTO || delay_auto);
    t->rate = rate < own_rate() ? rate : own_rate();
    return 1;
}

static void welcome(const char* to, const unsigned char* h, const TERMS* t, uint64_t code) {
    unsigned char p[WELCOME_SIZE];
    KEYS k;
    int n = header(p, M_WELCOME);
    if (!keys_make(&k, own_public, h + 43, code)) {
        return;
    }
    p[n++] = PROTO;
    put64(p + n, build), n += 8;
    p[n++] = shared.game, p[n++] = (uint8_t)(shared.unlock | shared.match_type << 1);
    p[n++] = shared.freeplay;
    put64(p + n, (uint64_t)shared.clock), n += 8;
    p[n++] = t->limited;
    p[n++] = front->catches_up != 0;
    p[n++] = t->window;
    p[n++] = t->delay;
    put32(p + n, t->rate), n += 4;
    memcpy(p + n, h + 23, 4), n += 4;     /* the hello's time */
    p[n++] = shared.country;
    memcpy(p + n, h + 27, 8), n += 8;     /* its nonce */
    put64(p + n, cookie(to, h)), n += 8;
    p[n++] = t->auto_delay;
    memcpy(p + n, own_public, 32), n += 32;
    mac_put(p, n, k.mac_hj);
    crypto_wipe(&k, sizeof k);
    send_to(to, p, WELCOME_SIZE);
}

/* a GAME_, for the player */
static const char* game_name(int game) {
    static const char* const names[GAMES] = { "the arcade's GDL-0007A", "the arcade's GDL-0008",
                                              "the Dreamcast version in Japanese",
                                              "the Dreamcast version in English (patch 1.2)" };
    return game >= 0 && game < GAMES ? names[game] : "another game";
}

static void refuse_maybe(const char* why) {
    if (refused_maybe[0] == 0) {
        snprintf(refused_maybe, sizeof refused_maybe, "%s", why);
        refused_maybe_at = now_ms();
    }
}

/* the host's settings, each checked, and none past this side's own */
static void got_welcome(const unsigned char* p, int n) {
    int64_t clock;
    uint32_t rate;
    if (n != WELCOME_SIZE || p[5] != PROTO || get64(p + 6) != build) {
        refuse_maybe(DIFFERENT);
        return;
    }
    if (memcmp(p + 38, nonce, 8) != 0 || !keys_make(&keys, p + 55, own_public, join_key) ||
        !mac_ok(p, WELCOME_MAC, keys.mac_hj)) {
        return;     /* no answer to this side's hello, or not from a host that has its code */
    }
    clock = (int64_t)get64(p + 17);
    rate = get32(p + 29);
    if (p[14] >= GAMES || p[15] > 5 || p[16] > 1 || p[25] > 1 || p[26] > 1 || clock < CLOCK_LO || clock > CLOCK_HI ||
        p[27] > 16 || p[28] > 10 || p[37] > HOST_COUNTRY_AUSTRALIA || p[54] > 1 || rate < RATE_LO || rate > RATE_HI) {
        snprintf(refused, sizeof refused, "The host's settings could not be read.");
        return;
    }
    if (p[27] > window || p[28] < delay || rate > own_rate() || p[25] < want_limited) {
        snprintf(refused, sizeof refused, "%s", reasons[R_TERMS]);
        refuse(peer, R_TERMS, NULL, REFUSE_SIZE);
        return;
    }
    shared.game = p[14], shared.unlock = p[15] & 1, shared.match_type = p[15] >> 1;
    shared.freeplay = p[16], shared.limited = p[25];
    shared.clock = clock;
    peer_catches_up = p[26];
    shared.window = p[27], shared.delay = p[28], shared.rate = rate;
    shared.country = p[37];
    shared.auto_delay = p[54];
    welcome_time = get32(p + 33);
    ping_ms = (double)((uint32_t)now_ms() + time_base - welcome_time);
    if (!game_take(shared.game)) {
        snprintf(refused, sizeof refused, "The host plays %s, whose data isn't here.", game_name(shared.game));
        refuse(peer, R_DATA, NULL, REFUSE_SIZE);
        return;
    }
    memcpy(token, p + 46, TOKEN_SIZE);
    have_token = 1;
    welcomed = 1;
}

/* this network: a private address (a carrier's NAT's 100.64/10 only where this host has one), or one on this host's
   networks (a VPN's too) */
static int nearby(const char* from) {
    uint32_t ip = text_ip(from);
    return (code_private(ip) && (ip & 0xFFC00000u) != 0x64400000u) || net_udp_on_link(ip);
}

/* another version on this network: shown once, without which; the address only in the log */
static void other_seen(const char* from, const char* what) {
    static char last[64];
    static int logged;
    other_version = 1;
    if (strcmp(last, from) != 0 && logged++ < 5) {
        snprintf(last, sizeof last, "%s", from);
        host_log("netplay: %s at %s runs another version", what, from);
    }
}

/* the key a hello's (or a ready's) tag was made with: the host's code's, or none from this network or with
   net_open = on. 0 for any other: asked first, so that a stranger learns nothing more of the host (n: its size) */
static int hello_key(const char* from, const unsigned char* p, int n, uint64_t* k) {
    if (n < HELLO_BODY) {
        return 0;
    }
    if (tag_is(p, room_key)) {
        *k = room_key;
        return 1;
    }
    *k = 0;
    return (open_door || nearby(from)) && tag_is(p, 0);
}

/* the host: a ready with the cookie its hello got. The first takes the second player's place; another from it asks
   for the go again (the first was lost). */
static void got_ready(const char* from, const unsigned char* p, int n) {
    unsigned char g[GO_SIZE];
    TERMS t;
    uint64_t code;
    int k;
    if (n != READY_SIZE || p[5] != PROTO || get64(p + 6) != build || get64(p + 75) != cookie(from, p) || p[83] > 10) {
        return;
    }
    if (ready && strcmp(peer, from) != 0) {
        refuse(from, R_FULL, p, n);
        return;
    }
    if (ready ? !mac_ok(p, READY_MAC, keys.mac_jh) : !hello_key(from, p, n, &code)) {
        return;
    }
    if (!ready) {
        KEYS kk;
        if (!hello_terms(p, &t) || !keys_make(&kk, own_public, p + 43, code) || !mac_ok(p, READY_MAC, kk.mac_jh) ||
            !got_image(p + 84)) {
            return;
        }
        keys = kk;
        shared.limited = t.limited, shared.window = t.window, shared.rate = t.rate, shared.auto_delay = t.auto_delay;
        shared.delay = p[83] > t.delay ? p[83] : t.delay;   /* the joining side's, from the ping */
        if (rate_slack() && shared.delay < 10) {
            shared.delay++;
        }
        peer_catches_up = t.catches_up;
        memcpy(token, p + 75, TOKEN_SIZE);
        have_token = 1;
        snprintf(peer, sizeof peer, "%s", from);
        ready = 1;
        host_log("netplay: %s joins", relayed ? "the other player, through the relay," : from);
        if (relayed) {
            relay_lock(peer);
        }
    }
    k = header(g, M_GO);
    memcpy(g + k, token, TOKEN_SIZE), k += TOKEN_SIZE;
    k += put_image(g + k);
    g[k++] = shared.delay;
    mac_put(g, k, keys.mac_hj);
    send_to(peer, g, GO_SIZE);
}

/* the joining side: a punch from the host's address but not its code's port. Some routers give each address they send to
   a port of its own, and then the code's port, which the STUN server saw, leads nowhere. Nothing is sent for it: every
   other hello goes there instead, and only a welcome made with the code's key makes it the host's place */
static void got_punch(const char* from, int n) {
    if (n != 5 || welcomed || relayed || laned || text_ip(from) == 0 || text_ip(from) != text_ip(peer) ||
        strlen(from) >= sizeof peer_too) {
        return;
    }
    if (peer_too[0] == 0) {
        host_log("netplay: the other side's router uses another port for this side: trying that one too");
    }
    snprintf(peer_too, sizeof peer_too, "%s", from);
}

/* a handshake packet, on either side; GekkoNet's are passed on */
static void handle(const GekkoNetResult* r) {
    const unsigned char* p = r->data;
    int n = (int)r->data_len;
    char from[64];
    snprintf(from, sizeof from, "%.*s", (int)r->addr.size, (const char*)r->addr.data);
    if (role == HOST && p[4] == M_FIND) {
        /* a player on this network looking for a game: answered as long as it has no second player, only from a
           private address or one on this host's networks (a VPN's too), as often as a refusal at most; the answer
           is no larger than the question */
        if (n == FIND_SIZE && !ready && nearby(from)) {
            unsigned char h[FIND_SIZE];
            int k = header(h, M_HERE), same = p[5] == PROTO && get64(p + 6) == build;
            if (!same) {
                other_seen(from, "a player looking for a game");
            }
            if (answer_ok(&heres, from)) {
                /* to another version, an answer that says only that: no protocol, no code */
                h[k++] = same ? PROTO : 0;
                put64(h + k, same ? build : 0);
                send_to(from, h, FIND_SIZE);
            }
        }
        return;
    }
    if (role == JOIN && finding && p[4] == M_HERE) {
        if (n == FIND_SIZE && p[5] == PROTO && get64(p + 6) == build && nearby(from)) {
            snprintf(peer, sizeof peer, "%s", from);
            finding = 0;
            host_log("netplay: a game found on this network at %s", from);
        } else if (n == FIND_SIZE && p[5] == 0 && get64(p + 6) == 0 && nearby(from)) {
            other_seen(from, "a game");
        }
        return;
    }
    if (role == HOST) {
        TERMS t;
        uint64_t code;
        if (p[4] == M_HELLO) {
            /* nothing kept: a welcome, with the cookie a ready must bring back */
            int near = open_door || nearby(from);
            if (ready) {
                if (strcmp(peer, from) != 0) {
                    refuse(from, R_FULL, p, n);
                }
            } else if (near && (n != HELLO_SIZE || p[5] != PROTO)) {
                refuse(from, R_VERSION, p, n);  /* an older release's, on this network */
            } else if (!hello_key(from, p, n, &code)) {
                refuse(from, R_CODE, p, n);
            } else if (n != HELLO_SIZE || p[5] != PROTO || get64(p + 6) != build) {
                refuse(from, R_VERSION, p, n);
            } else if (!hello_terms(p, &t)) {
                refuse(from, R_SETTINGS, p, n);
            } else if (answer_ok(&welcomes, from)) {
                welcome(from, p, &t, code);
            }
        } else if (p[4] == M_READY) {
            got_ready(from, p, n);
        }
        return;
    }
    if (strcmp(peer, from) != 0) {
        if (p[4] == M_PUNCH) {
            got_punch(from, n);
        } else if (!welcomed && p[4] == M_WELCOME && n == WELCOME_SIZE &&
                   ((near_port != 0 && nearby(from)) || strcmp(from, peer_too) == 0)) {
            /* the host is on this network, or at its router's other port, and has the code's key: that address instead */
            char far[sizeof peer];
            snprintf(far, sizeof far, "%s", peer);
            snprintf(peer, sizeof peer, "%s", from);
            got_welcome(p, n);
            if (!welcomed) {
                snprintf(peer, sizeof peer, "%s", far);
            }
        }
        return;
    }
    if (p[4] == M_REFUSE && !go && n == REFUSE_SIZE && memcmp(p + 6, nonce, 8) == 0) {
        snprintf(refused, sizeof refused, "%s", reasons[p[5] >= 1 && p[5] <= R_MOST ? p[5] : 0]);
    } else if (p[4] == M_REFUSE && !welcomed && n != REFUSE_SIZE) {
        refuse_maybe(DIFFERENT);    /* an older release's: words, not a code */
    } else if (p[4] == M_WELCOME && !welcomed && refused[0] == 0) {
        got_welcome(p, n);
    } else if (p[4] == M_GO && ready && !go && n == GO_SIZE && memcmp(p + 5, token, TOKEN_SIZE) == 0 &&
               mac_ok(p, GO_MAC, keys.mac_hj) && p[21] <= 10 && p[21] >= shared.delay && got_image(p + 13)) {
        shared.delay = p[21];
        go = 1;
    }
}

static GekkoNetResult* passed[NET_UDP_READS_MOST];

/* "a.b.c.d:port" */
static void address_text(char* out, size_t n, uint32_t ip, unsigned port) {
    snprintf(out, n, "%u.%u.%u.%u:%u", (unsigned)(ip >> 24), (unsigned)(ip >> 16 & 255), (unsigned)(ip >> 8 & 255),
             (unsigned)(ip & 255), port);
}

static void stun_got(const char* data, int n) {
    uint32_t ip;
    uint16_t p;
    char text[200];
    if (!stun_reply((const unsigned char*)data, n, stun_id, &ip, &p) || ip == 0 || p == 0 || code_private(ip)) {
        return;
    }
    code_make(ip, p, room_key, code_text);
    host_log("netplay: this side's code %s", code_text);
    snprintf(text, sizeof text, role == HOST ? "Capcom vs. SNK 2: waiting for the other player, code %s"
                                             : "Capcom vs. SNK 2: joining; this side's code %s", code_text);
    if (front->title != NULL) {
        front->title(text);
    }
}

/* a request to the STUN server now and then, from the game's own socket, till it answers */
static void stun_ask(double t) {
    unsigned char q[STUN_REQUEST_SIZE];
    if (stun_to[0] == 0 || code_text[0] != 0 || stun_tries >= STUN_TRIES || t - stun_last < 500) {
        return;
    }
    stun_request(q, sizeof q, stun_id);
    send_to(stun_to, q, STUN_REQUEST_SIZE);
    stun_tries++;
    stun_last = t;
}

/* the STUN server, unless net_stun = off (a test run asks none unless CVS2_NET_STUN names one) */
static void stun_start(void) {
    const char* e = getenv("CVS2_NET_STUN");
    const char* server = e != NULL ? e : test ? NULL : config_get("net_stun") != NULL ? config_get("net_stun")
                                                                                       : STUN_DEFAULT;
    if (server == NULL || strcmp(server, "off") == 0 || !net_udp_resolve(server, stun_to, sizeof stun_to) ||
        !net_udp_random(stun_id, sizeof stun_id)) {
        stun_to[0] = 0;
    }
}

/* GekkoNet's packets, sealed */
static void token_send(GekkoNetAddress* to, const char* data, int n) {
    seal_send(to, (const unsigned char*)data, n);
}

/* the other side's data, sent sealed after the start */
static void got_data(const unsigned char* p, int n) {
    if (n != DATA_SIZE) {
        return;
    }
    if (!data_have) {
        data_theirs = get64(p + 5);
        data_have = 1;
    }
    data_acked |= (p[13] & 1) != 0;
    data_owed |= (p[13] & 2) == 0;  /* that side isn't done: it hears from this one again */
}

/* a piece from the other side, answered each time it comes (the answer may be lost), or the answer to one of ours */
static void got_share(const unsigned char* p, int n) {
    int slot = n >= SHARE_HEAD ? p[5] : SHARE_SLOTS;
    if (slot >= SHARE_SLOTS) {
        return;
    }
    if (p[4] == M_SHARE_GOT) {
        if (n == SHARE_HEAD && p[6] == shares[slot].out_no) {
            shares[slot].tries = 0;
        }
    } else if (n > SHARE_HEAD && n <= SHARE_HEAD + SHARE_MOST) {
        unsigned char a[SHARE_HEAD];
        int k = header(a, M_SHARE_GOT);
        a[k++] = (unsigned char)slot;
        a[k++] = p[6];
        seal_to(peer, a, k);
        /* a number behind the last is an old packet come late */
        if (shares[slot].in_size == 0 || (signed char)(p[6] - shares[slot].in_no) > 0) {
            shares[slot].in_no = p[6];
            shares[slot].in_size = n - SHARE_HEAD;
            memcpy(shares[slot].in, p + SHARE_HEAD, (size_t)(n - SHARE_HEAD));
            shares[slot].fresh = 1;
        }
    }
}

static GekkoNetResult** shim_receive(int* length) {
    int n, i, k = 0;
    GekkoNetResult** r;
    double t;
    flush_late();
    t = now_ms();
    r = sock->receive_data(&n);
    st.read_ms += now_ms() - t;
    st.reads++;
    st.got += (unsigned)n;
    for (i = 0; i < n; i++) {
        if (have_token && r[i]->data_len > SEAL_SIZE && r[i]->data_len <= PACKET_MOST &&
            memcmp(r[i]->data, token, TOKEN_SIZE) == 0 && r[i]->addr.size == strlen(peer) &&
            memcmp(r[i]->addr.data, peer, r[i]->addr.size) == 0) {
            unsigned char b[PACKET_MOST];
            int size = seal_open(b, r[i]->data, (int)r[i]->data_len);
            if (size >= 5 && memcmp(b, magic, 4) == 0) {
                if (b[4] == M_DATA) {
                    got_data(b, size);
                } else if (b[4] == M_STATS && size == STATS_SIZE) {
                    their_delay = b[5], their_back = b[6];
                } else if (b[4] == M_SHARE || b[4] == M_SHARE_GOT) {
                    got_share(b, size);
                }
            } else if (size > 0) {
                memcpy(r[i]->data, b, (size_t)size);
                r[i]->data_len = (unsigned)size;
                passed[k++] = r[i];
                continue;
            }
            sock->free_data(r[i]->addr.data);
            sock->free_data(r[i]->data);
            sock->free_data(r[i]);
        } else if (r[i]->data_len >= 5 && memcmp(r[i]->data, magic, 4) == 0) {
            handle(r[i]);
            sock->free_data(r[i]->addr.data);
            sock->free_data(r[i]->data);
            sock->free_data(r[i]);
        } else {
            if (stun_to[0] != 0 && code_text[0] == 0 && r[i]->addr.size == strlen(stun_to) &&
                memcmp(r[i]->addr.data, stun_to, r[i]->addr.size) == 0) {
                stun_got(r[i]->data, (int)r[i]->data_len);
            }
            sock->free_data(r[i]->addr.data);
            sock->free_data(r[i]->data);
            sock->free_data(r[i]);
        }
    }
    *length = k;
    return passed;
}

static void shim_free(void* p) {
    sock->free_data(p);
}

static GekkoNetAdapter shim = { token_send, shim_receive, shim_free };

/* ---- before the game starts ---- */

static int number(const char* s, int lo, int hi, int dflt) {
    int v;
    if (s == NULL || sscanf(s, "%d", &v) != 1) {
        return dflt;
    }
    return v < lo ? lo : v > hi ? hi : v;
}

/* cvs2://join/CODE: the code, for the page to show; the player still chooses to join */
static void link_take(const char* s) {
    size_t n = 0;
    for (; *s != 0 && *s != '/' && *s != '?' && n < sizeof link_code - 1; s++) {
        char c = *s >= 'a' && *s <= 'z' ? (char)(*s - 'a' + 'A') : *s;
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == '-' || c == '.' || c == ':') {
            link_code[n++] = c;
        }
    }
    link_code[n] = 0;
}

const char* net_link(void) {
    return link_code;
}

int net_args(int* argc, char** argv) {
    int i, k = 1;
    const char* e = getenv("CVS2_NET_STRESS");
    test = getenv("CVS2_FRAMES") != NULL;
    for (i = 1; i < *argc; i++) {
        if (strcmp(argv[i], "--host") == 0) {
            role = HOST;
            port = 0;       /* net_port's, or 7000 */
            if (i + 1 < *argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') {
                port = (unsigned short)number(argv[++i], 1, 65535, 7000);
            }
        } else if (strncmp(argv[i], "cvs2://join/", 12) == 0) {
            link_take(argv[i] + 12);
        } else if (strcmp(argv[i], "--join") == 0 && i + 1 < *argc) {
            role = JOIN;
            snprintf(peer, sizeof peer, "%s", argv[++i]);
        } else if (strcmp(argv[i], "--net") == 0 && i + 1 < *argc && strcmp(argv[i + 1], "off") == 0) {
            cfg_off = 1;
            i++;
        } else {
            argv[k++] = argv[i];
        }
    }
    *argc = k;
    argv[k] = NULL;
    if (role == OFF && e != NULL && atoi(e) > 0) {
        role = STRESS;
        stress_n = number(e, 1, 30, 8);
        stress_sums = getenv("CVS2_NET_STRESS_SUMS") != NULL ? number(getenv("CVS2_NET_STRESS_SUMS"), 1, 600, 1) : 1;
    }
    return role != OFF;
}

int net_on(void) {
    return role != OFF;
}

int net_play(void) {
    return role == HOST || role == JOIN;
}

/* the arcade board's country as start.c reads it: a HOST_COUNTRY_ */
static int own_country(void) {
    const char* v = getenv("CVS2_COUNTRY") != NULL ? getenv("CVS2_COUNTRY") : test ? NULL : config_get("country");
    int c = host_country_parse(v);
    return c < 0 ? HOST_COUNTRY_AUTO : c;
}

static int setting_on(const char* env, const char* key, const char* on) {
    if (getenv(env) != NULL) {
        return atoi(getenv(env)) != 0;
    }
    return !test && config_get(key) != NULL && strcmp(config_get(key), on) == 0;
}

static void tell_front(const char* text) {
    host_log("netplay: %s", text);
    if (!test && front->tell != NULL) {
        front->tell(text);
    }
}

int net_start(const NET_FRONT* f) {
    char title[320];
    double start, last = 0, punched = 0;
    uint32_t code_ip;
    uint16_t code_port;
    const char* e;
    int too = 0;
    front = f;
    way_lost = 0;
    start = now_ms();
    if (role == OFF && !cfg_off && config_get("net_host") != NULL) {
        role = HOST;
        port = (unsigned short)number(config_get("net_host"), 1, 65535, 7000);
    } else if (role == OFF && !cfg_off && config_get("net_join") != NULL) {
        role = JOIN;
        snprintf(peer, sizeof peer, "%s", config_get("net_join"));
    }
    if (role == OFF) {
        return 1;
    }
    if (role == HOST && port == 0) {
        port = (unsigned short)number(config_get("net_port"), 1, 65535, 7000);
    }
    if (role == STRESS && front->lockstep) {
        tell_front("Netplay: the rollback check needs a front end that can roll back.");
        return 0;
    }
    /* both games from the same start, as a new program finds it: main RAM clear and no credits or coin counts. A front
       that restarts the game in place (the 3DS's) keeps what the last game left there, the Dreamcast's too. Before
       the state's watch on main RAM begins */
    board_clear();
    board_state_on();
    board_flush = 1;            /* both sides' floats the same */
    if (role == STRESS) {
        host_saves_off = 1;     /* the check leaves the player's saves alone */
        return 1;
    }
    e = getenv("CVS2_NET_DELAY") != NULL ? getenv("CVS2_NET_DELAY") : config_get("net_delay");
    delay_lean = e == NULL ? 0 : strcmp(e, "auto_delay") == 0 ? 1 : strcmp(e, "auto_rollback") == 0 ? -1 : 0;
    delay_auto = e == NULL || strcmp(e, "auto") == 0 || delay_lean != 0;
    delay = delay_auto ? 1 : number(e, 0, 10, 1);
    window = number(config_get("net_prediction"), 0, 16, 8);
    own_port = (unsigned short)number(config_get("net_port"), 0, 65535, 0);
    delay_most = number(getenv("CVS2_NET_DELAY_MOST") ? getenv("CVS2_NET_DELAY_MOST") : config_get("net_delay_most"),
                        1, 10, front->screen_hz >= 120 ? 3 : 2);
    delay_most = delay_lean > 0 ? 6 : delay_lean < 0 ? 1 : delay_most;
    test_delays = getenv("CVS2_NET_TEST_DELAYS");
    if ((e = getenv("CVS2_NET_PREDICTION")) != NULL) {
        window = number(e, 0, 16, window);
    }
    /* delay-based play (net_mode = delay): a front that can't roll back, or the player's choice */
    lockstep = front->lockstep || (config_get("net_mode") != NULL && strcmp(config_get("net_mode"), "delay") == 0);
    if ((e = getenv("CVS2_NET_MODE")) != NULL && !front->lockstep) {
        lockstep = strcmp(e, "delay") == 0;
    }
    window = lockstep ? 0 : window;
    lockstep = window == 0;
    if (delay_auto && !lockstep) {   /* delay-based play takes its delay from the ping once, as the match starts */
        host_log("netplay: auto delay in rollback%s, from the ping, %d at most (the screen %.0f Hz)",
                 delay_lean > 0 ? ", preferring delay" : delay_lean < 0 ? ", preferring rollback" : "", delay_most,
                 front->screen_hz);
    }
    shared.window = (uint8_t)window, shared.delay = (uint8_t)delay, shared.rate = own_rate();
    /* limited saving unless cvs2.cfg says full: one save a frame keeps full speed at 8 frames of lag on the MiSTer,
       where a save per guessed frame doesn't */
    want_limited = config_get("net_saving") == NULL || strcmp(config_get("net_saving"), "full") != 0;
    if ((e = getenv("CVS2_NET_LIMITED")) != NULL) {
        want_limited = atoi(e) != 0;
    }
    if ((e = getenv("CVS2_NET_LAG")) != NULL) {
        sscanf(e, "%lf,%lf,%lf", &lag, &jitter, &loss);
        rng ^= (uint32_t)(now_ms() * 1000.0);
    }
    test_desync = test && getenv("CVS2_NET_TEST_DESYNC") != NULL ? atoi(getenv("CVS2_NET_TEST_DESYNC")) : 0;
    if (test_desync > 0) {
        host_log("netplay: a test: left held from frame %d on this side alone", test_desync);
    }
    if ((e = getenv("CVS2_NET_CUT")) != NULL) {
        sscanf(e, "%lf,%lf", &cut_every, &cut_for);
    }
    if ((e = getenv("CVS2_NET_HOLD")) != NULL) {
        sscanf(e, "%u,%u", &hold_at, &hold_for);
    }
    if ((e = getenv("CVS2_NET_SUMS")) != NULL) {
        sums_every = number(e, 1, 600, 16);
    }
    if ((e = getenv("CVS2_NET_SUM_PARTS")) != NULL) {
        sum_parts = number(e, 1, 4096, 256);
    }
    save_all = (e = getenv("CVS2_NET_SAVE_ALL")) != NULL && atoi(e) != 0;
    saves_check = (e = getenv("CVS2_NET_SAVES_CHECK")) != NULL && atoi(e) != 0;
    ahead_on = (e = getenv("CVS2_NET_AHEAD")) == NULL || atoi(e) != 0;
#ifdef __linux__
    poll_thread = role != STRESS && (e = getenv("CVS2_NET_POLL_THREAD")) != NULL && atoi(e) != 0;
    poll_cpu = (e = getenv("CVS2_NET_POLL_CPU")) != NULL ? atoi(e) : -1;
    if (poll_thread) {
        pthread_mutexattr_t ma;
        pthread_mutexattr_init(&ma);
        pthread_mutexattr_setprotocol(&ma, PTHREAD_PRIO_INHERIT);
        pthread_mutex_init(&gk, &ma);
        pthread_mutexattr_destroy(&ma);
    }
#endif
    state_ahead_check(saves_check);
    test_unkept = test && (e = getenv("CVS2_NET_TEST_UNKEPT")) != NULL ? atoi(e) : 0;
    /* both sides must save the same state */
    build = CVS2_GAME_ID ^ (uint64_t)state_mode_id() * 0x9E3779B97F4A7C15ull;
    if (!net_udp_random(key, sizeof key) || !net_udp_random(nonce, sizeof nonce) ||
        !net_udp_random((unsigned char*)&time_base, sizeof time_base) ||
        !net_udp_random((unsigned char*)&room_key, sizeof room_key) || !net_udp_random(own_secret, 32)) {
        tell_front("Netplay: this system gives no random numbers.");
        return 0;
    }
    crypto_x25519_public_key(own_public, own_secret);
    room_key &= (1ULL << CODE_KEY_BITS) - 1;
    open_door = config_get("net_open") != NULL && strcmp(config_get("net_open"), "on") == 0;
    sock = net_udp_open(role == HOST ? port : own_port);
    if (sock == NULL) {
        if (net_udp_why() != NULL) {
            snprintf(title, sizeof title, "Netplay: %s", net_udp_why());
        } else if (role == HOST || own_port != 0) {
            snprintf(title, sizeof title, "Netplay: UDP port %u could not be opened.", role == HOST ? port : own_port);
        } else {
            snprintf(title, sizeof title, "Netplay: the network could not be opened.");
        }
        tell_front(title);
        return 0;
    }
    e = getenv("CVS2_NET_RELAY") != NULL ? getenv("CVS2_NET_RELAY") : config_get("net_relay");
    if (lane_at[0] != 0) {
        char at[32];
        GekkoNetAdapter* w = NULL;
        turned = strchr(lane_ticket, ' ') != NULL;
        if (net_udp_resolve(lane_at, at, sizeof at)) {
            w = turned ? tway_wrap(sock, at, lane_ticket) : lane_wrap(sock, at, lane_ticket);
        }
        lane_at[0] = 0;
        memset(lane_ticket, 0, sizeof lane_ticket);
        if (w == NULL) {
            tell_front("Netplay: the relay couldn't be found.");
            return 0;
        }
        sock = w;
        laned = 1;
    } else if (role == HOST && e != NULL && strcmp(e, "off") != 0) {
        char at[32];
        GekkoNetAdapter* w = net_udp_resolve(e, at, sizeof at) ? relay_wrap(sock, at) : NULL;
        if (w == NULL) {
            snprintf(title, sizeof title, "Netplay: the relay %s is not an address (IP:PORT or NAME:PORT).", e);
            tell_front(title);
            return 0;
        }
        sock = w;
        relayed = 1;
    }
    other_version = 0;
    near_port = 0;
    if (role == JOIN && strchr(peer, '/') != NULL) {
        char* own = strchr(peer, '/');
        *own = 0;
        near_port = net_udp_broadcast() ? (unsigned short)number(own + 1, 1, 65535, LAN_PORT) : 0;
    }
    if (role == JOIN && (strcmp(peer, "lan") == 0 || strncmp(peer, "lan:", 4) == 0)) {
        /* "lan" or "lan:PORT": the first host on this network that answers, found by broadcast */
        lan_port = (unsigned short)(peer[3] == ':' ? number(peer + 4, 1, 65535, LAN_PORT) : LAN_PORT);
        finding = net_udp_broadcast();
        if (!finding) {
            tell_front("Netplay: this network can't be searched for a game (no broadcast).");
            return 0;
        }
    } else if (role == JOIN && code_read(peer, &code_ip, &code_port, &join_key)) {
        if (turned) {
            tway_peer(code_ip, code_port);
            tway_place(&code_ip, &code_port);
            near_port = 0;
        } else if (laned) {
            lane_place(&code_ip, &code_port);   /* the way in nearest this side */
            near_port = 0;
        } else {
            stun_start();       /* this side's code too, for a host whose router needs it */
        }
        address_text(peer, sizeof peer, code_ip, code_port);
    } else if (role == JOIN && !net_udp_resolve(peer, peer, sizeof peer)) {
        snprintf(title, sizeof title, "Netplay: %s is not a code or an address to join (IP:PORT).", peer);
        tell_front(title);
        return 0;
    }
    if (role == HOST) {
        e = test ? getenv("CVS2_CLOCK") : NULL;
        shared.game = (uint8_t)game_offer();
        shared.unlock = (uint8_t)setting_on("CVS2_UNLOCK", "unlock", "all");
        shared.freeplay = (uint8_t)setting_on("CVS2_FREEPLAY", "freeplay", "on");
        shared.match_type = (uint8_t)(config_match_type() > 0 ? config_match_type() : 0);
        shared.country = (uint8_t)own_country();
        shared.clock = e != NULL ? (int64_t)strtoll(e, NULL, 10) : (int64_t)time(NULL);
        shared.clock = shared.clock < CLOCK_LO ? CLOCK_LO : shared.clock > CLOCK_HI ? CLOCK_HI : shared.clock;
        snprintf(title, sizeof title, "Capcom vs. SNK 2: waiting for the other player on port %u", port);
        host_log("netplay: hosting on port %u, delay %d%s, prediction %d%s", port, delay, delay_auto ? " or more (auto)" : "",
                 window, net_relayed() ? ", through a relay" : "");
        if (!net_relayed()) {
            stun_start();
        }
        e = getenv("CVS2_NET_PEER") != NULL ? getenv("CVS2_NET_PEER") : config_get("net_peer");
        if (e != NULL && !net_relayed() && code_read(e, &code_ip, &code_port, NULL)) {
            address_text(punch_to, sizeof punch_to, code_ip, code_port);
            host_log("netplay: opening the way to %s", punch_to);
        }
    } else if (finding) {
        snprintf(title, sizeof title, "Capcom vs. SNK 2: looking for a game on this network (port %u)", lan_port);
        host_log("netplay: looking for a game on this network, port %u, delay %d, prediction %d", lan_port, delay,
                 window);
    } else {
        snprintf(title, sizeof title, "Capcom vs. SNK 2: joining %s", peer);
        host_log("netplay: joining %s, delay %d, prediction %d", peer, delay, window);
    }
    if (front->title != NULL) {
        front->title(title);
    }
    while (role == HOST ? !ready : !go) {
        double t = now_ms();
        int n, i;
        GekkoNetResult** r = shim_receive(&n);
        for (i = 0; i < n; i++) {
            sock->free_data(r[i]->addr.data);
            sock->free_data(r[i]->data);
            sock->free_data(r[i]);
        }
        if (refused[0] == 0 && refused_maybe[0] != 0 && !welcomed && t - refused_maybe_at > 3000) {
            snprintf(refused, sizeof refused, "%s", refused_maybe);
        }
        if (refused[0] != 0) {
            snprintf(title, sizeof title, "Netplay: %s", refused);
            tell_front(title);
            return 0;
        }
        if (front->waiting != NULL && !front->waiting()) {
            return 0;
        }
        if (test && t - start > 60000) {
            tell_front("no answer in a minute");
            return 0;
        }
        stun_ask(t);
        if (relayed) {
            int r = relay_tick(t);
            if (r < 0) {
                tell_front("Netplay: the relay didn't answer.");
                return 0;
            }
            if (r > 0 && code_text[0] == 0) {
                uint32_t ip;
                uint16_t p;
                relay_place(&ip, &p);
                code_make(ip, p, room_key, code_text);
                host_log("netplay: this side's code %s (the relay's)", code_text);
            }
        }
        if (laned) {
            int r = turned ? tway_tick(t) : lane_tick(t);
            if (r < 0 && turned) {
                host_log("netplay: the TURN service failed: %s", tway_why());
                way_lost = 1;       /* the front tries another way, or says so */
                return 0;
            }
            if (r < 0) {
                tell_front("Netplay: the relay didn't answer.");
                return 0;
            }
            if (r > 0 && (role == HOST || turned) && code_text[0] == 0) {
                uint32_t ip;
                uint16_t p;
                if (turned) {
                    tway_own(&ip, &p);      /* the host needs the joining side's too */
                } else {
                    lane_place(&ip, &p);
                }
                code_make(ip, p, room_key, code_text);
            }
            if (r > 0 && !lane_said) {
                lane_said = 1;
                host_log(turned ? "netplay: through a TURN service" : "netplay: through the lobby's relay");
            }
        }
        if (punch_to[0] != 0 && peer[0] == 0 && t - punched > 250) {
            /* to the other side's code, so that this side's router lets its hello in */
            unsigned char g[8];
            send_to(punch_to, g, header(g, M_PUNCH));
            punched = t;
        }
        if (finding && t - last > 500) {
            unsigned char f[FIND_SIZE];
            int k = header(f, M_FIND);
            f[k++] = PROTO;
            put64(f + k, build);
            net_udp_broadcast_all(f, FIND_SIZE, lan_port);
            last = t;
        }
        if (finding) {
            if (!net_udp_read_full()) {
                front->sleep_ms(2);
            }
            continue;
        }
        if (role == JOIN && welcomed && !ready) {
            ready = 1;
            last = 0;
        }
        if (role == JOIN && (!welcomed || ready) && t - last > 250) {
            unsigned char p[HELLO_SIZE > READY_SIZE ? HELLO_SIZE : READY_SIZE];
            hello_make(p, ready ? M_READY : M_HELLO, ready ? welcome_time : (uint32_t)t + time_base);
            if (ready) {
                memcpy(p + 75, token, TOKEN_SIZE);
                p[83] = (unsigned char)ping_delay();
                put_image(p + 84);
                mac_put(p, READY_MAC, keys.mac_jh);
            }
            send_to(!ready && peer_too[0] != 0 && (too ^= 1) ? peer_too : peer, p, ready ? READY_SIZE : HELLO_SIZE);
            if (!ready && near_port != 0) {
                net_udp_broadcast_all(p, HELLO_SIZE, near_port);
            }
            last = t;
        }
        if (!net_udp_read_full()) {
            front->sleep_ms(2);     /* not while a flood waits: the ping would read it */
        }
    }
    host_shared_clock = shared.clock;
    host_frame_us = (uint32_t)(1000000.0 / (shared.rate / 1000.0) + 0.5);     /* as snd_set_rate rounds it */
    host_saves_off = 1;
    int asked_lockstep = lockstep;
    window = shared.window;
    lockstep = window == 0;
    if (lockstep) {
        delay = shared.delay;   /* delay-based: both wait on each frame's inputs, so both play the longer one */
    } else if (delay_auto) {
        delay = ping_ms >= 0 ? auto_delay(ping_ms, 0) : 1;     /* the host has no ping yet */
    }
    if (front->set_rate != NULL) {
        front->set_rate(shared.rate / 1000.0);
    }
    host_log("netplay: %s, %s, country %d, match type %d, unlock %s, free play %s, %s saving, the other side %s, in %.0f ms",
             role == HOST ? "the other player joined" : "joined", game_name(shared.game), shared.country, shared.match_type,
             shared.unlock ? "all" : "off", shared.freeplay ? "on" : "off", shared.limited ? "limited" : "full",
             peer_catches_up ? "catching up" : "holding only", now_ms() - start);
    host_log("netplay: %s, delay %d, prediction %d, %.3f frames a second", lockstep ? "delay-based" : "rollback",
             delay, window, shared.rate / 1000.0);
    if (ping_ms >= 0) {
        host_log("netplay: ping %.0f ms", ping_ms);
    }
    snprintf(title, sizeof title, "%s: netplay, player %d, %s", game_title(), role == HOST ? 1 : 2,
             !lockstep ? "rollback" : asked_lockstep ? "no rollback" : "no rollback (the other player's choice)");
    if (front->title != NULL) {
        front->title(title);
    }
    return 1;
}

void net_settings(int* unlock, int* freeplay, int* country, int* match_type, int* boss_rush) {
    if (net_play()) {
        if (unlock != NULL) {
            *unlock = shared.unlock;
        }
        if (freeplay != NULL) {
            *freeplay = shared.freeplay;
        }
        if (country != NULL) {
            *country = shared.country;
        }
        if (match_type != NULL) {
            *match_type = shared.match_type;
        }
        if (boss_rush != NULL) {
            *boss_rush = 0;     /* it's for one player */
        }
    }
}

/* ---- the session ---- */

/* GekkoNet's own messages: who connected and left, and why */
static void gekko_says(GekkoLogLevel level, const char* message) {
    host_log("gekkonet: %s%s", level == GekkoLogError ? "error: " : "", message);
}

static int start_session(void) {
    GekkoConfig c;
    GekkoNetAddress a;
    /* delay-based play runs no frame again: nothing saved, the state only hashed for the checks */
    state_sums_only = role != STRESS && lockstep;
    if (state_resim_nodraw() && getenv("CVS2_STATE_MIN") != NULL && strcmp(getenv("CVS2_STATE_MIN"), "all") == 0 &&
        role != STRESS) {
        /* the whole state's checksum includes what drawing writes, so replays have to draw */
        host_log("netplay: CVS2_RESIM_NODRAW needs the minimal state, not CVS2_STATE_MIN=all");
        return 0;
    }
    if (!state_init()) {
        host_log("netplay: the game's state can't be kept");
        return 0;
    }
    if (getenv("CVS2_NET_LOG") != NULL) {
        log_file = fopen(getenv("CVS2_NET_LOG"), "w");
    }
    if (getenv("CVS2_NET_FRAMES") != NULL) {
        frames_file = fopen(getenv("CVS2_NET_FRAMES"), "w");
    }
    memset(&c, 0, sizeof c);
    coin_for = (unsigned)-1, coin_left = 0;
    press_left = press_given = 0;
    c.num_players = 2;
    c.input_size = INPUT_SIZE;
    c.state_size = (unsigned)state_most();
    c.desync_detection = true;
    gekko_set_log_callback(gekko_says);
    if (!gekko_create(&gs, role == STRESS ? GekkoStressSession : GekkoGameSession)) {
        return 0;
    }
    if (role == STRESS) {
        c.check_distance = (unsigned)stress_n;
        c.max_input_prediction_window = (unsigned char)stress_n;
        gekko_start(gs, &c);
        gekko_add_actor(gs, GekkoLocalPlayer, NULL);
        gekko_add_actor(gs, GekkoLocalPlayer, NULL);
        host_log("netplay: the stress session, %d frames back each frame, %u KB a state", stress_n,
                 (unsigned)(c.state_size >> 10));
        return 1;
    }
    c.max_input_prediction_window = (unsigned char)window;
    limited = shared.limited || lockstep;   /* delay-based: GekkoNet asks for the health checks' frames alone */
    c.limited_saving = limited;
    if (lockstep) {
        c.state_size = 16;
    }
    gekko_start(gs, &c);
    gekko_net_adapter_set(gs, &shim);
    a.data = peer;
    a.size = (unsigned)strlen(peer);
    if (role == HOST) {
        local = gekko_add_actor(gs, GekkoLocalPlayer, NULL);
        gekko_add_actor(gs, GekkoRemotePlayer, &a);
    } else {
        gekko_add_actor(gs, GekkoRemotePlayer, &a);
        local = gekko_add_actor(gs, GekkoLocalPlayer, NULL);
    }
    gekko_set_local_delay(gs, local, (unsigned char)delay);
    gekko_set_input_prediction_window(gs, (unsigned char)window);
    session_at = now_ms();
    host_log("netplay: session with %s, player %d, %u KB a state", peer, local + 1, (unsigned)(c.state_size >> 10));
    poll_begin();
    return 1;
}

static void pack(unsigned char* b, uint32_t jvs, int coin) {
    jvs &= PLAYER_BITS;
    b[0] = (unsigned char)jvs;
    b[1] = (unsigned char)(jvs >> 8);
    b[2] = (unsigned char)(coin != 0);
    b[3] = 0;
}

/* the frame whose sum a checked frame carries: with full saving, the checked frame before it */
static int summed_frame(int f) {
    return role != STRESS && !limited ? f - sums_every : f;
}

static void timed(double* total, double* most, double t0) {
    double t = now_ms() - t0;
    *total += t;
    if (most != NULL && t > *most) {
        *most = t;
    }
}

/* the session's events since the last look: an update starts its list again, a poll between frames adds to it */
static int events_seen;

static int session_events(void) {
    int n, i;
    GekkoSessionEvent** se = gekko_session_events(gs, &n);
    for (i = events_seen; i < n; i++) {
        switch (se[i]->type) {
        case GekkoPlayerConnected:
            host_log("netplay: player %d connected", se[i]->data.connected.handle + 1);
            break;
        case GekkoPlayerDisconnected:
            host_log("netplay: player %d left", se[i]->data.disconnected.handle + 1);
            over = 1;
            break;
        case GekkoSessionStarted:
            host_log("netplay: started");
            net_udp_counts(&st.calls_at);
            started = 1;
            shown_at = started_at = now_ms();
            break;
        case GekkoDesyncDetected:
            if (st.desyncs++ < 10) {
                int at = se[i]->data.desynced.frame, was = summed_frame(at);
                if (was != at) {
                    /* the sum of the state at was, made over the frames up to at; the one before was the same */
                    host_log("netplay: the states went apart in frames %d-%d (frame %d's sum, compared at frame %d): "
                             "%08X here, %08X there", was - sums_every + 1, was, was, at,
                             se[i]->data.desynced.local_checksum, se[i]->data.desynced.remote_checksum);
                } else {
                    host_log("netplay: frame %d differs: %08X here, %08X there", at,
                             se[i]->data.desynced.local_checksum, se[i]->data.desynced.remote_checksum);
                }
            }
            if (st.first_desync < 0) {
                st.first_desync = summed_frame(se[i]->data.desynced.frame);
            }
            if (role != STRESS && !over) {
                /* the two games no longer the same: played on, each side would see another match */
                snprintf(over_text, sizeof over_text, "The two games went out of step, so the match was stopped.");
                over = 1;
            }
            break;
        default:
            break;
        }
    }
    events_seen = n;
    return n;
}

/* each side's data sent until both have the other's; 0 when they differ */
static int check_data(void) {
    double t = now_ms();
    if (data_have && data_theirs != data_mine) {
        snprintf(over_text, sizeof over_text, "%s", data_mine == 0 || data_theirs == 0
                 ? "One side's game data could not be read."
                 : "The two sides' game data differ (another dump or version of the ROM or disc).");
        host_log("netplay: the data differs: %016llX here, %016llX there", (unsigned long long)data_mine,
                 (unsigned long long)data_theirs);
        over = 1;
        return 0;
    }
    if (data_have && data_acked && !data_agreed) {
        host_log("netplay: the two sides' data agree (%016llX)", (unsigned long long)data_mine);
        data_agreed = 1;
    }
    if ((!(data_have && data_acked) || data_owed) && t - data_last > 250) {
        data_owed = 0;
        unsigned char p[DATA_SIZE];
        int k = header(p, M_DATA);
        put64(p + k, data_mine), k += 8;
        p[k++] = (unsigned char)(data_have | (data_have && data_acked) << 1);   /* have theirs; done */
        seal_to(peer, p, k);
        data_last = t;
    }
    return 1;
}

/* rollback with net_delay = auto (or CVS2_NET_TEST_DELAYS): the delay picked again once the session's ping is known
   (6 s in, as the game starts up), and at each round's set-up, before the round's input counts. A delay raised
   repeats this side's last input, one lowered leaves out as many new ones. Lowered only after two set-ups in a row
   want it lower, so a ping near the line doesn't change it each round */
static void delay_turn(void) {
    const HOST_PROGRAM* p = naomi_program();
    HOST_FIGHT f;
    double ping = 0, spread = 0;
    int d, set_up;
    if (lockstep || (!delay_auto && test_delays == NULL) || p == NULL || p->fight == NULL) {
        return;
    }
    ping_take();
    p->fight(&f);
    set_up = round_over == 1 && f.round_over == 0;
    round_over = f.round_over;
    if (test_delays != NULL) {
        if (!set_up || *test_delays == 0) {
            return;
        }
        d = number(test_delays, 0, 10, delay);
        test_delays += strcspn(test_delays, ",");
        test_delays += *test_delays == ',';
    } else {
        if ((auto_first ? !set_up : next < 360) || !ping_spread(&ping, &spread)) {
            return;
        }
        d = auto_delay(ping, spread);
        auto_lower = d < delay ? auto_lower + 1 : 0;
        if (d < delay && auto_first && auto_lower < 2) {
            return;
        }
        auto_first = 1;
        auto_lower = 0;
    }
    if (d != delay) {
        host_log("netplay: frame %u, delay %d to %d (ping %.0f ms, %.1f ms either way)", next, delay, d, ping, spread);
        delay = d;
        gekko_set_local_delay(gs, local, (unsigned char)delay);
        st.delay_changes++;
    }
}

static void send_stats(void) {
    double t = now_ms();
    unsigned char p[STATS_SIZE];
    int k;
    if (t - stats_last < STATS_EACH) {
        return;
    }
    stats_last = t;
    back_most = back_now, back_now = 0;
    k = header(p, M_STATS);
    p[k++] = (unsigned char)delay;
    p[k++] = (unsigned char)back_most;
    seal_to(peer, p, k);
}

static void send_shares(void) {
    double t = now_ms();
    int i;
    if (t - share_last < SHARE_EACH) {
        return;
    }
    for (i = 0; i < SHARE_SLOTS; i++) {
        if (shares[i].tries > 0 && t - shares[i].sent >= SHARE_AGAIN) {
            unsigned char p[SHARE_HEAD + SHARE_MOST];
            int k = header(p, M_SHARE);
            p[k++] = (unsigned char)i;
            p[k++] = shares[i].out_no;
            memcpy(p + k, shares[i].out, (size_t)shares[i].out_size);
            seal_to(peer, p, k + shares[i].out_size);
            shares[i].tries--;
            shares[i].sent = share_last = t;
            return;
        }
    }
}

static int frame_turn(HOST_INPUT* in, int test_run) {
    unsigned char mine[INPUT_SIZE], other[INPUT_SIZE];
    GekkoGameEvent** ev;
    int n, i, shown = 0;
    unsigned resim_before = st.resim;
    double began = now_ms(), ran = 0;
    if (!booted) {
        /* the game's first frame before the session, so that it waits where a state can be kept */
        if (role != STRESS) {
            memset(in, 0, sizeof *in);
        }
        data_mine = role == STRESS ? 0 : game_data_id();
        naomi_run_frame();
        booted = 1;
        if (!start_session()) {
            over = 1;
        }
        return 1;
    }
    if (gs == NULL) {
        return 0;
    }
    if (role != STRESS && !check_data()) {
        return 0;
    }
    if (role == STRESS) {
        pack(mine, in->player[0], in->coin);
        pack(other, in->player[1], 0);
        gekko_add_local_input(gs, 0, mine);
        gekko_add_local_input(gs, 1, other);
    } else {
        /* a test run's press list is both players': each side plays its own, the coins on the host's. A frame's
           input goes in once, at its first turn: a coin on a later turn (a wait) is kept for the next frame */
        int coin = test_run && local != 0 ? 0 : in->coin;
        uint32_t own = in->player[test_run ? local : 0];
        test_turn = test_run;
        if (next != coin_for) {
            coin |= coin_left;
            own |= press_left;
            coin_left = 0, press_left = 0;
            coin_for = next;
            press_given = own;
        } else {
            coin_left |= coin;
            coin = 0;
            press_left |= test_run ? 0 : own & ~press_given & PRESS_BITS;
        }
        pack(mine, own, coin);
        delay_turn();
        gekko_add_local_input(gs, local, mine);
    }
    if (front->keep != NULL) {
        front->keep(next);
    }
    events_seen = 0;
    ev = gekko_update_session(gs, &n);
    st.update_ms += now_ms() - began;
    for (i = 0; i < n; i++) {
        GekkoGameEvent* e = ev[i];
        double t0 = now_ms();
        if (e->type == GekkoAdvanceEvent) {
            const unsigned char* p = e->data.adv.inputs;
            int again = e->data.adv.rolling_back || e->data.adv.running_ahead;
            unsigned f = (unsigned)e->data.adv.frame;
            if (unsaved != NULL && e->data.adv.predicted && !(test_unkept > 0 && unsaved_frame >= test_unkept)) {
                /* a guess: a rollback may come back to the frame before */
                state_save(unsaved);
                state_dump((unsigned)unsaved_frame);
                st.saves_late++;
                timed(&st.late_ms, &st.late_most, t0);
            }
            unsaved = NULL;
            adv_frame = again ? adv_frame : f;
            in->player[0] = (p[0] | (uint32_t)p[1] << 8) & PLAYER_BITS;
            in->player[1] = (p[INPUT_SIZE] | (uint32_t)p[INPUT_SIZE + 1] << 8) & PLAYER_BITS;
            in->coin = (p[2] | p[INPUT_SIZE + 2]) & 1;
            in->test = 0;
            if (test_desync > 0 && f >= (unsigned)test_desync && f < (unsigned)test_desync + 30) {
                in->player[local] |= JVS_LEFT;  /* CVS2_NET_TEST_DESYNC: a move this side alone sees */
            }
            input_opposites(in);
            if (front->again != NULL) {     /* the test script's writes to this frame, again after a load */
                front->again(f);
            }
            board_resim = again;
            {
                double r = now_ms();
                running = again ? -1 : (int)f;
                gk_give();
                naomi_run_frame();
                gk_take();
                running = -1;
                ran += now_ms() - r;
            }
            board_resim = 0;
            if (front->fought != NULL && naomi_program() != NULL && naomi_program()->fight != NULL) {
                HOST_FIGHT now;
                naomi_program()->fight(&now);
                front->fought(f, &now);
            }
            if (lockstep && role != STRESS) {
                double t1 = now_ms();
                rolling_sum = state_sum_rolling(f, (unsigned)sum_parts);
                timed(&st.sum_ms, &st.sum_most, t1);
                st.sums++;
            }
            if (again) {
                st.resim++;
                timed(&st.resim_ms, NULL, t0);
            } else {
                st.last_ms = now_ms();
                if (st.frames++ == 0) {
                    st.first_ms = st.last_ms;
                }
                next = f + 1;
                shown = 1;
            }
        } else if (e->type == GekkoSaveEvent && lockstep && role != STRESS) {
            /* a health check's: the rolling sum, made as the frames ran */
            *e->data.save.state_len = 0;
            *e->data.save.checksum = rolling_sum;
            if (log_file != NULL) {
                fprintf(log_file, "%d %08X\n", e->data.save.frame, (unsigned)rolling_sum);
            }
            st.saves++;
        } else if (e->type == GekkoSaveEvent) {
            STATE* s = (STATE*)e->data.save.state;
            int f = e->data.save.frame;
            *e->data.save.state_len = (unsigned)state_most();
            state_tag(s, f);
            if (role != STRESS && !limited && !save_all && f % sums_every != 0) {
                /* a session rolls back only to the frame before one played on a guess: kept if the next is */
                state_unsaved(s);
                unsaved = s, unsaved_frame = f;
                st.saves_left++;
            } else {
                state_save(s);
                state_dump((unsigned)f);
            }
            /* the sides compare every 16th frame (0 == 0 elsewhere), limited saving's health frames, which saves
               full saving a checksum on most frames; the check, as CVS2_NET_STRESS_SUMS says. With full saving the
               16th frame carries the sum of the 16th before it, made over the saves between */
            if (f % (role == STRESS ? stress_sums : sums_every) == 0) {
                double t1 = now_ms();
                if (role != STRESS && !limited) {
                    *e->data.save.checksum = state_checksum_later(s, (unsigned)f, (unsigned)(f - sums_every),
                                                                  (unsigned)(f + sums_every - 1));
                    if (log_file != NULL && f >= sums_every) {
                        fprintf(log_file, "%d %08X\n", f - sums_every, *e->data.save.checksum);
                    }
                } else {
                    *e->data.save.checksum = state_checksum(s);
                }
                if (st.sums == 0) {
                    st.sum_first = now_ms() - t1;                     /* every piece hashed */
                } else if (f > st.saved_top) {
                    timed(&st.sum_new_ms, &st.sum_new_most, t1);    /* a frame saved for the first time */
                    st.sums_new++;
                }
                timed(&st.sum_ms, &st.sum_most, t1);
                st.sums++;
            } else {
                *e->data.save.checksum = 0;
            }
            if (log_file != NULL) {
                fprintf(log_file, "%d %08X\n", f, role != STRESS && !limited ? 0 : *e->data.save.checksum);
            }
            if (role != STRESS) {
                double t2 = now_ms();
                state_checksum_step((unsigned)f);
                timed(&st.step_ms, &st.step_most, t2);
            }
            st.saves++;
            st.saved_top = f > st.saved_top ? f : st.saved_top;
            timed(&st.save_ms, &st.save_most, t0);
        } else if (e->type == GekkoLoadEvent && lockstep && role != STRESS) {
            over = 1;       /* delay-based play keeps no state to load */
        } else if (e->type == GekkoLoadEvent) {
            const STATE* s = (const STATE*)e->data.load.state;
            if (unsaved == s) {
                state_save(unsaved);    /* going back to where it is */
                st.saves_late++;
            }
            unsaved = NULL;
            if (!state_kept(s)) {
                host_log("netplay: frame %d's state wasn't kept", e->data.load.frame);
                if (saves_check) {
                    abort();
                }
                snprintf(over_text, sizeof over_text, "Netplay stopped: a state it needed wasn't kept. See the log.");
                over = 1;
                break;
            }
            /* the slot holds the frame asked for, and loads; else the guess can't be put right */
            if (state_tag_of(s) != e->data.load.frame || !state_load(s)) {
                host_log("netplay: frame %d's state couldn't be loaded (the slot's frame %d)", e->data.load.frame,
                         state_tag_of(s));
                if (saves_check) {
                    abort();
                }
                snprintf(over_text, sizeof over_text, "This side couldn't go back to fix a frame, so the match "
                         "was stopped. See the log.");
                over = 1;
                break;
            }
            st.loads++;
            timed(&st.load_ms, &st.load_most, t0);
        }
    }
    if (!shown) {
        st.stalls++;
    }
    if (role != STRESS && started) {
        /* the other side's input late: a hold of 0.1 s or more (a lag switch's mark) */
        double t = now_ms();
        if (!shown && st.hold_at == 0) {
            st.hold_at = t;
        } else if (shown && st.hold_at != 0) {
            double held = t - st.hold_at;
            if (held >= 100 && st.hold_at - started_at >= 3000) {
                st.holds++;
                st.hold_most = held > st.hold_most ? held : st.hold_most;
            }
            st.hold_at = 0;
        }
        if (relayed) {
            relay_tick(t);
        }
        if (turned) {
            static int moves;
            tway_tick(t);
            if (tway_moves() != moves && (moves = tway_moves()) != 0) {
                host_log("netplay: moved to a newer connection to the TURN service (%d)", moves);
            }
        } else if (laned) {
            lane_tick(t);
        }
    }
    if (role != STRESS && started && !lockstep) {
        /* a short stop in the other side's input, which rollback plays through on guesses: its new inputs 3 frames or
           more apart. A delay lowered mid-round makes one (the inputs it already sent cover those frames), and so
           does a short lag switch; a delay auto lowers, at a round's set-up, makes one at most */
        int newest = gekko_newest_input(gs, local == 0 ? 1 : 0);
        double t = now_ms(), frame_ms = 1000000.0 / shared.rate;
        if (newest != stop_newest) {
            double gap = t - stop_since;
            if (stop_newest >= 0 && gap >= 3 * frame_ms && stop_since - started_at >= 3000) {
                st.stops++;
                st.stop_most = gap > st.stop_most ? gap : st.stop_most;
            }
            stop_newest = newest, stop_since = t;
        }
    }
    if (role != STRESS && started) {
        double a = gekko_frames_ahead(gs);
        st.ahead_sum += a < 0 ? -a : a;
        st.ahead_most = a > st.ahead_most ? a : st.ahead_most;
        st.behind_most = -a > st.behind_most ? -a : st.behind_most;
        st.ahead_n++;
        /* the frames on screen that used a guess at the other side's input: the most a correction can change */
        int guess = (int)next - 1 - gekko_newest_input(gs, local == 0 ? 1 : 0);
        guess = guess < 0 || lockstep ? 0 : guess;
        if (shown && !lockstep) {
            st.guess_sum += guess, st.guess_n++;
            st.guess_most = (unsigned)guess > st.guess_most ? (unsigned)guess : st.guess_most;
            back_now = guess > back_now ? guess : back_now;
        }
        send_stats();
        send_shares();
        if (frames_file != NULL) {
            fprintf(frames_file, "%.2f %u %u %.2f %d\n", now_ms(), shown ? next : 0, st.resim - resim_before, a, guess);
        }
    }
    session_events();
    if (role != STRESS && !over) {
        /* the other side gone quiet, or never in step: stop, and say so */
        double t = now_ms();
        shown_at = shown ? t : shown_at;
        if (started ? t - shown_at > SILENT_MOST : t - session_at > START_MOST) {
            snprintf(over_text, sizeof over_text, "The connection to the other player was lost.");
            host_log("netplay: %s", started ? "no frame for 10 s" : "not started in 60 s");
            over = 1;
        }
    }
    if (role != STRESS && started) {
        st.own_ms += now_ms() - began - ran;
        st.turns++;
    }
    return shown;
}

/* between frames, while the front end waits: the other side's packets taken and answered now, not at the next
   frame, so that its inputs and the ping aren't held up a frame */
void net_ahead(void) {
    if (ahead_on && gs != NULL && role != STRESS && !limited && started && !over && running >= 0 &&
        (save_all || running % sums_every == 0)) {
        state_mark_ahead();
    }
}

int net_frame(HOST_INPUT* in, int test_run) {
    int r;
    gk_take();
    r = frame_turn(in, test_run);
    gk_give();
    return r;
}

static void poll_now(void) {
    if (gs != NULL && role != STRESS && started && !over) {
        double t = now_ms();
        gekko_network_poll(gs);
        session_events();
        st.poll_ms += now_ms() - t;
        st.polls++;
    }
}

#ifdef __linux__
static void* poll_main(void* arg) {
    (void)arg;
    if (poll_cpu >= 0) {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(poll_cpu, &set);
        if (sched_setaffinity(0, sizeof set, &set) != 0) {
            host_log("netplay: no CPU %d for the polls", poll_cpu);
        }
    }
    pthread_mutex_lock(&gk);
    for (;;) {
        while (!poll_asked && !poll_stop) {
            pthread_cond_wait(&poll_cv, &gk);
        }
        if (poll_stop) {
            break;
        }
        poll_asked = 0;
        poll_now();
    }
    pthread_mutex_unlock(&gk);
    return NULL;
}
#endif

/* the poll thread started with the session (the caller holds the lock), and ended before the session's end */
static void poll_begin(void) {
#ifdef __linux__
    if (poll_thread && !poll_made) {
        poll_asked = poll_stop = 0;
        poll_made = pthread_create(&poller, NULL, poll_main, NULL) == 0;
        host_log("netplay: the polls between frames on a thread of their own%s", poll_made ? "" : ": not made");
    }
#endif
}

static void poll_end(void) {
#ifdef __linux__
    if (poll_made) {
        pthread_mutex_lock(&gk);
        poll_stop = 1;
        pthread_cond_signal(&poll_cv);
        pthread_mutex_unlock(&gk);
        pthread_join(poller, NULL);
        poll_made = 0;
    }
#endif
}

void net_poll(void) {
#ifdef __linux__
    if (poll_made) {
        /* asked, not waited for: a poll still going is enough */
        if (pthread_mutex_trylock(&gk) == 0) {
            poll_asked = 1;
            pthread_cond_signal(&poll_cv);
            pthread_mutex_unlock(&gk);
        }
        return;
    }
#endif
    poll_now();
}

/* for a front whose frames can take any time (the PC's): GekkoNet's frames ahead (each side's half of the gap,
   averaged), as frames up to 10% longer when ahead or shorter when behind, from a quarter frame on. It keeps the
   gap near none, so a front that can only leave frames out (net_slow) seldom has to. */
double net_pace(void) {
    float ahead;
    if (gs == NULL || role == STRESS || !started) {
        return 0;
    }
    gk_take();
    ahead = gekko_frames_ahead(gs);
    gk_give();
    ahead = ahead > 4 ? 4 : ahead < -4 ? -4 : ahead;
    return ahead >= 0.25f || ahead <= -0.25f ? 0.025 * ahead : 0;
}

/* for a front at a fixed rate (the MiSTer's, the 3DS's), added up each frame while it isn't 0 and dropped when it
   is: a frame left out at each +1, an extra frame run (not shown) at each -1. From three quarters of a frame ahead or
   behind, and slowly, as whole frames show: a gap that a stall left, which the sides' catching up closes, is gone
   before it adds up to a frame; a drift between the clocks is not. Delay-based, from half a frame short of the delay:
   nearer, the other side's input is in before the frame needs it, and a frame left out for the network's jitter
   only shows. */
double net_step(void) {
    float ahead, from = lockstep && delay > 1 ? (float)delay - 0.5f : 0.75f;
    if (gs == NULL || role == STRESS || !started) {
        return 0;
    }
    gk_take();
    ahead = gekko_frames_ahead(gs);
    gk_give();
    ahead = ahead > 4 ? 4 : ahead < -4 ? -4 : ahead;
    return ahead >= from || ahead <= -from ? 0.01 * ahead : 0;
}

void net_keep_presses(const HOST_INPUT* in) {
    coin_left |= in->coin;
    press_left |= test_turn ? 0 : in->player[0] & ~press_given & PRESS_BITS;
}

int net_wait_holds(void) {
    return !peer_catches_up && net_step() > 0;
}

/* a wait isn't owed: this side is three quarters of a frame or more ahead of the other, so it can't make the wait up.
   A side nearer even still catches up after a wait, which both sides may have shared (a late packet) */
int net_wait_free(void) {
    if (gs == NULL || role == STRESS || !started) {
        return 0;
    }
    return gekko_frames_ahead(gs) >= 0.75f;
}

double net_slow(void) {
    double s = net_step();
    return s > 0 ? s : 0;
}

int net_over(void) {
    return over;
}

/* for a front's status line: the session's ping (the handshake's before it starts), -1 unknown */
int net_ping(void) {
    if (gs != NULL && role != STRESS) {
        GekkoNetworkStats ns;
        gk_take();
        gekko_network_stats(gs, local == 0 ? 1 : 0, &ns);
        gk_give();
        if (ns.avg_ping > 0) {
            return (int)(ns.avg_ping + 0.5);
        }
    }
    return ping_ms >= 0 ? (int)(ping_ms + 0.5) : -1;
}

/* this side's room code once the STUN server answered, else "" */
const char* net_code(void) {
    return code_text;
}

/* while connecting: what this side is doing, for a front's screen */
const char* net_doing(void) {
    static char text[160];
    if (role == HOST) {
        snprintf(text, sizeof text, "Waiting for the other player");
    } else if (finding) {
        snprintf(text, sizeof text, "Looking for a game on this network");
    } else {
        snprintf(text, sizeof text, "Joining");
    }
    return text;
}

/* while connecting: 1 once a game or a player of another version was seen on this network */
int net_other_version(void) {
    return other_version;
}

int net_hosting(void) {
    return role == HOST;
}

int net_port(void) {
    return role == HOST ? port : 0;
}

/* the other side's IP:PORT: the one joined, or the one that joined; "" until known */
const char* net_peer(void) {
    return finding ? "" : peer;
}

int net_relayed(void) {
    return relayed || laned;
}

int net_way_lost(void) {
    return way_lost;
}

int net_lane(const char* relay, const char* ticket) {
    if (strlen(relay) >= sizeof lane_at || strlen(ticket) >= sizeof lane_ticket ||
        (strlen(ticket) != LANE_TICKET && strchr(ticket, ' ') == NULL)) {
        return 0;
    }
    snprintf(lane_at, sizeof lane_at, "%s", relay);
    snprintf(lane_ticket, sizeof lane_ticket, "%s", ticket);
    return 1;
}

/* the host, while waiting: the other side's code (as net_peer), so that this side's router lets its hello in */
int net_open_way(const char* code) {
    uint32_t ip;
    uint16_t p;
    if (role == HOST && turned && code_read(code, &ip, &p, NULL)) {
        tway_peer(ip, p);
        return 1;
    }
    if (role != HOST || net_relayed() || !code_read(code, &ip, &p, NULL)) {
        return 0;     /* through a relay this side's address stays its own */
    }
    address_text(punch_to, sizeof punch_to, ip, p);
    host_log("netplay: opening the way to %s", punch_to);
    return 1;
}

int net_lockstep(void) {
    return lockstep;
}

int net_delay(void) {
    return delay;
}

int net_share_first(void) {
    int first = !share_begun;
    share_begun = 1;
    return first;
}

int net_share(int slot, const void* piece, int size) {
    if (gs == NULL || role == STRESS || slot < 0 || slot >= SHARE_SLOTS || size <= 0 || size > SHARE_MOST) {
        return 0;
    }
    gk_take();
    memcpy(shares[slot].out, piece, (size_t)size);
    shares[slot].out_size = size;
    shares[slot].out_no++;
    shares[slot].tries = SHARE_TRIES;
    shares[slot].sent = 0;
    gk_give();
    return 1;
}

int net_shared(int slot, void* piece) {
    int n = 0;
    if (gs == NULL || role == STRESS || slot < 0 || slot >= SHARE_SLOTS) {
        return 0;
    }
    gk_take();
    if (shares[slot].fresh) {
        n = shares[slot].in_size;
        memcpy(piece, shares[slot].in, (size_t)n);
        shares[slot].fresh = 0;
    }
    gk_give();
    return n;
}

int net_mine(int pl) {
    return pl == local;
}

/* player pl's (0 or 1) delay and frames rolled back, -1 not known yet */
void net_side(int pl, int* own_delay, int* back) {
    *own_delay = pl == local ? delay : their_delay;
    *back = pl == local ? back_most : their_back;
}

int net_delay_auto(void) {
    return delay_auto && !lockstep;
}

const char* net_over_text(void) {
    static char text[320];
    snprintf(text, sizeof text, "%s", over_text[0] != 0 ? over_text : NET_LEFT);
    if (st.holds > 0) {
        size_t n = strlen(text);
        snprintf(text + n, sizeof text - n, " Their input stalled %u time%s (the longest %.1f s).", st.holds,
                 st.holds == 1 ? "" : "s", st.hold_most / 1000);
    }
    if (st.stops >= 10) {   /* a few a match are a network's; many are a mark of tampering */
        size_t n = strlen(text);
        snprintf(text + n, sizeof text - n, " Their input paused briefly %u times.", st.stops);
    }
    if (!lockstep && delay_auto && delay_lean == 0 && delay == delay_most && st.guess_n >= 3600 &&
        st.guess_sum / st.guess_n >= 3) {   /* a long way: auto at its most, and big corrections */
        size_t n = strlen(text);
        snprintf(text + n, sizeof text - n, " For a long distance, Auto (prefer delay) can make it steadier.");
    }
    return text;
}

void net_report(void) {
    GekkoRollbackStats r;
    NET_UDP_COUNTS calls;
    char more[48] = "";
    if (gs == NULL) {
        return;
    }
    poll_end();
    gekko_rollback_stats(gs, &r);
    if (role != STRESS && limited) {
        /* limited saving's other loads catch up from the last confirmed save, mispredicted or not */
        snprintf(more, sizeof more, "; %u to save a confirmed frame",
                 st.loads > r.total_count ? st.loads - r.total_count : 0);
    }
    host_log("netplay: %u frames, %u run again (%u loads; rollbacks %u, %.2f frames each, most %u%s), %u waits, "
             "%u saves", st.frames, st.resim, st.loads, r.total_count, r.avg_frames, r.max_frames, more, st.stalls,
             st.saves);
    if (st.frames > 1 && st.last_ms > st.first_ms) {
        double span = st.last_ms - st.first_ms;
        host_log("netplay: %.3f frames a second shown, over %.1f s", (st.frames - 1) * 1000.0 / span, span / 1000.0);
    }
    host_log("netplay: save %.3f ms (most %.3f), load %.3f ms (most %.3f), a frame run again %.3f ms; %u checksums, "
             "%.3f ms (most %.3f) of the saves", st.saves ? st.save_ms / st.saves : 0, st.save_most,
             st.loads ? st.load_ms / st.loads : 0, st.load_most, st.resim ? st.resim_ms / st.resim : 0, st.sums,
             st.sums ? st.sum_ms / st.sums : 0, st.sum_most);
    if (st.step_ms > 0) {
        host_log("netplay: the checksums' shares at the saves after theirs: %.3f ms a save (most %.3f)",
                 st.saves ? st.step_ms / st.saves : 0, st.step_most);
    }
    if (st.turns > 0) {
        host_log("netplay: its own time a frame, outside the game's frames: %.3f ms (the session's update %.3f, the "
                 "saves %.3f); between frames, %.3f ms in %.1f polls", st.own_ms / st.turns,
                 st.update_ms / st.turns, st.save_ms / st.turns, st.poll_ms / st.turns, (double)st.polls / st.turns);
        host_log("netplay: a frame's packets: %.1f sent in %.3f ms, %.1f read in %.3f ms (%.1f reads), sealing and "
                 "opening %.3f ms", (double)st.sends / st.turns, st.send_ms / st.turns, (double)st.got / st.turns,
                 st.read_ms / st.turns, (double)st.reads / st.turns, st.seal_ms / st.turns);
        net_udp_counts(&calls);
        if (net_udp_threaded() >= 0) {
            host_log("netplay: the socket's calls a frame on a thread of their own: %.1f sends, %.1f reads, %.1f "
                     "polls, %.3f ms in the sends and reads; %ld datagrams dropped",
                     (double)(calls.sends - st.calls_at.sends) / st.turns,
                     (double)(calls.reads - st.calls_at.reads) / st.turns,
                     (double)(calls.polls - st.calls_at.polls) / st.turns, (calls.ms - st.calls_at.ms) / st.turns,
                     net_udp_threaded());
        } else {
            host_log("netplay: the socket's calls a frame on the game's thread: %.1f sends, %.1f reads",
                     (double)(calls.sends - st.calls_at.sends) / st.turns,
                     (double)(calls.reads - st.calls_at.reads) / st.turns);
        }
#ifdef __linux__
        if (poll_thread) {
            host_log("netplay: the poll thread's lock waited %.2f times a frame, for %.3f ms a frame",
                     (double)st.lock_waits / st.turns, st.lock_ms / st.turns);
        }
#endif
    }
    if (st.saves_left > 0) {
        host_log("netplay: of %u saves, %u kept at their frame, %u at the next (its input a guess, %.3f ms, most "
                 "%.3f) and %u not (it wasn't)", st.saves, st.saves - st.saves_left, st.saves_late,
                 st.saves_late ? st.late_ms / st.saves_late : 0, st.late_most, st.saves_left - st.saves_late);
    }
    state_undo_report();
    if (st.sums > 1) {
        unsigned again = st.sums - 1 - st.sums_new;
        host_log("netplay: checksums after the first (%.3f ms): of frames saved for the first time %u, %.3f ms (most %.3f); "
                 "of frames saved again %u, %.3f ms", st.sum_first, st.sums_new, st.sums_new ? st.sum_new_ms / st.sums_new : 0,
                 st.sum_new_most, again, again ? (st.sum_ms - st.sum_first - st.sum_new_ms) / again : 0);
    }
    if (role != STRESS) {
        GekkoNetworkStats ns;
        gekko_network_stats(gs, local == 0 ? 1 : 0, &ns);
        host_log("netplay: ping %.1f ms (last %u), jitter %.1f ms; %u packets sent, %u lost on purpose",
                 ns.avg_ping, ns.last_ping, ns.jitter, st.sent, st.lost);
        host_log("netplay: frames ahead of the other side (half the gap): %.2f on average either way, most %.2f "
                 "ahead, %.2f behind", st.ahead_n ? st.ahead_sum / st.ahead_n : 0, st.ahead_most, st.behind_most);
        host_log("netplay: delay %d at the end%s, changed %u times", delay, delay_auto && !lockstep ? " (auto)" : "",
                 st.delay_changes);
        if (!lockstep) {
            host_log("netplay: frames shown on a guess at the other side's input: %.2f on average, most %u",
                     st.guess_n ? st.guess_sum / st.guess_n : 0, st.guess_most);
        }
        host_log("netplay: the other side's input stopped %u times for 0.1 s or more (the longest %.0f ms)",
                 st.holds, st.hold_most);
        if (!lockstep) {
            host_log("netplay: its new inputs came 3 frames or more apart %u times (the longest %.0f ms)", st.stops,
                     st.stop_most);
        }
        if (st.cut) {
            host_log("netplay: %u packets dropped by CVS2_NET_CUT", st.cut);
        }
    }
    host_log("netplay: %u desyncs%s", st.desyncs, st.desyncs ? " (see above)" : "");
    if (log_file != NULL) {
        fclose(log_file);
        log_file = NULL;
    }
    if (frames_file != NULL) {
        fclose(frames_file);
        frames_file = NULL;
    }
    if (role != STRESS && !over) {
        /* the other side told now, not at its timeout: a few times, as a packet may be lost */
        double until = now_ms() + LEAVE_MS;
        gekko_disconnect_actor(gs, local);
        while (now_ms() < until) {
            gekko_network_poll(gs);
            front->sleep_ms(5);
        }
    }
    if (relayed) {
        relay_close();
    }
    if (turned) {
        tway_close();
    } else if (laned) {
        lane_close();
    }
    gekko_destroy(&gs);
    crypto_wipe(&keys, sizeof keys);
    crypto_wipe(own_secret, sizeof own_secret);
}

/* a session over (after net_report) or one that never started: what it held let go and this side as before it, so
   that another can start. The front starts the game again after it, which puts the board's netplay settings back */
void net_close(void) {
    ANSWERS* answers[3] = { &welcomes, &refusals, &heres };
    int i;
    if (gs != NULL) {
        net_report();
    }
    if (relayed) {
        relay_close();
    }
    if (turned) {
        tway_close();
    } else if (laned) {
        lane_close();
    }
    for (i = 0; i < nlate; i++) {
        free(late[i].to.data);
        free(late[i].data);
    }
    nlate = 0;
    if (log_file != NULL) {
        fclose(log_file);
        log_file = NULL;
    }
    if (frames_file != NULL) {
        fclose(frames_file);
        frames_file = NULL;
    }
    net_udp_close();
    sock = NULL;
    unsaved = NULL;     /* GekkoNet's */
    state_close();
    crypto_wipe(&keys, sizeof keys);
    crypto_wipe(own_secret, sizeof own_secret);
    role = OFF;
    cfg_off = 1;        /* cvs2.cfg's net_host or net_join started this run's first session at most */
    port = own_port = 0;
    lane_at[0] = 0;
    crypto_wipe(lane_ticket, sizeof lane_ticket);
    peer[0] = peer_too[0] = stun_to[0] = code_text[0] = punch_to[0] = refused[0] = refused_maybe[0] = over_text[0] = 0;
    finding = relayed = laned = turned = lane_said = limited = lockstep = 0;
    other_version = 0;
    near_port = 0, lan_port = LAN_PORT;
    back_now = back_most = 0, their_delay = their_back = -1, stats_last = 0;
    memset(shares, 0, sizeof shares);
    share_last = 0;
    share_begun = 0;
    ping_ms = -1;
    round_over = -1;
    auto_lower = auto_first = 0;
    stop_newest = -1, stop_since = 0;
    pings_n = 0, pings_at = (unsigned)-1;
    stun_tries = 0;
    stun_last = 0;
    rolling_sum = 0;
    peer_catches_up = 0;
    local = booted = started = over = 0;
    next = adv_frame = 0;
    cut_from = 0;
    coin_for = (unsigned)-1, coin_left = 0;
    press_left = press_given = 0, test_turn = 0;
    memset(&shared, 0, sizeof shared);
    welcomed = ready = go = have_token = 0;
    join_key = 0;
    seq_out = seq_top = seq_seen = 0;
    seq_any = 0;
    data_mine = data_theirs = 0;
    data_have = data_acked = data_owed = data_agreed = 0;
    data_last = 0;
    memset(&st, 0, sizeof st);
    st.first_desync = -1, st.saved_top = -2;
    running = -1;
    events_seen = 0;
    for (i = 0; i < 3; i++) {
        memset(answers[i]->seen, 0, sizeof answers[i]->seen);
        answers[i]->second = 0, answers[i]->in_second = 0;
    }
}
