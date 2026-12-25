/*
 * lobby.c  The online lobby's client (lobby.h). The server only introduces two players: the match itself is between
 * their games, as with a join code. Its messages are in the server's PROTOCOL.md.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "naomi_host.h"
#include "lobby.h"
#include "lobby_link.h"
#include "lobby_report.h"
#include "lobby_turn.h"
#include "net_opts.h"
#include "net_report.h"

#ifndef CVS2_VERSION_STR
#define CVS2_VERSION_STR ""
#endif

#define SERVER "https://decomp-lobby.com"
#define GAME "cvs2"
#ifdef CVS2_MISTER
#define DEVICE "MiSTer"
#elif defined(_WIN32)
#define DEVICE "Windows%20PC"
#else
#define DEVICE "Linux%20PC"
#endif

enum { ASKS = 8, WORDS = 10, IGNORES = 50, NO_ANSWER_MS = 45000, MEET_MS = 60000, CODE_MS = 8000, RELIST_MS = 1000,
       LOGIN_MS = 600000, LOGIN_AGAIN_MS = 60000, LOGIN_SOON_MS = 5000,
       DIRECT_MS = 30 /* about two frames */ };

static LINK* sock;                  /* the lobby; kept during a match, so the others see this side playing */
static LINK* meet_sock;             /* the meeting */
static int state, signing_in;
static int want_host, hosting;      /* listed again after a lost connection; listed now */
static double now, retry_at, asked_at, relist_at, tags_at;
static char tags_told[32];
static int tries;
static char note[168], token[80], fresh[80], name[LOBBY_NAME], my_id[12], code[16];
static LOBBY_GAME games[LOBBY_GAMES], asks[ASKS];
static int ngames, nasks;
static char ignored[IGNORES][LOBBY_NAME];   /* for the session, by name: told again to each new connection */
static int once_direct;             /* the player chose direct for the match they asked for or said yes to */
static LOBBY_GAME asking;           /* id "" when nobody is */
static char room[ROOM_CODE + 1];    /* the private lobby to be in: its code, "new" to make one, "" for the public one */
static int room_in;                 /* it let this side in */

static const char* server(void) {
    const char* s = getenv("CVS2_LOBBY") != NULL ? getenv("CVS2_LOBBY") : config_get("net_lobby");
    return s != NULL ? s : SERVER;
}

/* ---- this device's sign-in, beside the saves: the server it's for, then its key. Only ever sent to that server ---- */

static void token_read(void) {
    char line[256], at[160], t[80];
    FILE* f = fopen(host_save_path("lobby.key"), "r");
    token[0] = 0;
    if (f != NULL) {
        if (fgets(line, sizeof line, f) != NULL && sscanf(line, "%159s %79[A-Za-z0-9_-]", at, t) == 2 &&
            strcmp(at, server()) == 0) {
            snprintf(token, sizeof token, "%s", t);
        }
        fclose(f);
    }
}

static void token_write(void) {
    FILE* f = link_secret_file(host_save_path("lobby.key"));
    if (f == NULL || fprintf(f, "%s %s\n", server(), token) < 0) {
        host_log("lobby: lobby.key couldn't be written, so this device signs in again next time");
    }
    if (f != NULL) {
        fclose(f);
    }
}

/* ---- the connection ---- */

static void say(const char* text) {
    if (sock != NULL) {
        link_say(sock, text);
    }
}

static void renew_login(void);

static void drop(void) {
    link_close(sock);
    sock = NULL;
    ngames = nasks = hosting = 0;
    relist_at = 0;
    asking.id[0] = 0;
}

static void fail(const char* why) {
    drop();
    want_host = 0;
    state = LOBBY_FAILED;
    snprintf(note, sizeof note, "%.160s", why);
}

static void connect_now(void) {
    char path[64];
    drop();
    signing_in = token[0] == 0;
    state = LOBBY_OPENING;
    snprintf(path, sizeof path, "/api/lobby?game=" GAME "%s%s%s", tway_works() ? "&turn=1" : "", room[0] != 0 ? "&room=" : "", room);
    sock = link_open(server(), signing_in ? "/api/device?game=" GAME "&label=" DEVICE : path,
                     signing_in ? NULL : token);
    if (sock == NULL) {
        fail("net_lobby isn't an address the lobby can use");
    }
}

