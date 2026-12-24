/*
 * netmenu_sdl.c  Netplay's screens: its tab in the F1 menu (host, join on the LAN, join with a code or an address),
 * the screen while connecting (this side's code, and the host's way to the other side's), and why a session ended.
 * PLAYING.md explains them.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sdl_front.h"
#include "input_sdl.h"

#include "naomi_host.h"
#include "net_play.h"
#include "net_code.h"
#include "menu_font.h"
#include "menu_look.h"
#include "menu_words.h"
#include "netmenu_sdl.h"
#include "lobby.h"
#include "lobby_view.h"
#include "net_opts.h"

enum { SCALE = 2, CW = 6 * SCALE, CH = 16, LEFT = 32, TOP = 16, FIELD = 40 };     /* the F1 menu's lines */

#ifdef CVS2_SDL3
#define key_mods(e) ((e)->key.mod)
#else
#define key_mods(e) ((e)->key.keysym.mod)
#define SDL_KMOD_CTRL KMOD_CTRL
#define SDL_KMOD_SHIFT KMOD_SHIFT
#define SDLK_A SDLK_a
#define SDLK_C SDLK_c
#define SDLK_V SDLK_v
#define SDLK_Z SDLK_z
#endif

#define WHITE 0xFFFFFFFFu
#define YELLOW 0xFFFFE040u
#define GREY 0xFFA0A0A0u
#define RED 0xFFFF9080u
#define HEAD 0xFF707888u    /* the tab's group names, as the menu's */

static uint32_t* dst;
static int dst_w, dst_h, line_h = CH;

/* the connecting screens' lines are close together: taller letters take more room, the last two from the bottom */
static int line_top(int line) {
    if (line_h == CH && words_japanese()) {
        return line > 20 ? dst_h - 34 - (25 - line) * 24 : TOP + line * 22;
    }
    return TOP + line * line_h;
}

static void text_at(int col, int line, const char* s, uint32_t color) {
    char buf[200];
    int x = LEFT + col * CW;
    s = tr(s);
    snprintf(buf, sizeof buf, "%.*s", menu_clip(s, dst_w - LEFT / 2 - x, SCALE), s);
    menu_text(dst, dst_w, dst_h, x, line_top(line), buf, color, SCALE);
}

/* broken between words to the screen's width; the line below it */
static int wrapped(int line, const char* s, uint32_t color) {
    char buf[200];
    s = tr_said(s);
    while (*s != 0) {
        int n = menu_fit(s, dst_w - LEFT - LEFT / 2, SCALE);
        snprintf(buf, sizeof buf, "%.*s", n, s);
        text_at(0, line++, buf, color);
        s += n;
        while (*s == ' ') {
            s++;
        }
    }
    return line;
}

static void begin(uint32_t* frame, int w, int h) {
    int i;
    dst = frame, dst_w = w, dst_h = h, line_h = CH;
    for (i = 0; i < w * h; i++) {
        frame[i] = 0xFF101830u;
    }
    text_at(0, 0, "NETPLAY", WHITE);
}

/* ---- a code or an address typed, pasted, or put together a character at a time on a pad ---- */

