/*
 * mister_net.c  The MiSTer front end's side of the netplay (port/net/net_play.c): its clock, the controls while the
 * other side is found, and the session's lines in the log and on the wrapper's OSD
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mister_front.h"
#include "naomi_host.h"
#include "net_play.h"
#include "net_report.h"
#include "lobby.h"
#include "../sdl/hunt.h"

static double now(void) {
    return (double)mister_us() / 1000.0;
}

static void wait_ms(int ms) {
    usleep((useconds_t)ms * 1000u);
}

/* a lobby's match: this side's code told, and the host's way opened to the joiner's. 1 when their code came, -1 when
   they never will */
static double match_from;
static int starting;    /* in net_start */
static int again;       /* the lobby gave another way to connect: from the start */

static int meet(char theirs[24], int* port) {
    int got = lobby_meet_tick(now(), net_code(), net_port(), theirs, port);
    if (got > 0 && lobby_meet_host() && strcmp(theirs, "NONE") != 0) {
        net_open_way(theirs);
    }
    again |= lobby_meet_moved();
    return got;
}

static int match_waiting(void) {
    char theirs[24];
    int port;
    if ((meet(theirs, &port) < 0 && lobby_meet_host()) || (again && starting)) {
        return 0;
    }
    return mister_lobby_connecting(0, lobby_meet_slow(now() - match_from)) && !mister_input_quit() && !mister_stopping();
}

/* while connecting: Start and Coin held, or the wrapper's stop, gives up */
static int waiting(void) {
    HOST_INPUT in = { 0 };
    if (lobby_meeting()) {
        return match_waiting();
    }
    mister_input_read(&in);
    mister_net_status(MISTER_NET_CONNECTING | (net_other_version() ? MISTER_NET_OTHER : 0), net_ping(), net_code());
    return !mister_input_quit() && !mister_stopping();
}

static void say(const char* text) {
    host_log("netplay: %s", text);
    mister_note(text);
    if (lobby_meeting()) {
        lobby_say(text);
    }
}

static NET_FRONT front = { now, wait_ms, waiting, say, say, hunt_keep, hunt_again, 0 };

int mister_net_catches_up(void) {
    return front.catches_up;
}

/* the state, and how the two sides agreed to play: 0x100 delay-based, the delay << 16 (auto's: MISTER_NET_AUTO) */
static unsigned agreed(unsigned state) {
    return state | (net_lockstep() ? 0x100u : 0) | (net_delay_auto() ? MISTER_NET_AUTO : 0) |
           (unsigned)net_delay() << 16;
}

/* 1 it runs, 0 it doesn't, -1 the TURN service failed and the lobby gives another way */
int mister_net_start(void) {
    int ok;
    front.rate = mister_rate();          /* the display's: fixed */
    front.catches_up = getenv("CVS2_NET_CATCHUP") != NULL && atoi(getenv("CVS2_NET_CATCHUP")) == 1;
    starting = 1;
    ok = net_start(&front);
    starting = 0;
    if (!ok && (again || (net_way_lost() && lobby_meet_fall()))) {
        return -1;
    }
    if (!ok) {
        if (net_way_lost()) {
            say("Netplay: the relay didn't answer.");
        }
        mister_net_status(MISTER_NET_OVER, -1, "");
        return 0;
    }
    if (net_play()) {
        mister_net_status(agreed(MISTER_NET_PLAYING), net_ping(), net_code());
    }
    return 1;
}

/* through the relay, or directly: known once both sides are at the meeting */
static int find_way(void) {
    const char *relay, *ticket;
    int way;
    while ((way = lobby_meet_way(&relay, &ticket)) == 0) {
        if (!match_waiting()) {
            return 0;
        }
        wait_ms(5);
    }
    again = 0;
    return way == 1 || (way == 2 && net_lane(relay, ticket));
}

/* the joiner has nothing to join till the host's code comes; a host with no code can still be found on this network */
static int find_host(void) {
    char theirs[24], to[32], *args[4] = { "", "--join", to, NULL };
    int port = 0, got, n = 3;
    while ((got = meet(theirs, &port)) == 0) {
        if (again) {
            return -1;
        }
        if (!mister_lobby_connecting(0, lobby_meet_slow(now() - match_from)) || mister_input_quit() || mister_stopping()) {
            return 0;
        }
        wait_ms(5);
    }
    if (got < 0) {
        return 0;
    }
    if (strcmp(theirs, "NONE") == 0) {
        snprintf(to, sizeof to, "lan:%d", port);
    } else {
        snprintf(to, sizeof to, "%s/%d", theirs, port);
    }
    net_args(&n, args);
    return 1;
}

static int try_match(void) {
    char* host[] = { "", "--host", NULL };
    int n = 2, r;
    if (!find_way()) {
        return 0;
    }
    if (lobby_meet_host()) {
        net_args(&n, host);
    } else if ((r = find_host()) <= 0) {
        return r;
    }
    r = mister_net_start();
    return r > 0 ? net_play() : r;
}

int mister_net_match(void) {
    int r;
    match_from = now();
    again = 0;
    front.fought = net_report_frame;
    mister_lobby_connecting(1, 0);
    while ((r = try_match()) < 0) {
        net_close();
    }
    return r;
}

void mister_net_end(void) {
    char left[96] = "";
    if (net_over()) {
        if (strncmp(net_over_text(), NET_LEFT, strlen(NET_LEFT)) == 0) {
            snprintf(left, sizeof left, "%s left the match", lobby_meet_name());
        } else {
            snprintf(left, sizeof left, "%s", net_over_text());
        }
        host_log("netplay: %s", net_over_text());
    }
    net_close();
    game_put_back();
    lobby_meet_end();
    lobby_open();
    if (left[0] != 0) {
        lobby_say(left);
    }
    mister_net_status(MISTER_NET_OFF, -1, "");
}

void mister_net_frame(void) {
    static unsigned n;
    mister_lobby_stats();
    if (++n % 60 == 0) {
        mister_net_status(agreed(net_over() ? MISTER_NET_OVER : MISTER_NET_PLAYING), net_ping(), net_code());
    }
}
