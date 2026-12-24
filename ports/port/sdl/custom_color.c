/*
 * custom_color.c  Players' own colours for the fighters: palettes/iori-hp.png is Iori's when picked with heavy punch,
 * palettes/iori.png his for every button without a file of its own.
 *
 * Only what is drawn changes. The game keeps its own colours, so its state, its saves and netplay's checksums are the
 * same with and without them; in a netplay match each player's are sent to the other. As a frame's palettes are made
 * ready to draw (nl_palette_show), a line that holds a fighter's own colours gets the player's instead, and one lit
 * by a colour effect (pl_color.c) gets the player's colours with the same effect
 */

#include <stdio.h>
#include <string.h>

#include "naomi_host.h"
#include "color_file.h"
#include "custom_color.h"
#include "../nl/nl_port.h"
#ifdef CVS2_NETPLAY
#include "../net/net_play.h"
#endif

enum { ROWS = 6, ROW = 16, SETS = 8, SIDE_LINE = 8, AWAY = 120, FIGHTERS = 48 };

/* by pl_type (include/fighter.h). Vega, Balrog and M. Bison are the claw, the boxer and the dictator, as in the
   arcade's English */
static const COLOR_NAME names[] = {
    { "ryu", 0 }, { "ken", 1 }, { "chunli", 2 }, { "guile", 3 }, { "zangief", 4 }, { "gief", 4 }, { "dhalsim", 5 },
    { "sim", 5 }, { "ehonda", 6 }, { "honda", 6 }, { "blanka", 7 }, { "vega", 8 }, { "claw", 8 }, { "sagat", 9 },
    { "mbison", 10 }, { "bison", 10 }, { "dictator", 10 }, { "sakura", 11 }, { "cammy", 12 }, { "akuma", 13 },
    { "gouki", 13 }, { "morrigan", 14 }, { "evilryu", 15 }, { "kyo", 16 }, { "iori", 17 }, { "terry", 18 },
    { "ryo", 19 }, { "mai", 20 }, { "kim", 21 }, { "geese", 22 }, { "yamazaki", 23 }, { "raiden", 24 },
    { "rugal", 25 }, { "vice", 26 }, { "benimaru", 27 }, { "yuri", 28 }, { "king", 29 }, { "nakoruru", 30 },
    { "orochiiori", 31 }, { "oiori", 31 }, { "balrog", 32 }, { "boxer", 32 }, { "dan", 33 }, { "joe", 34 },
    { "eagle", 35 }, { "maki", 36 }, { "kyosuke", 37 }, { "athena", 38 }, { "chang", 39 }, { "todoh", 40 },
    { "todo", 40 }, { "rock", 41 }, { "hibiki", 42 }, { "haohmaru", 43 }, { "yun", 44 }, { "shingouki", 45 },
    { "shinakuma", 45 }, { "godrugal", 46 }, { "ultimaterugal", 46 }, { "rolento", 47 }, { NULL, 0 }
};

/* a colour's number, by what picks it in the character select (select.c) */
static const COLOR_NAME buttons[] = {
    { "lp", 0 }, { "mp", 1 }, { "hp", 2 }, { "lk", 3 }, { "mk", 4 }, { "hk", 5 }, { "ppp", 6 }, { "3p", 6 },
    { "kkk", 7 }, { "3k", 7 }, { NULL, 0 }
};

/* a fighter's colours from a file: the fighter, the colour picked, a bit for each row given, and the rows */
typedef struct {
    int who, color;             /* -1 none */
    int rows;
    uint16_t own[ROWS][ROW];
} COLORS;

/* each side's fighter's */
static struct {
    COLORS c;
    int away;                   /* frames since its colours were last in the palettes */
    int mix, col;               /* the effect found last */
} side[2] = { { { -1, -1, 0, { { 0 } } }, 0, -1, 0 }, { { -1, -1, 0, { { 0 } } }, 0, -1, 0 } };

static const char* const words[] = { "all", "mine", "off" };
enum { ALL, MINE, OFF, WORDS };
static int shown;

#ifdef CVS2_NETPLAY
static const char* names_of(int who) {
    int i;
    for (i = 0; names[i].name != NULL && names[i].no != who; i++) {
    }
    return names[i].name != NULL ? names[i].name : "a fighter";
}
#endif

int custom_color_shown(void) {
    return shown;
}

const char* custom_color_word(void) {
    return words[shown];
}

void custom_color_turn(int way) {
    shown = (shown + way + WORDS) % WORDS;
    config_set("custom_colors", words[shown]);
}

/* a row to be shown: its first colour always clear, the others always solid, whatever it came with. 0 for one of a
   single colour (what fills a list made longer, or a fighter made a shadow): the game's row stays */
