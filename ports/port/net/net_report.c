/*
 * net_report.c  Notes each round of a netplay match as the game decides it, and a finished game as one line of whole
 * numbers (the server's PROTOCOL.md lists them). A frame played on a guess can be taken back, so a frame is only read
 * once it's too old for that: both sides then read the same frames, and write the same line.
 */

#include <stdio.h>
#include <string.h>

#include "net_report.h"

enum { KEPT = 32, SURE = 20, ROUNDS = 9, WAITING = 4, FORMAT = 1 };     /* SURE: past the longest prediction window, 16 */

typedef struct {
    int who[2], winner, end, finish, time, life[2], combo[2];
} ROUND;

static HOST_FIGHT kept[KEPT];
static unsigned next;           /* the next frame to read */
static HOST_FIGHT last;         /* the frame read before it */
static ROUND rounds[ROUNDS];
static int nrounds;             /* -1: this game wasn't seen from its first round */
static unsigned frames;         /* the game's, while its rounds were played */
static char done[WAITING][REPORT_TEXT];
static int ndone;

void net_report_begin(void) {
    memset(&last, 0, sizeof last);
    next = frames = 0;
    ndone = 0;
    nrounds = -1;
}

/* the life left: 0 only once beaten, as a fighter can win on less than 1% */
static int percent(const HOST_FIGHTER* p) {
    int n = p->vital_max > 0 ? p->vitality * 100 / p->vital_max : 0;
    return p->vitality < 0 ? 0 : n < 1 ? 1 : n > 100 ? 100 : n;
}

static void put(char* to, int* at, int v) {
    if (*at < REPORT_TEXT - 12) {
        *at += snprintf(to + *at, (size_t)(REPORT_TEXT - *at), *at > 0 ? " %d" : "%d", v);
    }
}

/* the game's line: cleared is the sides that won it, a bit each */
static void finished(const HOST_FIGHT* f, int cleared) {
    char* to = done[ndone];
    int at = 0, i, k;
    if (ndone == WAITING) {
        return;
    }
    put(to, &at, FORMAT);
    put(to, &at, cleared == 1 ? 0 : cleared == 2 ? 1 : 2);
    put(to, &at, (int)(frames / 60) > 0 ? (int)(frames / 60) : 1);
    put(to, &at, f->battle_type);
    for (i = 0; i < 2; i++) {
        const HOST_FIGHTER* p = &f->pl[i];
        put(to, &at, p->groove_no);
        put(to, &at, p->team_cnt);
        for (k = 0; k < p->team_cnt && k < 4; k++) {
            put(to, &at, p->team_type[k]);
            put(to, &at, f->battle_type == 0 ? p->team_ratio[k] : 0);
        }
    }
    put(to, &at, nrounds);
    for (i = 0; i < nrounds; i++) {
        const ROUND* r = &rounds[i];
        const int v[] = { r->who[0], r->who[1], r->winner, r->end, r->finish, r->time, r->life[0], r->life[1], r->combo[0], r->combo[1] };
        for (k = 0; k < (int)(sizeof v / sizeof v[0]); k++) {
            put(to, &at, v[k]);
        }
    }
    ndone++;
    host_log("netplay: a finished game: %s", to);
}

/* a frame nothing can take back */
static void sure(const HOST_FIGHT* f) {
    int people = f->versus && !f->pl[0].cpu_flag && !f->pl[1].cpu_flag, i;
    if (people && f->round_no == 0 && !f->round_over && (last.round_over || !last.versus || nrounds < 0)) {
        nrounds = 0, frames = 0;
    }
    frames += people && !f->round_over;
    if (people && f->decided && !last.decided && nrounds >= 0) {
        if (f->round_no != nrounds || nrounds == ROUNDS) {
            nrounds = -1;
        } else {
            ROUND* r = &rounds[nrounds++];
            for (i = 0; i < 2; i++) {
                r->who[i] = last.pl[i].team_no;     /* the loser's next is already named in this frame */
                r->life[i] = percent(&f->pl[i]);
                r->combo[i] = f->pl[i].combo_most;
            }
            r->winner = f->winner == 0 || f->winner == 1 ? f->winner : 2;
            r->end = f->round_result;
            r->finish = f->finish;
            r->time = f->round_time;
            if (f->game_won != 0) {
                finished(f, f->game_won);
                nrounds = -1;
            }
        }
    }
    last = *f;
}

void net_report_frame(unsigned frame, const HOST_FIGHT* f) {
    kept[frame % KEPT] = *f;
    for (; frame >= SURE && next <= frame - SURE; next++) {
        sure(&kept[next % KEPT]);
    }
}

int net_report_take(char text[REPORT_TEXT]) {
    if (ndone == 0) {
        return 0;
    }
    memcpy(text, done[0], REPORT_TEXT);
    memmove(done[0], done[1], (size_t)(--ndone) * sizeof done[0]);
    return 1;
}
