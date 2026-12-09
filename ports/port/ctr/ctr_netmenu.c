/*
 * ctr_netmenu.c  Netplay's screens on the bottom screen (ctr_net.c starts the sessions): its page, from the options'
 * NETPLAY button (host, join on this network, join with a code or IP:PORT typed on the system's keyboard, the
 * delay), the screen while the other side is found, and why a session ended or couldn't start. 3DS.md explains them.
 * Tests work them as a player would: CVS2_NET_MENU=step,... (up, down, left, right, a, b, cancel or wait), a step half
 * a second after the last, on the screen it is for; CVS2_NET_TEXT is what the keyboard gives; CVS2_NET_SHOTS=1 saves
 * each screen as drawn (netmenu_N.bmp).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#include <3ds.h>

#include "naomi_host.h"
#include "net_play.h"
#include "net_code.h"
#include "front_art.h"
#include "ctr_front.h"
#include "ctr_render.h"

#define GREY 0xC0C8D8
#define PINK 0xFF9080

static double now_ms(void) {
    return (double)svcGetSystemTick() * 1000.0 / SYSCLOCK_ARM11;
}

/* ---- the tests' steps ---- */

static const char* steps;
static int steps_read;
static double step_at;
static int unshown;         /* a screen opened and not drawn yet: its steps wait for it */

int ctr_netmenu_scripted(void) {
    return getenv("CVS2_NET_MENU") != NULL;
}

/* the next step for this screen, as the 3DS's keys: while connecting, cancel (B) or wait; on the others any but
   cancel */
static u32 step_keys(int connecting) {
    static const struct {
        const char* name;
        u32 key;
    } names[] = { { "up", KEY_UP }, { "down", KEY_DOWN }, { "left", KEY_LEFT }, { "right", KEY_RIGHT },
                  { "a", KEY_A }, { "b", KEY_B }, { "cancel", KEY_B }, { "wait", 0 } };
    char step[16];
    size_t n, i;
    double t = now_ms();
    u32 key = 0;
    if (!steps_read) {
        steps = getenv("CVS2_NET_MENU");
        steps_read = 1;
        step_at = t;
    }
    if (steps == NULL || *steps == 0 || t - step_at < 500 || unshown) {
        return 0;
    }
    n = strcspn(steps, ",");
    snprintf(step, sizeof step, "%.*s", (int)n, steps);
    if (strcmp(step, "wait") != 0 && (strcmp(step, "cancel") == 0) != connecting) {
        return 0;
    }
    for (i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (strcmp(step, names[i].name) == 0) {
            key = names[i].key;
        }
    }
    steps += n + (steps[n] == ',');
    step_at = t;
    host_log("netmenu: the step %s", step);
    return key;
}

/* ---- drawing ---- */

static void flush(void) {
    static int n;
    char name[32];
    ctr_art_flush();
    unshown = 0;
    if (getenv("CVS2_NET_SHOTS") != NULL && n < 60) {
        snprintf(name, sizeof name, "netmenu_%d.bmp", n++);
        ctr_shot_bottom(name);
    }
}

typedef struct {
    int x, y, w, h;
} BOX;

static int in_box(const BOX* b, int x, int y) {
    return x >= b->x && x < b->x + b->w && y >= b->y && y < b->y + b->h;
}

/* the ground, the logo, and the screen's name beside it */
static u16* begin(const char* name, const char* under) {
    u16* fb = ctr_art_bottom();
    ctr_art_font();
    ctr_art_ground(fb);
    ctr_art_logo(fb, 14, 6, 56);
    ctr_art_text(fb, 110, 18, name, FRONT_YELLOW, 16);
    ctr_art_text(fb, 110, 40, under, GREY, 10);
    return fb;
}

/* text broken at spaces to w pixels, from y down: the line below it */
static int wrapped(u16* fb, int x, int y, int w, const char* s, u32 c, int size) {
    char line[96];
    while (*s != 0) {
        int n = 0, cut = 0;
        while (s[n] != 0 && n < (int)sizeof line - 1) {
            snprintf(line, sizeof line, "%.*s", n + 1, s);
            if (front_text_width(line, size) > w) {
                break;
            }
            n++;
            if (s[n] == ' ' || s[n] == 0) {
                cut = n;
            }
        }
        cut = cut > 0 ? cut : n > 0 ? n : 1;
        snprintf(line, sizeof line, "%.*s", cut, s);
        ctr_art_text(fb, x, y, line, c, size);
        y += size + 6;
        s += cut;
        while (*s == ' ') {
            s++;
        }
    }
    return y;
}

