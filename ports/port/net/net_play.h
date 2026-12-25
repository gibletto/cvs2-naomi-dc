/*
 * net_play.h  Two players over UDP with rollback, and the rollback check (net_play.c), for any front end
 */

#ifndef NET_PLAY_H
#define NET_PLAY_H

#include "naomi_input.h"
#include "naomi_host.h"

/* what the front end gives the netplay */
typedef struct {
    double (*now_ms)(void);
    void (*sleep_ms)(int ms);
    int (*waiting)(void);                   /* while connecting, each few ms: 0 when the player gives up; or NULL */
    void (*title)(const char* text);        /* the connecting screen's line, then the game's; or NULL */
    void (*tell)(const char* text);         /* why it could not connect, for the player; or NULL */
    void (*keep)(unsigned frame);           /* test runs: the front end's writes before this frame; or NULL */
    void (*again)(unsigned frame);          /* test runs: those writes again, as the frame is run again; or NULL */
    int catches_up;                         /* 1: frames this side runs late are made up, run without being shown */
    int lockstep;                           /* 1: this side can't roll back (no time to run frames again): both
                                               sides play delay-based */
    double rate;                            /* the frames a second this side can't change (its display's); 0: any */
    void (*set_rate)(double hz);            /* the rate both sides agreed (the slower side's); or NULL */
    double screen_hz;                       /* its screen's refreshes a second, 0 unknown: from 120, the picture
                                               comes sooner, so auto's most delay is 3, not 2 */
    void (*fought)(unsigned frame, const HOST_FIGHT* f);    /* the fight after each frame, those run again too; or NULL */
} NET_FRONT;

int net_args(int* argc, char** argv);   /* takes out --host [PORT], --join CODE[/PORT]|IP:PORT|lan, --net off (cvs2.cfg's
                                           net_host and net_join left alone) and cvs2://join/CODE: 1 for netplay or
                                           the check */
const char* net_link(void);             /* a cvs2://join/CODE link's code, or "" */
int net_on(void);
int net_play(void);                     /* two players, not the check */
int net_start(const NET_FRONT* front);  /* before the game starts: the other side found, and its settings agreed */
void net_settings(int* unlock, int* freeplay, int* country, int* match_type, int* boss_rush);   /* the host's, for both (NULL: not that one) */
int net_frame(HOST_INPUT* in, int test_run);   /* the session's frames: 1 when a new one was shown */
void net_ahead(void);   /* at the end of a frame's own work, before the swap's wait: a kept frame's mark made now */
void net_poll(void);                    /* while waiting between frames, as often as it likes */
double net_slow(void);                  /* how much longer a frame should take, to let the other side catch up */
double net_pace(void);                  /* the same, either way (shorter when behind), for a front free to do both */
double net_step(void);                  /* a fixed-rate front's, added up: a frame left out at +1, one more at -1 */
void net_keep_presses(const HOST_INPUT* in);    /* a held frame's coin and new button presses, for the next frame
                                                   the session takes */
int net_wait_holds(void);               /* net_frame waited: 1 when that is a held frame, the front's schedule moved
                                           on (ahead of a side that doesn't catch up); 0 when the schedule stays */
int net_wait_free(void);                /* a wait isn't owed: this side is ahead, so it can't make the wait up */
int net_over(void);                     /* the other side left, or the session can't go on */
const char* net_over_text(void);        /* why, for the player */
#define NET_LEFT "The other player left the game."   /* when that's all */
int net_ping(void);                     /* ms, -1 unknown */
const char* net_code(void);             /* this side's room code, or "" */
const char* net_doing(void);            /* while connecting: hosting, looking on the LAN or joining, as text */
int net_other_version(void);    /* while connecting: another version seen on this network (never which) */
int net_hosting(void);
int net_port(void);                     /* the host's UDP port (0 when joining) */
const char* net_peer(void);             /* the other side's IP:PORT, "" until known */
int net_relayed(void);                  /* through a relay: hosting on one (net_relay), or the lobby's */
int net_way_lost(void);     /* net_start ended as the TURN service failed, and nothing has been said about it */
int net_lane(const char* relay, const char* ticket);   /* before net_start: both sides through the lobby's relay
                                           (lobby_relay.h) at NAME:PORT; 0 when they're no good.
                                           A ticket of two words is a login for a TURN service there (lobby_turn.h) */
int net_open_way(const char* code);     /* the host, while waiting: the other side's code; 0 when it isn't one */
int net_lockstep(void);                 /* 1: delay-based */
int net_delay(void);
int net_mine(int pl);                    /* player pl (0 or 1) is this side's */
/* small pieces the front ends give each other beside the game (players' own colours): SHARE_SLOTS of them, each up to
   SHARE_MOST bytes, sent sealed until the other side has it. Nothing in the game or its state depends on them */
enum { SHARE_SLOTS = 4, SHARE_MOST = 200 };
int net_share(int slot, const void* piece, int size);    /* 0 when there's no session to send it in yet */
int net_share_first(void);                  /* 1 once in each session: nothing was shared in it before */
int net_shared(int slot, void* piece);      /* the other side's, when a new one came (its bytes, any at all, to be
                                               checked): its size, else 0. piece holds SHARE_MOST */
void net_side(int pl, int* own_delay, int* back);   /* player pl's (0 or 1) delay and, in rollback, the most frames
                                                       guessed in the last half second; -1 not known yet */
int net_delay_auto(void);                /* 1: rollback's delay picked from the ping */
void net_report(void);
void net_close(void);                   /* the session over (net_report's counts logged if they weren't), or one that
                                           never started: all let go for another net_start, the game to be started
                                           again */

#endif