static const char base32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static const char base36[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";

typedef struct {
    char text[FIELD + 1];
    int editing, cursor;    /* a pad's: the cursor on one of the code's 18 characters */
} FIELD_TEXT;

static int field_char(char c) {
    return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || c == '-' || c == '.' || c == ':';
}

static void field_add(FIELD_TEXT* f, const char* s) {
    size_t n = strlen(f->text);
    for (; *s != 0 && n < FIELD; s++) {
        char c = *s >= 'a' && *s <= 'z' ? (char)(*s - 'a' + 'A') : *s;
        if (field_char(c)) {
            f->text[n++] = c;
        }
    }
    f->text[n] = 0;
}

static void field_paste(FIELD_TEXT* f) {
    char* clip = SDL_HasClipboardText() ? SDL_GetClipboardText() : NULL;
    if (clip != NULL) {
        f->text[0] = 0;
        field_add(f, clip);
        SDL_free(clip);
    }
}

/* the place on the line of the cursor's character: the dashes are places of their own */
static int field_at(const FIELD_TEXT* f) {
    return f->cursor + f->cursor / 6;
}

static void field_edit(FIELD_TEXT* f) {
    if (strlen(f->text) != 20 || f->text[6] != '-' || f->text[13] != '-') {
        strcpy(f->text, "000000-000000-000000");
    }
    f->editing = 1, f->cursor = 0;
}

/* a pad's up or down on the cursor's character; the last is the check character, any of 0-9A-Z */
static void field_turn(FIELD_TEXT* f, int way) {
    const char* set = f->cursor == 17 ? base36 : base32;
    int n = (int)strlen(set);
    const char* now = strchr(set, f->text[field_at(f)]);
    int k = now != NULL ? (int)(now - set) : 0;
    f->text[field_at(f)] = set[(k + way + n) % n];
}

/* a key on the field's line: 1 when it took it */
static int field_key(FIELD_TEXT* f, const SDL_Event* e) {
    SDL_Keycode k = key_sym(e);
    size_t n = strlen(f->text);
    if ((key_mods(e) & SDL_KMOD_CTRL) != 0) {
        if (k == SDLK_V) {
            field_paste(f);
            f->editing = 0;
            return 1;
        }
        return 0;
    }
    if (k == SDLK_BACKSPACE) {
        if (n > 0) {
            f->text[n - 1] = 0;
        }
        f->editing = 0;
        return 1;
    }
    if (k == SDLK_DELETE) {
        f->text[0] = 0;
        f->editing = 0;
        return 1;
    }
    if ((k >= SDLK_A && k <= SDLK_Z) || (k >= SDLK_0 && k <= SDLK_9) || k == SDLK_MINUS || k == SDLK_PERIOD ||
        k == SDLK_SEMICOLON || (k >= SDLK_KP_1 && k <= SDLK_KP_0) || k == SDLK_KP_PERIOD || k == SDLK_KP_MINUS) {
        char c[2] = { 0, 0 };
        c[0] = k >= SDLK_KP_1 && k <= SDLK_KP_9 ? (char)('1' + (k - SDLK_KP_1))
               : k == SDLK_KP_0                ? '0'
               : k == SDLK_KP_PERIOD           ? '.'
               : k == SDLK_KP_MINUS            ? '-'
               : k == SDLK_SEMICOLON           ? ((key_mods(e) & SDL_KMOD_SHIFT) != 0 ? ':' : 0)
                                               : (char)k;
        if (c[0] != 0) {
            field_add(f, c);
        }
        f->editing = 0;
        return 1;
    }
    return 0;
}

static void field_draw(const FIELD_TEXT* f, int line, uint32_t color, int cursor) {
    char shown[FIELD + 4];
    snprintf(shown, sizeof shown, "%s%s", f->text, f->editing || !cursor ? "" : "_");
    text_at(2, line, shown, color);
    if (f->editing) {
        char c[2] = { f->text[field_at(f)], 0 };
        int x = LEFT + (2 + field_at(f)) * CW, y = line_top(line), i, j;
        for (j = -1; j < 7 * SCALE + 1; j++) {
            for (i = -1; i < 5 * SCALE + 1; i++) {
                if (x + i >= 0 && x + i < dst_w && y + j >= 0 && y + j < dst_h) {
                    dst[(y + j) * dst_w + x + i] = YELLOW;
                }
            }
        }
        menu_text(dst, dst_w, dst_h, x, y, c, 0xFF101830u, SCALE);
    }
}

/* ---- the F1 menu's NETPLAY tab ---- */

enum { ROW_LOBBY, ROW_HOST, ROW_LAN, ROW_JOIN, ROW_MODE, ROW_DELAY, ROW_STATS, ROWS };

static const int lines[ROWS] = { 3, 4, 5, 6, 10, 11, 12 };     /* each row's line; the code's field on the line after JOIN's */
static int row;
static FIELD_TEXT join;
static char note[40];
static int nav_axis[2];

int netmenu_editing(void) {
    return row == ROW_JOIN && join.editing;
}

static int joinable(const char* text) {
    uint32_t ip;
    uint16_t port;
    return code_read(text, &ip, &port, NULL) || strchr(text, ':') != NULL;
}

/* from the news down: the top row */
void netmenu_top(void) {
    row = 0;
}

void netmenu_open(void) {
    char* clip;
    row = 0, join.editing = 0, note[0] = 0;
    /* a code waiting on the clipboard, sent by the host */
    clip = join.text[0] == 0 && SDL_HasClipboardText() ? SDL_GetClipboardText() : NULL;
    if (clip != NULL) {
        FIELD_TEXT f = { "", 0, 0 };
        uint32_t ip;
        uint16_t port;
        field_add(&f, clip);
        if (code_read(f.text, &ip, &port, NULL)) {
            join = f;
        }
        SDL_free(clip);
    }
}

void netmenu_open_code(const char* code) {
    netmenu_open();
    join.text[0] = 0;
    field_add(&join, code);
    row = ROW_JOIN;
}

static void start_join(void) {
    join.editing = 0;
    if (join.text[0] == 0) {
        snprintf(note, sizeof note, "PASTE OR TYPE A CODE");
    } else if (joinable(join.text)) {
        net_ask("--join", join.text);
    } else {
        snprintf(note, sizeof note, "NOT A CODE OR IP:PORT");
    }
}

static void start_host(void) {
    char port[8];
    int p = 0;
    if (config_get("net_port") != NULL) {
        sscanf(config_get("net_port"), "%d", &p);
    }
    snprintf(port, sizeof port, "%d", p > 0 && p < 65536 ? p : 7000);
    net_ask("--host", port);
}

static void act(int up, int down, int left, int right, int enter, int back) {
    if (netmenu_editing()) {
        if (up || down) {
            field_turn(&join, up ? 1 : -1);
        } else if (left || right) {
            join.cursor = (join.cursor + (left ? 17 : 1)) % 18;
        } else if (enter) {
            start_join();
        } else if (back) {
            join.editing = 0;
        }
        return;
    }
    if (up && row == 0 && menu_news_take()) {
        note[0] = 0;    /* up from the top: the news of a release, when there is one */
    } else if (up || down) {
        row = (row + (up ? ROWS - 1 : 1)) % ROWS;
        note[0] = 0;
    } else if (enter && row == ROW_LOBBY) {
        netmenu_open_lobby(LOBBY_FROM_TAB);
    } else if (enter && row == ROW_HOST) {
        start_host();
    } else if (enter && row == ROW_LAN) {
        net_ask("--join", "lan");
    } else if (enter && row == ROW_JOIN) {
        start_join();
    } else if ((left || right || enter) && row == ROW_MODE) {
        net_opt_mode_turn();
    } else if ((left || right || enter) && row == ROW_DELAY) {
        net_opt_delay_turn(left ? -1 : 1);
    } else if ((left || right || enter) && row == ROW_STATS) {
        net_opt_stats_turn(left ? -1 : 1);
    }
}

static int line_mid(int line) {
    return line_top(line) + line_h / 2 - 4;
}

/* a value between its arrows, as the menu's other tabs have them */
static void value_at(int line, const char* v, int chosen) {
    text_at(14, line, "<", LOOK_ARROW);
    text_at(16, line, v, chosen ? LOOK_PICK : LOOK_VALUE);
    menu_text(dst, dst_w, dst_h, LEFT + 17 * CW + menu_width(tr(v), SCALE), line_top(line), ">", LOOK_ARROW, SCALE);
}

/* under the F1 menu's tab bar, on its backing, with lh its line height; foot: the help's last line */
void netmenu_draw(uint32_t* frame, int w, int h, int lh, int foot) {
    static const char* const names[ROWS] = { "PLAY ONLINE", "HOST", "JOIN ON THIS NETWORK", "JOIN WITH CODE OR IP", "MODE",
                                             "INPUT DELAY", "SHOW STATS" };
    int i;
    dst = frame, dst_w = w, dst_h = h, line_h = lh;
    look_box(dst, w, h, LEFT - 10, line_mid(2), w - 10, line_mid(lines[ROW_JOIN] + 2), LOOK_NETPLAY, "PLAY");
    look_box(dst, w, h, LEFT - 10, line_mid(9), w - 10, line_mid(lines[ROW_STATS] + 1), LOOK_NETPLAY, "OPTIONS");
    for (i = 0; i < ROWS; i++) {
        if (i == row && !menu_news_chosen()) {
            look_fill(dst, w, h, LEFT - 6, line_top(lines[i]) - 2, w - 14,
                      line_top(lines[i] + (i == ROW_JOIN ? 2 : 1)) - 3, LOOK_NETPLAY & 0xFFFFFFu, 96);
            look_fill(dst, w, h, LEFT - 6, line_top(lines[i]) - 2, LEFT - 4,
                      line_top(lines[i] + (i == ROW_JOIN ? 2 : 1)) - 3, LOOK_NETPLAY & 0xFFFFFFu, 255);
        }
        text_at(1, lines[i], names[i], i == row && !menu_news_chosen() ? LOOK_VALUE : LOOK_LABEL);
    }
    field_draw(&join, lines[ROW_JOIN] + 1, row == ROW_JOIN ? LOOK_PICK : LOOK_WORD, row == ROW_JOIN);
    value_at(lines[ROW_MODE], net_opt_mode(), row == ROW_MODE);
    value_at(lines[ROW_DELAY], net_opt_delay(), row == ROW_DELAY);
    value_at(lines[ROW_STATS], net_opt_stats_name(), row == ROW_STATS);
    if (note[0] != 0) {
        text_at(1, 14, note, LOOK_WARN);
    }
    if (netmenu_editing()) {
        look_hint(dst, w, h, LEFT, TOP + (foot - 1) * line_h, "UP/DOWN LETTER   LEFT/RIGHT MOVE", SCALE);
        look_hint(dst, w, h, LEFT, TOP + foot * line_h, "A JOIN   B DONE", SCALE);
        return;
    }
    if (row == ROW_LOBBY) {
        text_at(0, foot - 4, "FIND SOMEONE TO PLAY", LOOK_WORD);
    } else if (row == ROW_JOIN) {
        text_at(0, foot - 4, "TYPE OR CTRL+V   A ON A PAD EDITS", LOOK_WORD);
    } else if (row == ROW_MODE) {
        text_at(0, foot - 4, net_opt_mode_help(), LOOK_WORD);
    } else if (row == ROW_DELAY) {
        text_at(0, foot - 4, net_opt_delay_help(), LOOK_WORD);
    } else if (row == ROW_STATS) {
        text_at(0, foot - 4, "NAMES, PING, ROLLBACK (R) AND DELAY (D)", LOOK_WORD);
        text_at(0, foot - 3, "AT THE TOP OF THE SCREEN IN A MATCH", LOOK_WORD);
    }
    look_hint(dst, w, h, LEFT, TOP + (foot - 1) * line_h, "UP/DOWN CHOOSE  LEFT/RIGHT CHANGE  TAB/LB/RB PAGE", SCALE);
    look_hint(dst, w, h, LEFT, TOP + foot * line_h,
              row == ROW_JOIN ? "ENTER/A JOIN   ESC/B DONE" : "ENTER/A SELECT   ESC/B DONE", SCALE);
}

/* the mouse on the tab (the menu's): the row on line chosen; a click does it, or turns a setting (on its "<",
   back), the right button back */
void netmenu_mouse(int click, int line, int col) {
    int i, back = col >= 14 && col <= 15;
    if (netmenu_editing()) {
        return;
    }
    for (i = 0; i < ROWS && lines[i] != line && !(i == ROW_JOIN && line == lines[i] + 1); i++) {
    }
    if (i == ROWS) {
        return;
    }
    if (row != i) {
        note[0] = 0;
    }
    row = i;
    if (click == SDL_BUTTON_LEFT && i >= ROW_MODE) {
        act(0, 0, back, !back, 0, 0);
    } else if (click == SDL_BUTTON_LEFT) {
        act(0, 0, 0, 0, 1, 0);
    } else if (click == SDL_BUTTON_RIGHT && i >= ROW_MODE) {
        act(0, 0, 1, 0, 0, 0);
    }
}

/* ---- the online lobby (lobby_view.c), over the whole menu ---- */

static int in_lobby, left_lobby, opened_from;
static char join_note[40];      /* the connecting screen's */

void netmenu_open_lobby(int from) {
    in_lobby = 1, opened_from = from;
    lobby_view_open();
}

void netmenu_close(void) {
    in_lobby = left_lobby = 0, join.editing = 0, note[0] = 0;
    join_note[0] = 0;
}

int netmenu_in_lobby(void) {
    return in_lobby;
}

int netmenu_left(void) {
    int left = left_lobby;
    left_lobby = 0;
    return left;
}

static void lobby_do(int up, int down, int left, int right, int ok, int back) {
    if (ok && lobby_state() == LOBBY_CODE && lobby_asked() == NULL) {
        SDL_OpenURL(lobby_link(0));
        return;
    }
    if (!lobby_view_act(up, down, left, right, ok, back)) {
        in_lobby = 0;
        left_lobby = opened_from == LOBBY_FROM_GAME || (opened_from == LOBBY_FROM_TAB && lobby_hosting());
    }
}

/* the players' own buttons that this event presses, for a private lobby's combo */
static uint32_t pressed(const SDL_Event* e) {
    static uint32_t axes[2];
    uint32_t bits = 0, held;
    int pl, a, i;
    for (pl = 0; pl < 2; pl++) {
        for (a = held = 0; a < ACTIONS; a++) {
            for (i = 0; i < MAX_BINDINGS && bindings[pl][a][i].type != BIND_NONE; i++) {
                const BINDING* b = &bindings[pl][a][i];
                if ((b->type == BIND_KEY && e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat && b->code == (int)key_scancode(e)) ||
                    (b->type == BIND_BUTTON && e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && b->code == (int)e->gbutton.button &&
                     input_pad_player(e->gbutton.which) == pl)) {
                    bits |= input_actions[a].bit;
                } else if (b->type == BIND_AXIS && input_held(pl, b)) {
                    held |= input_actions[a].bit;
                }
            }
        }
        if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION) {
            bits |= held & ~axes[pl];
            axes[pl] = held;
        }
    }
    return bits;
}

