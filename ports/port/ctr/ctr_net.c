/*
 * ctr_net.c  The 3DS front end's side of the netplay (port/net/net_play.c): delay-based only, as a rollback's saves
 * cost more than a frame here. Its clock; a session started from cvs2.cfg at the start or from the Netplay page
 * (ctr_netmenu.c, whose screen shows while the other side is found); the bottom screen's line during the match; each
 * frame's turn at the top screen's fixed rate, frames left out for a slower agreed rate; and the session let go when it
 * ends, so that the game plays on alone.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <3ds.h>

#include "naomi_host.h"
#include "net_play.h"
#include "ctr_front.h"
#include "ctr_render.h"
#include "../sdl/hunt.h"

#define TOP_HZ (268111856.0 / 4481136.0)     /* the top screen's refresh */

static double now(void) {
    return (double)svcGetSystemTick() * 1000.0 / SYSCLOCK_ARM11;
}

static void wait_ms(int ms) {
    svcSleepThread((s64)ms * 1000000);
}

static char why[320];       /* why the last session ended or couldn't start; "" when the player cancelled */
static int cancelled;

/* while connecting, each few ms: the player's cancel, or the system closing the game, gives up */
static int waiting(void) {
    if (!aptMainLoop()) {
        return 0;
    }
    hidScanInput();
    ctr_render_alive();
    if (!ctr_netmenu_lobby()) {
        cancelled = 1;
        return 0;
    }
    return 1;
}

static void tell(const char* text) {
    snprintf(why, sizeof why, "%s", text);
}

static double leave;        /* a frame's share of one this side leaves out for the agreed rate, slower than its own */

static void agreed_rate(double hz) {
    leave = hz < TOP_HZ ? 1.0 - hz / TOP_HZ : 0;
}

static NET_FRONT front = { now, wait_ms, waiting, NULL, tell, hunt_keep, hunt_again, 0, 1, TOP_HZ, agreed_rate };

/* Frames are left out only for the agreed rate, evenly: this side reads the other's frames a frame and more late, so
   its own count of frames ahead runs high, and frames held on it starve the other side of input. Truly ahead, a turn
   waits for the other side's input, which holds the frame as well. */
static double rate_debt;    /* the frames the agreed rate leaves out, added up: one held at each whole one */
static int waited;          /* the last turn waited for the other side's input */
static unsigned held, held_last, shown, rate_held;

/* an Old 3DS or 2DS can't keep a session's pace (CVS2_NET_O3DS=1 tries anyway, for tests) */
static int too_slow(void) {
    bool n3ds = false;
    APT_CheckNew3DS(&n3ds);
#ifdef OLD_3DS_TEST
    n3ds = false;
#endif
    return !n3ds && getenv("CVS2_NET_O3DS") == NULL;
}

const char* ctr_net_unable(void) {
    if (!too_slow()) {
        return NULL;
    }
    host_log("netplay: not on an Old 3DS or 2DS");
    return "NETPLAY NEEDS A NEW 3DS OR NEW 2DS XL: AN OLD 3DS OR 2DS CAN'T KEEP UP WITH THE OTHER SIDE.";
}

/* net_start with a command line's netplay arguments; when it doesn't start, all let go and why kept for the page */
static int start(int n, char** args) {
    rate_debt = leave = 0, waited = 0, held = held_last = shown = rate_held = 0;
    why[0] = 0, cancelled = 0;
    net_args(&n, args);
    if ((net_on() || config_get("net_host") != NULL || config_get("net_join") != NULL) && ctr_net_unable() != NULL) {
        tell(ctr_net_unable());
        net_close();
        return 0;
    }
    if (net_start(&front)) {
        return 1;
    }
    if (!cancelled && net_other_version()) {
        snprintf(why, sizeof why, "%s BOTH NEED THE SAME RELEASE.", net_hosting() ? "A PLAYER HERE HAS ANOTHER VERSION."
                                                                                 : "A GAME HERE RUNS ANOTHER VERSION.");
    } else if (why[0] == 0 && !cancelled) {
        snprintf(why, sizeof why, "Netplay couldn't start: see %s/%s.", CTR_HOME, CTR_LOG);
    }
    host_log("netplay: %s", cancelled ? "cancelled" : "not started");
    net_close();
    return 0;
}

/* CVS2_NET="--host PORT" or "--join IP:PORT" (env.txt's, or a test's), as a command line would give them, else
   cvs2.cfg's net_host or net_join: 0 when netplay was asked for and didn't start */
int ctr_net_start(void) {
    static char text[128], *args[16];
    const char* e = getenv("CVS2_NET");
    int n = 0;
    char* w;
    args[n++] = "cvs2";
    if (e != NULL && strlen(e) < sizeof text) {
        strcpy(text, e);
        for (w = strtok(text, " "); w != NULL && n < 15; w = strtok(NULL, " ")) {
            args[n++] = w;
        }
    }
    args[n] = NULL;
    return start(n, args);
}

/* the page's choice: --host PORT, or --join lan, CODE or IP:PORT */
static char chosen[2][64];

void ctr_net_choose(const char* flag, const char* value) {
    snprintf(chosen[0], sizeof chosen[0], "%s", flag);
    snprintf(chosen[1], sizeof chosen[1], "%s", value);
}

int ctr_net_chosen(void) {
    static char* args[4];
    args[0] = "cvs2", args[1] = chosen[0], args[2] = chosen[1], args[3] = NULL;
    host_log("netplay: from the Netplay page, %s %s", chosen[0], chosen[1]);
    return start(3, args);
}

const char* ctr_net_why(void) {
    return why;
}

/* ---- the session's frames, at the top screen's rate ---- */

/* a frame's time with the other side's packets read as they come */
static void hold(void) {
    double until = now() + 1000.0 / TOP_HZ;
    held++, held_last = host_frame();
    while (now() < until) {
        svcSleepThread(1000000);
        net_poll();
    }
}

/* the bottom screen's line, once a second: the session as it goes, or why it ended */
static void status(void) {
    char text[96];
    int ping = net_ping();
    if (net_over()) {
        snprintf(text, sizeof text, "NETPLAY OVER");
    } else if (ping >= 0) {
        snprintf(text, sizeof text, "NETPLAY P%d   ping %d ms   delay %d", net_hosting() ? 1 : 2, ping, net_delay());
    } else {
        snprintf(text, sizeof text, "NETPLAY P%d   delay %d", net_hosting() ? 1 : 2, net_delay());
    }
    ctr_options_net(text);
}

/* a turn of the session: 1 when a frame of the game ran, 0 when this side held a frame or waits for the other's input */
int ctr_net_frame(HOST_INPUT* in, int test_run) {
    if (!waited) {
        rate_debt += leave;
    }
    waited = 0;
    if (rate_debt >= 1) {
        rate_debt -= 1;
        rate_held++;
        net_keep_presses(in);
        hold();
        return 0;
    }
    if (net_frame(in, test_run)) {
        if (++shown % 60 == 1 || net_over()) {
            status();
        }
        return 1;
    }
    svcSleepThread(1000000);
    net_poll();
    waited = 1;
    if (net_over()) {
        status();
    }
    return 0;
}

/* the session's counts in the log, why it ended kept for the page, and all let go */
void ctr_net_end(void) {
    why[0] = 0;
    if (net_over()) {
        snprintf(why, sizeof why, "%s", net_over_text());
        host_log("netplay: %s", why);
    }
    host_log("netplay: %u frames held to keep in step, %u of them for the agreed rate (the last at frame %u)", held,
             rate_held, held_last);
    net_report();
    net_close();
}