void lobby_open(void) {
    if (state == LOBBY_MATCHED && sock != NULL) {
        say("BACK");
        note[0] = 0;
        state = LOBBY_IN;
        return;
    }
    if (state != LOBBY_OFF && state != LOBBY_FAILED && state != LOBBY_MATCHED) {
        return;
    }
    note[0] = 0, tries = 0, want_host = 0;
    token_read();
    connect_now();
}

void lobby_close(void) {
    drop();
    want_host = 0;
    state = LOBBY_OFF;
    note[0] = 0;
}

/* the connection ended or was refused */
static void ended(void) {
    int status = link_status(sock);
    char why[LINK_LINE];
    int had_room = room[0] != 0, was_in = room_in, making = strcmp(room, "new") == 0;
    snprintf(why, sizeof why, "%s", link_why(sock));
    if (status != 0 && status != 401 && had_room && (!was_in || status == 404)) {
        room[0] = 0, room_in = 0;       /* never let in, or it's gone: the public one next */
    }
    if (status == 401 && !signing_in) {
        token[0] = 0;       /* removed on the website: this device signs in again */
        connect_now();
    } else if (status == 404 && had_room && !signing_in) {
        tries = 0;
        snprintf(note, sizeof note, "%s", was_in ? "That private lobby has closed" : "No private lobby has that code");
        connect_now();
    } else if (status == 503 && had_room) {
        fail(making ? "Too many private lobbies are open. Try again later" : "That private lobby is full");
    } else if (status == 403 && strncmp(why, "banned", 6) == 0) {
        snprintf(note, sizeof note, "This account is %.150s", why);
        host_log("lobby: refused (403)");
        drop();
        want_host = 0, state = LOBBY_FAILED;
    } else if (status == 429) {
        fail("Too many tries. Wait a few minutes");
    } else if (status != 0) {
        snprintf(why, sizeof why, "The lobby can't be reached now (%d)", status);
        fail(why);
    } else if (!signing_in && (state == LOBBY_IN || tries > 0) && tries < 6) {
        /* lost: again after 2 seconds, then 4, 8... */
        drop();
        state = LOBBY_OPENING;
        retry_at = now + (2000 << tries++);
        snprintf(note, sizeof note, "Connection lost. Trying again");
    } else {
        host_log("lobby: %s", why);
        fail(strstr(why, "libcurl") != NULL ? "The lobby needs libcurl.so.4 on this system" : "Couldn't reach the lobby");
    }
}

/* the match both sides now meet for; 0 when the server's words make no sense */
static int meet(const char* side, const char* id, const char* with);

/* ---- what the server says ---- */

static int find(const LOBBY_GAME* list, int n, const char* id) {
    int i;
    for (i = 0; i < n && strcmp(list[i].id, id) != 0; i++) {
    }
    return i < n ? i : -1;
}

static void take_out(LOBBY_GAME* list, int* n, const char* id) {
    int i = find(list, *n, id);
    if (i >= 0) {
        memmove(list + i, list + i + 1, (size_t)(--*n - i) * sizeof *list);
    }
}

/* in its place by what they do, after those there before; a full list loses its last */
static void put_in(const LOBBY_GAME* g) {
    int at;
    take_out(games, &ngames, g->id);
    for (at = 0; at < ngames && games[at].doing <= g->doing; at++) {
    }
    if (at < LOBBY_GAMES) {
        ngames -= ngames == LOBBY_GAMES;
        memmove(games + at + 1, games + at, (size_t)(ngames - at) * sizeof *games);
        games[at] = *g;
        ngames++;
    }
}

static void set_game(LOBBY_GAME* g, char** w, int n) {
    const char* ping = n >= 8 ? w[7] : n >= 5 ? w[4] : "";      /* RELAY/DIRECT, or one number */
    const char* direct = strchr(ping, '/');
    memset(g, 0, sizeof *g);
    snprintf(g->id, sizeof g->id, "%s", w[1]);
    snprintf(g->name, sizeof g->name, "%s", w[2]);
    snprintf(g->region, sizeof g->region, "%s", w[3]);
    g->ping = atoi(ping);
    g->direct = direct != NULL ? atoi(direct + 1) : 0;
    g->asks_direct = n == 6 && strcmp(w[5], "direct") == 0;
    if (n == 9 || n == 6) {
        g->ignored = strcmp(w[n - 1], "always") == 0 ? IGNORE_ALWAYS : strcmp(w[n - 1], "session") == 0 ? IGNORE_SESSION : IGNORE_NO;
    }
    if (n >= 7) {
        snprintf(g->version, sizeof g->version, "%s", w[4]);
        snprintf(g->mode, sizeof g->mode, "%s", w[5]);
        snprintf(g->edition, sizeof g->edition, "%s", w[6]);
    }
}

