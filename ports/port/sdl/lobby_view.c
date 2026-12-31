/*
 * lobby_view.c  The online lobby's screens (lobby_view.h): signing in, the open games, and yes or no to a player who
 * wants to join. Everything is at least two lines thick, so it reads at 240 lines too.
 */

#include <stdio.h>
#include <string.h>

#include "lobby.h"
#include "lobby_view.h"
#include "menu_font.h"
#include "menu_look.h"
#include "menu_words.h"
#include "naomi_host.h"
#include "naomi_input.h"
#include "net_opts.h"
#include "qr.h"

enum { SCALE = 2, CW = 6 * SCALE, LEFT = 32, TOP = 16, HOST_Y = 53, ROOM_Y = 75, KEPT_Y = 97, LIST_Y = 151, ROW_H = 22,
       SHOWN = 4, GROWN = 12,
       OPT_Y = 268, GUARD_MS = 800 };

#ifdef CVS2_MISTER
#define OK "BUTTON-1"
#define BACK "BUTTON-2"
#else
#define OK "ENTER/A"
#define BACK "ESC/B"
#endif

static uint32_t* dst;
static int dst_w, dst_h;
enum { ROW_HOST, ROW_ROOM, ROW_KEPT, FIRST };   /* this side's game, the private lobby, the replays; then the list's, then the settings */
static int row, top;
static int grown;           /* the keys or a pad are in the list: a long one is over the settings too */
static char row_id[16];     /* the listed game chosen, kept as others come and go */
static int over_game;       /* opened by a player's question: back to the game once it's answered */
static double now, asked_at;
static char asked_id[16];   /* the question on the screen */
static char about_id[16];   /* the listed player or match whose box is open, or "" */
static int kick_box;        /* and it asks whether to put them out */
static int pick;            /* the DO_* chosen in the question or the box */
enum { ROOM_SHUT, ROOM_MENU, ROOM_TYPE, ROOM_COMBO };
static int room_box, room_pick;         /* the private lobby's box: its choices, or its code being put in */
static char typed[ROOM_CODE + 1] = "______";
static int typed_at;
static int kept_box, kept_row, kept_top, kept_game;     /* the replays' page, and which game to start from */
enum { MOVES = 8 };
static int moves[MOVES], moves_n, moves_bad;    /* the combo so far, and whether the last one was no code's */

static void say(int x, int y, const char* s, uint32_t color) {
    menu_text(dst, dst_w, dst_h, x, y, tr(s), color, SCALE);
}

/* where a phrase of s ends, the last one before at: bytes, without its mark; or 0 */
static size_t phrase(const char* s, size_t at) {
    static const char* const marks[] = { ", ", ": ", ". ", " (", "、", "。", "：", "（" };
    int i;
    while (at > 0) {
        at--;
        for (i = 0; i < (int)(sizeof marks / sizeof marks[0]); i++) {
            if (strncmp(s + at, marks[i], strlen(marks[i])) == 0) {
                return at;
            }
        }
    }
    return 0;
}

/* the note on one line, over a page or in place of the list's help: a longer one ends at its last phrase that fits, or
   else between words */
static void say_note(int y) {
    char s[200];
    int most = dst_w - LEFT - 14;
    size_t n;
    snprintf(s, sizeof s, "%s", tr(tr_said(lobby_note())));
    if (menu_width(s, SCALE) > most) {
        n = phrase(s, (size_t)menu_clip(s, most, SCALE) + 1);
        if (n > 0) {
            s[n] = 0;
        } else {
            n = (size_t)menu_fit(s, most - 3 * CW, SCALE);
            snprintf(s + n, sizeof s - n, "...");
        }
    }
    menu_text(dst, dst_w, dst_h, LEFT, y, s, LOOK_WARN, SCALE);
}

static void middle(int y, const char* s, uint32_t color, int scale) {
    s = tr(s);
    menu_text(dst, dst_w, dst_h, (dst_w - menu_width(s, scale) + scale) / 2, y, s, color, scale);
}

/* the note with the screen to itself: whole, on as many lines as it takes */
static void say_failed(int y) {
    const char* s = tr(tr_said(lobby_note()));
    for (; *s != 0; y += ROW_H) {
        char one[400];
        int n = menu_fit(s, dst_w - 2 * 14, SCALE);
        snprintf(one, sizeof one, "%.*s", n, s);
        menu_text(dst, dst_w, dst_h, (dst_w - menu_width(one, SCALE) + SCALE) / 2, y, one, LOOK_WARN, SCALE);
        for (s += n; *s == ' '; s++) {
        }
    }
}

/* a player's name: as it is, even when it's one of the menus' words */
static void plain(int y, const char* s, uint32_t color, int scale) {
    menu_text(dst, dst_w, dst_h, (dst_w - menu_width(s, scale) + scale) / 2, y, s, color, scale);
}

static void hint(const char* s) {
    look_hint(dst, dst_w, dst_h, LEFT, dst_h - 28, s, SCALE);
}

static void bar(int x0, int y, int x1) {
    look_fill(dst, dst_w, dst_h, x0, y - 4, x1, y + ROW_H - 8, LOOK_NETPLAY & 0xFFFFFFu, 96);
    look_fill(dst, dst_w, dst_h, x0, y - 4, x0 + 3, y + ROW_H - 8, LOOK_NETPLAY & 0xFFFFFFu, 255);
}

static const char* region(const char* r) {
    static const char* const names[][2] = { { "EU", "EUROPE" }, { "NA", "N AMERICA" }, { "SA", "S AMERICA" },
                                            { "AS", "ASIA" }, { "OC", "OCEANIA" }, { "AF", "AFRICA" } };
    size_t i;
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (strcmp(names[i][0], r) == 0) {
            return names[i][1];
        }
    }
    return "";
}

static const char* edition(const char* e) {
    return strcmp(e, "dc") == 0 ? "DC" : strcmp(e, "dcen") == 0 ? "DC EN" : strcmp(e, "us") == 0 ? "US" : "ARCADE";
}

/* the arcade's match type, or "" for the Dreamcast version and a game too old to say */
static const char* match_name(const LOBBY_GAME* g) {
    return strstr(g->tags, "3on3") != NULL ? "3 ON 3" : strstr(g->tags, "single") != NULL ? "SINGLE"
           : strstr(g->tags, "ratio") != NULL ? "RATIO" : "";
}

static int bosses(const LOBBY_GAME* g) {
    return strstr(g->tags, "bosses") != NULL;
}

void lobby_view_open(void) {
    row = top = 0, row_id[0] = about_id[0] = 0, room_box = ROOM_SHUT, kept_box = 0;
    over_game = lobby_asked() != NULL;
    lobby_open();
}

enum { OPT_MATCH = 1, OPT_BOSSES, OPT_MODE, OPT_DELAY, OPT_CHALLENGES, OPT_DIRECT, OPT_WATCH, OPTS = OPT_WATCH };

/* the arcade's match type, which the Dreamcast version hasn't got: -1 */
static int match_type(void) {
    return game_offer() > GAME_0008 ? -1 : config_match_type() > 0 ? config_match_type() : 0;
}

static int option(void) {
    return row >= FIRST + lobby_games() ? row - FIRST - lobby_games() + 1 : 0;
}

/* the row again on the game or the setting it was on, now that the list may have changed */
static void row_find(void) {
    static int had;
    int i, n = lobby_games();
    if (row >= FIRST + had) {
        row += n - had;
    } else if (row >= FIRST) {
        for (i = 0; i < n && strcmp(lobby_game(i)->id, row_id) != 0; i++) {
        }
        row = i < n ? FIRST + i : 0;    /* gone: the top row, never the next player's game */
    }
    had = n;
}

