/*
 * savestate.c  The player's save states (savestate.h): the state saved and loaded is naomi_state.c's, the one rollback
 * uses, but kept whole (CVS2_STATE_MIN=all, no undo log) so that a slot holds everything it needs and goes on holding
 * it however long the game runs on.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#define MAKE_DIR(d) _mkdir(d)
#else
#define MAKE_DIR(d) mkdir(d, 0777)
#endif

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

static void scan(void);

int ss_used(int n) {
    scan();
    return n >= 0 && n < SS_SLOTS && slot[n].picture != NULL;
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

/* a slot out of memory (its file stays) */
static void drop(int n) {
    free(slot[n].state);
    free(slot[n].picture);
    nl_snap_free(slot[n].textures);
    slot[n].textures = NULL;
    slot[n].state = NULL;
    slot[n].picture = NULL;
    slot[n].frame = 0;
}

static void file_name(char* to, size_t n, int slot_n, const char* ext);

static void let_go(int n) {
    char name[300];
    drop(n);
    file_name(name, sizeof name, n, "sav");
    remove(name);
}

static const void* scanned;

void ss_reset(void) {
    int i;
    for (i = 0; i < SS_SLOTS; i++) {
        drop(i);
    }
    scanned = NULL;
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

/* ---- the slots' files: states/<game>-<slot>.sav next to the game ---- */
#define FILE_MAGIC "CVS2STATE"
#define FILE_VERSION 1
#define PAGE 4096

typedef struct {
    char magic[16];
    uint32_t version, exe, frame, stack_top, data_n, pic_w, pic_h;
} HEAD;

static const char* game_key(void) {
    const HOST_PROGRAM* p = board_program();
    /* the arcade's has a table and the Dreamcast's a team lookup; the US disc's game is the arcade's kind */
    static char key[40];
    if (p == NULL) {
        return "game";
    }
    /* the data's place tells the programs of one build apart (the arcade's and the US disc's) */
    snprintf(key, sizeof key, "%s-%x", p->team != NULL ? "dreamcast" : p->table != 0 ? "arcade" : "game",
             (unsigned)(uintptr_t)p->span.data & 0xFFFFFF);
    return key;
}

static void file_name(char* to, size_t n, int slot_n, const char* ext) {
    snprintf(to, n, "states/%s-%d.%s", game_key(), slot_n + 1, ext);
}

/* the running program's own bytes, which a state's pointers into its data hold only for: a rebuilt program makes
   every file before it unusable */
static uint32_t exe_hash(void) {
    static uint32_t h;
    static int done;
    if (!done) {
        FILE* f = fopen("/proc/self/exe", "rb");
        unsigned char buf[65536];
        size_t n;
        h = 2166136261u;
        while (f != NULL && (n = fread(buf, 1, sizeof buf, f)) > 0) {
            size_t i;
            for (i = 0; i < n; i++) {
                h = (h ^ buf[i]) * 16777619u;
            }
        }
        if (f != NULL) {
            fclose(f);
        }
        done = 1;
    }
    return h;
}

/* the bytes as pages, the pages that are all zero not written (most of the game's memory) */
static int put_pages(FILE* f, const unsigned char* d, size_t n) {
    size_t at;
    for (at = 0; at < n; at += PAGE) {
        size_t k = n - at < PAGE ? n - at : PAGE, i;
        unsigned char flag = 0;
        for (i = 0; i < k && !flag; i++) {
            flag = d[at + i] != 0;
        }
        if (fputc(flag, f) == EOF || (flag && fwrite(d + at, 1, k, f) != k)) {
            return 0;
        }
    }
    return 1;
}

static int get_pages(FILE* f, unsigned char* d, size_t n) {
    size_t at;
    for (at = 0; at < n; at += PAGE) {
        size_t k = n - at < PAGE ? n - at : PAGE;
        int flag = fgetc(f);
        if (flag == EOF) {
            return 0;
        }
        if (flag) {
            if (fread(d + at, 1, k, f) != k) {
                return 0;
            }
        } else {
            memset(d + at, 0, k);
        }
    }
    return 1;
}

static int head_ok(const HEAD* h) {
    return memcmp(h->magic, FILE_MAGIC, sizeof FILE_MAGIC) == 0 && h->version == FILE_VERSION && h->exe == exe_hash() &&
           h->pic_w == SS_PIC_W && h->pic_h == SS_PIC_H;
}

static int write_file(int n, const STATE* s, const NL_SNAP* snap, const uint32_t* pic, unsigned frame) {
    char name[300], tmp[310];
    HEAD h;
    FILE* f;
    size_t bytes;
    uintptr_t top;
    const void* data = state_bytes(s, &bytes, &top);
    int ok;
    MAKE_DIR("states");
    file_name(name, sizeof name, n, "sav");
    snprintf(tmp, sizeof tmp, "%s.tmp", name);
    if ((f = fopen(tmp, "wb")) == NULL) {
        return 0;
    }
    memset(&h, 0, sizeof h);
    memcpy(h.magic, FILE_MAGIC, sizeof FILE_MAGIC);
    h.version = FILE_VERSION, h.exe = exe_hash(), h.frame = frame, h.stack_top = (uint32_t)top;
    h.data_n = (uint32_t)bytes, h.pic_w = SS_PIC_W, h.pic_h = SS_PIC_H;
    ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(pic, 4, SS_PIC_W * SS_PIC_H, f) == SS_PIC_W * SS_PIC_H &&
         put_pages(f, data, bytes) && nl_snap_write(snap, f);
    ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(name);       /* where rename won't replace */
        ok = rename(tmp, name) == 0;
    }
    if (!ok) {
        remove(tmp);
    }
    return ok;
}