static int is(char** w, int n, const char* word, int words) {
    return n >= words && strcmp(w[0], word) == 0;
}

/* this side's game: word is HOST to list it, or SET for the lobby to know it and whether challenges are welcome */
static void tell_game(const char* word) {
    static const char* const editions[GAMES] = { "arcade", "us", "dc", "dcen" };
    char line[LINK_LINE];
    snprintf(line, sizeof line, "%s %s %s %s%s", word, CVS2_VERSION_STR[0] != 0 ? CVS2_VERSION_STR : "DEV",
             net_opt_delay_only() ? "delay" : "rollback", editions[game_offer()],
             word[0] == 'H' ? "" : net_opt_challenges() ? " on" : " off");
    say(line);
}

/* this side's settings the others see beside its game: sent when they change, once they stay put */
static void tell_tags(void) {
    int arcade = game_offer() <= GAME_0008, match = arcade && config_match_type() > 0 ? config_match_type() : 0;
    char tags[32], line[LINK_LINE];
    snprintf(tags, sizeof tags, "%s%s%s", arcade ? host_match_names[match] : "", arcade && host_unlock ? "," : "",
             host_unlock ? "bosses" : "");
    if (strcmp(tags, tags_told) == 0) {
        tags_at = 0;
    } else if (tags_at == 0) {
        tags_at = now + RELIST_MS;
    } else if (now >= tags_at) {
        tags_at = 0;
        snprintf(tags_told, sizeof tags_told, "%s", tags);
        snprintf(line, sizeof line, "TAGS %s", tags[0] != 0 ? tags : "none");
        say(line);
    }
}

/* the place of a name in the session's ignored, or -1; "" finds a free one */
static int ignored_at(const char* who) {
    int i;
    for (i = 0; i < IGNORES && strcmp(ignored[i], who) != 0; i++) {
    }
    return i < IGNORES ? i : -1;
}

static void tell_ignore(const LOBBY_GAME* g, int how) {
    static const char* const words[] = { "no", "session", "always" };
    char line[LINK_LINE];
    snprintf(line, sizeof line, "IGNORE %s %s", g->id, words[how]);
    say(line);
}

/* someone ignored for the session, met on a new connection */
static void tell_again(const LOBBY_GAME* g) {
    if (g->ignored == IGNORE_NO && ignored_at(g->name) >= 0) {
        tell_ignore(g, IGNORE_SESSION);
    }
}

