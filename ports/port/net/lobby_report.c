/*
 * lobby_report.c  Finished games on their way to the server (lobby_report.h): each is kept till the server has it, in a
 * file too, so leaving the match or closing the game loses none. They go over a connection of its own that's only open
 * while there is one to send. The server keeps a game only when both players' reports are the same.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lobby_link.h"
#include "lobby_report.h"

enum { WAITING = 8, TRIES = 5, AGAIN_MS = 5000, ANSWER_MS = 20000 };

typedef struct {
    char id[24], text[LINK_LINE];       /* the match, and what's said: REPORT n key numbers */
} REPORT;

static char match_id[24], match_key[36];
static int games;               /* the match's so far */
static REPORT list[WAITING];
static int nlist, said, tries;
static LINK* sock;
static double retry_at, said_at;
static char path[512], at[160];         /* the file, and the server its games are for */
static void (*log_line)(const char* fmt, ...);

/* the file: a line each, the server, the match and what's said. It's gone once they all are */
static void keep(void) {
    FILE* f;
    int i;
    if (nlist == 0) {
        remove(path);
        return;
    }
    f = link_secret_file(path);
    for (i = 0; f != NULL && i < nlist; i++) {
        fprintf(f, "%s %s %s\n", at, list[i].id, list[i].text);
    }
    if (f == NULL || fclose(f) != 0) {
        log_line("lobby: finished games not sent yet couldn't be saved");
    }
}

void report_start(const char* file, const char* server, void (*log)(const char* fmt, ...)) {
    char line[LINK_LINE + 200], to[160];
    FILE* f;
    if (log_line != NULL) {
        return;
    }
    log_line = log;
    snprintf(path, sizeof path, "%s", file);
    snprintf(at, sizeof at, "%s", server);
    if ((f = fopen(path, "r")) == NULL) {
        return;
    }
    while (nlist < WAITING && fgets(line, sizeof line, f) != NULL) {
        REPORT* r = &list[nlist];
        if (sscanf(line, "%159s %23[a-z0-9] %511[^\r\n]", to, r->id, r->text) == 3 && strcmp(to, at) == 0 &&
            strncmp(r->text, "REPORT ", 7) == 0) {
            nlist++;
        }
    }
    fclose(f);
}

void report_match(const char* id, const char* key) {
    snprintf(match_id, sizeof match_id, "%s", id);
    snprintf(match_key, sizeof match_key, "%s", key);
    games = 0;
}

void report_game(const char* numbers) {
    REPORT* r = &list[nlist];
    games++;
    if (match_key[0] == 0 || nlist == WAITING) {
        return;
    }
    memcpy(r->id, match_id, sizeof r->id);
    if (snprintf(r->text, sizeof r->text, "REPORT %d %s %s", games, match_key, numbers) < (int)sizeof r->text) {
        nlist++;
        keep();
    }
}

static void hang_up(void) {
    link_close(sock);
    sock = NULL;
    said = 0;
}

static void drop_first(void) {
    memmove(list, list + 1, (size_t)(--nlist) * sizeof list[0]);
    memset(&list[nlist], 0, sizeof list[0]);
    said = tries = 0;
    keep();
}

void report_tick(double now_ms, const char* game, const char* token) {
    char line[LINK_LINE];
    if (nlist == 0) {
        return;
    }
    if (sock == NULL) {
        if (now_ms < retry_at) {
            return;
        }
        snprintf(line, sizeof line, "/api/report?game=%s&id=%s", game, list[0].id);
        sock = link_open(at, line, token);
        said_at = now_ms;
    }
    while (sock != NULL && said && link_read(sock, line)) {
        if (strncmp(line, "OK ", 3) == 0 && atoi(line + 3) == atoi(list[0].text + 7)) {
            char id[sizeof list[0].id];
            memcpy(id, list[0].id, sizeof id);
            log_line("lobby: the server has the match's game %d", atoi(line + 3));
            drop_first();
            if (nlist == 0 || strcmp(list[0].id, id) != 0) {
                hang_up();
                return;
            }
        }
    }
    if (sock != NULL && !said && link_state(sock) == LINK_OPEN) {
        link_say(sock, list[0].text);
        said = 1, said_at = now_ms;
    }
    if (sock == NULL || link_state(sock) == LINK_OVER || now_ms - said_at > ANSWER_MS) {
        int status = sock != NULL ? link_status(sock) : 0, heard = said;
        int refused = status >= 400 && status < 500 && status != 429;
        log_line("lobby: a finished game not sent (%s, %d, after %.1f s)", heard ? "no answer" : "no connection", status,
                 (now_ms - said_at) / 1000);
        hang_up();
        retry_at = now_ms + AGAIN_MS;
        /* one the server won't have is let go: only a count is lost. With no way to the server, it waits */
        if (refused || (heard && ++tries == TRIES)) {
            drop_first();
        }
    }
}
