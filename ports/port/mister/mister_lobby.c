/*
 * mister_lobby.c  The online lobby on the MiSTer: its screens (port/sdl/lobby_view.c) worked with the pads over the
 * stopped game, the screen while a match connects, and the names and ping at the top of a match
 */

#include <stdio.h>
#include <string.h>

#include "lobby.h"
#include "lobby_view.h"
#include "mister_front.h"
#include "naomi_input.h"
#include "net_play.h"
#include "net_stats.h"
#include "rd.h"
#include "../sdl/menu_font.h"
#include "../sdl/menu_words.h"
#include "../sdl/menu_look.h"

enum { REPEAT_FROM_MS = 350, REPEAT_MS = 90, STATS_FRAMES = 30, PAGE_FRAMES = 10 };

static uint32_t page[RD_WIDTH * RD_HEIGHT];
static int page_due;        /* frames until the lobby's page is drawn again */

static double ms(void) {
    return (double)mister_us() / 1000.0;
}

/* The pads as presses: what went down since the last call, a held direction again and again. The first call only
   notes what's held, so a button from the game doesn't answer for the player. */
static uint32_t last = ~0u;
static double again_at;

static uint32_t presses(HOST_INPUT* in, int again) {
    const uint32_t ways = JVS_UP | JVS_DOWN | JVS_LEFT | JVS_RIGHT;
    uint32_t held, down;
    memset(in, 0, sizeof *in);
    mister_input_read(in);
    held = in->player[0] | in->player[1];
    down = held & ~last;
    if (down & ways) {
        again_at = ms() + REPEAT_FROM_MS;
    } else if (again && (held & ways) != 0 && ms() >= again_at) {
        down |= held & ways;
        again_at = ms() + REPEAT_MS;
    }
    last = held;
    return down;
}

void mister_lobby_open(void) {
    last = ~0u, page_due = 0;
    lobby_view_open();
}

int mister_lobby_frame(const uint32_t* under, int* coins) {
    HOST_INPUT in;
    int moves = lobby_view_moves(), stay = 1;
    uint32_t p = presses(&in, !moves);
    *coins |= in.coin;      /* a coin put in here still counts */
    if (p != 0 && moves) {
        lobby_view_move(p);
    } else if ((p & JVS_B3) != 0) {
        words_turn();
    } else if (p != 0) {
        stay = lobby_view_act((p & JVS_UP) != 0, (p & JVS_DOWN) != 0, (p & JVS_LEFT) != 0, (p & JVS_RIGHT) != 0,
                              (p & (JVS_B1 | JVS_START)) != 0, (p & JVS_B2) != 0);
    }
    /* at once for a button, a few times a second for the list: each picture costs most of a frame */
    if (p != 0 || --page_due < 0) {
        page_due = PAGE_FRAMES - 1;
        memcpy(page, under, sizeof page);
        lobby_view_draw(page, RD_WIDTH, RD_HEIGHT, ms());
        mister_gl_show(page);
    }
    return stay;
}

static void line(int y, const char* s, uint32_t color, int scale) {
    menu_text(page, RD_WIDTH, RD_HEIGHT, (RD_WIDTH - menu_width(s, scale)) / 2, y, s, color, scale);
}

/* drawn only when it changes: a picture shown waits for the display, which the ping would count */
int mister_lobby_connecting(int fresh, int late) {
    static int was = -1;
    HOST_INPUT in;
    int now = late | (net_other_version() ? 2 : 0);
    uint32_t p;
    if (fresh) {
        last = ~0u, was = -1;
    }
    p = presses(&in, 1);
    if (lobby_meet_asks()) {
        if (!lobby_view_ask_act((p & (JVS_UP | JVS_DOWN)) != 0, (p & (JVS_B1 | JVS_START)) != 0, (p & JVS_B2) != 0)) {
            return 0;
        }
        if (p != 0 || was != 4 + lobby_meet_asks()) {
            was = 4 + lobby_meet_asks();
            lobby_view_ask_draw(page, RD_WIDTH, RD_HEIGHT);
            mister_gl_show(page);
        }
        return 1;
    }
    if (p & JVS_B2) {
        return 0;
    }
    if (now != was) {
        was = now;
        memset(page, 0, sizeof page);
        look_back(page, RD_WIDTH, RD_HEIGHT);
        line(170, tr("CONNECTING TO"), LOOK_VALUE, 2);
        line(206, lobby_meet_name(), LOOK_PICK, 4);
        if (now & 2) {
            line(270, tr("BOTH NEED THE SAME RELEASE"), LOOK_WARN, 2);
        } else if ((now & 1) && lobby_meet_direct()) {
            line(270, tr("STILL TRYING. SOME ROUTERS BLOCK DIRECT PLAY."), LOOK_WORD, 2);
            line(300, tr("THE RELAY CAN HELP: CANCEL, THEN PLAY BY RELAY."), LOOK_PICK, 2);
        } else if (now & 1) {
            line(270, tr("STILL TRYING. SOME ROUTERS BLOCK THIS"), LOOK_WORD, 2);
        }
        look_hint(page, RD_WIDTH, RD_HEIGHT, 32, RD_HEIGHT - 28, "BUTTON-2 CANCEL", 2);
        mister_gl_show(page);
    }
    return 1;
}

void mister_lobby_stats(void) {
    static uint32_t px[STATS_W * STATS_H];
    static unsigned n;
    static int on;
    if (!net_stats_shown()) {
        if (on) {
            rd_gl1_over(NULL, 0, 0, 0);
        }
        on = 0;
        return;
    }
    if (on && ++n % STATS_FRAMES != 0) {
        return;
    }
    if (net_stats_read() || !on) {
        net_stats_paint(px, 1, STATS_GAP + 16);   /* its letters are taller, down beside the timer */
        rd_gl1_over(px, STATS_X, STATS_W, STATS_H);
    }
    on = 1;
}