static void heard(char** w, int n) {
    LOBBY_GAME g;
    if (is(w, n, "CODE", 3)) {
        snprintf(code, sizeof code, "%s", w[1]);
        snprintf(fresh, sizeof fresh, "%s", w[2]);
        state = LOBBY_CODE;
    } else if (is(w, n, "OK", 2) && fresh[0] != 0) {
        memcpy(token, fresh, sizeof token);
        memset(fresh, 0, sizeof fresh);
        token_write();
        connect_now();
    } else if (is(w, n, "EXPIRED", 1)) {
        fail("That code ran out");
    } else if (is(w, n, "HELLO", 4)) {
        snprintf(my_id, sizeof my_id, "%s", w[1]);
        snprintf(name, sizeof name, "%s", w[2]);
        state = LOBBY_IN;
        tags_told[0] = 0, tags_at = 0;
        if (tries > 0) {
            note[0] = 0, tries = 0;     /* back after a lost connection */
        }
        tell_game("SET");
        if (want_host) {
            lobby_host(1);
        }
    } else if (is(w, n, "ROOM", 2) && strlen(w[1]) == ROOM_CODE && strspn(w[1], ROOM_LETTERS) == ROOM_CODE) {
        snprintf(room, sizeof room, "%s", w[1]);
        room_in = 1;
    } else if (is(w, n, "ADD", 7)) {
        if (strcmp(w[1], my_id) == 0) {
            hosting = 1;
        } else {
            set_game(&g, w, n);
            put_in(&g);
            tell_again(&g);
        }
    } else if (is(w, n, "IDLE", 8) || is(w, n, "BUSY", 5) || is(w, n, "PLAYING", 5)) {
        if (strcmp(w[1], my_id) == 0) {
            hosting = 0;
        } else {
            set_game(&g, w, n);
            g.doing = w[0][0] == 'I' ? LOBBY_IDLE : w[0][0] == 'B' ? LOBBY_BUSY : LOBBY_PLAYING;
            put_in(&g);
            tell_again(&g);
        }
    } else if (is(w, n, "TAGS", 3)) {
        int i;
        for (i = 0; i < ngames; i++) {
            if (strcmp(games[i].id, w[1]) == 0) {
                snprintf(games[i].tags, sizeof games[i].tags, "%s", w[2]);
            }
        }
    } else if (is(w, n, "DEL", 2)) {
        take_out(games, &ngames, w[1]);
    } else if (is(w, n, "ASK", 4)) {
        set_game(&g, w, n);
        if (ignored_at(g.name) >= 0) {
            tell_ignore(&g, IGNORE_SESSION);
        } else if (nasks < ASKS) {
            asks[nasks++] = g;
        }
    } else if (is(w, n, "GONE", 2)) {
        take_out(asks, &nasks, w[1]);
    } else if (is(w, n, "MATCH", 4)) {
        nasks = hosting = want_host = 0;
        relist_at = 0;
        asking.id[0] = 0;
        if (meet(w[2], w[1], w[3])) {
            state = LOBBY_MATCHED;
        } else {
            fail("The lobby closed the connection");
        }
    } else if (is(w, n, "DENIED", 3)) {
        snprintf(note, sizeof note, strcmp(w[2], "no") == 0      ? "%s can't play now"
                                    : strcmp(w[2], "taken") == 0 ? "%s is in a match"
                                                                 : "%s left", asking.name);
        asking.id[0] = 0;
    } else if (is(w, n, "UNLISTED", 1)) {
        want_host = 0;
        snprintf(note, sizeof note, "You were away, so your game was closed");
    } else if (is(w, n, "ERR", 2)) {
        asking.id[0] = 0;
        if (strcmp(w[1], "denied") == 0 || strcmp(w[1], "closed") == 0) {
            snprintf(note, sizeof note, "%s can't play now", asking.name);
        } else {
            snprintf(note, sizeof note, "%s", strcmp(w[1], "version") == 0 ? "Both players need the same version"
                                              : strcmp(w[1], "gone") == 0  ? "They're not free now"
                                                                           : "They're busy. Try again soon");
        }
    } else if (is(w, n, "BYE", 2)) {
        if (strcmp(w[1], "signedout") == 0) {
            token[0] = 0;
        }
        if (state == LOBBY_MATCHED) {
            drop();         /* the match goes on without it */
            return;
        }
        if (strcmp(w[1], "quiet") == 0 || strcmp(w[1], "closed") == 0) {
            room[0] = 0, room_in = 0;
            fail(w[1][0] == 'c' ? "The private lobby was closed by its maker" : "The private lobby closed: no matches for a while");
            return;
        }
        fail(strcmp(w[1], "elsewhere") == 0   ? "Your account joined the lobby somewhere else"
             : strcmp(w[1], "banned") == 0    ? "This account is banned"
             : strcmp(w[1], "signedout") == 0 ? "This device was signed out"
             : strcmp(w[1], "renamed") == 0   ? "Your player name was changed. See your account page"
             : strcmp(w[1], "update") == 0    ? "Update the game to play online"
                                              : "The lobby closed the connection");
    }
}

static int split(char* line, char** w) {
    int n = 0;
    char* p = strtok(line, " ");
    for (; p != NULL && n < WORDS; p = strtok(NULL, " ")) {
        w[n++] = p;
    }
    return n;
}

