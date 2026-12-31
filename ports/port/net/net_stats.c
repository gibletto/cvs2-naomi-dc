/*
 * net_stats.c  A match's names, ping, frames rolled back and input delay, as text and drawn (net_stats.h)
 */

#include <stdio.h>
#include <string.h>

#include "lobby.h"
#include "lobby_tv.h"
#include "net_opts.h"
#include "net_play.h"
#include "net_stats.h"
#include "../sdl/menu_font.h"
#include "../sdl/menu_words.h"

typedef struct {
    char name[2][13], ping[16], tail[2][32];
    int ms, progress, at, of, newest;
} STATS;

static STATS shown;

int net_stats_shown(void) {
    int at, of;
    if (net_watch_paused()) {
        return 0;       /* the pause says it all */
    }
    return ((net_play() || net_watch_code()[0] != 0) && net_opt_stats() != STATS_NONE) || net_watch_progress(&at, &of);
}

/* a match watched: who plays, whether it's live, and how many watch */
static void read_watched(STATS* s) {
    int pl;
    s->ms = -1;
    s->progress = net_watch_progress(&s->at, &s->of);
    s->newest = net_watch_newest();
    if (net_watch_code()[0] == 0 || net_opt_stats() == STATS_NONE) {
        return;     /* a file, whose players it doesn't say */
    }
    for (pl = 0; pl < 2; pl++) {
        snprintf(s->name[pl], sizeof s->name[pl], "%.12s", tv_name(pl)[0] != 0 ? tv_name(pl) : "ANONYMOUS");
    }
    if (net_opt_stats() >= STATS_PING) {
        snprintf(s->tail[0], sizeof s->tail[0], tv_live() ? "LIVE" : "REPLAY");
        if (tv_others() > 1) {
            snprintf(s->tail[1], sizeof s->tail[1], "%d WATCHING", tv_others());
        }
    }
}

int net_stats_read(void) {
    STATS s;
    int pl, changed;
    memset(&s, 0, sizeof s);
    s.ms = net_ping();
    if (s.ms >= 0 && net_opt_stats() >= STATS_PING) {
        snprintf(s.ping, sizeof s.ping, "%dMS", s.ms > 9999 ? 9999 : s.ms);
    }
    if (net_watching()) {
        read_watched(&s);
    }
    for (pl = 0; pl < 2 && !net_watching(); pl++) {
        int delay, back, own = pl == (net_hosting() ? 0 : 1);
        net_side(pl, &delay, &back);
        snprintf(s.name[pl], sizeof s.name[pl], "%.12s", !lobby_meeting() ? (pl == 0 ? "P1" : "P2")
                                                         : own            ? lobby_name()
                                                                          : lobby_meet_name());
        if (delay < 0 || net_opt_stats() < STATS_ALL) {
            continue;
        }
        if (net_lockstep()) {
            snprintf(s.tail[pl], sizeof s.tail[pl], "D%d", delay > 99 ? 99 : delay);
        } else {
            snprintf(s.tail[pl], sizeof s.tail[pl], "R%d D%d", back > 99 ? 99 : back, delay > 99 ? 99 : delay);
        }
    }
    changed = memcmp(&s, &shown, sizeof s) != 0;
    shown = s;
    return changed;
}

/* x and y in the picture's pixels, each k of px's */
static int part(uint32_t* px, int k, int x, int y, const char* s, uint32_t color) {
    int i, n;
    for (n = 0; n < 2; n++) {       /* the outline, then the letters */
        for (i = n == 0 ? 0 : 4; i < (n == 0 ? 9 : 5); i++) {
            menu_text(px, STATS_W * k, STATS_H * k, (x + (n == 0 ? i % 3 - 1 : 0)) * k,
                      (y + (n == 0 ? i / 3 - 1 : 0)) * k, s, n == 0 ? 0xFF000000u : color, k);
        }
    }
    return x + (int)strlen(s) * 6;
}

static void progress_text(char* s, size_t n, int at, int of) {
    if (net_watch_newest()) {
        snprintf(s, n, "%d:%02d LIVE", at / 60, at % 60);
        return;
    }
    snprintf(s, n, "%d:%02d / %d:%02d", at / 60, at % 60, of / 60, of % 60);
}

static void progress_bar(uint32_t* px, int stride, int x, int y, int w, int h, int k, int at, int of) {
    int done = of > 0 ? (int)((long long)(w - 2 * k) * (at < of ? at : of) / of) : 0, i, j;
    for (j = 0; j < h; j++) {
        for (i = 0; i < w; i++) {
            int edge = i < k || j < k || i >= w - k || j >= h - k;
            px[(size_t)(y + j) * stride + x + i] = edge ? 0xFFFFFFFFu : i - k < done ? 0xFFFFD83Cu : 0xFF000000u;
        }
    }
}