/* the keys and the touch that closed a screen let go first */
static void wait_release(void) {
    do {
        gspWaitForVBlank();
        ctr_render_alive();
        hidScanInput();
    } while (aptMainLoop() && (hidKeysHeld() & (0xFFFF | KEY_TOUCH)) != 0);
}

/* the boxes touched: the one held (-1 none), acted on when let go there (*act); steadied (ctr_touch) */
typedef struct {
    const BOX* boxes;
    int n;
} BOXES;

static int box_at(const void* ctx, int x, int y) {
    const BOXES* b = ctx;
    int i, at = -1;
    for (i = 0; i < b->n; i++) {
        at = in_box(&b->boxes[i], x, y) ? i : at;
    }
    return at;
}

static int touch(const BOX* boxes, int n, CTR_TOUCH* touched, int* act) {
    BOXES b;
    b.boxes = boxes;
    b.n = n;
    return ctr_touch(touched, box_at, &b, act);
}

/* ---- why a session ended or couldn't start, till the player has read it ---- */

static const BOX ok_box = { 100, 196, 120, 28 };

static void said_screen(const char* text) {
    int drawn = -2, act;
    CTR_TOUCH touched = { 0 };
    host_log("netmenu: says %s", text);
    wait_release();
    unshown = 1;
    while (aptMainLoop()) {
        u32 keys;
        int now;
        hidScanInput();
        keys = hidKeysDown() | step_keys(0);
        now = touch(&ok_box, 1, &touched, &act);
        if ((keys & (KEY_A | KEY_B | KEY_START)) || act == 0) {
            break;
        }
        if (now != drawn || ctr_bottom_lost) {
            u16* fb = begin("NETPLAY", "delay-based");
            ctr_bottom_lost = 0;
            ctr_art_fill(fb, 14, 70, 292, 118, 0x000000);
            wrapped(fb, 22, 78, 276, text, 0xFFFFFF, 12);
            ctr_art_button(fb, ok_box.x, ok_box.y, ok_box.w, ok_box.h, "OK", FRONT_YELLOW, now == 0);
            flush();
            drawn = now;
        }
        gspWaitForVBlank();
        ctr_render_alive();
    }
    wait_release();
}

/* ---- the page ---- */

enum { ROW_HOST, ROW_LAN, ROW_JOIN, ROW_DELAY, ROW_BACK, ROWS };
static const BOX row_box[ROWS] = { { 30, 66, 260, 28 }, { 30, 98, 260, 28 }, { 30, 130, 260, 28 },
                                   { 30, 182, 126, 28 }, { 164, 182, 126, 28 } };

static int host_port(void) {
    const char* p = config_get("net_port");
    int n = p != NULL ? atoi(p) : 0;
    return n > 0 && n < 65536 ? n : 7000;
}

/* net_delay: auto (-1) or 0 to 10 */
static int delay_now(void) {
    const char* d = config_get("net_delay");
    int n = d != NULL && strcmp(d, "auto") != 0 ? atoi(d) : -1;
    return n >= 0 && n <= 10 ? n : -1;
}

static void delay_turn(int way) {
    char v[8];
    int n = (delay_now() + 1 + way + 12) % 12 - 1;
    snprintf(v, sizeof v, "%d", n);
    config_set("net_delay", n < 0 ? "auto" : v);
}

static void draw_page(int row, int down, const char* note) {
    const char* last = config_get("net_last");
    char label[ROWS][32], text[96];
    u16* fb = begin("NETPLAY", "delay-based");
    static const u32 colour[ROWS] = { FRONT_RED, FRONT_BLUE, FRONT_BLUE, FRONT_YELLOW, FRONT_YELLOW };
    int i;
    snprintf(label[ROW_HOST], sizeof label[0], "HOST ON PORT %d", host_port());
    snprintf(label[ROW_LAN], sizeof label[0], "JOIN ON THIS NETWORK");
    snprintf(label[ROW_JOIN], sizeof label[0], "JOIN BY CODE OR IP");
    if (delay_now() < 0) {
        snprintf(label[ROW_DELAY], sizeof label[0], "DELAY AUTO");
    } else {
        snprintf(label[ROW_DELAY], sizeof label[0], "DELAY %d", delay_now());
    }
    snprintf(label[ROW_BACK], sizeof label[0], "BACK");
    for (i = 0; i < ROWS; i++) {
        const BOX* b = &row_box[i];
        ctr_art_button(fb, b->x, b->y, b->w, b->h, label[i], colour[i], i == row || i == down);
    }
    if (last != NULL && last[0] != 0) {
        snprintf(text, sizeof text, "LAST: %s", last);
    } else {
        snprintf(text, sizeof text, "THE HOST'S CODE, OR IP:PORT");
    }
    ctr_art_label(fb, 0, 162, 320, 12, text, GREY, 10);
    if (note != NULL && note[0] != 0) {
        ctr_art_label(fb, 0, 213, 320, 12, note, PINK, 10);
    }
    ctr_art_label(fb, 0, 226, 320, 12, row == ROW_DELAY ? "LEFT/RIGHT DELAY   A NEXT   B BACK" : "A CHOOSE   B BACK",
                  GREY, 10);
    flush();
}