void lobby_tick(double now_ms) {
    char line[LINK_LINE] = "", *w[WORDS], game[REPORT_TEXT];
    now = now_ms;
    report_start(host_save_path("lobby.games"), server(), host_log);
    while (net_report_take(game)) {
        report_game(game);
    }
    if (token[0] != 0) {
        report_tick(now_ms, GAME, token);
    }
    renew_login();
    if (state == LOBBY_OPENING && sock == NULL && now >= retry_at) {
        connect_now();
    }
    while (sock != NULL && link_read(sock, line)) {
        heard(w, split(line, w));
    }
    link_wipe(line, sizeof line);
    if (sock != NULL && link_state(sock) == LINK_OVER) {
        if (state == LOBBY_MATCHED) {
            drop();
        } else {
            ended();
        }
    }
    if (asking.id[0] != 0 && now - asked_at > NO_ANSWER_MS) {
        snprintf(note, sizeof note, "%s didn't reply", asking.name);
        say("CANCEL");
        asking.id[0] = 0;
    }
    if (state == LOBBY_IN) {
        tell_tags();
    }
    if (relist_at != 0 && now >= relist_at) {
        relist_at = 0;
        tell_game("SET");
    }
}

/* ---- what the player does ---- */

void lobby_relist(void) {
    relist_at = state == LOBBY_IN ? now + RELIST_MS : 0;
}

static void room_go(const char* to) {
    snprintf(room, sizeof room, "%s", to);
    room_in = 0;
    note[0] = 0, tries = 0, want_host = 0;
    if (state == LOBBY_IN) {
        connect_now();
    }
}

void lobby_room_make(void) {
    room_go("new");
}

void lobby_room_join(const char* to) {
    if (strlen(to) == ROOM_CODE && strspn(to, ROOM_LETTERS) == ROOM_CODE) {
        room_go(to);
    }
}

void lobby_room_leave(void) {
    room_go("");
}

const char* lobby_room(void) {
    return room_in ? room : "";
}

void lobby_host(int on) {
    want_host = on;
    note[0] = 0;
    if (state != LOBBY_IN || on == hosting) {
        return;
    }
    if (on) {
        lobby_cancel();
        tell_game("HOST");
    } else {
        nasks = 0;
        say("UNHOST");
    }
}

int lobby_direct_better(const LOBBY_GAME* g) {
    return g->direct > 0 && g->ping - g->direct >= DIRECT_MS;
}

int lobby_same(const LOBBY_GAME* g) {
    return g->version[0] == 0 || strcmp(g->version, CVS2_VERSION_STR[0] != 0 ? CVS2_VERSION_STR : "DEV") == 0;
}

/* 1.2.3 or 1.2.3-rc4 as four numbers, a release after its candidates; 0 for anything else */
static int version_numbers(const char* v, int n[4]) {
    char end;
    n[3] = 9999;
    return sscanf(v, "%4d.%4d.%4d%c", &n[0], &n[1], &n[2], &end) == 3 ||
           sscanf(v, "%4d.%4d.%4d-rc%4d%c", &n[0], &n[1], &n[2], &n[3], &end) == 4;
}

int lobby_newer(const LOBBY_GAME* g) {
    int theirs[4], ours[4], i;
    if (!version_numbers(g->version, theirs) || !version_numbers(CVS2_VERSION_STR, ours)) {
        return 0;
    }
    for (i = 0; i < 3 && theirs[i] == ours[i]; i++) {
    }
    return (theirs[i] > ours[i]) - (theirs[i] < ours[i]);
}

static int wants_direct(void) {
    return net_opt_direct() || once_direct;
}

void lobby_join(int i, int direct) {
    char line[LINK_LINE];
    if (state != LOBBY_IN || i < 0 || i >= ngames || asking.id[0] != 0) {
        return;
    }
    note[0] = 0;
    if (games[i].doing > LOBBY_IDLE) {
        snprintf(note, sizeof note, games[i].doing == LOBBY_BUSY ? "%s isn't taking challenges" : "%s is in a match",
                 games[i].name);
        return;
    }
    if (!lobby_same(&games[i])) {
        snprintf(note, sizeof note, "%s has version %s", games[i].name, games[i].version);
        return;
    }
    if (hosting) {
        lobby_host(0);
    }
    asking = games[i];
    asked_at = now;
    once_direct = direct;
    /* a server that tells both pings knows the last word */
    snprintf(line, sizeof line, "JOIN %s %s%s", asking.id, asking.version, wants_direct() && asking.direct > 0 ? " direct" : "");
    say(line);
}

void lobby_cancel(void) {
    if (asking.id[0] != 0) {
        say("CANCEL");
        asking.id[0] = 0;
    }
}