static void lobby_event(const SDL_Event* e) {
    uint32_t p = pressed(e);
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat && key_sym(e) == SDLK_V && (key_mods(e) & SDL_KMOD_CTRL) != 0) {
        char* text = SDL_GetClipboardText();
        lobby_view_paste(text != NULL ? text : "");
        SDL_free(text);
        return;
    }
    if (lobby_view_moves()) {
        SDL_Scancode k = e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat ? key_scancode(e) : SDL_SCANCODE_UNKNOWN;
        if (k == SDL_SCANCODE_ESCAPE || k == SDL_SCANCODE_F1) {
            lobby_do(0, 0, 0, 0, 0, 1);
        } else if (k == SDL_SCANCODE_BACKSPACE || p != 0) {
            lobby_view_move(k == SDL_SCANCODE_BACKSPACE ? JVS_START : p);
        }
        return;
    }
    if (e->type == SDL_EVENT_KEY_DOWN) {
        SDL_Scancode k = key_scancode(e);
        int fresh = !e->key.repeat, ctrl = (key_mods(e) & SDL_KMOD_CTRL) != 0;
        SDL_Keycode c = key_sym(e);
        if (ctrl && c == SDLK_C && lobby_room()[0] != 0) {
            SDL_SetClipboardText(lobby_view_copy());
            lobby_say("Code and combo copied");
            return;
        }
        if (lobby_view_typing() && !ctrl && ((c >= SDLK_A && c <= SDLK_Z) || c == SDLK_BACKSPACE)) {
            lobby_view_type(c == SDLK_BACKSPACE ? 8 : (int)c);
            return;
        }
        lobby_do(k == SDL_SCANCODE_UP, k == SDL_SCANCODE_DOWN, k == SDL_SCANCODE_LEFT, k == SDL_SCANCODE_RIGHT,
                 (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) && fresh,
                 (k == SDL_SCANCODE_ESCAPE || k == SDL_SCANCODE_F1) && fresh);
    } else if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        int b = e->gbutton.button;
        lobby_do(b == SDL_GAMEPAD_BUTTON_DPAD_UP, b == SDL_GAMEPAD_BUTTON_DPAD_DOWN, b == SDL_GAMEPAD_BUTTON_DPAD_LEFT,
                 b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT, b == SDL_GAMEPAD_BUTTON_SOUTH, b == SDL_GAMEPAD_BUTTON_EAST);
    } else if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
               (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)) {
        int way = e->gaxis.value > 24000 ? 1 : e->gaxis.value < -24000 ? -1 : 0;
        int y = e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY;
        if (way != nav_axis[y] && way != 0) {
            lobby_do(y && way < 0, y && way > 0, !y && way < 0, !y && way > 0, 0, 0);
        }
        nav_axis[y] = way;
    }
}