static void row_set(int to) {
    row = to;
    snprintf(row_id, sizeof row_id, "%s", row >= FIRST && row < FIRST + lobby_games() ? lobby_game(row - FIRST)->id : "");
}

/* how many of the list's rows show */
static int shown(void) {
    return grown && lobby_games() > SHOWN && row >= FIRST && row < FIRST + lobby_games() ? GROWN : SHOWN;
}

enum { DO_PLAY, DO_NOT_NOW, DO_JOIN, DO_CHALLENGE, DO_SESSION, DO_ALWAYS, DO_STOP, DO_BACK, DO_PLAY_DIRECT,
       DO_JOIN_DIRECT, DO_CHALLENGE_DIRECT, DO_WATCH, DO_KICK, CHOICES = 6, CHOICE_Y = 236,
       CHOICE_H = 24 };

/* a new question: its answer starts on NOT NOW, and a button pressed for the game doesn't answer it */
static int question(void) {
    const LOBBY_GAME* g = lobby_asked();
    if (g == NULL) {
        asked_id[0] = 0;
        return 0;
    }
    if (strcmp(asked_id, g->id) != 0) {
        snprintf(asked_id, sizeof asked_id, "%s", g->id);
        asked_at = now, pick = DO_NOT_NOW, about_id[0] = 0, kick_box = 0, room_box = ROOM_SHUT, kept_box = 0;
    }
    return 1;
}

/* the player whose box is open, or NULL once they've gone */
static const LOBBY_GAME* about(void) {
    int i;
    for (i = 0; about_id[0] != 0 && i < lobby_games(); i++) {
        if (strcmp(lobby_game(i)->id, about_id) == 0) {
            return lobby_game(i);
        }
    }
    about_id[0] = 0, kick_box = 0;
    return NULL;
}

/* the question's answers, or the box's choices for player g; how many */
static int choices(const LOBBY_GAME* g, int out[CHOICES]) {
    int n = 0;
    if (kick_box) {
        out[n++] = DO_KICK;
        out[n++] = DO_BACK;
        return n;
    }
    if (g->doing == LOBBY_LIVE) {
        out[n++] = DO_WATCH;
        out[n++] = DO_BACK;
        return n;
    }
    if (asked_id[0] != 0) {
        out[n++] = DO_PLAY;
        if (g->asks_direct && !net_opt_direct()) {
            out[n++] = DO_PLAY_DIRECT;
        }
        out[n++] = DO_NOT_NOW;
    } else if (g->doing <= LOBBY_IDLE && lobby_same(g)) {
        out[n++] = g->doing == LOBBY_OPEN ? DO_JOIN : DO_CHALLENGE;
        if (lobby_direct_better(g) && !net_opt_direct()) {
            out[n++] = g->doing == LOBBY_OPEN ? DO_JOIN_DIRECT : DO_CHALLENGE_DIRECT;
        }
    }
    if (g->ignored != IGNORE_NO) {
        out[n++] = DO_STOP;
    } else {
        out[n++] = DO_SESSION, out[n++] = DO_ALWAYS;
    }
    if (asked_id[0] == 0) {
        if (lobby_maker()) {
            out[n++] = DO_KICK;
        }
        out[n++] = DO_BACK;
    }
    return n;
}

static int choice_at(const int* list, int n) {
    int i;
    for (i = 0; i < n && list[i] != pick; i++) {
    }
    return i < n ? i : n - 1;       /* it's gone, as when they stop hosting: the last, which does nothing */
}

/* ---- the screens ---- */

static void draw_code(void) {
    static unsigned char cells[QR_MOST][QR_MOST];
    static char made[160];
    static int n;
    const char* link = lobby_link(1);
    int size, x0 = LEFT, y0 = 88, x, y, tx;
    char line[128];
    if (strcmp(made, link) != 0) {
        snprintf(made, sizeof made, "%s", link);
        n = qr_make(link, cells);
    }
    size = n > 25 ? 6 : 8;      /* 240 lines still show each cell */
    if (n > 0) {
        int whole = (n + 8) * size;
        look_fill(dst, dst_w, dst_h, x0, y0, x0 + whole - 1, y0 + whole - 1, 0xFFFFFF, 255);
        for (y = 0; y < n; y++) {
            for (x = 0; x < n; x++) {
                if (cells[y][x]) {
                    int px = x0 + (x + 4) * size, py = y0 + (y + 4) * size;
                    look_fill(dst, dst_w, dst_h, px, py, px + size - 1, py + size - 1, 0, 255);
                }
            }
        }
        x0 += whole;
    }
    tx = x0 + 20;
    say(tx, 96, "SCAN THIS WITH", LOOK_VALUE);
    say(tx, 116, "YOUR PHONE TO", LOOK_VALUE);
    say(tx, 136, "SIGN IN", LOOK_VALUE);
    say(tx, 180, "OR OPEN", LOOK_WORD);
    snprintf(line, sizeof line, "%.*s", (int)(strcspn(lobby_link(0), "?")), lobby_link(0));
    say(tx, 200, strstr(line, "//") != NULL ? strstr(line, "//") + 2 : line, LOOK_LABEL);
    say(tx, 220, "AND TYPE", LOOK_WORD);
    menu_text(dst, dst_w, dst_h, tx, 250, lobby_code(), LOOK_PICK, 4);
    say(tx, 310, "ONLY ONCE ON", LOOK_WORD);
    say(tx, 330, "THIS DEVICE", LOOK_WORD);
#ifdef CVS2_MISTER
    hint(BACK " BACK");
#else
    hint(OK " USE THIS PC'S BROWSER   " BACK " BACK");
#endif
}

static void draw_option(int opt, const char* name, const char* value) {
    int y = OPT_Y + (opt - 1) * ROW_H, on = option() == opt;
    if (on) {
        bar(LEFT - 6, y, dst_w - 14);
    }
    say(LEFT + 4, y, name, on ? LOOK_VALUE : LOOK_LABEL);
    say(LEFT + 4 + 14 * CW, y, "<", LOOK_ARROW);
    say(LEFT + 4 + 16 * CW, y, value, on ? LOOK_PICK : LOOK_VALUE);
    say(LEFT + 4 + 17 * CW + menu_width(tr(value), SCALE), y, ">", LOOK_ARROW);
}

/* a private lobby's code as it's read out: BKT-RWM */
static const char* spaced(const char* code) {
    static char s[ROOM_CODE + 2];
    snprintf(s, sizeof s, "%.3s-%.3s", code, code + 3);
    return s;
}

/* A code is also a combo: its number, one digit a move. There are more combos than codes, so some are no code's. */
static const struct {
    const char* name;
    uint32_t bit, color;
} move[10] = { { MENU_UP, JVS_UP, 0xFFFFFF }, { MENU_DOWN, JVS_DOWN, 0xFFFFFF }, { MENU_LEFT, JVS_LEFT, 0xFFFFFF },
               { MENU_RIGHT, JVS_RIGHT, 0xFFFFFF }, { "LP", JVS_B1, 0x7FC8FF }, { "MP", JVS_B2, 0xFFE27A },
               { "HP", JVS_B3, 0xFF8A7A }, { "LK", JVS_B4, 0x7FC8FF }, { "MK", JVS_B5, 0xFFE27A }, { "HK", JVS_B6, 0xFF8A7A } };

static void code_to_moves(const char* code, int out[MOVES]) {
    uint32_t v = 0;
    int i;
    for (i = 0; i < ROOM_CODE; i++) {
        v = v * (sizeof ROOM_LETTERS - 1) + (uint32_t)(strchr(ROOM_LETTERS, code[i]) - ROOM_LETTERS);
    }
    for (i = MOVES; i-- > 0; v /= 10) {
        out[i] = (int)(v % 10);
    }
}