static void darken(uint32_t* px, int w, int from, int to) {
    int i;
    for (i = from * w; i < to * w; i++) {
        px[i] = 0xFF000000u | (px[i] >> 2 & 0x3F3F3F);
    }
}

static void middle(uint32_t* px, int w, int h, int y, const char* s, uint32_t color) {
    menu_text(px, w, h, (w - menu_width(s, 2)) / 2, y, s, color, 2);
}

enum { BAR_W = 480, BAR_H = 14, BAR_Y = 34 };      /* below the picture's middle */

double net_watch_bar_at(int w, int h, int x, int y, int dragged) {
    int top = h / 2 + BAR_Y;
    if (!dragged && (y < top - 8 || y >= top + BAR_H + 8 || x < (w - BAR_W) / 2 - 8 || x >= (w + BAR_W) / 2 + 8)) {
        return -1;
    }
    x -= (w - BAR_W) / 2;
    return x < 0 ? 0 : x > BAR_W ? 1 : (double)x / BAR_W;
}

void net_watch_pause_draw(uint32_t* px, int w, int h) {
    static const char* const help[] = { "LEFT/RIGHT: 10 SECONDS, HOLD TO GO FASTER", "WITH AN ATTACK BUTTON: 30 SECONDS",
                                        "UP: SHOW THE TIME", "HOLD START TO RESTART, HOLD DOWN TO LEAVE" };
    int y = h / 2 + BAR_Y, at, of, i;
    char s[96];
    menu_paused(px, w, h);
    if (!net_watch_progress(&at, &of)) {
        return;
    }
    darken(px, w, h / 2 - 62, h / 2 - 28);      /* PAUSED's band made taller */
    darken(px, w, h / 2 + 28, y + 146);
    if (net_watch_code()[0] != 0) {
        int n = snprintf(s, sizeof s, "%.12s VS %.12s", tv_name(0)[0] != 0 ? tv_name(0) : tr("ANONYMOUS"),
                         tv_name(1)[0] != 0 ? tv_name(1) : tr("ANONYMOUS"));
        if (tv_others() > 1) {
            snprintf(s + n, sizeof s - (size_t)n, tr(", %d WATCHING"), tv_others());
        }
        middle(px, w, h, h / 2 - 52, s, 0xFFFFD83Cu);
    }
    progress_bar(px, w, (w - BAR_W) / 2, y, BAR_W, BAR_H, 2, at, of);
    progress_text(s, sizeof s, at, of);
    middle(px, w, h, y + 24, s, 0xFFFFFFFFu);
    for (i = 0; i < 4; i++) {
        middle(px, w, h, y + 54 + i * 22, tr(help[i]), 0xFFB0B0B0u);
    }
}

/* in the names' place: the time by the left side, large, and the bar by the right */
static void paint_progress(uint32_t* px, int k, int gap) {
    int left = STATS_W / 2 - gap, i;
    char now[16], all[16];
    snprintf(now, sizeof now, "%d:%02d", shown.at / 60, shown.at % 60);
    if (shown.newest) {
        snprintf(all, sizeof all, "LIVE");
    } else {
        snprintf(all, sizeof all, "/ %d:%02d", shown.of / 60, shown.of % 60);
    }
    left -= (int)strlen(all) * 6;
    part(px, k, left, 8, all, 0xFFFFFFFFu);
    left -= (int)strlen(now) * 12 + 2;
    for (i = 0; i < 9; i++) {
        menu_text(px, STATS_W * k, STATS_H * k, (left + i % 3 - 1) * k, (1 + i / 3) * k, now, 0xFF000000u, 2 * k);
    }
    menu_text(px, STATS_W * k, STATS_H * k, left * k, 2 * k, now, 0xFFFFD83Cu, 2 * k);
    progress_bar(px, STATS_W * k, (STATS_W / 2 + gap) * k, 3 * k, (STATS_W / 2 - gap - 4) * k, 12 * k, k, shown.at, shown.of);
}

void net_stats_paint(uint32_t* px, int k, int gap) {
    int pl;
    memset(px, 0, (size_t)(STATS_W * STATS_H * k * k) * sizeof *px);
    if (shown.progress) {
        paint_progress(px, k, gap);
        return;
    }
    for (pl = 0; pl < 2; pl++) {
        int left = STATS_W / 2 - gap, right = STATS_W / 2 + gap, x;
        int ping = (int)strlen(shown.ping), tail = (int)strlen(shown.tail[pl]);
        part(px, k, pl == 0 ? left - (int)strlen(shown.name[pl]) * 6 : right, 1, shown.name[pl], 0xFFFFFFFFu);
        x = pl == 0 ? left - (ping + tail + (ping != 0 && tail != 0)) * 6 : right;
        if (ping != 0) {
            x = part(px, k, x, 9, shown.ping, net_ping_color(shown.ms)) + 6;
        }
        part(px, k, x, 9, shown.tail[pl], 0xFFFFFFFFu);
    }
}