static int row_ok(uint16_t* row) {
    int i, differ = 0;
    row[0] = 0;
    for (i = 1; i < ROW; i++) {
        row[i] |= 0x8000;
        differ |= row[i] != row[1];
    }
    return differ;
}

/* the colours in the file for a fighter and colour, read again each time, so a file just put there is found */
static void read_file(COLORS* c, int who, int color) {
    static char last[4][400];
    static int at;
    char folder[1024], path[1300], file[256], said[400];
    uint32_t list[COLOR_FILE_MOST];
    const char* why;
    int n, r, i;
    memset(c, 0, sizeof *c);
    c->who = who;
    c->color = color;
    snprintf(folder, sizeof folder, "%s", host_save_path("palettes"));
    if (!color_file_find(folder, names, buttons, who, color, file, sizeof file)) {
        return;
    }
    snprintf(path, sizeof path, "%s/%s", folder, file);
    n = color_png_file(path, list, &why);
    for (r = 0; (r + 1) * ROW <= n && r < ROWS; r++) {
        for (i = 0; i < ROW; i++) {
            uint32_t v = list[r * ROW + i];
            c->own[r][i] = (uint16_t)((v >> 19 & 31) << 10 | (v >> 11 & 31) << 5 | (v >> 3 & 31));
        }
        c->rows |= row_ok(c->own[r]) << r;
    }
    if (c->rows == 0) {
        snprintf(said, sizeof said, "palettes/%s isn't used: %s", file, n == 0 ? why : "it needs 16 colours or more");
    } else {
        snprintf(said, sizeof said, "palettes/%s: read", file);
    }
    for (i = 0; i < 4 && strcmp(said, last[i]) != 0; i++) {
    }
    if (i == 4) {       /* not said lately */
        strcpy(last[at++ % 4], said);
        host_log("%s", said);
    }
}

#ifdef CVS2_NETPLAY
/* the players' colours shared in a netplay match: each side reads its own team's files and sends the colours alone,
   never the file: the fighter, the colour picked, the rows' bits, then each row's colours 1 to 15, two bytes each */
enum { PIECE_MOST = 3 + ROWS * (ROW - 1) * 2 };
typedef char piece_fits[(int)PIECE_MOST <= (int)SHARE_MOST ? 1 : -1];

static COLORS sent[SHARE_SLOTS], theirs[SHARE_SLOTS];
static int theirs_new;

static int pack(const COLORS* c, uint8_t* p) {
    int n = 0, r, i;
    p[n++] = (uint8_t)c->who;
    p[n++] = (uint8_t)c->color;
    p[n++] = (uint8_t)c->rows;
    for (r = 0; r < ROWS; r++) {
        for (i = 1; i < ROW && c->rows & 1 << r; i++) {
            p[n++] = (uint8_t)c->own[r][i];
            p[n++] = (uint8_t)(c->own[r][i] >> 8);
        }
    }
    return n;
}

/* the other side's bytes, which can be anything: 0 unless they are exactly a fighter's colours */
static int unpack(COLORS* c, const uint8_t* p, int size) {
    int n = 3, want = 3, r, i;
    memset(c, 0, sizeof *c);
    c->who = c->color = -1;
    if (size < 3 || p[0] >= FIGHTERS || p[1] >= SETS || p[2] >> ROWS != 0) {
        return 0;
    }
    for (r = 0; r < ROWS; r++) {
        want += p[2] >> r & 1 ? (ROW - 1) * 2 : 0;
    }
    if (size != want) {
        return 0;
    }
    for (r = 0; r < ROWS; r++) {
        if (p[2] >> r & 1) {
            for (i = 1; i < ROW; i++, n += 2) {
                c->own[r][i] = (uint16_t)(p[n] | p[n + 1] << 8);
            }
            c->rows |= row_ok(c->own[r]) << r;
        }
    }
    c->who = p[0];
    c->color = p[1];
    return 1;
}

static void share(int slot, int who, int color) {
    uint8_t piece[SHARE_MOST];
    if (sent[slot].who == who && sent[slot].color == color) {
        return;
    }
    read_file(&sent[slot], who, color);
    if (!net_share(slot, piece, pack(&sent[slot], piece))) {
        sent[slot].who = -1;    /* tried again */
    }
}

