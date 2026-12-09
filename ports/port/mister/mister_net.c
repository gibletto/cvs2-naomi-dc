/*
 * mister_net.c  The MiSTer front end's side of the netplay (port/net/net_play.c): its clock, the controls while the
 * other side is found, and the session's lines in the log and on the wrapper's OSD
 */

#include <stdlib.h>
#include <unistd.h>

#include "mister_front.h"
#include "naomi_host.h"
#include "net_play.h"
#include "../sdl/hunt.h"

static double now(void) {
    return (double)mister_us() / 1000.0;
}

static void wait_ms(int ms) {
    usleep((useconds_t)ms * 1000u);
}

/* while connecting: Start and Coin held, or the wrapper's stop, gives up */
static int waiting(void) {
    HOST_INPUT in = { 0 };
    mister_input_read(&in);
    mister_net_status(MISTER_NET_CONNECTING | (net_other_version() ? MISTER_NET_OTHER : 0), net_ping(), net_code());
    return !mister_input_quit() && !mister_stopping();
}

static void say(const char* text) {
    host_log("netplay: %s", text);
    mister_note(text);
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

int mister_net_start(void) {
    front.rate = mister_rate();          /* the display's: fixed */
    front.catches_up = getenv("CVS2_NET_CATCHUP") != NULL && atoi(getenv("CVS2_NET_CATCHUP")) == 1;
    if (!net_start(&front)) {
        mister_net_status(MISTER_NET_OVER, -1, "");
        return 0;
    }
    if (net_play()) {
        mister_net_status(agreed(MISTER_NET_PLAYING), net_ping(), net_code());
    }
    return 1;
}

void mister_net_frame(void) {
    static unsigned n;
    if (++n % 60 == 0) {
        mister_net_status(agreed(net_over() ? MISTER_NET_OVER : MISTER_NET_PLAYING), net_ping(), net_code());
    }
}
