/*
 * savestate.c  The player's save states (savestate.h): the state saved and loaded is naomi_state.c's, the one rollback
 * uses, but kept whole (CVS2_STATE_MIN=all, no undo log) so that a slot holds everything it needs and goes on holding
 * it however long the game runs on.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "savestate.h"
#include "naomi_host.h"
#include "naomi_state.h"
#include "../nl/nl_port.h"

typedef struct {
    STATE* state;
    NL_SNAP* textures;          /* the host's textures: references to their sources where those are still in memory */
    unsigned frame;
    uint32_t* picture;
    uint32_t thumb[SS_THUMB_W * SS_THUMB_H];
} SLOT;

static SLOT slot[SS_SLOTS];
static int want = -1, want_slot;        /* 0 save, 1 load, 2 clear */
static int inited, broken;
static char message[80] = "";
static unsigned serial;             /* counts the messages, for a front end that shows each once */
static int current;                 /* the slot the keys and the menu act on */

#define MSG(...) (snprintf(message, sizeof message, __VA_ARGS__), serial++)

#ifdef CVS2_NETPLAY
#include "net_play.h"
#endif

void ss_prepare(void) {
    /* the whole state, copied: the minimal list and the undo log are for rollback, which keeps only a few frames */
    if (getenv("CVS2_STATE_MIN") == NULL) {
        setenv("CVS2_STATE_MIN", "all", 1);
    }
    if (getenv("CVS2_STATE_UNDO") == NULL) {
        setenv("CVS2_STATE_UNDO", "0", 1);
    }
    board_state_on();
    nl_tex_origins = 1;         /* each texture load notes its source: a state keeps a reference, not the texels */
}

int ss_available(void) {
#ifdef CVS2_NETPLAY
    if (net_on()) {
        return 0;
    }
#endif
    return !broken;
}

int ss_used(int n) {
    return n >= 0 && n < SS_SLOTS && slot[n].state != NULL;
}

unsigned ss_frame(int n) {
    return ss_used(n) ? slot[n].frame : 0;
}

const uint32_t* ss_thumb(int n) {
    return ss_used(n) ? slot[n].thumb : NULL;
}

const uint32_t* ss_picture(int n) {
    return ss_used(n) ? slot[n].picture : NULL;
}

void ss_request_save(int n) {
    want = 0, want_slot = n;
}

void ss_request_load(int n) {
    want = 1, want_slot = n;
}

void ss_request_clear(int n) {
    want = 2, want_slot = n;
}

const char* ss_message(void) {
    return message;
}

unsigned ss_serial(void) {
    return serial;
}

int ss_current(void) {
    return current;
}

void ss_select(int n) {
    current = (n % SS_SLOTS + SS_SLOTS) % SS_SLOTS;
}

/* the keys' slot changed by way: its number and whether it holds a state, as a message */
void ss_step(int way) {
    ss_select(current + way);
    MSG(ss_used(current) ? "SLOT %d" : "SLOT %d (EMPTY)", current + 1);
}

static void let_go(int n) {
    free(slot[n].state);
    free(slot[n].picture);
    nl_snap_free(slot[n].textures);
    slot[n].textures = NULL;
    slot[n].state = NULL;
    slot[n].picture = NULL;
    slot[n].frame = 0;
}

void ss_reset(void) {
    int i;
    for (i = 0; i < SS_SLOTS; i++) {
        let_go(i);
    }
    want = -1;
    if (inited) {
        state_close();
        inited = 0;
    }
    message[0] = 0;
}

/* the frame's 640 by 480 made 112 by 84: each pixel the average of the source's it covers */
static void thumb_make(uint32_t* to, const uint32_t* pic) {
    int x, y;
    for (y = 0; y < SS_THUMB_H; y++) {
        int y0 = y * SS_PIC_H / SS_THUMB_H, y1 = (y + 1) * SS_PIC_H / SS_THUMB_H;
        for (x = 0; x < SS_THUMB_W; x++) {
            int x0 = x * SS_PIC_W / SS_THUMB_W, x1 = (x + 1) * SS_PIC_W / SS_THUMB_W, i, j;
            uint32_t r = 0, g = 0, b = 0, n = (uint32_t)((x1 - x0) * (y1 - y0));
            for (j = y0; j < y1; j++) {
                for (i = x0; i < x1; i++) {
                    uint32_t p = pic[j * SS_PIC_W + i];
                    r += p >> 16 & 255, g += p >> 8 & 255, b += p & 255;
                }
            }
            to[y * SS_THUMB_W + x] = 0xFF000000u | (r + n / 2) / n << 16 | (g + n / 2) / n << 8 | (b + n / 2) / n;
        }
    }
}

