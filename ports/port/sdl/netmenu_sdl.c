/*
 * netmenu_sdl.c  Netplay's screens: its tab in the F1 menu (host, join on the LAN, join with a code or an address),
 * the screen while connecting (this side's code, and the host's way to the other side's), and why a session ended.
 * PLAYING.md explains them.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sdl_front.h"

#include "naomi_host.h"
#include "net_play.h"
#include "net_code.h"
#include "menu_font.h"
#include "netmenu_sdl.h"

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

static void text_at(int col, int line, const char* s, uint32_t color) {
    char c[2] = { 0, 0 };
    int x = LEFT + col * CW;
    for (; *s != 0 && x + CW <= dst_w - LEFT / 2; s++, x += CW) {
        c[0] = *s;
        menu_text(dst, dst_w, dst_h, x, TOP + line * line_h, c, color, SCALE);
    }
}

/* broken at spaces to the screen's width; the line below it */
static int wrapped(int line, const char* s, uint32_t color) {
    int cols = (dst_w - LEFT - LEFT / 2) / CW;
    char buf[160];
    while (*s != 0) {
        int n = (int)strlen(s), cut = n;
        if (n > cols) {
            for (cut = cols; cut > 0 && s[cut] != ' '; cut--) {
            }
            cut = cut > 0 ? cut : cols;
        }
        snprintf(buf, sizeof buf, "%.*s", cut, s);
        text_at(0, line++, buf, color);
        s += cut;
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
        int x = LEFT + (2 + field_at(f)) * CW, y = TOP + line * line_h, i, j;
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

enum { ROW_HOST, ROW_LAN, ROW_JOIN, ROW_MODE, ROW_DELAY, ROWS };

/* net_mode: rollback or delay (no rollback); net_delay: one of DELAYS */
static int mode_delay(void) {
    return config_get("net_mode") != NULL && strcmp(config_get("net_mode"), "delay") == 0;
}

static const char* const DELAYS[] = { "auto", "auto_delay", "auto_rollback", "0", "1", "2", "3", "4", "5", "6" };
enum { DELAY_CHOICES = sizeof DELAYS / sizeof DELAYS[0] };

static int delay_now(void) {
    const char* d = config_get("net_delay");
    int i;
    for (i = 0; d != NULL && i < DELAY_CHOICES; i++) {
        if (strcmp(d, DELAYS[i]) == 0) {
            return i;
        }
    }
    return 0;
}

static void delay_turn(int way) {
    config_set("net_delay", DELAYS[(delay_now() + way + DELAY_CHOICES) % DELAY_CHOICES]);
}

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
        net_relaunch("--join", join.text);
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
    net_relaunch("--host", port);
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
    if (up || down) {
        row = (row + (up ? ROWS - 1 : 1)) % ROWS;
        note[0] = 0;
    } else if (enter && row == ROW_HOST) {
        start_host();
    } else if (enter && row == ROW_LAN) {
        net_relaunch("--join", "lan");
    } else if (enter && row == ROW_JOIN) {
        start_join();
    } else if ((left || right || enter) && row == ROW_MODE) {
        config_set("net_mode", mode_delay() ? "rollback" : "delay");
    } else if ((left || right || enter) && row == ROW_DELAY) {
        delay_turn(left ? -1 : 1);
    }
}

/* under the F1 menu's tab bar, on its backing, with lh its line height; foot: the help's last line */
void netmenu_draw(uint32_t* frame, int w, int h, int lh, int foot) {
    static const char* const names[ROWS] = { "HOST", "JOIN ON THIS NETWORK", "JOIN WITH CODE OR IP", "MODE",
                                             "INPUT DELAY" };
    static const int lines[ROWS] = { 3, 4, 5, 9, 10 };
    char value[32], hint[48];
    int i, d;
    dst = frame, dst_w = w, dst_h = h, line_h = lh;
    text_at(0, 2, "PLAY", HEAD);
    text_at(0, 8, "OPTIONS", HEAD);
    for (i = 0; i < ROWS; i++) {
        text_at(1, lines[i], names[i], i == row ? YELLOW : WHITE);
    }
    field_draw(&join, lines[ROW_JOIN] + 1, row == ROW_JOIN ? YELLOW : GREY, row == ROW_JOIN);
    text_at(14, lines[ROW_MODE], mode_delay() ? "< NO ROLLBACK >" : "< ROLLBACK >", row == ROW_MODE ? YELLOW : WHITE);
    d = delay_now();
    snprintf(value, sizeof value, d == 0 ? "< AUTO >" : d == 1 ? "< AUTO (PREFER DELAY) >" :
             d == 2 ? "< AUTO (PREFER ROLLBACK) >" : "< %s >", DELAYS[d]);
    text_at(14, lines[ROW_DELAY], value, row == ROW_DELAY ? YELLOW : WHITE);
    if (note[0] != 0) {
        text_at(1, 12, note, RED);
    }
    if (netmenu_editing()) {
        text_at(0, foot - 1, "UP/DOWN LETTER   LEFT/RIGHT MOVE", GREY);
        text_at(0, foot, "A JOIN   B DONE", GREY);
        return;
    }
    if (row == ROW_JOIN) {
        text_at(0, foot - 4, "TYPE OR CTRL+V   A ON A PAD EDITS", GREY);
    } else if (row == ROW_MODE) {
        text_at(0, foot - 5, "NO ROLLBACK: EACH FRAME WAITS FOR THE", GREY);
        text_at(0, foot - 4, "OTHER SIDE. FOR A WIRED LAN. IF EITHER", GREY);
        text_at(0, foot - 3, "SIDE PICKS IT, BOTH PLAY IT", GREY);
    } else if (row == ROW_DELAY && mode_delay()) {
        text_at(0, foot - 4, "NO ROLLBACK: BOTH SIDES PLAY THE", GREY);
        text_at(0, foot - 3, "LONGER OF THE TWO DELAYS", GREY);
    } else if (row == ROW_DELAY && d == 0) {
        text_at(0, foot - 4, "SET FROM THE PING BEFORE EACH ROUND", GREY);
    } else if (row == ROW_DELAY) {
        snprintf(hint, sizeof hint, "ALWAYS %s FRAMES (ABOUT %d MS).", DELAYS[d], atoi(DELAYS[d]) * 17);
        text_at(0, foot - 4, d == 1 ? "MORE DELAY, FEWER CORRECTIONS." : d == 2 ? "LESS DELAY, MORE CORRECTIONS." : hint,
                GREY);
        text_at(0, foot - 3, "ONLY CHANGES YOUR SIDE, NOT THEIRS", GREY);
    }
    text_at(0, foot - 1, "UP/DOWN CHOOSE  LEFT/RIGHT CHANGE  TAB/LB/RB PAGE", GREY);
    text_at(0, foot, row == ROW_JOIN ? "ENTER/A JOIN   ESC/B DONE" : "ENTER/A SELECT   ESC/B DONE", GREY);
}

/* the tab's keys and buttons: the menu keeps its page keys and ESC/B, but while netmenu_editing() */
int netmenu_event(const SDL_Event* e) {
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
static char lobby_note[40];

void netmenu_lobby_draw(uint32_t* frame, int w, int h) {
    int y = 4;
    begin(frame, w, h);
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
    if (lobby_note[0] != 0) {
        text_at(0, y + 1, lobby_note, YELLOW);
    }
    if (net_other_version()) {
        text_at(0, y + 3, net_hosting() ? "A PLAYER HERE HAS ANOTHER VERSION." : "A GAME HERE RUNS ANOTHER VERSION.",
                YELLOW);
        text_at(0, y + 4, "BOTH NEED THE SAME RELEASE.", YELLOW);
    }
    if (theirs.editing) {
        text_at(0, 24, "UP/DOWN LETTER   LEFT/RIGHT MOVE", GREY);
        text_at(0, 25, "A ENTER   B DONE", GREY);
    } else if (net_hosting() && !net_relayed()) {
        text_at(0, 24, net_code()[0] != 0 ? "CTRL+C/Y COPY   CTRL+V PASTE" : "CTRL+V PASTE", GREY);
        text_at(0, 25, "ESC/B CANCEL", GREY);
    } else {
        text_at(0, 25, net_code()[0] != 0 ? "CTRL+C/Y COPY   ESC/B CANCEL" : "ESC/B CANCEL", GREY);
    }
}

static void copy_code(void) {
    if (net_code()[0] != 0) {
        SDL_SetClipboardText(net_code());
        snprintf(lobby_note, sizeof lobby_note, "COPIED");
    }
}

static void open_way(void) {
    theirs.editing = 0;
    snprintf(lobby_note, sizeof lobby_note, "%s", net_open_way(theirs.text) ? "LETTING THEM IN" : "NOT A CODE");
}

int netmenu_lobby_event(const SDL_Event* e) {
    int theirs_too = net_hosting() && !net_relayed();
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
            lobby_note[0] = 0;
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
    text_at(0, 25, back ? "ENTER/A BACK TO THE GAME" : "ENTER/A OK", GREY);
}

int netmenu_said_event(const SDL_Event* e) {
    if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
        SDL_Keycode k = key_sym(e);
        return k == SDLK_RETURN || k == SDLK_KP_ENTER || k == SDLK_ESCAPE || k == SDLK_SPACE;
    }
    return e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
           (e->gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH || e->gbutton.button == SDL_GAMEPAD_BUTTON_EAST);
}