static int moves_to_code(const int in[MOVES], char code[ROOM_CODE + 1]) {
    uint32_t v = 0;
    int i;
    for (i = 0; i < MOVES; i++) {
        v = v * 10 + (uint32_t)in[i];
    }
    code[ROOM_CODE] = 0;
    for (i = ROOM_CODE; i-- > 0; v /= sizeof ROOM_LETTERS - 1) {
        code[i] = ROOM_LETTERS[v % (sizeof ROOM_LETTERS - 1)];
    }
    return v == 0;
}

/* n moves in a row around cx, and lines for those to come */
static void draw_moves(int cx, int y, const int* m, int n, int scale, int wide) {
    int i;
    for (i = 0; i < MOVES; i++) {
        const char* s = i < n ? move[m[i]].name : "_";
        int x = cx + (2 * i - MOVES + 1) * wide / 2 - ((int)strlen(s) * 6 - 1) * scale / 2;
        menu_text(dst, dst_w, dst_h, x, y, s, i < n ? move[m[i]].color | 0xFF000000u : LOOK_OFF, scale);
    }
}

/* what the player could do when the relay is far out of the way */
static const char* direct_help(void) {
    return net_opt_direct() ? "MUCH LOWER PING IF THEY CHOOSE DIRECT TOO" : "MUCH LOWER PING IF YOU BOTH CHOOSE DIRECT";
}

/* a television, 18 by 14 */
static void draw_tv(int x, int y, uint32_t color) {
    uint32_t c = color & 0xFFFFFFu;
    look_fill(dst, dst_w, dst_h, x + 4, y, x + 5, y + 1, c, 255);
    look_fill(dst, dst_w, dst_h, x + 12, y, x + 13, y + 1, c, 255);
    look_fill(dst, dst_w, dst_h, x + 6, y + 2, x + 11, y + 3, c, 255);
    look_fill(dst, dst_w, dst_h, x, y + 4, x + 17, y + 5, c, 255);
    look_fill(dst, dst_w, dst_h, x, y + 12, x + 17, y + 13, c, 255);
    look_fill(dst, dst_w, dst_h, x, y + 6, x + 1, y + 11, c, 255);
    look_fill(dst, dst_w, dst_h, x + 12, y + 6, x + 13, y + 11, c, 255);
    look_fill(dst, dst_w, dst_h, x + 16, y + 6, x + 17, y + 11, c, 255);
    look_fill(dst, dst_w, dst_h, x + 14, y + 8, x + 15, y + 9, c, 255);
}

static const char* who(const char* s) {
    return s[0] != 0 ? s : tr("ANONYMOUS");
}

/* a match to watch, on its row of the list */
static void draw_live(const LOBBY_GAME* g, int y, int on) {
    uint32_t c = on ? LOOK_PICK : LOOK_VALUE;
    char line[64];
    draw_tv(LEFT + 4, y, LOOK_NETPLAY);
    snprintf(line, sizeof line, "%s VS %s", who(g->name), who(g->other));
    menu_text(dst, dst_w, dst_h, LEFT + 4 + 2 * CW + 2, y, line, c, SCALE);
    if (g->watching > 0) {
        snprintf(line, sizeof line, tr("LIVE (%d)"), g->watching);
    } else {
        snprintf(line, sizeof line, "%s", tr("LIVE"));
    }
    menu_text(dst, dst_w, dst_h, LEFT + 4 + 49 * CW - menu_width(line, SCALE), y, line, c, SCALE);
}