void netmenu_lobby_mouse(int click, int x, int y) {
    if (click == SDL_BUTTON_RIGHT) {
        lobby_do(0, 0, 0, 0, 0, 1);
    } else if (click == SDL_BUTTON_LEFT && look_language_at(x, y)) {
        words_turn();
    } else if (lobby_view_point(x, y) && click == SDL_BUTTON_LEFT) {
        lobby_do(0, 0, 0, 0, 1, 0);
    }
}

/* the tab's keys and buttons: the menu keeps its page keys and ESC/B, but while netmenu_editing() */
int netmenu_event(const SDL_Event* e) {
    if (in_lobby) {
        lobby_event(e);
        return e->type != SDL_EVENT_QUIT;
    }
    if (e->type == SDL_EVENT_KEY_DOWN) {
        SDL_Scancode k = key_scancode(e);
        int enter = (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) && !e->key.repeat;
        int back = (k == SDL_SCANCODE_ESCAPE || k == SDL_SCANCODE_F1) && !e->key.repeat;
        int arrows = k == SDL_SCANCODE_UP || k == SDL_SCANCODE_DOWN || k == SDL_SCANCODE_LEFT ||
                     k == SDL_SCANCODE_RIGHT;
        if (row == ROW_JOIN && !arrows && !enter && !back && field_key(&join, e)) {
            note[0] = 0;
            return 1;
        }
        act(k == SDL_SCANCODE_UP, k == SDL_SCANCODE_DOWN, k == SDL_SCANCODE_LEFT, k == SDL_SCANCODE_RIGHT, enter,
            back);
    } else if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        int b = e->gbutton.button;
        if (b == SDL_GAMEPAD_BUTTON_SOUTH && row == ROW_JOIN && !join.editing && !joinable(join.text)) {
            field_edit(&join);      /* a code put together on the pad */
            note[0] = 0;
            return 1;
        }
        act(b == SDL_GAMEPAD_BUTTON_DPAD_UP, b == SDL_GAMEPAD_BUTTON_DPAD_DOWN, b == SDL_GAMEPAD_BUTTON_DPAD_LEFT,
            b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT, b == SDL_GAMEPAD_BUTTON_SOUTH, b == SDL_GAMEPAD_BUTTON_EAST);
    } else if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
               (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)) {
        int way = e->gaxis.value > 24000 ? 1 : e->gaxis.value < -24000 ? -1 : 0;
        int y = e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY;
        if (way != nav_axis[y] && way != 0) {
            act(y && way < 0, y && way > 0, !y && way < 0, !y && way > 0, 0, 0);
        }
        nav_axis[y] = way;
    }
    return e->type != SDL_EVENT_QUIT;
}