void custom_color_net(void) {
    const HOST_PROGRAM* p = naomi_program();
    const HOST_FIGHTER* w;
    HOST_FIGHT f;
    uint8_t piece[SHARE_MOST];
    COLORS c;
    int i, n, in_team = 0;
    if (!net_play() || net_over()) {
        return;
    }
    if (net_share_first()) {
        for (i = 0; i < SHARE_SLOTS; i++) {
            sent[i].who = theirs[i].who = -1;
            sent[i].rows = theirs[i].rows = 0;
        }
        theirs_new = 1;
    }
    for (i = 0; i < SHARE_SLOTS; i++) {
        static int said;
        if ((n = net_shared(i, piece)) > 0 && unpack(&c, piece, n)) {
            theirs[i] = c;
            theirs_new = 1;
            if (c.rows != 0 && said < 40) {
                said++;
                host_log("the other player's colours for %s came", names_of(c.who));
            }
        }
    }
    if (shown == OFF) {
        /* not shown to the other player either */
        for (i = 0; i < SHARE_SLOTS; i++) {
            if (sent[i].who >= 0) {
                sent[i].rows = 0;
                net_share(i, piece, pack(&sent[i], piece));
                sent[i].who = -1;
            }
        }
        return;
    }
    if (p == NULL || p->fight == NULL) {
        return;
    }
    p->fight(&f);
    w = &f.pl[net_mine(0) ? 0 : 1];
    if (w->cpu_flag) {
        return;
    }
    /* the team as it's picked, long before it fights; and the fighter itself, if the game made it another */
    for (i = 0; i < SHARE_SLOTS - 1; i++) {
        if (w->member_type[i] >= 0 && w->member_type[i] < FIGHTERS && w->member_color[i] >= 0 &&
            w->member_color[i] < SETS) {
            share(i, w->member_type[i], w->member_color[i]);
            in_team |= w->member_type[i] == w->pl_type && w->member_color[i] == w->pl_color;
        }
    }
    if (!in_team && w->be_flag && w->pl_type >= 0 && w->pl_type < FIGHTERS && w->pl_color >= 0 && w->pl_color < SETS) {
        share(SHARE_SLOTS - 1, w->pl_type, w->pl_color);
    }
}
#endif

/* a side's colours: this player's from the file, the other player's as they came */
static void load(int s, int who, int color) {
    side[s].mix = -1;
#ifdef CVS2_NETPLAY
    if (net_play() && !net_mine(s)) {
        int i;
        memset(&side[s].c, 0, sizeof side[s].c);
        side[s].c.who = who;
        side[s].c.color = color;
        for (i = 0; i < SHARE_SLOTS; i++) {
            if (theirs[i].who == who && theirs[i].color == color) {
                side[s].c = theirs[i];
            }
        }
        return;
    }
#endif
    read_file(&side[s].c, who, color);
}

/* pl_color.c's ways to mix an effect's colour with a line's */
static uint16_t mixed(int mix, uint16_t src, uint16_t col) {
    static const int sh[3] = { 10, 5, 0 };
    float max = 31.0f, f;
    int a[3], b[3], i;
    uint16_t res = 0x8000;
    for (i = 0; i < 3; i++) {
        a[i] = src >> sh[i] & 31;
        b[i] = col >> sh[i] & 31;
    }
    f = (float)(a[0] + a[1] + a[2]) / 3.0f;
    for (i = 0; i < 3; i++) {
        int light = (uint8_t)((float)(31 - b[i]) / max * f) + b[i], dark = (int)((float)b[i] * (f / max)) & 31, c;
        switch (mix) {
        case 0: c = light; break;
        case 2: c = (light + dark) / 2; break;
        case 3: c = (int)((float)a[i] / max * (float)b[i]) & 31; break;
        default: c = (uint8_t)((float)(31 - b[i]) / max * (float)a[i]) + b[i]; break;     /* 4 */
        }
        res |= (uint16_t)(c << sh[i]);
    }
    return res;
}

/* the effects: how each is mixed, and its colour. Past them, the K-groove's full gauge's, which swings between two
   reds in 80 steps (calc_col_01) */
static const struct {
    uint16_t col;
    int mix;
} effects[] = {
    { 0x8000, 3 }, { 0xC080, 3 }, { 0xA010, 2 }, { 0xC21F, 2 }, { 0x81A0, 3 }, { 0xC210, 4 }, { 0xA21C, 4 },
    { 0x801F, 2 }, { 0xFFFF, 0 }, { 0xB184, 4 }, { 0x8000, 4 },
};
enum { EFFECTS = sizeof effects / sizeof effects[0], SWING = 80 };

static void effect(int no, int* mix, int* col) {
    static const int sh[3] = { 10, 5, 0 };
    int i, t = (no - EFFECTS) % 40;
    if (no < EFFECTS) {
        *mix = effects[no].mix;
        *col = effects[no].col;
        return;
    }
    *mix = 3;
    *col = 0x8000;
    for (i = 0; i < 3; i++) {
        int a = 0xF2B3 >> sh[i] & 31, b = 0xF127 >> sh[i] & 31;
        int d = (uint8_t)(int)((float)(a - b) / 40.0f * (float)t);
        *col |= ((no - EFFECTS < 40 ? b + d : a - d) & 31) << sh[i];
    }
}