void lobby_answer(int answer) {
    char line[LINK_LINE];
    if (nasks > 0) {
        snprintf(line, sizeof line, "%s %s", answer != ANSWER_NO ? "ACCEPT" : "DENY", asks[0].id);
        if (answer != ANSWER_NO) {      /* a no leaves the choice made for the player being asked */
            once_direct = answer == ANSWER_DIRECT;
        }
        say(line);
        take_out(asks, &nasks, asks[0].id);
    }
}

void lobby_ignore(const LOBBY_GAME* g, int how) {
    LOBBY_GAME who = *g;        /* g may be one of those taken out here */
    int i = ignored_at(who.name);
    if (i >= 0) {
        ignored[i][0] = 0;
    }
    if (how == IGNORE_SESSION && (i = ignored_at("")) >= 0) {
        snprintf(ignored[i], sizeof ignored[i], "%s", who.name);
    }
    tell_ignore(&who, how);
    if (how != IGNORE_NO) {
        take_out(asks, &nasks, who.id);
    }
}

int lobby_state(void) {
    return state;
}

const char* lobby_note(void) {
    return note;
}

void lobby_say(const char* text) {
    snprintf(note, sizeof note, "%s", text);
}

const char* lobby_name(void) {
    return name;
}

const char* lobby_code(void) {
    return code;
}

const char* lobby_link(int qr) {
    static char link[160];
    char* to;
    const char* c;
    if (!qr) {
        snprintf(link, sizeof link, "%s/link?code=%s", server(), code);
        return link;
    }
    snprintf(link, sizeof link, "%s/L/", server());
    for (to = link; *to != 0; to++) {
        *to = *to >= 'a' && *to <= 'z' ? (char)(*to - 'a' + 'A') : *to;
    }
    for (c = code; *c != 0 && to < link + sizeof link - 1; c++) {
        if (*c != '-') {
            *to++ = *c;
        }
    }
    *to = 0;
    return link;
}

int lobby_games(void) {
    return ngames;
}

const LOBBY_GAME* lobby_game(int i) {
    return &games[i];
}

int lobby_hosting(void) {
    return hosting;
}

const LOBBY_GAME* lobby_asking(void) {
    return asking.id[0] != 0 ? &asking : NULL;
}

const LOBBY_GAME* lobby_asked(void) {
    return nasks > 0 ? &asks[0] : NULL;
}

/* ---- the meeting ---- */

static char meet_id[24], meet_name[LOBBY_NAME];
static int meet_host, met, told, meet_over;
static int way, way_told;                       /* lobby_meet_way's */
static char relay_at[48], relay_ticket[TWAY_LOGIN];
static int by_turn;                             /* the relay is a TURN service, and the ticket a login for it */
static LINK* login_sock;                        /* asking for the next one */
static double login_at, login_asked;            /* when to, and when it last did */
static int turn_tries, fell, moved;             /* TURN's tries that failed, 2 at most; this side's own failure is still
                                                   to be told; the lobby starts both sides over, or gave another way */
static int way_ask;                             /* no relay: 1 the player is asked, 2 they said yes or chose it before */
static double meet_from, meet_retry;

static int meet(const char* side, const char* id, const char* with) {
    lobby_meet_end();
    if (strlen(id) >= sizeof meet_id || strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789") != strlen(id) ||
        (strcmp(side, "host") != 0 && strcmp(side, "join") != 0)) {
        return 0;
    }
    snprintf(meet_id, sizeof meet_id, "%s", id);
    snprintf(meet_name, sizeof meet_name, "%s", with);
    meet_host = side[0] == 'h';
    return 1;
}

void lobby_meet_end(void) {
    link_close(login_sock);
    login_sock = NULL;
    link_close(meet_sock);
    meet_sock = NULL;
    meet_id[0] = meet_name[0] = 0;
    meet_host = met = told = meet_over = way = way_told = way_ask = by_turn = turn_tries = fell = moved = 0;
    memset(relay_ticket, 0, sizeof relay_ticket);
    meet_from = meet_retry = 0;
}

/* the way isn't known any more: another is coming, with new codes */
static void way_again(double now_ms) {
    link_close(login_sock);
    login_sock = NULL;
    way = way_told = way_ask = by_turn = met = told = 0;
    memset(relay_ticket, 0, sizeof relay_ticket);
    meet_from = now_ms;
}