static void say(const char* fmt, int n) {
    MSG(fmt, n + 1);
}

static void do_save(int n, const uint32_t* (*grab)(void), unsigned frame) {
    const uint32_t* pic;
    STATE* s;
    uint32_t* copy;
    if (!board_waited()) {
        MSG("THE GAME ISN'T AT A POINT A STATE CAN BE KEPT");
        return;
    }
    if (!inited) {
        if (!state_init()) {
            MSG("THE GAME'S STATE CAN'T BE KEPT");
            broken = 1;
            return;
        }
        inited = 1;
    }
    s = slot[n].state != NULL ? slot[n].state : state_new();
    copy = slot[n].picture != NULL ? slot[n].picture : malloc(sizeof(uint32_t) * SS_PIC_W * SS_PIC_H);
    if (s == NULL || copy == NULL) {
        if (slot[n].state == NULL) {
            free(s);
        }
        if (slot[n].picture == NULL) {
            free(copy);
        }
        MSG("NOT ENOUGH MEMORY FOR ANOTHER STATE");
        return;
    }
    {
        NL_SNAP* snap = nl_snap_save();
        int refs, copies;
        size_t bytes;
        if (snap == NULL) {
            if (slot[n].state == NULL) {
                free(s);
            }
            if (slot[n].picture == NULL) {
                free(copy);
            }
            MSG("NOT ENOUGH MEMORY FOR ANOTHER STATE");
            return;
        }
        nl_snap_counts(snap, &refs, &copies, &bytes);
        host_log("savestate: slot %d's textures: %d kept as references to their sources, %d kept whole (%lu KB)", n + 1,
                 refs, copies, (unsigned long)(bytes >> 10));
        nl_snap_free(slot[n].textures);
        slot[n].textures = snap;
    }
    pic = grab();
    state_save(s);
    memcpy(copy, pic, sizeof(uint32_t) * SS_PIC_W * SS_PIC_H);
    thumb_make(slot[n].thumb, copy);
    slot[n].state = s;
    slot[n].picture = copy;
    slot[n].frame = frame;
    say("SAVED SLOT %d", n);
    host_log("savestate: slot %d saved at frame %u (%lu bytes)", n + 1, frame, (unsigned long)state_size(s));
}

static int do_load(int n) {
    if (!ss_used(n)) {
        say("SLOT %d IS EMPTY", n);
        return 0;
    }
    if (!state_load(slot[n].state)) {
        MSG("THE STATE COULDN'T BE LOADED");
        host_log("savestate: slot %d couldn't be loaded", n + 1);
        return 0;
    }
    nl_snap_load(slot[n].textures);     /* after the game's state: the textures made again from the memory it put back */
    say("LOADED SLOT %d", n);
    host_log("savestate: slot %d loaded (saved at frame %u)", n + 1, slot[n].frame);
    return 1;
}

int ss_service(const uint32_t* (*grab)(void), unsigned frame) {
    int what = want, n = want_slot, loaded = 0;
    if (what < 0) {
        return 0;
    }
    want = -1;
    if (!ss_available()) {
        MSG("NO SAVE STATES DURING NETPLAY");
        return 0;
    }
    if (n < 0 || n >= SS_SLOTS) {
        return 0;
    }
    if (what == 0) {
        do_save(n, grab, frame);
    } else if (what == 1) {
        loaded = do_load(n);
    } else {
        let_go(n);
        say("CLEARED SLOT %d", n);
    }
    return loaded;
}

/* CVS2_SS=s1@300,l1@400,c1@500: a test run's requests, slot 1 to 10: s saves at that frame, l loads, c clears */
void ss_script(unsigned frame) {
    static const char* list;
    static int read;
    const char* p;
    if (!read) {
        read = 1;
        list = getenv("CVS2_SS");
    }
    for (p = list; p != NULL && *p != 0;) {
        char kind = 0;
        int n = 0, at = 0, used = 0;
        if (sscanf(p, "%c%d@%d%n", &kind, &n, &at, &used) >= 3 && (unsigned)at == frame && n >= 1 && n <= SS_SLOTS) {
            kind == 's' ? ss_request_save(n - 1) : kind == 'l' ? ss_request_load(n - 1) : ss_request_clear(n - 1);
        }
        p += used > 0 ? used : 1;
        while (*p == ',') {
            p++;
        }
    }
}