/* the host's code or IP:PORT, from the system's keyboard (the last one joined first): 0 when cancelled */
static int type_target(char* out, size_t n) {
    const char* given = getenv("CVS2_NET_TEXT");
    const char* last = config_get("net_last");
    char text[64];
    size_t i, k = 0;
    SwkbdButton b = SWKBD_BUTTON_RIGHT;
    ctr_render_hold(1);
    if (given != NULL) {
        snprintf(text, sizeof text, "%s", given);
        host_log("netmenu: the keyboard gives %s (CVS2_NET_TEXT)", text);
    } else {
        SwkbdState kb;
        swkbdInit(&kb, SWKBD_TYPE_QWERTY, 2, 40);
        swkbdSetHintText(&kb, "The host's code, or IP:PORT");
        swkbdSetInitialText(&kb, last != NULL ? last : "");
        swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
        swkbdSetButton(&kb, SWKBD_BUTTON_LEFT, "Cancel", false);
        swkbdSetButton(&kb, SWKBD_BUTTON_RIGHT, "Join", true);
        b = swkbdInputText(&kb, text, sizeof text);
    }
    ctr_render_hold(0);
    ctr_bottom_lost = 1;
    if (b != SWKBD_BUTTON_RIGHT) {
        return 0;
    }
    /* as a code is written: no spaces, capitals */
    for (i = 0; text[i] != 0 && k + 1 < n; i++) {
        if (text[i] != ' ') {
            out[k++] = text[i] >= 'a' && text[i] <= 'z' ? (char)(text[i] - 'a' + 'A') : text[i];
        }
    }
    out[k] = 0;
    return 1;
}

static int joinable(const char* text) {
    uint32_t ip;
    uint16_t port;
    return code_read(text, &ip, &port, NULL) || strchr(text, ':') != NULL;
}

int ctr_netmenu(const char* said) {
    CTR_TOUCH touched = { 0 };
    int row = ROW_HOST, drawn_row = -1, drawn_down = -2, chose = -1, act;
    char note[48] = "", port[8], target[64];
    if (said != NULL && said[0] != 0) {
        said_screen(said);
    }
    wait_release();
    unshown = 1;
    host_log("netmenu: the page");
    while (chose < 0) {
        u32 keys;
        int at = -1, now;
        if (!aptMainLoop()) {
            return 0;
        }
        hidScanInput();
        keys = hidKeysDown() | step_keys(0);
        now = touch(row_box, ROWS, &touched, &act);
        if (keys & (KEY_UP | KEY_DOWN)) {
            row = (row + (keys & KEY_UP ? ROWS - 1 : 1)) % ROWS;
            note[0] = 0;
        }
        if (row == ROW_DELAY && (keys & (KEY_LEFT | KEY_RIGHT))) {
            delay_turn(keys & KEY_LEFT ? -1 : 1);
            drawn_row = -1;
        }
        if (keys & KEY_B) {
            chose = 0;
        } else if (keys & KEY_A) {
            at = row;
        } else if (act >= 0) {
            at = row = act;
        }
        switch (at) {
        case ROW_HOST:
            snprintf(port, sizeof port, "%d", host_port());
            ctr_net_choose("--host", port);
            chose = 1;
            break;
        case ROW_LAN:
            ctr_net_choose("--join", "lan");
            chose = 1;
            break;
        case ROW_JOIN:
            if (!type_target(target, sizeof target)) {
                drawn_row = -1;
            } else if (!joinable(target)) {
                snprintf(note, sizeof note, "NOT A CODE OR IP:PORT");
                drawn_row = -1;
            } else {
                config_set("net_last", target);
                ctr_net_choose("--join", target);
                chose = 1;
            }
            break;
        case ROW_DELAY:
            delay_turn(1);
            drawn_row = -1;
            break;
        case ROW_BACK:
            chose = 0;
            break;
        }
        if (chose < 0 && (row != drawn_row || now != drawn_down || ctr_bottom_lost)) {
            ctr_bottom_lost = 0;
            draw_page(row, now, note);
            drawn_row = row, drawn_down = now;
            if (at >= 0 || (keys & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT))) {
                host_log("netmenu: row %d, delay %d%s%s", row, delay_now(), note[0] ? ", " : "", note);
            }
        }
        gspWaitForVBlank();
        ctr_render_alive();
    }
    wait_release();
    host_log("netmenu: %s", chose ? "a session chosen" : "back to the game");
    return chose;
}