/* ---- while connecting ---- */

static FIELD_TEXT theirs;      /* the host's: the other side's code, when its router keeps their hello out */

void netmenu_lobby_draw(uint32_t* frame, int w, int h) {
    int y = 4;
    if (lobby_meet_asks()) {
        lobby_view_ask_draw(frame, w, h);
        return;
    }
    begin(frame, w, h);
    if (lobby_meeting()) {
        text_at(0, 2, "PLAYING", WHITE);
        menu_text(dst, dst_w, dst_h, LEFT + menu_width(tr("PLAYING"), SCALE) + CW, line_top(2), lobby_meet_name(),
                  YELLOW, SCALE);
        text_at(0, 4, "CONNECTING...", WHITE);
        if (net_waited()) {
            if (lobby_meet_direct()) {
                text_at(0, 7, "STILL TRYING. SOME ROUTERS BLOCK DIRECT PLAY.", GREY);
                text_at(0, 9, "THE RELAY CAN HELP: CANCEL, THEN PLAY BY RELAY.", YELLOW);
            } else {
                text_at(0, 7, "STILL TRYING. SOME ROUTERS BLOCK THIS.", GREY);
            }
        }
        if (net_other_version()) {
            text_at(0, 11, "BOTH NEED THE SAME RELEASE.", YELLOW);
        }
        look_hint(dst, dst_w, dst_h, LEFT, line_top(25), "ESC/B CANCEL", SCALE);
        return;
    }
    text_at(0, 2, net_doing(), WHITE);
    if (net_hosting()) {
        text_at(0, y++, "YOUR CODE", WHITE);
        if (net_code()[0] != 0) {
            text_at(2, y++, net_code(), YELLOW);
        } else {
            int off = !net_relayed() && config_get("net_stun") != NULL && strcmp(config_get("net_stun"), "off") == 0;
            text_at(2, y++, off ? "NONE (NET_STUN IS OFF)" : "GETTING IT...", GREY);
        }
        if (!net_relayed()) {
            y++;
            text_at(0, y++, "THEIR CODE, IF THEY CAN'T JOIN", WHITE);
            field_draw(&theirs, y++, theirs.editing ? YELLOW : WHITE, 1);
        }
    } else if (net_code()[0] != 0) {
        text_at(0, y++, "YOUR CODE, IF THE HOST ASKS", WHITE);
        text_at(2, y++, net_code(), YELLOW);
    }
    if (join_note[0] != 0) {
        text_at(0, y + 1, join_note, YELLOW);
    }
    if (net_other_version()) {
        text_at(0, y + 3, net_hosting() ? "A PLAYER HERE HAS ANOTHER VERSION." : "A GAME HERE RUNS ANOTHER VERSION.",
                YELLOW);
        text_at(0, y + 4, "BOTH NEED THE SAME RELEASE.", YELLOW);
    }
    if (theirs.editing) {
        look_hint(dst, dst_w, dst_h, LEFT, line_top(24), "UP/DOWN LETTER   LEFT/RIGHT MOVE", SCALE);
        look_hint(dst, dst_w, dst_h, LEFT, line_top(25), "A ENTER   B DONE", SCALE);
    } else if (net_hosting() && !net_relayed()) {
        look_hint(dst, dst_w, dst_h, LEFT, line_top(24),
                  net_code()[0] != 0 ? "CTRL+C/Y COPY   CTRL+V PASTE" : "CTRL+V PASTE", SCALE);
        look_hint(dst, dst_w, dst_h, LEFT, line_top(25), "ESC/B CANCEL", SCALE);
    } else {
        look_hint(dst, dst_w, dst_h, LEFT, line_top(25),
                  net_code()[0] != 0 ? "CTRL+C/Y COPY   ESC/B CANCEL" : "ESC/B CANCEL", SCALE);
    }
}