static void draw_list(void) {
    int i, n = lobby_games(), hosting = lobby_hosting(), at = row < FIRST || row >= FIRST + n ? 0 : row - FIRST + 1;
    int rows = shown(), players = 0;
    int private = lobby_room()[0] != 0;
    static const char* const kinds[HOST_MATCHES] = { "RATIO", "3 ON 3", "SINGLE" };
    char line[128], title[128];
    const LOBBY_GAME* on = row >= FIRST && row < FIRST + n ? lobby_game(row - FIRST) : NULL;
    top = at - 1 < top ? (at > 0 ? at - 1 : 0) : at > top + rows ? at - rows : top;
    top = top > n - rows ? (n > rows ? n - rows : 0) : top;
    if (row < FIRST) {
        bar(LEFT - 6, row == ROW_HOST ? HOST_Y : row == ROW_ROOM ? ROOM_Y : KEPT_Y, dst_w - 14);
    }
    say(LEFT + 4, HOST_Y, hosting ? "STOP HOSTING" : "HOST A GAME", row == ROW_HOST ? LOOK_VALUE : LOOK_LABEL);
    if (hosting) {
        say(LEFT + 4 + 15 * CW, HOST_Y, "WAITING FOR A PLAYER", LOOK_PICK);
    }
    say(LEFT + 4, ROOM_Y, "PRIVATE LOBBY", row == ROW_ROOM ? LOOK_VALUE : LOOK_LABEL);
    if (private) {
        snprintf(line, sizeof line, tr("CODE %s"), spaced(lobby_room()));
    }
    say(LEFT + 4 + 15 * CW, ROOM_Y, private ? line : "MAKE ONE, OR JOIN A FRIEND'S", private ? LOOK_PICK : LOOK_WORD);
    if (private) {
        int combo[MOVES];
        code_to_moves(lobby_room(), combo);
        draw_moves(500, ROOM_Y, combo, MOVES, SCALE, 30);
    }
    say(LEFT + 4, KEPT_Y, "REPLAYS", row == ROW_KEPT ? LOOK_VALUE : LOOK_LABEL);
    say(LEFT + 4 + 15 * CW, KEPT_Y, "WATCH MATCHES PLAYED HERE", LOOK_WORD);
    for (i = 0; i < n; i++) {
        players += lobby_game(i)->doing != LOBBY_LIVE;
    }
    if (n > SHOWN && at > 0) {
        snprintf(title, sizeof title, tr("PLAYERS (%d OF %d)"), at, n);
    } else if (n > SHOWN) {
        snprintf(title, sizeof title, tr("PLAYERS (%d)"), players);
    } else {
        snprintf(title, sizeof title, "%s", tr("PLAYERS"));
    }
    for (i = 0; i < n && lobby_game(i)->direct == 0; i++) {
    }
    look_box(dst, dst_w, dst_h, LEFT - 10, LIST_Y - 20, dst_w - 10, LIST_Y + rows * ROW_H, LOOK_NETPLAY, title);
    if (i < n) {        /* in the box's top line, over the pings */
        int right = LEFT + 4 + 49 * CW, wide = menu_width(tr("PING: RELAY (DIRECT)"), SCALE);
        look_fill(dst, dst_w, dst_h, right - wide - 6, LIST_Y - 20, right + 3, LIST_Y - 19, LOOK_CLEAR & 0xFFFFFFu, 255);
        menu_text(dst, dst_w, dst_h, right - wide, LIST_Y - 26, tr("PING: RELAY (DIRECT)"), LOOK_NETPLAY, SCALE);
    }
    if (n == 0) {
        middle(LIST_Y + 18, "NOBODY ELSE IS HERE YET", LOOK_LABEL, SCALE);
        middle(LIST_Y + 44, private ? "GIVE YOUR FRIENDS THE CODE OR THE COMBO" : hosting ? "YOU CAN KEEP PLAYING WHILE YOU WAIT" : "HOST A GAME, AND KEEP PLAYING WHILE YOU WAIT",
               LOOK_WORD, SCALE);
    }
    for (i = top; i < n && i < top + rows; i++) {
        const LOBBY_GAME* g = lobby_game(i);
        int y = LIST_Y + 2 + (i - top) * ROW_H;
        char kind[40];
        static const char* const doing[] = { "HOSTING", "IDLE", "", "BUSY", "PLAYING" };
        uint32_t c = !lobby_same(g) || g->doing > LOBBY_IDLE || g->ignored != IGNORE_NO ? LOOK_OFF
                     : FIRST + i == row                          ? LOOK_PICK
                     : g->doing == LOBBY_IDLE                    ? LOOK_LABEL
                                                                 : LOOK_VALUE;
        if (FIRST + i == row) {
            bar(LEFT - 6, y, dst_w - 14);
        }
        if (g->doing == LOBBY_LIVE) {
            draw_live(g, y, FIRST + i == row);
            continue;
        }
        menu_text(dst, dst_w, dst_h, LEFT + 4, y, g->name, c, SCALE);
        say(LEFT + 4 + 13 * CW, y, g->region[0] != '?' ? g->region : "", c);
        say(LEFT + 16 * CW, y, g->ignored != IGNORE_NO ? "IGNORED" : doing[g->doing], c);
        if (g->version[0] != 0) {
            snprintf(line, sizeof line, "V%.10s", g->version);
            /* what they'd play: +B when the bosses can be picked. Japanese has shorter words before it and longer after */
            snprintf(kind, sizeof kind, "%s%s", tr(match_name(g)[0] != 0 ? match_name(g) : edition(g->edition)),
                     bosses(g) ? "+B" : "");
            menu_text(dst, dst_w, dst_h, LEFT - 5 + 24 * CW - (words_japanese() ? 20 : 0), y, kind, c, SCALE);
            say(LEFT - 1 + 32 * CW + (words_japanese() ? -13 : 7), y, !lobby_same(g) ? line : strcmp(g->mode, "delay") == 0 ? "DELAY" : "ROLLBACK", c);
        }
        if (g->ping > 0) {
            int ping = g->ping > 999 ? 999 : g->ping;
            if (g->direct > 0) {
                snprintf(line, sizeof line, "%d(%d)", ping, g->direct > 999 ? 999 : g->direct);
            } else {
                snprintf(line, sizeof line, "~%dMS", ping);
            }
            say(LEFT + 4 + (49 - (int)strlen(line)) * CW, y, line, lobby_same(g) ? net_ping_color(g->ping) : c);
        }
    }
    if (rows == SHOWN) {
        look_box(dst, dst_w, dst_h, LEFT - 10, OPT_Y - 19, dst_w - 10, OPT_Y + OPTS * ROW_H, LOOK_NETPLAY, "YOUR SETTINGS");
        draw_option(OPT_MATCH, "MATCH TYPE", match_type() < 0 ? "ARCADE ONLY" : kinds[match_type()]);
        draw_option(OPT_BOSSES, "UNLOCK BOSSES", host_unlock ? "ON" : "OFF");
        draw_option(OPT_MODE, "MODE", net_opt_mode());
        draw_option(OPT_DELAY, "INPUT DELAY", net_opt_delay());
        draw_option(OPT_CHALLENGES, "CHALLENGES", net_opt_challenges() ? "ON" : "OFF");
        draw_option(OPT_DIRECT, "CONNECTION", net_opt_direct() ? "DIRECT" : "RELAY");
        draw_option(OPT_WATCH, "SPECTATORS", net_opt_watch() ? "ON" : "OFF");
    }
    if (lobby_note()[0] != 0) {
        say_note(dst_h - 51);
    } else if (rows == SHOWN || (on != NULL && lobby_direct_better(on))) {
        say(LEFT, dst_h - 51, on != NULL && lobby_direct_better(on) ? direct_help()
                              : option() == OPT_MATCH  ? "THE HOST'S CHOICE IS USED"
                              : option() == OPT_BOSSES ? "WHEN YOU HOST, BOTH PLAYERS CAN PICK THE BOSSES"
                              : option() == OPT_MODE    ? net_opt_mode_help()
                              : option() == OPT_DELAY ? net_opt_delay_help()
                              : option() == OPT_CHALLENGES ? (net_opt_challenges() ? "OTHERS CAN ASK YOU TO PLAY WHEN YOU'RE NOT HOSTING"
                                                                                   : "YOU SHOW AS BUSY UNLESS YOU HOST")
                              : option() == OPT_WATCH ? (net_opt_watch() ? "OTHERS CAN WATCH YOUR MATCHES IF YOU BOTH ALLOW IT"
                                                                         : "NOBODY CAN WATCH YOUR MATCHES")
                                                      : net_opt_direct() ? "IF THEY CHOSE DIRECT TOO, YOU SEE EACH OTHER'S IP"
                                                                         : "PLAYERS CAN'T SEE YOUR IP ADDRESS", LOOK_WORD);
    }
    hint(option() > 0          ? "LEFT/RIGHT CHANGE   " BACK " BACK"
         : rows == GROWN && n > GROWN ? OK " CHOOSE   LEFT/RIGHT PAGE   " BACK " BACK"
         : row > 0             ? private ? OK " CHOOSE   " BACK " KEEP PLAYING" : OK " CHOOSE   " BACK " BACK"
         : hosting             ? OK " STOP   " BACK " KEEP PLAYING"
         : private             ? OK " HOST   " BACK " KEEP PLAYING"
                               : OK " HOST   " BACK " BACK");
}

/* ---- the private lobby's box ---- */

enum { ROOMS_MAKE, ROOMS_JOIN, ROOMS_COMBO, ROOMS_LEAVE, ROOMS_BACK };

static int room_choices(int out[4]) {
    int n = 0;
    if (lobby_room()[0] != 0) {
        out[n++] = ROOMS_LEAVE;
    } else {
        out[n++] = ROOMS_MAKE, out[n++] = ROOMS_JOIN, out[n++] = ROOMS_COMBO;
    }
    out[n++] = ROOMS_BACK;
    return n;
}

static void draw_room(void) {
    static const char* const names[] = { "MAKE ONE", "ENTER A CODE", "ENTER A COMBO", "LEAVE THIS LOBBY", "BACK" };
    const char* code = lobby_room();
    int list[4], i, n = room_choices(list);
    look_box(dst, dst_w, dst_h, 60, 120, dst_w - 60, 366, LOOK_NETPLAY, NULL);
    if (room_box == ROOM_TYPE) {
        middle(144, "YOUR FRIEND'S CODE", LOOK_VALUE, SCALE);
        for (i = 0; i < ROOM_CODE; i++) {
            char c[2] = { 0, 0 };
            int x = dst_w / 2 - 141 + i * 44 + (i >= 3 ? 24 : 0);
            c[0] = typed[i];
            if (i == typed_at) {
                look_fill(dst, dst_w, dst_h, x - 8, 200, x + 27, 244, LOOK_NETPLAY & 0xFFFFFFu, 130);
            }
            menu_text(dst, dst_w, dst_h, x, 208, c, typed[i] == '_' ? LOOK_OFF : i == typed_at ? LOOK_VALUE : LOOK_PICK, 4);
        }
        middle(290, "UP/DOWN LETTER   LEFT/RIGHT MOVE", LOOK_WORD, SCALE);
#ifndef CVS2_MISTER
        middle(314, "OR TYPE IT, OR CTRL+V TO PASTE", LOOK_WORD, SCALE);
#endif
        hint(typed_at == ROOM_CODE - 1 ? OK " JOIN   " BACK " BACK" : OK " NEXT   " BACK " BACK");
        return;
    }
    if (room_box == ROOM_COMBO) {
        middle(144, "YOUR FRIEND'S COMBO", LOOK_VALUE, SCALE);
        draw_moves(dst_w / 2, 208, moves, moves_n, 3, 54);
        if (moves_bad) {
            middle(256, "THAT'S NOT A LOBBY'S COMBO. TRY AGAIN", LOOK_WARN, SCALE);
        }
        middle(290, "USE THE BUTTONS YOU PLAY WITH", LOOK_WORD, SCALE);
        middle(314, "UP, DOWN, LEFT, RIGHT, PUNCHES, KICKS", LOOK_WORD, SCALE);
#ifdef CVS2_MISTER
        hint(moves_n > 0 ? "START TAKE ONE BACK" : "START BACK");
#else
        hint(moves_n > 0 ? "BACKSPACE/START TAKE ONE BACK   ESC BACK" : "ESC/START BACK");
#endif
        return;
    }
    middle(140, "PRIVATE LOBBY", LOOK_VALUE, SCALE);
    if (code[0] != 0) {
        int combo[MOVES];
        code_to_moves(code, combo);
        middle(160, spaced(code), LOOK_PICK, 4);
        draw_moves(dst_w / 2, 195, combo, MOVES, SCALE, 34);
        middle(216, "FRIENDS JOIN WITH THE CODE OR THE COMBO", LOOK_WORD, SCALE);
    } else {
        middle(172, "JUST FOR YOU AND YOUR FRIENDS:", LOOK_WORD, SCALE);
        middle(194, "ONLY PLAYERS WITH ITS CODE CAN JOIN", LOOK_WORD, SCALE);
    }
    for (i = 0; i < n; i++) {
        int y = CHOICE_Y + 8 + i * CHOICE_H;
        if (i == room_pick) {
            bar(180, y, dst_w - 180);
        }
        middle(y, names[list[i]], i == room_pick ? LOOK_VALUE : LOOK_LABEL, SCALE);
    }
#ifndef CVS2_MISTER
    if (code[0] != 0) {
        middle(330, "CTRL+C COPIES BOTH", LOOK_WORD, SCALE);
    }
#endif
    hint("UP/DOWN CHOOSE   " OK " SELECT   " BACK " BACK");
}