int lobby_meet_fall(void) {
    if (meet_id[0] == 0 || !by_turn || meet_over) {
        return 0;
    }
    way_again(now);
    link_close(meet_sock);      /* opened again with try=2, or then without turn=1, which tells the lobby */
    meet_sock = NULL;
    meet_retry = 0;
    turn_tries++;
    fell = 1;
    return 1;
}

int lobby_meet_moved(void) {
    int was = moved;
    moved = 0;
    return was;
}

void lobby_meet_leave(void) {
    if (meet_id[0] != 0) {
        link_close(meet_sock);
        meet_sock = NULL;
        meet_over = 1;
    }
}

static double login_ms(void) {
    const char* e = getenv("CVS2_LOGIN_MS");        /* tests: sooner */
    return e != NULL ? atof(e) : LOGIN_MS;
}

/* A login for the TURN service is short, in case it gets out, so a match asks for another long before it ends. On a
   connection of its own, as the lobby's may have dropped */
static void renew_login(void) {
    char line[LINK_LINE], *w[WORDS];
    if (!by_turn || meet_id[0] == 0) {
        return;
    }
    if (login_at - now > login_ms() || login_asked > now) {     /* a front's clock in a match isn't the one it waited by */
        login_at = now + login_ms();
        login_asked = 0;
    }
    if (login_sock == NULL && (now >= login_at || (tway_wants() && now - login_asked >= LOGIN_SOON_MS))) {
        login_asked = now;
        snprintf(line, sizeof line, "/api/login?game=" GAME "&id=%s", meet_id);
        login_sock = link_open(server(), line, token);
        login_at = now + LOGIN_AGAIN_MS;
    }
    if (login_sock != NULL && link_read(login_sock, line)) {
        if (split(line, w) >= 4 && strcmp(w[0], "TURN") == 0) {
            tway_login(w[2], w[3]);
            login_at = now + login_ms();
        }
        link_wipe(line, sizeof line);
        link_close(login_sock);
        login_sock = NULL;
    }
    if (login_sock != NULL && (link_state(login_sock) == LINK_OVER || now >= login_at)) {
        link_close(login_sock);
        login_sock = NULL;
    }
}

int lobby_meeting(void) {
    return meet_id[0] != 0;
}

int lobby_meet_host(void) {
    return meet_host;
}

const char* lobby_meet_name(void) {
    return meet_name;
}

static int meet_failed(const char* why) {
    link_close(meet_sock);
    meet_sock = NULL;
    meet_over = 1;
    snprintf(note, sizeof note, "%s", why);
    return -1;
}

int lobby_meet_way(const char** relay, const char** ticket) {
    *relay = relay_at;
    *ticket = relay_ticket;
    return meet_over && way == 0 ? -1 : way;
}

int lobby_meet_direct(void) {
    return way == 1 && way_ask == 0;
}

int lobby_meet_slow(double ms) {
    return ms > (way == 1 ? 6000 : 20000);      /* directly it takes a second or two */
}

int lobby_meet_asks(void) {
    return way == 0 && !meet_over ? way_ask : 0;
}

void lobby_meet_agree(void) {
    if (lobby_meet_asks() == 1) {
        way_ask = 2;
        if (meet_sock != NULL) {
            link_say(meet_sock, "WAY direct");
        }
    }
}