static void copy_code(void) {
    if (net_code()[0] != 0) {
        SDL_SetClipboardText(net_code());
        snprintf(join_note, sizeof join_note, "COPIED");
    }
}

static void open_way(void) {
    theirs.editing = 0;
    snprintf(join_note, sizeof join_note, "%s", net_open_way(theirs.text) ? "LETTING THEM IN" : "NOT A CODE");
}

int netmenu_lobby_event(const SDL_Event* e) {
    int theirs_too = net_hosting() && !net_relayed();
    if (lobby_meet_asks()) {
        if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
            SDL_Keycode k = key_sym(e);
            return lobby_view_ask_act(k == SDLK_UP || k == SDLK_DOWN, k == SDLK_RETURN || k == SDLK_KP_ENTER, k == SDLK_ESCAPE);
        }
        if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            int b = e->gbutton.button;
            return lobby_view_ask_act(b == SDL_GAMEPAD_BUTTON_DPAD_UP || b == SDL_GAMEPAD_BUTTON_DPAD_DOWN,
                                      b == SDL_GAMEPAD_BUTTON_SOUTH, b == SDL_GAMEPAD_BUTTON_EAST);
        }
        return 1;
    }
    if (lobby_meeting()) {
        return !(e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat && key_sym(e) == SDLK_ESCAPE) &&
               !(e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e->gbutton.button == SDL_GAMEPAD_BUTTON_EAST);
    }
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
        SDL_Keycode k = key_sym(e);
        if (k == SDLK_ESCAPE) {
            return 0;
        }
        if (k == SDLK_C && (key_mods(e) & SDL_KMOD_CTRL) != 0) {
            copy_code();
        } else if (theirs_too && (k == SDLK_RETURN || k == SDLK_KP_ENTER)) {
            open_way();
        } else if (theirs_too && theirs.editing &&
                   (k == SDLK_LEFT || k == SDLK_RIGHT || k == SDLK_UP || k == SDLK_DOWN)) {
            if (k == SDLK_UP || k == SDLK_DOWN) {
                field_turn(&theirs, k == SDLK_UP ? 1 : -1);
            } else {
                theirs.cursor = (theirs.cursor + (k == SDLK_LEFT ? 17 : 1)) % 18;
            }
        } else if (theirs_too && field_key(&theirs, e)) {
            join_note[0] = 0;
            if (k == SDLK_V && (key_mods(e) & SDL_KMOD_CTRL) != 0 && theirs.text[0] != 0) {
                open_way();     /* pasted: let them in at once */
            }
        }
    } else if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        int b = e->gbutton.button;
        if (b == SDL_GAMEPAD_BUTTON_EAST) {
            if (!theirs.editing) {
                return 0;
            }
            theirs.editing = 0;
        } else if (b == SDL_GAMEPAD_BUTTON_NORTH) {
            copy_code();
        } else if (theirs_too && b == SDL_GAMEPAD_BUTTON_SOUTH) {
            if (theirs.editing) {
                open_way();
            } else {
                field_edit(&theirs);
            }
        } else if (theirs.editing && (b == SDL_GAMEPAD_BUTTON_DPAD_UP || b == SDL_GAMEPAD_BUTTON_DPAD_DOWN)) {
            field_turn(&theirs, b == SDL_GAMEPAD_BUTTON_DPAD_UP ? 1 : -1);
        } else if (theirs.editing && (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT || b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) {
            theirs.cursor = (theirs.cursor + (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT ? 17 : 1)) % 18;
        }
    }
    return 1;
}

/* ---- why it ended, or couldn't start ---- */

void netmenu_said_draw(uint32_t* frame, int w, int h, const char* text, int back) {
    begin(frame, w, h);
    wrapped(2, text, WHITE);
    look_hint(dst, dst_w, dst_h, LEFT, line_top(25),
              lobby_meeting() ? "ENTER/A BACK TO THE LOBBY" : back ? "ENTER/A BACK TO THE GAME" : "ENTER/A OK", SCALE);
}

int netmenu_said_event(const SDL_Event* e) {
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
        SDL_Keycode k = key_sym(e);
        return k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_ESCAPE || k == SDLK_SPACE;
    }
    return e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
           (e->gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH || e->gbutton.button == SDL_GAMEPAD_BUTTON_EAST);
}