int lobby_view_typing(void) {
    return room_box == ROOM_TYPE && lobby_state() == LOBBY_IN && lobby_asked() == NULL;
}

void lobby_view_type(int c) {
    c = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
    if (c == 8) {
        typed_at -= typed[typed_at] == '_' && typed_at > 0;
        typed[typed_at] = '_';
    } else if (c > 0 && c < 128 && strchr(ROOM_LETTERS, c) != NULL) {
        typed[typed_at] = (char)c;
        typed_at += typed_at < ROOM_CODE - 1;
    }
}

int lobby_view_moves(void) {
    return room_box == ROOM_COMBO && lobby_state() == LOBBY_IN && lobby_asked() == NULL && lobby_asking() == NULL;
}

void lobby_view_move(uint32_t pressed) {
    char code[ROOM_CODE + 1];
    int i;
    if (pressed & JVS_START) {
        room_box = moves_n > 0 ? ROOM_COMBO : ROOM_MENU;
        moves_n -= moves_n > 0;
        return;
    }
    for (i = 0; i < 10 && moves_n < MOVES; i++) {
        if (pressed & move[i].bit) {
            moves[moves_n++] = i, moves_bad = 0;
        }
    }
    if (moves_n == MOVES) {
        moves_n = 0;
        moves_bad = !moves_to_code(moves, code);
        if (!moves_bad) {
            room_box = ROOM_SHUT;
            lobby_room_join(code);
        }
    }
}

/* up, down, left, right, over and over. A chat's arrows are emoji; it may give them back as their names, or as plain arrows */
static const char* const said[] = {
    "\xE2\xAC\x86", "\xE2\xAC\x87", "\xE2\xAC\x85", "\xE2\x9E\xA1",
    "\xE2\x86\x91", "\xE2\x86\x93", "\xE2\x86\x90", "\xE2\x86\x92",
    ":ARROW_UP:", ":ARROW_DOWN:", ":ARROW_LEFT:", ":ARROW_RIGHT:",
    "UP", "DOWN", "LEFT", "RIGHT",
};

const char* lobby_view_copy(void) {
    static char s[128];
    int combo[MOVES], i, n;
    if (lobby_room()[0] == 0) {
        return "";
    }
    code_to_moves(lobby_room(), combo);
    n = snprintf(s, sizeof s, "%s ", spaced(lobby_room()));
    for (i = 0; i < MOVES; i++) {
        /* the emoji, not the plain sign: U+FE0F */
        n += snprintf(s + n, sizeof s - (size_t)n, " %s%s", combo[i] < 4 ? said[combo[i]] : move[combo[i]].name,
                      combo[i] < 4 ? "\xEF\xB8\x8F" : "");
    }
    return s;
}