/* ---- while the other side is found ---- */

static const BOX cancel_box = { 100, 196, 120, 28 };

int ctr_netmenu_lobby(void) {
    static double checked;
    static char shown[512];
    static CTR_TOUCH touched;
    static int down = -1;
    char text[512], line[96], own[32] = "";
    const char* code = net_code();
    const char* stun = config_get("net_stun");
    int ping = net_ping(), act, now, y;
    u32 ip;
    double t = now_ms();
    if (t - checked > 1000) {
        shown[0] = 0;       /* a new connection's first call */
        unshown = 1;
    }
    now = touch(&cancel_box, 1, &touched, &act);
    if ((hidKeysDown() & KEY_B) || (step_keys(1) & KEY_B) || act == 0) {
        memset(&touched, 0, sizeof touched);
        down = -1;
        shown[0] = 0;
        return 0;
    }
    if (t - checked < 100 && now == down && !ctr_bottom_lost) {
        return 1;
    }
    checked = t;
    ip = (u32)gethostid();
    if (ip != 0) {
        struct in_addr a;
        a.s_addr = ip;
        snprintf(own, sizeof own, "This 3DS: %s", inet_ntoa(a));
    } else {
        snprintf(own, sizeof own, "This 3DS isn't on a network");
    }
    /* the screen's lines, drawn again when they change; those starting with * in yellow. Another version seen on this
       network is said in place of the host's hint, never which */
    if (net_hosting()) {
        const char* none = !net_relayed() && stun != NULL && strcmp(stun, "off") == 0 ? "none (net_stun is off)"
                                                                                     : "getting it...";
        snprintf(text, sizeof text, "WAITING FOR THE OTHER PLAYER\n%s, UDP port %d\nCode: %s\n%s\n", own, net_port(),
                 code[0] ? code : none, net_other_version() ? "*A PLAYER HERE HAS ANOTHER VERSION.\n*BOTH NEED THE "
                 "SAME RELEASE." : "On this network they choose JOIN ON THIS NETWORK; elsewhere, send them the code.");
    } else if (net_peer()[0] == 0) {
        snprintf(text, sizeof text, "LOOKING FOR A GAME ON THIS NETWORK\n%s\n%s", own, net_other_version()
                 ? "*A GAME HERE RUNS ANOTHER VERSION.\n*BOTH NEED THE SAME RELEASE.\n" : "");
    } else {
        snprintf(text, sizeof text, "JOINING %s\n%s\n%s%s\n", net_peer(), own,
                 code[0] ? "Your code, if the host asks: " : "", code);
    }
    if (ping >= 0) {
        snprintf(line, sizeof line, "Ping %d ms", ping);
        strncat(text, line, sizeof text - strlen(text) - 1);
    }
    if (strcmp(text, shown) == 0 && now == down && !ctr_bottom_lost) {
        return 1;
    }
    if (strcmp(text, shown) != 0) {
        host_log("netmenu: connecting: %s", text);
    }
    snprintf(shown, sizeof shown, "%s", text);
    down = now;
    ctr_bottom_lost = 0;
    {
        u16* fb = begin("NETPLAY", "connecting");
        const char* s = text;
        int first = 1;
        ctr_art_fill(fb, 14, 70, 292, 122, 0x000000);
        for (y = 76; *s != 0; first = 0) {
            size_t n = strcspn(s, "\n");
            snprintf(line, sizeof line, "%.*s", (int)n, s);
            if (line[0] == '*') {
                y = wrapped(fb, 22, y, 276, line + 1, FRONT_YELLOW, 10);
            } else if (line[0] != 0) {
                y = wrapped(fb, 22, y, 276, line, first ? FRONT_YELLOW : 0xFFFFFF, first ? 12 : 10);
            } else {
                y += 16;
            }
            s += n + (s[n] == '\n');
        }
        ctr_art_button(fb, cancel_box.x, cancel_box.y, cancel_box.w, cancel_box.h, "CANCEL", FRONT_YELLOW, now == 0);
        ctr_art_label(fb, 0, 226, 320, 12, "B CANCEL", GREY, 10);
        flush();
    }
    return 1;
}