/* the slot's picture and frame, from its file's start */
static int peek_file(int n) {
    char name[300];
    HEAD h;
    FILE* f;
    uint32_t* pic;
    int ok = 0;
    file_name(name, sizeof name, n, "sav");
    if ((f = fopen(name, "rb")) == NULL) {
        return 0;
    }
    if (fread(&h, sizeof h, 1, f) == 1 && head_ok(&h) && (pic = malloc(sizeof(uint32_t) * SS_PIC_W * SS_PIC_H)) != NULL) {
        if (fread(pic, 4, SS_PIC_W * SS_PIC_H, f) == SS_PIC_W * SS_PIC_H) {
            thumb_make(slot[n].thumb, pic);
            slot[n].picture = pic;
            slot[n].frame = h.frame;
            ok = 1;
        } else {
            free(pic);
        }
    }
    fclose(f);
    return ok;
}

/* the slots of the files this game has, as a state saved in an earlier run */
static void scan(void) {
    const void* p = board_program();
    int i, found = 0;
    if (p == NULL || p == scanned) {
        return;
    }
    scanned = p;
    for (i = 0; i < SS_SLOTS; i++) {
        found += slot[i].picture == NULL && peek_file(i);
    }
    if (found != 0) {
        host_log("savestate: %d state%s from an earlier run found in states/", found, found == 1 ? "" : "s");
    }
}

static int load_file(int n, STATE** state, NL_SNAP** snap) {
    char name[300];
    HEAD h;
    FILE* f;
    unsigned char* data = NULL;
    int ok = 0;
    file_name(name, sizeof name, n, "sav");
    if ((f = fopen(name, "rb")) == NULL) {
        return 0;
    }
    *state = NULL, *snap = NULL;
    if (fread(&h, sizeof h, 1, f) == 1 && head_ok(&h) && h.data_n <= state_bytes_max() + 1 &&
        fseek(f, (long)sizeof(uint32_t) * SS_PIC_W * SS_PIC_H, SEEK_CUR) == 0 && (data = malloc(h.data_n)) != NULL &&
        get_pages(f, data, h.data_n) && (*snap = nl_snap_read(f)) != NULL &&
        (*state = state_import(data, h.data_n, h.frame, h.stack_top)) != NULL) {
        ok = 1;
    } else {
        nl_snap_free(*snap);
        *snap = NULL;
    }
    free(data);
    fclose(f);
    return ok;
}

static int ensure_init(void) {
    if (!board_waited()) {
        MSG("THE GAME ISN'T AT A POINT A STATE CAN BE KEPT");
        return 0;
    }
    if (!inited) {
        if (!state_init()) {
            MSG("THE GAME'S STATE CAN'T BE KEPT");
            broken = 1;
            return 0;
        }
        inited = 1;
    }
    return 1;
}

static void do_save(int n, const uint32_t* (*grab)(void), unsigned frame) {
    const uint32_t* pic;
    STATE* s;
    uint32_t* copy;
    NL_SNAP* snap;
    int refs, copies;
    size_t bytes, size_n;
    if (!ensure_init()) {
        return;
    }
    scan();
    s = state_new();
    copy = slot[n].picture != NULL ? slot[n].picture : malloc(sizeof(uint32_t) * SS_PIC_W * SS_PIC_H);
    snap = s != NULL && copy != NULL ? nl_snap_save() : NULL;
    if (snap == NULL) {
        free(s);
        if (slot[n].picture == NULL) {
            free(copy);
        }
        MSG("NOT ENOUGH MEMORY FOR ANOTHER STATE");
        return;
    }
    nl_snap_counts(snap, &refs, &copies, &bytes);
    host_log("savestate: slot %d's textures: %d kept as references to their sources, %d kept whole (%lu KB)", n + 1,
             refs, copies, (unsigned long)(bytes >> 10));
    pic = grab();
    state_save(s);
    memcpy(copy, pic, sizeof(uint32_t) * SS_PIC_W * SS_PIC_H);
    thumb_make(slot[n].thumb, copy);
    free(slot[n].state);
    nl_snap_free(slot[n].textures);
    slot[n].state = NULL, slot[n].textures = NULL;
    size_n = state_size(s);
    if (write_file(n, s, snap, copy, frame)) {
        /* it is in the file: the memory goes back */
        free(s);
        nl_snap_free(snap);
    } else {
        host_log("savestate: slot %d's file couldn't be written; it is kept in memory only", n + 1);
        slot[n].state = s, slot[n].textures = snap;
    }
    slot[n].picture = copy;
    slot[n].frame = frame;
    say("SAVED SLOT %d", n);
    host_log("savestate: slot %d saved at frame %u (%lu bytes)", n + 1, frame, (unsigned long)size_n);
}

static int do_load(int n) {
    STATE* s = slot[n].state;
    NL_SNAP* t = slot[n].textures;
    int from_file = s == NULL, ok;
    if (!ss_used(n)) {
        say("SLOT %d IS EMPTY", n);
        return 0;
    }
    if (!ensure_init()) {
        return 0;
    }
    if (from_file && !load_file(n, &s, &t)) {
        MSG("THE STATE'S FILE COULDN'T BE READ");
        host_log("savestate: slot %d's file couldn't be read (or is another build's)", n + 1);
        return 0;
    }
    ok = state_load(s);
    if (ok) {
        nl_snap_load(t);        /* after the game's state: the textures made again from the memory it put back */
    }
    if (from_file) {
        free(s);
        nl_snap_free(t);
    }
    if (!ok) {
        MSG("THE STATE COULDN'T BE LOADED");
        host_log("savestate: slot %d couldn't be loaded", n + 1);
        return 0;
    }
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