int lobby_meet_tick(double now_ms, const char* own, int port, char theirs[24], int* their_port) {
    char line[LINK_LINE], *w[WORDS];
    int came = 0;
    lobby_tick(now_ms);
    if (meet_id[0] == 0 || meet_over) {
        return 0;
    }
    if (meet_from == 0) {
        meet_from = now_ms;
    }
    if (meet_sock == NULL && now_ms >= meet_retry) {
        snprintf(line, sizeof line, "/api/match?game=" GAME "&id=%s%s%s%s%s", meet_id, turn_tries < 2 && tway_works() ? "&turn=1" : "",
                 fell && turn_tries == 1 && tway_works() ? "&try=2" : "", fell ? "&why=" : "", fell ? tway_code() : "");
        meet_sock = link_open(server(), line, token);
        told = way_told = 0;
        meet_retry = now_ms + 3000;
    }
    if (meet_sock != NULL && !way_told && link_state(meet_sock) == LINK_OPEN) {
        link_say(meet_sock, wants_direct() || way_ask == 2 ? "WAY direct" : "WAY relay");
        way_told = 1;
    }
    while (meet_sock != NULL && link_read(meet_sock, line)) {
        int n = split(line, w);
        if (n >= 1 && by_turn && (strcmp(w[0], "RELAY") == 0 || strcmp(w[0], "TURN") == 0 || strcmp(w[0], "NOWAY") == 0 || strcmp(w[0], "NO") == 0)) {
            way_again(now_ms);      /* it failed for the other side */
            tway_other_port();
            turn_tries++;
            fell = 0;
            moved = 1;
        }
        if (n >= 2 && strcmp(w[0], "KEY") == 0 && way == 0) {
            net_report_begin();
            report_match(meet_id, w[1]);
            link_wipe(line, sizeof line);
        } else if (n >= 1 && way == 0) {
            if (strcmp(w[0], "RELAY") == 0 && n >= 3 && strlen(w[1]) < sizeof relay_at && strlen(w[2]) < sizeof relay_ticket) {
                snprintf(relay_at, sizeof relay_at, "%s", w[1]);
                snprintf(relay_ticket, sizeof relay_ticket, "%s", w[2]);
                way = 2;
                link_wipe(line, sizeof line);
                return 0;       /* the front starts the session before the rest is read */
            }
            if (strcmp(w[0], "TURN") == 0 && turn_tries > 1) {
                link_wipe(line, sizeof line);
                return meet_failed("The relay didn't answer. Try again.");
            }
            if (strcmp(w[0], "TURN") == 0 && n >= 4 && strlen(w[1]) < sizeof relay_at &&
                strlen(w[2]) + strlen(w[3]) + 1 < sizeof relay_ticket) {
                snprintf(relay_at, sizeof relay_at, "%s", w[1]);
                snprintf(relay_ticket, sizeof relay_ticket, "%s %s", w[2], w[3]);
                way = 2;
                by_turn = 1;
                login_at = now_ms + login_ms();
                login_asked = 0;
                link_wipe(line, sizeof line);
                return 0;
            }
            if (strcmp(w[0], "DIRECT") == 0 && (wants_direct() || way_ask == 2)) {
                way = 1;
                return 0;
            }
            if (strcmp(w[0], "NOWAY") == 0) {
                way_ask = way_ask == 2 || wants_direct() ? 2 : 1;
                meet_from = now_ms;     /* time to answer */
            } else if (strcmp(w[0], "NO") == 0) {
                return meet_failed(n > 1 && strcmp(w[1], "limit") == 0 ? "One of you has used up the relay for today"
                                                               : "The relay is off, and they don't want to play directly");
            } else if (strcmp(w[0], "DIRECT") == 0) {
                return meet_failed("This player didn't agree to play directly");     /* never what the server should say */
            }
        }
        if (n >= 3 && strcmp(w[0], "CODE") == 0 && !met) {
            snprintf(theirs, 24, "%s", w[1]);
            *their_port = atoi(w[2]);
            met = came = 1;
        }
    }
    if (way == 2 && !by_turn && !meet_host) {
        own = "NONE";           /* the relay gives the host nothing to open */
    }
    if (meet_sock != NULL && way != 0 && !told && link_state(meet_sock) == LINK_OPEN &&
        (own[0] != 0 || (way == 1 && now_ms - meet_from > CODE_MS))) {
        snprintf(line, sizeof line, "CODE %s %d", own[0] != 0 ? own : "NONE", port > 0 ? port : 7000);
        link_say(meet_sock, line);
        told = 1;
    }
    if (meet_sock != NULL && link_state(meet_sock) == LINK_OVER) {
        int status = link_status(meet_sock);
        link_close(meet_sock);
        meet_sock = NULL;
        if (met && told) {
            meet_over = 1;
        } else if (status != 0) {
            return meet_failed(status == 429 ? "Too many matches in a short time. Wait a few minutes."
                                             : "The other player left.");
        }
    }
    if (!met && now_ms - meet_from > MEET_MS) {
        return meet_failed(way_ask != 0 && way == 0 ? "The relay is off, and nobody answered in time" : "The other player didn't connect.");
    }
    return came;
}