static int letter(int c) {
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

/* a word of six of a code's letters, with or without its dash */
static int find_code(const char* s, char code[ROOM_CODE + 1]) {
    int i, j, n;
    for (i = 0; s[i] != 0; i++) {
        if (i > 0 && letter(s[i - 1])) {
            continue;
        }
        for (j = i, n = 0; n < ROOM_CODE && s[j] != 0 && (strchr(ROOM_LETTERS, s[j]) != NULL || (n == 3 && s[j] == '-' && j == i + 3)); j++) {
            if (s[j] != '-') {
                code[n++] = s[j];
            }
        }
        if (n == ROOM_CODE && !letter(s[j])) {
            code[n] = 0;
            return 1;
        }
    }
    return 0;
}

static int find_combo(const char* s, char code[ROOM_CODE + 1]) {
    int got[MOVES], n = 0, i;
    while (*s != 0) {
        size_t skip = 0;
        int m = -1;
        for (i = 0; i < (int)(sizeof said / sizeof said[0]) && m < 0; i++) {
            if (strncmp(s, said[i], strlen(said[i])) == 0) {
                m = i % 4, skip = strlen(said[i]);
            }
        }
        for (i = 4; i < 10 && m < 0; i++) {
            if (strncmp(s, move[i].name, 2) == 0) {
                m = i, skip = 2;
            }
        }
        if (m < 0) {
            s++;
            continue;
        }
        if (n == MOVES) {
            return 0;
        }
        got[n++] = m, s += skip;
    }
    return n == MOVES && moves_to_code(got, code);
}

void lobby_view_paste(const char* text) {
    char s[256], code[ROOM_CODE + 1];
    int i;
    if (lobby_state() != LOBBY_IN || lobby_asked() != NULL || lobby_asking() != NULL || lobby_room()[0] != 0) {
        return;
    }
    for (i = 0; i < (int)sizeof s - 1 && text[i] != 0; i++) {
        s[i] = (char)(text[i] >= 'a' && text[i] <= 'z' ? text[i] - 'a' + 'A' : text[i]);
    }
    s[i] = 0;
    if (find_code(s, code) || find_combo(s, code)) {
        memcpy(typed, code, sizeof typed);
        about_id[0] = 0, room_box = ROOM_TYPE, typed_at = ROOM_CODE - 1;
    } else {
        lobby_say("There's no lobby code in that");
    }
}

static void type_act(int up, int down, int left, int right, int ok, int back) {
    static const char letters[] = ROOM_LETTERS;
    const char* at = strchr(letters, typed[typed_at]);
    int n = (int)sizeof letters - 1;
    if (up || down) {
        typed[typed_at] = at == NULL ? letters[up ? 0 : n - 1] : letters[((int)(at - letters) + (up ? 1 : n - 1)) % n];
    } else if (left || right) {
        typed_at = (typed_at + (left ? ROOM_CODE - 1 : 1)) % ROOM_CODE;
    } else if (back) {
        room_box = ROOM_MENU;
    } else if (ok && typed_at < ROOM_CODE - 1) {
        typed_at += at != NULL;
    } else if (ok && strchr(typed, '_') == NULL) {
        room_box = ROOM_SHUT;
        lobby_room_join(typed);
    }
}

static void room_act(int up, int down, int ok, int back) {
    int list[4], n = room_choices(list);
    room_pick = (room_pick + (up ? n - 1 : down ? 1 : 0)) % n;
    if (back || (ok && list[room_pick] == ROOMS_BACK)) {
        room_box = ROOM_SHUT;
    } else if (ok && list[room_pick] == ROOMS_JOIN) {
        room_box = ROOM_TYPE, typed_at = 0;
    } else if (ok && list[room_pick] == ROOMS_COMBO) {
        room_box = ROOM_COMBO, moves_n = moves_bad = 0;
    } else if (ok) {
        room_box = ROOM_SHUT;
        list[room_pick] == ROOMS_MAKE ? lobby_room_make() : lobby_room_leave();
    }
}

static void draw_choices(const LOBBY_GAME* g) {
    static const char* const names[] = { "PLAY", "NOT NOW", "JOIN", "CHALLENGE", "IGNORE THIS SESSION", "IGNORE FOREVER",
                                         "STOP IGNORING", "BACK", "PLAY DIRECT", "JOIN DIRECT", "CHALLENGE DIRECT", "WATCH",
                                         "KICK FROM LOBBY" };
    int list[CHOICES], i, n = choices(g, list), at = choice_at(list, n);
    for (i = 0; i < n; i++) {
        int y = CHOICE_Y + i * CHOICE_H;
        if (i == at) {
            bar(180, y, dst_w - 180);
        }
        middle(y, list[i] == DO_PLAY && list[1] == DO_PLAY_DIRECT ? "PLAY BY RELAY" : names[list[i]],
               i == at ? LOOK_VALUE : LOOK_LABEL, SCALE);
    }
}

/* a player's name and ping, with what they want or are doing between, and up to three lines of help below */
static void draw_player(const LOBBY_GAME* g, const char* line, const char* const help[3]) {
    char ping[64];
    int list[CHOICES], i, y = CHOICE_Y + choices(g, list) * CHOICE_H + 10;
    int bottom = y + 24 * ((help[0] != NULL) + (help[1] != NULL) + (help[2] != NULL)) + 4;
    look_box(dst, dst_w, dst_h, 60, 120, dst_w - 60, bottom > 366 ? bottom : 366, LOOK_NETPLAY, NULL);
    plain(140, g->name, LOOK_PICK, 4);
    middle(180, line, LOOK_VALUE, SCALE);
    if (g->ping > 0) {
        if (g->direct > 0) {
            snprintf(ping, sizeof ping, tr("PING: RELAY ~%dMS (DIRECT ~%dMS)"), g->ping, g->direct);
        } else {
            snprintf(ping, sizeof ping, "PING ~%dMS", g->ping);
        }
        middle(202, ping, net_ping_color(g->ping), SCALE);
    }
    for (i = 0; i < 3; i++) {
        if (help[i] != NULL) {
            middle(y, help[i], i == 1 ? LOOK_PICK : LOOK_WORD, SCALE);
            y += 24;
        }
    }
    draw_choices(g);
    hint("UP/DOWN CHOOSE   " OK " SELECT   " BACK " BACK");
}

static void draw_question(void) {
    const LOBBY_GAME* g = lobby_asked();
    const char* help[3] = { "PLAY ENDS YOUR CURRENT GAME", NULL, NULL };
    char line[128];
    snprintf(line, sizeof line, tr(region(g->region)[0] != 0 ? "FROM %s WANTS TO PLAY" : "%sWANTS TO PLAY"),
             tr(region(g->region)));
    if (g->asks_direct) {
        help[1] = net_opt_direct() ? "YOU BOTH CHOSE DIRECT" : lobby_direct_better(g) ? "THEY CHOSE DIRECT: MUCH LOWER PING" : "THEY CHOSE DIRECT";
        help[2] = "DIRECT SHOWS YOU EACH OTHER'S IP ADDRESS";
    }
    draw_player(g, line, help);
}

/* ---- the replays' page ---- */

enum { KEPT_TOP = 84, KEPT_SHOWN = 12, KEPT_HELP = 360 };

static void watch_controls(int y) {
    middle(y, "START TO PAUSE, HOLD START TO RESTART", LOOK_WORD, SCALE);
    middle(y + ROW_H, "LEFT TO REWIND, RIGHT TO SKIP, UP FOR THE TIME", LOOK_WORD, SCALE);
    middle(y + 2 * ROW_H, "HOLD DOWN TO LEAVE", LOOK_WORD, SCALE);
}

static void draw_kept(void) {
    int n = lobby_replays(), i;
    char line[96], title[48];
    const LOBBY_GAME* g;
    kept_row = kept_row < n ? kept_row : n > 0 ? n - 1 : 0;
    kept_top = kept_row < kept_top ? kept_row : kept_row >= kept_top + KEPT_SHOWN ? kept_row - KEPT_SHOWN + 1 : kept_top;
    snprintf(title, sizeof title, "%s", tr("REPLAYS"));
    if (n > KEPT_SHOWN) {
        snprintf(title, sizeof title, tr("REPLAYS (%d OF %d)"), kept_row + 1, n);
    }
    look_box(dst, dst_w, dst_h, LEFT - 10, KEPT_TOP - 20, dst_w - 10, KEPT_TOP + KEPT_SHOWN * ROW_H, LOOK_NETPLAY, title);
    if (n <= 0) {
        middle(210, n < 0 ? "LOADING" : "NO REPLAYS YET", LOOK_LABEL, SCALE);
        hint(BACK " BACK");
        return;
    }
    for (i = kept_top; i < n && i < kept_top + KEPT_SHOWN; i++) {
        int y = KEPT_TOP + 2 + (i - kept_top) * ROW_H, m;
        uint32_t c;
        g = lobby_replay(i), m = g->minutes;
        c = i == kept_row ? LOOK_PICK : LOOK_VALUE;
        if (i == kept_row) {
            bar(LEFT - 6, y, dst_w - 14);
        }
        snprintf(line, sizeof line, "%s VS %s", who(g->name), who(g->other));
        menu_text(dst, dst_w, dst_h, LEFT + 4, y, line, c, SCALE);
        snprintf(line, sizeof line, tr(m < 60 ? "%d MIN AGO" : m < 1440 ? "%d H AGO" : "%d D AGO"), m < 60 ? m : m < 1440 ? m / 60 : m / 1440);
        menu_text(dst, dst_w, dst_h, LEFT + 4 + 49 * CW - menu_width(line, SCALE), y, line, c, SCALE);
    }
    g = lobby_replay(kept_row);
    kept_game = kept_game > g->games ? g->games : kept_game;
    if (g->games > 1) {
        snprintf(line, sizeof line, tr("%s, FROM GAME < %d > OF %d"), tr(edition(g->edition)), kept_game, g->games);
        middle(KEPT_HELP, line, LOOK_VALUE, SCALE);
    } else {
        middle(KEPT_HELP, edition(g->edition), LOOK_VALUE, SCALE);
    }
    watch_controls(KEPT_HELP + ROW_H);
    hint(OK " WATCH   " BACK " BACK");
}

static void kept_act(int up, int down, int left, int right, int ok, int back) {
    int n = lobby_replays();
    if (back) {
        kept_box = 0;
    } else if (n > 0 && (up || down)) {
        kept_row = (kept_row + (up ? n - 1 : 1)) % n, kept_game = 1;
    } else if (n > 0 && (left || right)) {
        int most = lobby_replay(kept_row)->games;
        kept_game = most > 0 ? (kept_game - 1 + (left ? most - 1 : 1)) % most + 1 : 1;
    } else if (n > 0 && ok) {
        lobby_replay_watch(kept_row, kept_game);
    }
}

static void draw_match(const LOBBY_GAME* g) {
    char line[96], count[48] = "";
    look_box(dst, dst_w, dst_h, 60, 100, dst_w - 60, 392, LOOK_NETPLAY, NULL);
    plain(116, who(g->name), LOOK_PICK, 3);
    draw_tv(dst_w / 2 - 9, 148, LOOK_NETPLAY);
    plain(168, who(g->other), LOOK_PICK, 3);
    if (g->watching > 0) {
        snprintf(count, sizeof count, tr(", %d WATCHING"), g->watching);
    }
    snprintf(line, sizeof line, tr("%s, %s%s"), tr("LIVE"), tr(edition(g->edition)), count);
    middle(202, line, LOOK_VALUE, SCALE);
    middle(CHOICE_Y + 2 * CHOICE_H + 10, "A FEW SECONDS BEHIND LIVE", LOOK_WORD, SCALE);
    watch_controls(CHOICE_Y + 2 * CHOICE_H + 32);
    draw_choices(g);
    hint("UP/DOWN CHOOSE   " OK " SELECT   " BACK " BACK");
}

static void draw_about(const LOBBY_GAME* g) {
    static const char* const doing[] = { "HOSTING", "IDLE", "", "BUSY", "PLAYING" };
    const char* help[3] = { NULL, NULL, NULL };
    char line[128], tags[64];
    if (g->doing == LOBBY_LIVE) {
        draw_match(g);
        return;
    }
    if (g->version[0] == 0) {
        snprintf(line, sizeof line, "%s", doing[g->doing]);
    } else if (!lobby_same(g)) {
        int newer = lobby_newer(g);
        snprintf(line, sizeof line, tr(newer > 0 ? "YOU NEED TO UPDATE (THEY HAVE %.10s)"
                                  : newer < 0 ? "THEY NEED TO UPDATE (THEY HAVE %.10s)"
                                              : "NEEDS THE SAME VERSION (THEIRS: %.10s)"), g->version);
    } else {
        snprintf(tags, sizeof tags, "%s%s%s%s%s", tr(edition(g->edition)), match_name(g)[0] != 0 ? ", " : "",
                 tr(match_name(g)), bosses(g) ? ", " : "", bosses(g) ? tr("BOSSES") : "");
        snprintf(line, sizeof line, tr("%s, %s, %s"), tr(doing[g->doing]), tags,
                 tr(strcmp(g->mode, "delay") == 0 ? "DELAY" : "ROLLBACK"));
    }
    if (g->doing <= LOBBY_IDLE && lobby_same(g) && lobby_direct_better(g)) {
        help[1] = direct_help();
        help[2] = "DIRECT SHOWS YOU EACH OTHER'S IP ADDRESS";
    }
    if (kick_box) {
        help[0] = "THEY CAN'T COME BACK TO THIS LOBBY", help[1] = help[2] = NULL;
    }
    draw_player(g, line, help);
}

void lobby_view_draw(uint32_t* frame, int w, int h, double now_ms) {
    int state = lobby_state();
    int x, listed = 0;
    dst = frame, dst_w = w, dst_h = h, now = now_ms;
    look_back(frame, w, h);
    menu_text(dst, w, h, LEFT, TOP, tr("PLAY ONLINE"), LOOK_NETPLAY, 3);
    x = w - 14;
    if (lobby_name()[0] != 0 && state == LOBBY_IN) {
        x -= (int)strlen(lobby_name()) * CW;
        menu_text(dst, w, h, x, TOP + 4, lobby_name(), LOOK_LABEL, SCALE);
        x -= 24;
    }
    if (!lobby_view_moves()) {      /* the combo's buttons are all the players' */
        look_language(dst, w, h, x, TOP + 4);
    }
    if (question()) {
        draw_question();
        return;
    }
    if (state == LOBBY_CODE) {
        draw_code();
    } else if (state == LOBBY_IN && lobby_asking() != NULL) {
        middle(170, lobby_asking()->doing == LOBBY_IDLE ? "CHALLENGING" : "JOINING", LOOK_VALUE, SCALE);
        plain(206, lobby_asking()->name, LOOK_PICK, 4);
        middle(260, "WAITING FOR THEM TO SAY YES", LOOK_WORD, SCALE);
        hint(BACK " CANCEL");
    } else if (state == LOBBY_IN) {
        row_find();
        if (about() != NULL) {
            draw_about(about());
        } else if (room_box != ROOM_SHUT) {
            draw_room();
        } else if (kept_box) {
            draw_kept();
        } else {
            draw_list();
            listed = 1;
        }
    } else if (state == LOBBY_FAILED) {
        say_failed(210);
        hint(OK " TRY AGAIN   " BACK " BACK");
    } else {
        middle(210, state == LOBBY_MATCHED ? "STARTING" : "CONNECTING", LOOK_VALUE, SCALE);
        hint(BACK " BACK");
    }
    if (!listed && lobby_note()[0] != 0 && state != LOBBY_FAILED) {
        say_note(43);
    }
}

/* ---- no relay ---- */

static int ask_yes;     /* the answer the bar is on: never yes at the start */
static char ask_name[LOBBY_NAME];

void lobby_view_ask_draw(uint32_t* frame, int w, int h) {
    int i;
    dst = frame, dst_w = w, dst_h = h;
    memset(frame, 0, (size_t)w * (size_t)h * sizeof *frame);
    look_back(frame, w, h);
    menu_text(dst, w, h, LEFT, TOP, tr("PLAY ONLINE"), LOOK_NETPLAY, 3);
    look_box(dst, w, h, 60, 120, w - 60, 366, LOOK_NETPLAY, NULL);
    plain(140, lobby_meet_name(), LOOK_PICK, 4);
    if (lobby_meet_asks() == 2) {
        middle(200, "THE RELAY IS OFF", LOOK_VALUE, SCALE);
        middle(236, "ASKING THEM TO PLAY DIRECTLY", LOOK_WORD, SCALE);
        hint(BACK " CANCEL");
        return;
    }
    if (strcmp(ask_name, lobby_meet_name()) != 0) {
        snprintf(ask_name, sizeof ask_name, "%s", lobby_meet_name());
        ask_yes = 0;
    }
    middle(186, "THE RELAY IS OFF. PLAY DIRECTLY?", LOOK_VALUE, SCALE);
    middle(212, "YOU'LL SEE EACH OTHER'S IP ADDRESS", LOOK_WARN, SCALE);
    for (i = 0; i < 2; i++) {
        int y = CHOICE_Y + 20 + i * CHOICE_H;
        if (i == ask_yes) {
            bar(180, y, w - 180);
        }
        middle(y, i == 0 ? "DON'T PLAY" : "PLAY DIRECTLY", i == ask_yes ? LOOK_VALUE : LOOK_LABEL, SCALE);
    }
    middle(330, "IT ONLY GOES AHEAD IF THEY SAY YES TOO", LOOK_WORD, SCALE);
    hint("UP/DOWN CHOOSE   " OK " SELECT");
}

int lobby_view_ask_act(int move, int ok, int back) {
    if (lobby_meet_asks() == 2) {
        return !back;
    }
    ask_yes ^= move != 0;
    if (ok && ask_yes) {
        ask_name[0] = 0;
        lobby_meet_agree();
    } else if (ok || back) {
        ask_name[0] = 0;
        return 0;
    }
    return 1;
}

/* ---- the player's moves ---- */

/* leaving: a listed game stays listed while its player plays on, and so does a player in a private lobby */
static int leave(void) {
    if (!lobby_hosting() && !(lobby_room()[0] != 0 && lobby_state() == LOBBY_IN)) {
        lobby_close();
    }
    return 0;
}

/* up and down in the question or a player's box */
static void choose(const LOBBY_GAME* g, int up, int down) {
    int list[CHOICES], n = choices(g, list), at = choice_at(list, n);
    pick = list[(at + (up ? n - 1 : down ? 1 : 0)) % n];
}

int lobby_view_act(int up, int down, int left, int right, int ok, int back) {
    int state = lobby_state(), n = FIRST + lobby_games() + OPTS;
    if (question()) {
        if (now - asked_at < GUARD_MS) {
            return 1;
        }
        choose(lobby_asked(), up, down);
        if (ok || back) {
            int does = ok ? pick : DO_NOT_NOW;
            if (does == DO_SESSION || does == DO_ALWAYS) {
                lobby_ignore(lobby_asked(), does == DO_SESSION ? IGNORE_SESSION : IGNORE_ALWAYS);
            } else {
                lobby_answer(does == DO_PLAY ? ANSWER_YES : does == DO_PLAY_DIRECT ? ANSWER_DIRECT : ANSWER_NO);
            }
            return !(over_game && does != DO_PLAY && does != DO_PLAY_DIRECT);
        }
        return 1;
    }
    if (state == LOBBY_IN && lobby_asking() != NULL) {
        if (back) {
            lobby_cancel();
        }
        return 1;
    }
    if (state == LOBBY_IN && about() != NULL) {
        const LOBBY_GAME* g = about();
        choose(g, up, down);
        if (kick_box && (ok || back)) {
            if (ok && pick == DO_KICK) {
                lobby_kick(g);
                about_id[0] = 0;
            }
            kick_box = 0, pick = DO_BACK;
        } else if (ok && pick == DO_KICK) {
            kick_box = 1, pick = DO_BACK;
        } else if (ok || back) {
            about_id[0] = 0;
            if (ok && (pick == DO_JOIN || pick == DO_CHALLENGE || pick == DO_JOIN_DIRECT || pick == DO_CHALLENGE_DIRECT)) {
                row_find();
                lobby_join((int)(g - lobby_game(0)), pick == DO_JOIN_DIRECT || pick == DO_CHALLENGE_DIRECT);
            } else if (ok && pick == DO_WATCH) {
                lobby_watch((int)(g - lobby_game(0)));
            } else if (ok && pick != DO_BACK) {
                lobby_ignore(g, pick == DO_SESSION ? IGNORE_SESSION : pick == DO_ALWAYS ? IGNORE_ALWAYS : IGNORE_NO);
            }
        }
        return 1;
    }
    if (state == LOBBY_IN && room_box != ROOM_SHUT) {
        if (room_box == ROOM_TYPE) {
            type_act(up, down, left, right, ok, back);
        } else if (room_box == ROOM_COMBO) {
            room_box = back ? ROOM_MENU : ROOM_COMBO;       /* the rest comes by lobby_view_move */
        } else {
            room_act(up, down, ok, back);
        }
        return 1;
    }
    if (state == LOBBY_IN && kept_box) {
        kept_act(up, down, left, right, ok, back);
        return 1;
    }
    if (back) {
        return leave();
    }
    if (state == LOBBY_FAILED && ok) {
        lobby_open();
    } else if (state == LOBBY_IN) {
        over_game = 0;
        row_find();
        if (up || down) {
            row_set((row + (up ? n - 1 : 1)) % n);
            grown = 1;
        } else if ((left || right) && row >= FIRST && row < FIRST + lobby_games()) {
            int to = row + (left ? -GROWN : GROWN), last = FIRST + lobby_games() - 1;
            row_set(to < FIRST ? FIRST : to > last ? last : to);
            top = left ? (top > GROWN ? top - GROWN : 0) : top + GROWN;
            grown = 1;
        } else if ((left || right || ok) && option() == OPT_MATCH) {
            if (match_type() >= 0) {
                config_set("match_type", host_match_names[(match_type() + (left ? HOST_MATCHES - 1 : 1)) % HOST_MATCHES]);
            }
        } else if ((left || right || ok) && option() == OPT_BOSSES) {
            host_unlock = !host_unlock;
            config_set("unlock", host_unlock ? "all" : "off");
        } else if ((left || right || ok) && option() == OPT_MODE) {
            net_opt_mode_turn();
            lobby_relist();
        } else if ((left || right || ok) && option() == OPT_DELAY) {
            net_opt_delay_turn(left ? -1 : 1);
        } else if ((left || right || ok) && option() == OPT_CHALLENGES) {
            net_opt_challenges_turn();
            lobby_relist();
        } else if ((left || right || ok) && option() == OPT_DIRECT) {
            net_opt_direct_turn();
        } else if ((left || right || ok) && option() == OPT_WATCH) {
            net_opt_watch_turn();
        } else if (ok && row == ROW_HOST) {
            lobby_host(!lobby_hosting());
        } else if (ok && row == ROW_ROOM) {
            int list[4];
            room_box = ROOM_MENU, room_pick = lobby_room()[0] != 0 ? room_choices(list) - 1 : 0;    /* in one: BACK, not LEAVE */
        } else if (ok && row == ROW_KEPT) {
            kept_box = kept_game = 1, kept_row = kept_top = 0;
            lobby_replays_ask();
        } else if (ok) {
            const LOBBY_GAME* g = lobby_game(row - FIRST);
            int list[CHOICES];
            snprintf(about_id, sizeof about_id, "%s", g->id);
            choices(g, list);
            pick = g->ignored != IGNORE_NO ? DO_STOP : list[0] == DO_JOIN || list[0] == DO_CHALLENGE || list[0] == DO_WATCH ? list[0] : DO_BACK;
        }
    }
    return 1;
}

static int point_at(const LOBBY_GAME* g, int y) {
    int list[CHOICES], n = choices(g, list), i = y < CHOICE_Y - 4 ? n : (y - CHOICE_Y + 4) / CHOICE_H;
    if (i >= n) {
        return 0;
    }
    pick = list[i];
    return 1;
}

int lobby_view_point(int x, int y) {
    int i;
    (void)x;
    if (question()) {
        return point_at(lobby_asked(), y);
    }
    if (lobby_state() == LOBBY_IN && lobby_asking() == NULL && about() != NULL) {
        return point_at(about(), y);
    }
    if (lobby_state() == LOBBY_IN && lobby_asking() == NULL && room_box != ROOM_SHUT) {
        int list[4];
        i = y < CHOICE_Y + 4 ? -1 : (y - CHOICE_Y - 4) / CHOICE_H;
        if (room_box != ROOM_MENU || i < 0 || i >= room_choices(list)) {
            return 0;
        }
        room_pick = i;
        return 1;
    }
    if (lobby_state() == LOBBY_IN && lobby_asking() == NULL && kept_box) {
        i = y < KEPT_TOP - 2 ? -1 : (y - KEPT_TOP + 2) / ROW_H;
        if (i < 0 || i >= KEPT_SHOWN || kept_top + i >= lobby_replays()) {
            return 0;
        }
        kept_game = kept_row == kept_top + i ? kept_game : 1;
        kept_row = kept_top + i;
        return 1;
    }
    if (lobby_state() == LOBBY_CODE || lobby_state() == LOBBY_FAILED) {
        return 1;
    }
    if (lobby_state() != LOBBY_IN || lobby_asking() != NULL) {
        return 0;
    }
    i = y >= HOST_Y - 4 && y < KEPT_Y + 17   ? (y - HOST_Y + 4) / (ROOM_Y - HOST_Y)
        : y >= LIST_Y && y < LIST_Y + shown() * ROW_H    ? FIRST + top + (y - LIST_Y) / ROW_H
        : y >= OPT_Y - 4 && y < OPT_Y - 4 + OPTS * ROW_H ? -1 - (y - OPT_Y + 4) / ROW_H
                                                         : FIRST + lobby_games();
    if (i >= FIRST + lobby_games()) {
        return 0;
    }
    row_find();
    row_set(i < 0 ? FIRST + lobby_games() - 1 - i : i);
    grown = shown() == GROWN;
    return 1;
}