/* whether the line is the game's row in the effect */
static int is(const uint16_t* line, const uint16_t* row, int mix, int col) {
    int i;
    for (i = 1; i < ROW; i++) {
        if (line[i] != mixed(mix, row[i], (uint16_t)col)) {
            return 0;
        }
    }
    return 1;
}

/* a line that holds the game's row, as it is or in an effect, with the player's colours instead; 0 when it doesn't */
static int take(int s, uint16_t* line, const uint16_t* row, const uint16_t* own) {
    int i, e;
    for (i = 1; i < ROW && line[i] == (row[i] | 0x8000); i++) {
    }
    if (i == ROW) {
        if (own != NULL) {
            memcpy(line + 1, own + 1, (ROW - 1) * sizeof *line);
        }
        return 1;
    }
    if (side[s].mix < 0 || !is(line, row, side[s].mix, side[s].col)) {
        for (e = 0; e < EFFECTS + SWING; e++) {
            effect(e, &side[s].mix, &side[s].col);
            if (is(line, row, side[s].mix, side[s].col)) {
                break;
            }
        }
        if (e == EFFECTS + SWING) {
            side[s].mix = -1;
            return 0;
        }
    }
    for (i = 1; own != NULL && i < ROW; i++) {
        line[i] = mixed(side[s].mix, own[i], (uint16_t)side[s].col);
    }
    return 1;
}

/* whether the side's own colours are shown: its own player's, and with all the other player's or the computer's */
static int wanted(int s, const HOST_FIGHTER* p) {
#ifdef CVS2_NETPLAY
    if (net_play()) {
        return shown == ALL || net_mine(s);
    }
#endif
    return shown == ALL || !p->cpu_flag;
}

/* the palettes about to be drawn: 16 colours a line, player 1's fighter from line 0 and player 2's from 8 */
static void show(uint16_t* lines) {
    const HOST_PROGRAM* p = naomi_program();
    HOST_FIGHT f;
    int s, r;
    if (shown == OFF || p == NULL || p->fight == NULL) {
        return;
    }
    p->fight(&f);
#ifdef CVS2_NETPLAY
    if (theirs_new) {
        theirs_new = 0;
        s = net_mine(0);
        side[s].c.who = side[s].c.color = -1;       /* looked up again */
    }
#endif
    for (s = 0; s < 2; s++) {
        const HOST_FIGHTER* w = &f.pl[s];
        const uint16_t* set;
        uint16_t* at = lines + s * SIDE_LINE * ROW;
        uintptr_t a = (uintptr_t)w->colors;
        int same;
        if (a < NAOMI_RAM_BASE || a - NAOMI_RAM_BASE > host_ram_size - SETS * ROWS * ROW * 2 || (a & 1) != 0 ||
            w->pl_type < 0 || w->pl_type >= FIGHTERS || w->pl_color < 0 || w->pl_color >= SETS || !wanted(s, w)) {
            continue;
        }
        set = w->colors + w->pl_color * ROWS * ROW;
        if (side[s].c.who != w->pl_type || side[s].c.color != w->pl_color) {
            if (!take(s, at, set, NULL)) {      /* not its colours yet: a cursor passing over */
                continue;
            }
            load(s, w->pl_type, w->pl_color);
        }
        /* two of the same fighter in the same colours: player 2 keeps the game's, to tell them apart */
        same = s == 1 && side[0].c.who == w->pl_type && side[0].away == 0 && side[0].c.rows != 0 &&
               side[0].c.rows == side[1].c.rows && memcmp(side[0].c.own, side[1].c.own, sizeof side[0].c.own) == 0;
        if (!take(s, at, set, side[s].c.rows & 1 && !same ? side[s].c.own[0] : NULL)) {
            if (++side[s].away > AWAY) {
                side[s].c.who = side[s].c.color = -1;  /* its file is read again when it's back */
                side[s].away = 0;
            }
            continue;
        }
        side[s].away = 0;
        for (r = 1; r < ROWS && !same; r++) {
            if (side[s].c.rows & 1 << r) {
                take(s, at + r * ROW, set + r * ROW, side[s].c.own[r]);
            }
        }
    }
}

void custom_color_start(void) {
    const char* v = config_get("custom_colors");
    int i;
    for (i = 0; v != NULL && i < WORDS; i++) {
        if (strcmp(v, words[i]) == 0) {
            shown = i;
        }
    }
    nl_palette_show = show;
}
