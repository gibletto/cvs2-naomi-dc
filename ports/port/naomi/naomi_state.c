/*
 * naomi_state.c  The game's state between frames: the program's data, main RAM, the host's data that the game's
 * frames use, and the game's stack where it waits. Saved and loaded whole, for rollback; with checks:
 *
 *   CVS2_STATE_RAM=all|LO-HI,...   main RAM kept (SH-4 addresses; default all)
 *   CVS2_STATE_MIN=file|all        save only the variables a memory trace found to be state, from this file (unset:
 *                                  the built-in list, state_min.c), plus the stack; main RAM and the program's data
 *                                  go through the undo log. all: save the whole state
 *   CVS2_STATE_TEST=N              each frame, the last 1..N frames (in turn) loaded and run again, and compared
 *   CVS2_STATE_TEST_AHEAD=n        and before each load, n frames run on past the last save and thrown away, as
 *                                  limited saving and predicted frames do
 *   CVS2_STATE_LOG=file            each frame's state hash, and the checksum peers compare, to compare hosts with
 *                                  CVS2_STATE_PEER=LO-HI (the other host's executable, as its log's first line
 *                                  gives it)
 *   CVS2_STATE_SUMCHECK=n          every nth frame's checksum made whole too, against the pieces kept
 *   CVS2_STATE_LATER_CHECK=1       each checksum made later (netplay's) made whole at its save too, to compare
 *   CVS2_STATE_MAP=file            each frame, which blocks of RAM (CVS2_STATE_MAP_BLOCK, 64 KB) and pieces of the
 *                                  data (256 bytes) changed
 *   CVS2_STATE_DIRTY=file          each frame, how many 256-byte, 1 KB and 4 KB pieces of the state changed (by
 *                                  address) and how long finding and copying them took
 *   CVS2_STATE_DUMP=N,...          the state after those frames, region by region, in state_N.bin and state_N.txt
 *                                  (in netplay, as each save of those frames finds it)
 *                                  (in CVS2_STATE_DIR, a path's start)
 *   CVS2_STATE_XLOG=file           each frame, a hash of each of the program's names in CVS2_STATE_XSYMS (made by
 *                                  port/tools/state_x.py syms) and of each 64 KB of main RAM (CVS2_STATE_XRAM=n: a
 *                                  nth of them, in turn), its pointers made the same on every host, to compare hosts
 *                                  (state_x.py cmp)
 *   CVS2_STATE_SUMS=file           the pieces of the peers' first 4 checksums (main RAM's, the names' and the
 *                                  regions') from frame CVS2_STATE_SUMS_AT on, to compare two hosts
 */

#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#elif defined(__3DS__)
#include <3ds.h>
#elif defined(__PSP__)
#include <psprtc.h>
#else
#include <time.h>
#endif

#include "naomi_state.h"

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>
#endif

#define MAX_REGIONS 160

typedef struct {
    char* p;
    size_t n;
    const char* name;
    int live;               /* kept by the undo log, not copied */
} REGION;

#define NOT_KEPT 0xFFFFFFFFu

struct STATE {
    unsigned frame;         /* NOT_KEPT: none */
    int tag;                /* the caller's (state_tag) */
    size_t stack;           /* bytes of the stack kept */
    uint32_t mark;          /* the undo log's, for the live regions */
    uint32_t live_hash;     /* their hash, when checking */
    unsigned char data[];   /* the regions in order, then the stack */
};

void (*state_program)(STATE_ADD add);
void (*state_loaded)(void);
void (*state_settle)(void);
int state_barrier;
int state_sums_only;
static REGION region[MAX_REGIONS];
static int nregions;
static size_t fixed_bytes;
static size_t stack_most;
static int inited;
static int ram_all;
static int undo;            /* main RAM kept by the undo log (CVS2_STATE_UNDO) */
static const STATE_WATCH* watch;
static uint64_t mark_ticks, back_ticks;
static struct {
    int on, check;
    uint32_t mark;
    unsigned frame;
    unsigned long made, used, checked;
} ahead;
static uint64_t now_ticks(void);
static double ticks_ms(uint64_t t);

/* one range of the small state */
typedef struct {
    char* p;
    size_t n;
    int sum;                /* checksummed (0 for "nosum": drawing writes there too) */
    uint32_t seed;          /* checksum seed: the variable's id plus the offset */
} MIN_RANGE;
static MIN_RANGE* min_r;
static int nmin;
static int min_ram;         /* the list has main RAM ranges; if not, the undo log keeps all of main RAM */
/* CVS2_STATE_MIN_UNDO=1: the program's data and bss go through the undo log too, and the ranges are only read in
   place for the checksum. A save then copies just the pages written since the last one */
static int min_live;

static size_t kept(int i) {
    return region[i].live ? 0 : region[i].n;
}

static void add(void* p, size_t n, const char* name) {
    if (nregions == MAX_REGIONS || n == 0) {
        return;
    }
    region[nregions].p = p;
    region[nregions].n = n;
    region[nregions].name = name;
    region[nregions].live = 0;
    nregions++;
    fixed_bytes += n;
}

/* a region kept by the undo log where live (CVS2_STATE_UNDO), less the ends of pages it shares, which are copied */
static void add_kept(void* p, size_t n, const char* name, int live) {
    uintptr_t lo = (uintptr_t)p, hi = lo + n, page = live ? watch->page : 1;
    uintptr_t a = (lo + page - 1) & ~(page - 1), b = hi & ~(page - 1);
    if (!live || b <= a) {
        add(p, n, name);
        return;
    }
    add(p, a - lo, name);
    add((void*)a, b - a, name);
    region[nregions - 1].live = 1;
    fixed_bytes -= b - a;
    add((void*)b, hi - b, name);
}

static int kept_live;       /* the lists' kept regions go to the undo log */

void state_add_kept(void* p, size_t n, const char* name) {
    add_kept(p, n, name, kept_live);
}

static void add_ram(int live) {
    const char* e = getenv("CVS2_STATE_RAM");
    if (e == NULL || strcmp(e, "all") == 0) {
        add_kept(HOST_RAM(SH4_RAM_BASE), host_ram_size, "ram", live);
        ram_all = 1;
        return;
    }
    while (*e != 0) {
        unsigned long lo, hi;
        if (sscanf(e, "%lx-%lx", &lo, &hi) == 2 && lo >= SH4_RAM_BASE && hi > lo &&
            hi <= SH4_RAM_BASE + host_ram_size) {
            add(HOST_RAM(lo), hi - lo, "ram");
        }
        e = strchr(e, ',');
        if (e == NULL) {
            break;
        }
        e++;
    }
}

/* the live regions handed to the undo log; if it can't take them, copied after all */
static void undo_start(void) {
    void* p[8];
    size_t n[8];
    int i, k = 0;
    for (i = 0; i < nregions && k < 8; i++) {
        if (region[i].live) {
            p[k] = region[i].p;
            n[k++] = region[i].n;
        }
    }
    undo = k > 0 && state_undo_start(watch, p, n, k);
    for (i = 0; i < nregions && !undo; i++) {
        if (region[i].live) {
            region[i].live = 0;
            fixed_bytes += region[i].n;
        }
    }
    if (undo) {
        host_log("state: %s kept by the undo log%s", k > 1 ? "main RAM and the program's data" : "main RAM",
                 watch->protect == NULL ? ", found by comparing" : "");
    }
}

/* look up a variable by id (the list is sorted by id) */
static const STATE_SYM* sym_find(const STATE_SYM* syms, unsigned n, uint32_t id) {
    unsigned lo = 0, hi = n;
    while (lo < hi) {
        unsigned mid = lo + (hi - lo) / 2;
        if (syms[mid].id < id) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < n && syms[lo].id == id ? &syms[lo] : NULL;
}

/* The list of what the small state keeps (made by port/tools/mtrace.py names). One range a line:
     sym ID OFF LEN     LEN bytes at OFF in variable ID (ID from state_syms.py, the same on every build; OFF in hex)
     ram OFF LEN        LEN bytes at OFF in main RAM
     nosum ...          kept, but left out of the checksum
     skip sym ID        never kept (scratch buffers like textures)
   Every bss variable the list doesn't mention is kept anyway, without a checksum. That way a variable added or
   renamed in the decomp after the list was made is still saved. A line for a variable this build doesn't have is
   ignored. A range is cut at the next variable (padding differs by host), and any bytes past a variable's last line
   are kept too. A bad line, or a range outside its variable or main RAM, rejects the whole list */
enum { STATE_MIN_MOST = 4 << 20 };  /* cap on the ranges' total (all the game's data is less) */

/* The list's text: the built-in one (state_min.c) if CVS2_STATE_MIN is unset, a file's if it names one, NULL for
   CVS2_STATE_MIN=all (save the whole state). Sets *bad if the file can't be read. The caller frees it */
static char* min_lines(int* bad) {
    const char* path = getenv("CVS2_STATE_MIN");
    char* text = NULL;
    FILE* f;
    long n = -1;
    *bad = 0;
    if (path == NULL) {
        size_t k = strlen(state_min_text) + 1;
        text = malloc(k);
        *bad = text == NULL;
        return text != NULL ? memcpy(text, state_min_text, k) : NULL;
    }
    if (strcmp(path, "all") == 0) {
        return NULL;
    }
    f = fopen(path, "rb");
    if (f != NULL && fseek(f, 0, SEEK_END) == 0) {
        n = ftell(f);
    }
    if (n >= 0 && n < (1L << 20) && fseek(f, 0, SEEK_SET) == 0 && (text = malloc((size_t)n + 1)) != NULL) {
        text[fread(text, 1, (size_t)n, f)] = 0;
    }
    if (f != NULL) {
        fclose(f);
    }
    if (text == NULL) {
        host_log("state: can't read %s", path);
        *bad = 1;
    }
    return text;
}

/* adds a range; 0 if the state would get too big */
static int min_add(char* p, size_t n, int sum, uint32_t seed) {
    static int most;
    if (n > STATE_MIN_MOST - fixed_bytes) {
        return 0;                               /* bigger than any real state: a bad list */
    }
    if (min_r == NULL) {
        most = 0;
    }
    if (nmin == most) {
        MIN_RANGE* more;
        int k = most ? most * 2 : 1024;
        more = realloc(min_r, (size_t)k * sizeof *min_r);
        if (more == NULL) {
            return 0;
        }
        min_r = more;
        most = k;
    }
    min_r[nmin].p = p;
    min_r[nmin].n = n;
    min_r[nmin].sum = sum;
    min_r[nmin].seed = seed;
    fixed_bytes += n;
    nmin++;
    return 1;
}

static int min_read(const HOST_PROGRAM* p) {
    unsigned nsyms, i;
    const STATE_SYM* syms = state_syms(p, &nsyms);
    const char* path = getenv("CVS2_STATE_MIN") != NULL ? getenv("CVS2_STATE_MIN") : "the build's list";
    char line[160];
    int bad = 0, lines = 0, gone = 0;
    char* text = min_lines(&bad);
    const char* next = text;
    uint32_t* upto = syms != NULL && nsyms > 0 ? calloc(nsyms, sizeof *upto) : NULL;   /* where each variable's lines end */
    unsigned char* named = upto != NULL ? calloc(nsyms, 1) : NULL;
    free(min_r);            /* drop what an earlier session read */
    min_r = NULL;
    nmin = min_ram = min_live = 0;
    bad |= text == NULL || named == NULL;
    while (!bad && *next != 0) {
        size_t k = strcspn(next, "\n");
        char* at = line;
        char* end;
        unsigned long id = 0, off, len;
        char *lo, *hi;
        int sum = 1, ram = 0;
        const STATE_SYM* s = NULL;
        lines++;
        if (k >= sizeof line) {
            bad = 1;
            break;
        }
        memcpy(line, next, k);
        line[k] = 0;
        next += k + (next[k] != 0);
        line[strcspn(line, "\r")] = 0;
        if (strncmp(at, "skip sym ", 9) == 0) {
            id = isxdigit((unsigned char)at[9]) ? strtoul(at + 9, &end, 16) : 0;
            bad = !isxdigit((unsigned char)at[9]) || *end != 0;
            s = bad ? NULL : sym_find(syms, nsyms, (uint32_t)id);
            if (s != NULL) {
                named[s - syms] = 1;
                upto[s - syms] = s->size;
            }
            continue;
        }
        if (strncmp(at, "nosum ", 6) == 0) {
            at += 6;
            sum = 0;
        }
        if (strncmp(at, "sym ", 4) == 0) {
            id = isxdigit((unsigned char)at[4]) ? strtoul(at + 4, &end, 16) : 0;
            end = isxdigit((unsigned char)at[4]) ? end : at + 4;
            if (end == at + 4 || *end != ' ') {
                bad = 1;
                break;
            }
            s = sym_find(syms, nsyms, (uint32_t)id);
            lo = s != NULL ? (s->bss ? p->span.bss : p->span.data) + s->off : NULL;
            hi = s != NULL ? lo + s->size : NULL;
            at = end + 1;
            off = isxdigit((unsigned char)*at) ? strtoul(at, &end, 16) : 0;
            end = isxdigit((unsigned char)*at) ? end : at;
        } else if (strncmp(at, "ram ", 4) == 0) {
            lo = HOST_RAM(SH4_RAM_BASE);
            hi = lo + host_ram_size;
            at += 4;
            off = isxdigit((unsigned char)*at) ? strtoul(at, &end, 16) : 0;
            end = isxdigit((unsigned char)*at) ? end : at;
            min_ram = ram = 1;
        } else {
            bad = *at != 0;     /* skip empty lines */
            continue;
        }
        bad = end == at || *end != ' ';
        at = end + 1;
        len = isdigit((unsigned char)*at) ? strtoul(at, &end, 10) : 0;   /* no sign, no spaces */
        bad |= !isdigit((unsigned char)*at) || *end != 0 || len == 0;
        if (!bad && !ram && s == NULL) {
            gone++;
            continue;
        }
        if (bad || off >= (unsigned long)(hi - lo) || (ram && len > (unsigned long)(hi - lo) - off)) {
            bad = 1;
            break;
        }
        if (len > (unsigned long)(hi - lo) - off) {
            len = (unsigned long)(hi - lo) - off;   /* padding differs by host */
        }
        if (s != NULL) {
            named[s - syms] = 1;
            upto[s - syms] = off + len > upto[s - syms] ? (uint32_t)(off + len) : upto[s - syms];
        }
        bad = !min_add(lo + off, len, sum, (uint32_t)(id + off));
    }
    /* bss variables the list didn't mention, and bytes past a variable's last line */
    for (i = 0; !bad && i < nsyms; i++) {
        const STATE_SYM* s = &syms[i];
        if ((named[i] || s->bss) && upto[i] < s->size) {
            bad = !min_add((s->bss ? p->span.bss : p->span.data) + s->off + upto[i], s->size - upto[i], 0,
                           s->id + upto[i]);
        }
    }
    free(text);
    free(upto);
    free(named);
    if (bad) {
        host_log("state: %s line %d isn't a range inside one of the game's names; no state kept", path, lines);
        free(min_r);
        min_r = NULL;
        nmin = 0;
        fixed_bytes = 0;
        return 0;
    }
    host_log("state: %d ranges from %s, %lu bytes", nmin, path, (unsigned long)fixed_bytes);
    if (gone > 0) {
        host_log("state: %d lines name variables this build doesn't have (renamed?), ignored", gone);
    }
    return nmin > 0;
}

/* A hash of the list and of the no-draw setting, mixed into the build id so both players must use the same. 0 when
   the whole state is saved */
uint32_t state_mode_id(void) {
    int bad;
    char* text = min_lines(&bad);
    uint32_t h = 2166136261u;
    const char* c;
    if (text == NULL) {
        return bad;
    }
    for (c = text; *c != 0; c++) {
        h = (h ^ (uint32_t)(unsigned char)*c) * 16777619u;
    }
    free(text);
    if (state_resim_nodraw()) {
        h ^= 0x5A5A5A5Au;
    }
    return h | 2;
}

/* Skip drawing when rollback replays frames. CVS2_RESIM_NODRAW decides if set. Otherwise on with the small state
   (its checksum leaves out what drawing writes) and off with the whole state */
int state_resim_nodraw(void) {
    const char* e = getenv("CVS2_RESIM_NODRAW");
    const char* m = getenv("CVS2_STATE_MIN");
    return e != NULL ? atoi(e) != 0 : m == NULL || strcmp(m, "all") != 0;
}

int state_init(void) {
    const HOST_PROGRAM* p = board_program();
    int level;
    if (inited) {
        return 1;
    }
    if (p == NULL) {
        return 0;
    }
    if ((getenv("CVS2_STATE_MIN") == NULL || strcmp(getenv("CVS2_STATE_MIN"), "all") != 0) && !state_sums_only) {
        if (!min_read(p)) {
            return 0;
        }
        /* the port's own state, and the part of the graphics library's the game reads back (nl_state_min) */
        board_state(add);
        nla_state(add);
        nl_state_min(add);
        snd_state(add);
        if (state_program != NULL) {
            state_program(add);
        }
        if (getenv("CVS2_STATE_MIN_UNDO") != NULL && atoi(getenv("CVS2_STATE_MIN_UNDO")) != 0 &&
            (watch = state_watch_host()) != NULL) {
            int i;
            for (i = 0; i < nmin; i++) {
                fixed_bytes -= min_r[i].n;
            }
            add_kept(p->span.data, (size_t)(p->span.data_end - p->span.data), "program data", 1);
            add_kept(p->span.bss, (size_t)(p->span.bss_end - p->span.bss), "program bss", 1);
            min_live = 1, min_ram = 0;      /* main RAM ranges are read in place too */
        }
        if (!min_ram) {
            /* main RAM through the undo log: a fight writes a page or two a frame, loading a file much more */
            watch = state_watch_host();
            add_kept(HOST_RAM(SH4_RAM_BASE), host_ram_size, "ram", watch != NULL);
            /* and the program's data, in case a character or stage no trace played writes there */
            if (!min_live) {
                add_kept(p->span.data, (size_t)(p->span.data_end - p->span.data), "program data", watch != NULL);
            }
            ram_all = 1;
            if (watch != NULL) {
                undo_start();
            }
        }
        stack_most = 128u << 10;
        if (getenv("CVS2_STATE_REGIONS") != NULL) {
            int i;
            for (i = 0; i < nregions; i++) {
                host_log("state: %-24s %7lu bytes%s", region[i].name, (unsigned long)region[i].n,
                         region[i].live ? " (the undo log's)" : "");
            }
        }
        inited = 1;
        return 1;
    }
    /* CVS2_STATE_UNDO=0: all copied; 1: main RAM kept by the undo log; 2 (unless told): the program's data and bss
       too */
    level = getenv("CVS2_STATE_UNDO") != NULL ? atoi(getenv("CVS2_STATE_UNDO")) : 2;
    level = state_sums_only ? 0 : level;
    watch = level > 0 ? state_watch_host() : NULL;
    level = watch != NULL ? level : 0;
    add_kept(p->span.data, (size_t)(p->span.data_end - p->span.data), "program data", level >= 2);
    add_kept(p->span.bss, (size_t)(p->span.bss_end - p->span.bss), "program bss", level >= 2);
    add_ram(level >= 1);
    kept_live = level >= 2;
    board_state(add);
    nla_state(add);
    nl_state(add);
    snd_state(add);
    if (state_program != NULL) {
        state_program(add);
    }
    if (level > 0) {
        undo_start();
    }
    stack_most = 128u << 10;
    inited = 1;
    host_log("state: %d regions, %lu KB and the stack", nregions, (unsigned long)(fixed_bytes >> 10));
    return 1;
}

STATE* state_new(void) {
    STATE* s = host_try_malloc(sizeof(STATE) + fixed_bytes + stack_most);
    if (s != NULL) {
        s->frame = 0;
        s->tag = -1;
        s->stack = 0;
    }
    return s;
}

static uint32_t hash_bytes(uint32_t h, const unsigned char* p, size_t n);

void state_save(STATE* s) {
    unsigned char* at = s->data;
    int i;
    s->live_hash = 0;
    for (i = 0; i < nregions; i++) {
        if (region[i].live) {
            if (state_test_on()) {
                s->live_hash = hash_bytes(s->live_hash, (const unsigned char*)region[i].p, region[i].n);
            }
            continue;
        }
        memcpy(at, region[i].p, region[i].n);
        at += region[i].n;
    }
    for (i = 0; i < nmin && !min_live; i++) {
        memcpy(at, min_r[i].p, min_r[i].n);
        at += min_r[i].n;
    }
    if (undo && ahead.on && ahead.frame == host_frame()) {
        if (ahead.check) {
            long q = state_undo_quiet(ahead.mark);
            if (q > 0) {
                host_log("state: frame %u's memory changed after its mark made ahead (%ld pages)", host_frame(), q);
                abort();
            }
            ahead.checked += q == 0;
        }
        s->mark = ahead.mark;
        ahead.used++;
    } else if (undo) {
        uint64_t t = now_ticks();
        s->mark = state_undo_mark();
        mark_ticks += now_ticks() - t;
    }
    ahead.on = 0;
    if (board_stack_used() > stack_most) {
        host_log("state: the game's stack (%lu bytes) is more than is kept", (unsigned long)board_stack_used());
        abort();
    }
    s->stack = board_stack_save(at);
    s->frame = host_frame();
}

void state_mark_ahead(void) {
    uint64_t t;
    if (!undo) {
        return;
    }
    t = now_ticks();
    ahead.mark = state_undo_mark();
    mark_ticks += now_ticks() - t;
    ahead.frame = host_frame();
    ahead.on = 1;
    ahead.made++;
}

void state_ahead_check(int check) {
    ahead.check = check;
}

void state_unsaved(STATE* s) {
    s->frame = NOT_KEPT;
    if (undo) {
        state_undo_ready();     /* a part may run over many frames now: the log's room made up each one */
    }
}

int state_kept(const STATE* s) {
    return s->frame != NOT_KEPT;
}

void state_tag(STATE* s, int tag) {
    s->tag = tag;
}

int state_tag_of(const STATE* s) {
    return s->tag;
}

static void cells_keep(int back);

int state_load(const STATE* s) {
    const unsigned char* at = s->data;
    int i;
    /* a saved stack is never empty (it starts with the wait's jump buffer) nor more than is kept */
    if (s->frame == NOT_KEPT || s->stack == 0 || s->stack > stack_most) {
        host_log("state: no sane state to load (frame %u, %lu bytes of stack)", s->frame, (unsigned long)s->stack);
        return 0;
    }
    ahead.on = 0;
    cells_keep(0);      /* only a copy of the table as it is now */
    if (undo) {
        uint64_t t = now_ticks();
        if (!state_undo_back(s->mark)) {
            host_log("state: the undo log can't go back to frame %u", s->frame);
            return 0;
        }
        back_ticks += now_ticks() - t;
    }
    for (i = 0; i < nregions; i++) {
        if (!region[i].live) {
            memcpy(region[i].p, at, region[i].n);
            at += region[i].n;
        }
    }
    for (i = 0; i < nmin && !min_live; i++) {
        memcpy(min_r[i].p, at, min_r[i].n);
        at += min_r[i].n;
    }
    board_stack_load(at, s->stack);
    cells_keep(1);
    if (state_loaded != NULL) {
        state_loaded();
    }
    return 1;
}

int state_stops(void) {
    return (state_barrier & STATE_READ_ASYNC) != 0 || (state_barrier != 0 && !ram_all);
}

size_t state_size(const STATE* s) {
    return fixed_bytes + s->stack;
}

size_t state_most(void) {
    return sizeof(STATE) + fixed_bytes + stack_most;
}

static uint32_t hash_bytes(uint32_t h, const unsigned char* p, size_t n) {
    uint32_t a = h ^ 0x9E3779B9u, b = h + 0x7F4A7C15u, c = h ^ 0x85EBCA6Bu, d = h + 0xC2B2AE35u;
    size_t i = 0;
    for (; i + 16 <= n; i += 16) {
        uint32_t w[4];
        memcpy(w, p + i, 16);
        a = (a ^ w[0]) * 0x01000193u;
        b = (b ^ w[1]) * 0x01000193u;
        c = (c ^ w[2]) * 0x01000193u;
        d = (d ^ w[3]) * 0x01000193u;
    }
    for (; i < n; i++) {
        a = (a ^ p[i]) * 0x01000193u;
    }
    return (a ^ (b << 7 | b >> 25) ^ (c << 13 | c >> 19) ^ (d << 21 | d >> 11)) * 0x01000193u ^ (uint32_t)n;
}

/* the regions alone; the stack is compared apart, as the bytes its frames leave unused differ */
uint32_t state_hash(const STATE* s) {
    return hash_bytes(0, s->data, fixed_bytes) ^ s->live_hash;
}

/* the executable's place in memory, which ASLR moves from one run to the next */
#if !defined(_WIN32) && !defined(__3DS__) && !defined(__PSP__)
extern char __executable_start[], _end[];
#endif
#ifdef __3DS__
extern char __start__[], __cvs2_pbss_end__[];
#endif

static void image_span(uintptr_t* lo, uintptr_t* hi) {
#ifdef _WIN32
    uintptr_t base = (uintptr_t)GetModuleHandleA(NULL);
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
    const IMAGE_NT_HEADERS* nt = (const IMAGE_NT_HEADERS*)(base + (uintptr_t)dos->e_lfanew);
    *lo = base;
    *hi = base + nt->OptionalHeader.SizeOfImage;
#elif defined(__3DS__)
    *lo = (uintptr_t)__start__;     /* 3dsx.ld's: the code at 0x00100000, then the data and bss */
    *hi = (uintptr_t)__cvs2_pbss_end__;     /* to the end of the programs' .bss, laid apart below main RAM */
#elif !defined(__PSP__)
    *lo = (uintptr_t)__executable_start;
    *hi = (uintptr_t)_end;
#else
    *lo = *hi = 0;
#endif
}

/* ---- the checksum peers compare, the same on every host whatever loads it made: main RAM in 4 KB pieces by SH-4
   address and the game's names by id, each piece's hash mixed with its number and summed, so that the order doesn't
   matter and a piece changed changes the sum alone; a name without the zeros it ends with (the room to the next
   name holds padding on one host and none on another); each word that points into main RAM made its SH-4 address,
   and each in this host's executable or the peer's a mark alone, as a number there here may be a pointer there ---- */

static const STATE_SYM* syms;
static unsigned nsyms;
static uintptr_t image_lo, image_hi, data_at, bss_at;
static uint32_t peer_lo, peer_hi;
static unsigned char* name_words;   /* a name's piece as compared */
static FILE* sums_file;
static int sums_left = 4;

#define UNIT 4096u                  /* main RAM's pieces, by SH-4 address */
#define NAME_PIECE 1024u            /* the names', from each name's start */

void state_image(uint32_t* lo, uint32_t* hi) {
    uintptr_t a, b;
    image_span(&a, &b);
    *lo = (uint32_t)a;
    *hi = (uint32_t)b;
}

static int pieces_whole = 1;

void state_peer_image(uint32_t lo, uint32_t hi) {
    peer_lo = lo;
    peer_hi = hi;
    pieces_whole = 1;       /* the words in its span hash differently now */
}

static int syms_done;

static void syms_init(void) {
    const HOST_PROGRAM* p = board_program();
    uint32_t most = 0;
    unsigned i;
    if (syms_done) {
        return;
    }
    syms_done = 1;
    image_span(&image_lo, &image_hi);
    syms = state_syms(p, &nsyms);
    data_at = (uintptr_t)p->span.data;
    bss_at = (uintptr_t)p->span.bss;
    for (i = 0; i < nsyms; i++) {
        most = syms[i].size > most ? syms[i].size : most;
    }
    name_words = nsyms > 0 ? malloc((most < NAME_PIECE ? most : NAME_PIECE) + 4) : NULL;
    if (name_words == NULL) {
        nsyms = 0;
    }
}

/* work.c's char_cache: which fighter sprite part each texture cell holds (4 bytes a cell, part number plus 1 in the
   low half). The textures themselves live on the host and aren't saved, so after a load we keep the table as it
   was. Restoring it would point cells at parts they no longer hold, and fast moves would draw with the wrong
   sprites for a while */
#define CELLS_ID 0x774C8620u
static unsigned char *cells_at, *cells_now;
static size_t cells_n;
static unsigned long cells_stale, cells_loads;  /* cells a restored table would have got wrong */
static int found = -1;                          /* -1: not looked for yet; else whether this session saves it */

static void cells_keep(int back) {
    size_t i;
    if (found < 0) {
        const STATE_SYM* c;
        syms_init();
        c = nsyms > 0 ? sym_find(syms, nsyms, CELLS_ID) : NULL;
        found = c != NULL && (cells_now = malloc(c->size)) != NULL;
        if (found) {
            int i, in = nmin == 0 || min_live;     /* whole state, or the small state's ranges include it */
            for (i = 0; i < nregions && in; i++) {  /* not where the undo log keeps it: a write there after its
                                                       load throws the checksums out */
                in = !(region[i].live && strcmp(region[i].name, "program bss") == 0);
            }
            cells_at = (unsigned char*)(c->bss ? bss_at : data_at) + c->off;
            cells_n = c->size;
            for (i = 0; i < nmin && !in; i++) {
                in = min_r[i].p < (char*)cells_at + cells_n && min_r[i].p + min_r[i].n > (char*)cells_at;
            }
            found = in;
            if (!found) {
                free(cells_now);
                cells_now = NULL;
            }
        }
    }
    if (!found) {
        return;
    }
    if (!back) {
        memcpy(cells_now, cells_at, cells_n);
        return;
    }
    for (i = 0; i + 4 <= cells_n; i += 4) {
        uint16_t was, now;
        memcpy(&was, cells_at + i, 2);
        memcpy(&now, cells_now + i, 2);
        cells_stale += was != 0 && now != 0 && was != now;
    }
    cells_loads++;
    memcpy(cells_at, cells_now, cells_n);
}

/* a word as every host has it: an address in the board's RAM as the SH-4's, one in the program's image marked, and
   the default NaN without its sign (an invalid float operation gives FFC00000 on x86 and 7FC00000 on ARM; the game
   only draws or compares such a float, which the sign doesn't change) */
#define NAN_BITS 0x7FC00000u

static uint32_t same_word(uint32_t w) {
    if ((w & 0x7FFFFFFFu) == NAN_BITS) {
        return NAN_BITS;
    }
    if (w - NAOMI_RAM_BASE < host_ram_size) {
        return w - NAOMI_RAM_BASE + SH4_RAM_BASE;
    }
    if ((w >= image_lo && w < image_hi) || (w >= peer_lo && w < peer_hi)) {
        return 0xE0000000u;
    }
    return w;
}

/* the words in eight FNV-1 lanes, 32 bytes at a time, then one: apart so that they don't wait on each other, and four
   at once on NEON; the same sums on every host */
#define FNV 0x01000193u
#define LANES 8

/* the seed in the first lane only: in all eight, its low bits would cancel at the end */
static void lanes_start(uint32_t a[LANES], uint32_t h) {
    int l;
    a[0] = h ^ 0x9E3779B9u;
    for (l = 1; l < LANES; l++) {
        a[l] = 0x9E3779B9u * (uint32_t)(l + 1);
    }
}

/* the lanes together, then mixed down as well as up (FNV's multiply moves bits only up), so that a hash chained
   through many regions still depends on the first */
static uint32_t lanes_end(const uint32_t a[LANES]) {
    uint32_t h = 0;
    int l;
    for (l = 0; l < LANES; l++) {
        h = (h ^ a[l]) * FNV;
    }
    h ^= h >> 16, h *= 0x85EBCA6Bu;
    h ^= h >> 13, h *= 0xC2B2AE35u;
    return h ^ h >> 16;
}

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
static uint32_t span_of(uintptr_t lo, uintptr_t hi) {
    return hi > lo ? (uint32_t)(hi - lo) : 0;
}

static void lanes_blocks(uint32_t a[LANES], const unsigned char* d, size_t blocks) {
    const uint32x4_t base = vdupq_n_u32(NAOMI_RAM_BASE), size = vdupq_n_u32(host_ram_size),
                     sh4 = vdupq_n_u32(SH4_RAM_BASE), ilo = vdupq_n_u32((uint32_t)image_lo),
                     ispan = vdupq_n_u32(span_of(image_lo, image_hi)), plo = vdupq_n_u32(peer_lo),
                     pspan = vdupq_n_u32(span_of(peer_lo, peer_hi)), mark = vdupq_n_u32(0xE0000000u),
                     fnv = vdupq_n_u32(FNV), nan = vdupq_n_u32(NAN_BITS), unsign = vdupq_n_u32(0x7FFFFFFFu);
    uint32x4_t x0 = vld1q_u32(a), x1 = vld1q_u32(a + 4);
    size_t b;
    for (b = 0; b < blocks; b++, d += 32) {
        uint32x4_t w0 = vreinterpretq_u32_u8(vld1q_u8(d)), w1 = vreinterpretq_u32_u8(vld1q_u8(d + 16));
        uint32x4_t r0 = vsubq_u32(w0, base), r1 = vsubq_u32(w1, base);
        uint32x4_t n0 = vceqq_u32(vandq_u32(w0, unsign), nan), n1 = vceqq_u32(vandq_u32(w1, unsign), nan);
        uint32x4_t i0 = vorrq_u32(vcltq_u32(vsubq_u32(w0, ilo), ispan), vcltq_u32(vsubq_u32(w0, plo), pspan));
        uint32x4_t i1 = vorrq_u32(vcltq_u32(vsubq_u32(w1, ilo), ispan), vcltq_u32(vsubq_u32(w1, plo), pspan));
        w0 = vbslq_u32(vcltq_u32(r0, size), vaddq_u32(r0, sh4), vbslq_u32(i0, mark, w0));
        w1 = vbslq_u32(vcltq_u32(r1, size), vaddq_u32(r1, sh4), vbslq_u32(i1, mark, w1));
        w0 = vbslq_u32(n0, nan, w0);
        w1 = vbslq_u32(n1, nan, w1);
        x0 = vmulq_u32(veorq_u32(x0, w0), fnv);
        x1 = vmulq_u32(veorq_u32(x1, w1), fnv);
    }
    vst1q_u32(a, x0);
    vst1q_u32(a + 4, x1);
}
#else
#define LANE_RUN 64     /* blocks a lane goes through at a time: 2 KB, still in the data cache for the next lane */

/* each lane alone through a run of blocks, its words 32 bytes apart, so that its sum and the bounds stay in
   registers; same_word's tests, without branches */
static void lanes_blocks(uint32_t a[LANES], const unsigned char* d, size_t blocks) {
    const uint32_t size = host_ram_size, plo = peer_lo, pspan = peer_hi > peer_lo ? peer_hi - peer_lo : 0;
    const uintptr_t ilo = image_lo, ispan = image_hi > image_lo ? image_hi - image_lo : 0;
    while (blocks > 0) {
        size_t run = blocks < LANE_RUN ? blocks : LANE_RUN;
        int l;
        for (l = 0; l < LANES; l++) {
            const unsigned char* p = d + l * 4;
            const unsigned char* end = p + run * 32;
            uint32_t x = a[l];
            for (; p < end; p += 32) {
                uint32_t w, r, c;
                memcpy(&w, p, 4);
                r = w - NAOMI_RAM_BASE;
                c = ((uintptr_t)w - ilo < ispan) | (w - plo < pspan) ? 0xE0000000u : w;
                c = r < size ? r + SH4_RAM_BASE : c;
                c = (w & 0x7FFFFFFFu) == NAN_BITS ? NAN_BITS : c;
                x = (x ^ c) * FNV;
            }
            a[l] = x;
        }
        d += run * 32;
        blocks -= run;
    }
}
#endif

static uint32_t hash_canon(uint32_t h, const unsigned char* d, size_t n) {
    uint32_t a[LANES];
    size_t i = n / 32 * 32;
    lanes_start(a, h);
    lanes_blocks(a, d, n / 32);
    for (; i + 4 <= n; i += 4) {
        uint32_t w;
        memcpy(&w, d + i, 4);
        a[0] = (a[0] ^ same_word(w)) * FNV;
    }
    for (; i < n; i++) {
        a[0] = (a[0] ^ d[i]) * FNV;
    }
    return lanes_end(a) ^ (uint32_t)n;
}

/* CVS2_STATE_SUMS: a small region's words as compared, a big one's hash by 64 KB */
static void sums_words(const unsigned char* d, size_t n) {
    size_t i;
    for (i = 0; i < n; i += n <= 256 ? 4 : 0x10000) {
        uint32_t w = 0;
        if (n > 256) {
            fprintf(sums_file, "  %06lX %08X\n", (unsigned long)i,
                    (unsigned)hash_canon(0, d + i, n - i < 0x10000 ? n - i : 0x10000));
            continue;
        }
        memcpy(&w, d + i, n - i < 4 ? n - i : 4);
        fprintf(sums_file, "  %03lX %08X %08X\n", (unsigned long)i, (unsigned)w, (unsigned)same_word(w));
    }
}

/* a name's piece: its words made the same on every host, the last made whole with zeros, without the zero words it
   ends with (the room to the next name holds padding on one host and none on another); 0 when there are none */
static uint32_t hash_words(uint32_t h, const unsigned char* d, size_t n) {
    size_t i, nw = (n + 3) / 4;
    uint32_t a[LANES], last = 0;
    if (n % 4 != 0) {
        memcpy(&last, d + n / 4 * 4, n % 4);
    }
    while (nw > 0) {
        uint32_t w = last;
        if (nw * 4 <= n) {
            memcpy(&w, d + (nw - 1) * 4, 4);
        }
        if (w != 0) {
            break;
        }
        nw--, last = 0;
    }
    if (nw == 0) {
        return 0;
    }
    lanes_start(a, h);
    lanes_blocks(a, d, (nw - 1) / LANES);
    for (i = (nw - 1) / LANES * LANES; i + 1 < nw; i++) {
        uint32_t w;
        memcpy(&w, d + i * 4, 4);
        a[0] = (a[0] ^ same_word(w)) * FNV;
    }
    if (nw * 4 <= n) {
        memcpy(&last, d + (nw - 1) * 4, 4);
    }
    a[0] = (a[0] ^ same_word(last)) * FNV;
    return (lanes_end(a) ^ (uint32_t)nw) | 1;
}

/* a piece of a region kept at d, less the game's matrix stack where it lies in it */
static uint32_t hash_less(uint32_t h, const unsigned char* d, const unsigned char* p, size_t n,
                          const unsigned char* m, size_t mn) {
    if (m < p + n && m + mn > p) {
        size_t a = m > p ? (size_t)(m - p) : 0, b = m + mn < p + n ? (size_t)(m + mn - p) : n;
        h = hash_canon(h, d, a);
        return hash_canon(h, d + b, n - b);
    }
    return hash_canon(h, d, n);
}

/* ---- the pieces' hashes, kept: a checksum hashes again only the pieces the undo log saw change since the last
   one, and those it doesn't keep ---- */


enum { KEPT_NOT, KEPT_REDO, KEPT_ALWAYS, KEPT_NONE };   /* a piece's mark */

typedef struct {
    uint32_t* hash;
    unsigned char* mark;
    uint32_t *redo, nredo;          /* those marked KEPT_REDO */
    uint32_t *always, nalways;      /* those marked KEPT_ALWAYS */
    uint32_t n;
    uint32_t *sym, *at;             /* a name's piece: its name and its place in it */
    uint64_t sum;
} PIECES;

static PIECES units, names;
static int ram_regions[4], nram_regions;
static struct {
    uintptr_t lo, hi;
    uint32_t first;                 /* its first page in page_first */
} live_prog[2];
static int nlive_prog;
static uint32_t *page_first, *page_names;   /* each kept page's names: page_first[p] to page_first[p + 1] */
static int pieces_ok;
static const void* pieces_m;
static size_t pieces_mn;
static int as_then;                 /* the pieces read as at a mark (a checksum made later) */
static unsigned char* then_room;    /* a piece read as then where it spans pages */

static const unsigned char* bytes_then(uintptr_t at, size_t n);

static const unsigned char* bytes_of(uintptr_t at, size_t n) {
    return as_then ? bytes_then(at, n) : (const unsigned char*)at;
}
static unsigned check_every, checks_made, checks_bad;
static unsigned long sums_made, sums_units, sums_names, sums_always;
static uint64_t sums_bytes, sums_always_bytes;

/* a piece's hash mixed with its number, to be summed; 0, a name's piece of zeros alone, adds nothing (a name's room
   differs from host to host) */
static uint64_t piece(uint64_t at, uint32_t h) {
    uint64_t z = at * 0x9E3779B97F4A7C15ull ^ h;
    if (h == 0) {
        return 0;
    }
    z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ z >> 27) * 0x94D049BB133111EBull;
    return z ^ z >> 31;
}

static uintptr_t ram_lo(void) {
    return (uintptr_t)HOST_RAM(SH4_RAM_BASE);
}

static uint32_t unit_hash(uint32_t u, const void* m, size_t mn) {
    uintptr_t lo = ram_lo() + (uintptr_t)u * UNIT, hi = lo + UNIT;
    uint32_t h = u;
    int i;
    for (i = 0; i < nram_regions; i++) {
        const REGION* r = &region[ram_regions[i]];
        uintptr_t a = lo > (uintptr_t)r->p ? lo : (uintptr_t)r->p;
        uintptr_t b = hi < (uintptr_t)r->p + r->n ? hi : (uintptr_t)r->p + r->n;
        if (a < b) {
            h = hash_less(h, bytes_of(a, b - a), (const unsigned char*)a, b - a, m, mn);
        }
    }
    return h;
}

static uintptr_t name_at(uint32_t k) {
    return (syms[k].bss ? bss_at : data_at) + syms[k].off;
}

static size_t piece_size(uint32_t k) {
    uint32_t at = names.at[k], size = syms[names.sym[k]].size;
    return size - at < NAME_PIECE ? size - at : NAME_PIECE;
}

/* minus the matrix stack's part of it, and minus the texture cell table, which each side keeps its own way
   (cells_keep) */
static uint32_t name_hash(uint32_t k, const void* m, size_t mn) {
    uintptr_t at = name_at(names.sym[k]) + names.at[k];
    size_t n = piece_size(k);
    uint32_t seed = syms[names.sym[k]].id + names.at[k];
    const unsigned char* d;
    if (syms[names.sym[k]].id == CELLS_ID) {
        return seed;
    }
    d = bytes_of(at, n);
    if ((uintptr_t)m < at + n && (uintptr_t)m + mn > at) {
        size_t a = (uintptr_t)m > at ? (size_t)((uintptr_t)m - at) : 0;
        size_t b = (uintptr_t)m + mn < at + n ? (size_t)((uintptr_t)m + mn - at) : n;
        memcpy(name_words, d, n);
        memset(name_words + a, 0, b - a);
        return hash_words(seed, name_words, n);
    }
    return hash_words(seed, d, n);
}

static uint32_t hash_of(const PIECES* p, uint32_t k, const void* m, size_t mn) {
    return p == &units ? unit_hash(k, m, mn) : name_hash(k, m, mn);
}

static uint64_t number_of(const PIECES* p, uint32_t k) {
    return p == &units ? k : (uint64_t)syms[names.sym[k]].id << 32 | names.at[k];
}

static int pieces_alloc(PIECES* p, uint32_t n) {
    p->n = n;
    p->hash = calloc(n + 1, sizeof *p->hash);
    p->mark = calloc(n + 1, 1);
    p->redo = malloc((n + 1) * sizeof *p->redo);
    p->always = malloc((n + 1) * sizeof *p->always);
    return p->hash != NULL && p->mark != NULL && p->redo != NULL && p->always != NULL;
}

static void mark_always(PIECES* p, uint32_t k) {
    p->mark[k] = KEPT_ALWAYS;
    p->always[p->nalways++] = k;
}

static void redo(PIECES* p, uint32_t k) {
    if (p->mark[k] == KEPT_NOT) {
        p->mark[k] = KEPT_REDO;
        p->redo[p->nredo++] = k;
    }
}

/* a name's piece's place in the live program regions: each page it is in, counted (pass 0) or listed (pass 1); 0
   when some of it is outside them */
static int name_pages(uint32_t k, int pass, uint32_t* total) {
    uintptr_t lo = name_at(names.sym[k]) + names.at[k], hi = lo + piece_size(k);
    int j, inside = 0;
    for (j = 0; j < nlive_prog; j++) {
        uintptr_t a = lo > live_prog[j].lo ? lo : live_prog[j].lo;
        uintptr_t b = hi < live_prog[j].hi ? hi : live_prog[j].hi;
        uint32_t pg, last;
        if (a >= b) {
            continue;
        }
        inside = lo >= live_prog[j].lo && hi <= live_prog[j].hi;
        last = live_prog[j].first + (uint32_t)((b - 1 - live_prog[j].lo) / watch->page);
        for (pg = live_prog[j].first + (uint32_t)((a - live_prog[j].lo) / watch->page); pg <= last; pg++) {
            if (pass == 0) {
                page_first[pg + 1]++;
            } else {
                page_names[page_first[pg]++] = k;
            }
            (*total)++;
        }
    }
    return inside;
}

/* which pieces the undo log keeps (the rest are hashed at every checksum), and each kept page's names */
static int pieces_init(void) {
    uintptr_t r0 = ram_lo();
    uint32_t u, k, pages = 0, total = 0;
    int i;
    check_every = getenv("CVS2_STATE_SUMCHECK") != NULL ? (unsigned)atoi(getenv("CVS2_STATE_SUMCHECK")) : 0;
    for (i = 0; i < nregions; i++) {
        if (strcmp(region[i].name, "ram") == 0 && nram_regions < 4) {
            ram_regions[nram_regions++] = i;
        }
        if (undo && region[i].live && strncmp(region[i].name, "program", 7) == 0 && nlive_prog < 2) {
            live_prog[nlive_prog].lo = (uintptr_t)region[i].p;
            live_prog[nlive_prog].hi = (uintptr_t)region[i].p + region[i].n;
            live_prog[nlive_prog].first = pages;
            pages += (uint32_t)(region[i].n / watch->page);
            nlive_prog++;
        }
    }
    for (k = 0; k < nsyms; k++) {
        total += (syms[k].size + NAME_PIECE - 1) / NAME_PIECE;
    }
    if (!pieces_alloc(&units, (host_ram_size + UNIT - 1) / UNIT) || !pieces_alloc(&names, total) ||
        (names.sym = malloc((total + 1) * sizeof *names.sym)) == NULL ||
        (names.at = malloc((total + 1) * sizeof *names.at)) == NULL ||
        (page_first = calloc(pages + 2, sizeof *page_first)) == NULL) {
        return 0;
    }
    total = 0;
    for (k = 0; k < nsyms; k++) {
        uint32_t at;
        for (at = 0; at < syms[k].size; at += NAME_PIECE) {
            names.sym[total] = k;
            names.at[total++] = at;
        }
    }
    total = 0;
    for (u = 0; u < units.n; u++) {
        uintptr_t lo = r0 + (uintptr_t)u * UNIT, hi = lo + UNIT;
        int any = 0, copied = !undo;
        for (i = 0; i < nram_regions; i++) {
            const REGION* r = &region[ram_regions[i]];
            if (lo < (uintptr_t)r->p + r->n && hi > (uintptr_t)r->p) {
                any = 1;
                copied |= !r->live;
            }
        }
        if (!any) {
            units.mark[u] = KEPT_NONE;
        } else if (copied) {
            mark_always(&units, u);
        }
    }
    for (k = 0; k < names.n; k++) {
        if (!name_pages(k, 0, &total)) {
            mark_always(&names, k);
        }
    }
    for (u = 0; u < pages; u++) {
        page_first[u + 1] += page_first[u];
    }
    if ((page_names = malloc((total + 1) * sizeof *page_names)) == NULL) {
        return 0;
    }
    for (k = 0; k < names.n; k++) {
        name_pages(k, 1, &total);
    }
    /* listing moved each page's start to the next one's */
    for (u = pages; u > 0; u--) {
        page_first[u] = page_first[u - 1];
    }
    page_first[0] = 0;
    host_log("state: checksum pieces: %u of main RAM (%u hashed each time), %u of %u names (%u each time)",
             (unsigned)units.n, (unsigned)units.nalways, (unsigned)names.n, nsyms, (unsigned)names.nalways);
    return 1;
}

/* the regions the peers' checksum has, each one's hash: a copied one's made at each checksum, one the undo log
   keeps made again when it saw a page of it change */
static uint32_t region_sum[MAX_REGIONS];
static unsigned char region_stale[MAX_REGIONS];

static int peer_summed(const char* name);

/* the undo log's report of a page changed */
static void page_changed(const void* page) {
    uintptr_t a = (uintptr_t)page, b = a + watch->page, r0 = ram_lo(), r1 = r0 + host_ram_size;
    int j;
    for (j = 0; j < nregions; j++) {
        if (region[j].live && a < (uintptr_t)region[j].p + region[j].n && b > (uintptr_t)region[j].p) {
            region_stale[j] = 1;
        }
    }
    if (a < r1 && b > r0) {
        uint32_t u = (uint32_t)((a > r0 ? a - r0 : 0) / UNIT), last = (uint32_t)(((b < r1 ? b : r1) - 1 - r0) / UNIT);
        for (; u <= last; u++) {
            redo(&units, u);
        }
        return;
    }
    for (j = 0; j < nlive_prog; j++) {
        if (a >= live_prog[j].lo && a < live_prog[j].hi) {
            uint32_t pg = live_prog[j].first + (uint32_t)((a - live_prog[j].lo) / watch->page), i;
            for (i = page_first[pg]; i < page_first[pg + 1]; i++) {
                redo(&names, page_names[i]);
            }
        }
    }
}

static uint64_t pieces_sum(const PIECES* p, uint32_t* h, const void* m, size_t mn) {
    uint64_t sum = 0;
    uint32_t k;
    for (k = 0; k < p->n; k++) {
        if (p->mark[k] != KEPT_NONE) {
            h[k] = hash_of(p, k, m, mn);
            sum += piece(number_of(p, k), h[k]);
        }
    }
    return sum;
}

static void pieces_update(PIECES* p, const uint32_t* list, uint32_t n, const void* m, size_t mn) {
    uint32_t i;
    for (i = 0; i < n; i++) {
        uint32_t k = list[i], h = hash_of(p, k, m, mn);
        sums_bytes += p == &units ? UNIT : piece_size(k);
        if (h != p->hash[k]) {
            p->sum += piece(number_of(p, k), h) - piece(number_of(p, k), p->hash[k]);
            p->hash[k] = h;
        }
    }
}

static void pieces_redone(PIECES* p) {
    uint32_t i;
    for (i = 0; i < p->nredo; i++) {
        p->mark[p->redo[i]] = KEPT_NOT;
    }
    p->nredo = 0;
}

/* CVS2_STATE_SUMCHECK=n: at every nth frame, the kept sums against sums made whole */
static void pieces_check(unsigned frame, const void* m, size_t mn) {
    PIECES* all[2] = { &units, &names };
    int i;
    for (i = 0; i < 2; i++) {
        PIECES* p = all[i];
        uint32_t* h = malloc((p->n + 1) * sizeof *h), k;
        if (h == NULL) {
            return;
        }
        if (pieces_sum(p, h, m, mn) != p->sum) {
            for (k = 0; k < p->n; k++) {
                if (p->mark[k] != KEPT_NONE && h[k] != p->hash[k] && checks_bad < 20) {
                    host_log("state: frame %u, the kept checksum's %s %X+%X is %08X, made whole %08X", frame,
                             p == &units ? "RAM piece" : "name",
                             p == &units ? (unsigned)k : (unsigned)syms[p->sym[k]].id,
                             p == &units ? 0u : (unsigned)p->at[k], (unsigned)p->hash[k], (unsigned)h[k]);
                }
            }
            checks_bad++;
        }
        free(h);
    }
    checks_made++;
}

/* for comparing peers: main RAM and the game's names by their pieces, then the host's regions but the sound's and
   the disc handles' (the host's own), the matrices (floats a host may round differently, which only the drawing
   reads) and the stack. Made right after a save, from the live memory it saved */
static int sums_done;

static void sums_init(void) {
    if (!sums_done) {
        syms_init();
        pieces_ok = pieces_init();
        sums_done = 1;
    }
}

/* a region the peers' checksum has: not main RAM, nor the program's names (hashed by their pieces), nor the host's
   own (the sound's, the disc handles', the textures' surfaces in its memory) or the matrices */
static int peer_summed(const char* name) {
    return (nsyms == 0 || strncmp(name, "program", 7) != 0) && strcmp(name, "ram") != 0 &&
           strncmp(name, "sound", 5) != 0 && strncmp(name, "gd ", 3) != 0 && strcmp(name, "tex param") != 0 &&
           strcmp(name, "xm") != 0 && strcmp(name, "view_stack") != 0 && strcmp(name, "proj_stack") != 0;
}

/* peer_summed for region i, kept */
static unsigned char known[MAX_REGIONS];
static int known_syms = -1, known_regions;

static int summed(int i) {
    if (known_syms != nsyms || known_regions != nregions) {
        memset(known, 0, sizeof known);
        known_syms = nsyms, known_regions = nregions;
    }
    if (known[i] == 0) {
        known[i] = peer_summed(region[i].name) ? 1 : 2;
    }
    return known[i] == 1;
}

static void pieces_free(PIECES* p) {
    free(p->hash);
    free(p->mark);
    free(p->redo);
    free(p->always);
    free(p->sym);
    free(p->at);
    memset(p, 0, sizeof *p);
}

/* the checksums made later: their room, sized for this session's regions, and the sums kept by frame */
static void later_close(void);

void state_close(void) {
    if (undo) {
        state_undo_stop();
        undo = 0;
    }
    later_close();
    cells_at = NULL;
    cells_n = 0;
    cells_stale = cells_loads = 0;
    checks_made = checks_bad = 0;
    sums_made = sums_units = sums_names = sums_always = 0;
    sums_bytes = sums_always_bytes = 0;
    mark_ticks = back_ticks = 0;
    known_regions = 0;
    pieces_free(&units);
    pieces_free(&names);
    free(page_first);
    free(page_names);
    free(name_words);
    page_first = page_names = NULL;
    name_words = NULL;
    syms = NULL;
    nsyms = 0;
    syms_done = 0;
    free(cells_now);
    cells_now = NULL;
    found = -1;
    free(min_r);            /* the next session reads the list again */
    min_r = NULL;
    nmin = min_ram = min_live = 0;
    nram_regions = nlive_prog = 0;
    pieces_ok = sums_done = 0;
    pieces_m = NULL;
    pieces_mn = 0;
    pieces_whole = 1;
    peer_lo = peer_hi = 0;
    memset(region_sum, 0, sizeof region_sum);
    memset(region_stale, 0, sizeof region_stale);
    known_syms = -1;
    nregions = 0;
    fixed_bytes = stack_most = 0;
    kept_live = ram_all = 0;
    watch = NULL;
    state_sums_only = 0;
    inited = 0;
}

static uint64_t mix64(uint64_t z) {
    z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ z >> 27) * 0x94D049BB133111EBull;
    return z ^ z >> 31;
}

static uint32_t name_seed(const char* name) {
    uint32_t h = 0x811C9DC5u;
    while (*name != 0) {
        h = (h ^ (unsigned char)*name++) * FNV;
    }
    return h;
}

/* the regions' hashes: the copied ones' (copied), the undo log's that changed (live; all when whole) */
static void regions_hash(int copied, int live, int whole, const void* m, size_t mn) {
    int i;
    for (i = 0; i < nregions; i++) {
        if (summed(i) && (region[i].live ? live && (whole || region_stale[i]) : copied)) {
            const unsigned char* d = (const unsigned char*)region[i].p;
            region_sum[i] = hash_less(0, bytes_of((uintptr_t)d, region[i].n), d, region[i].n, m, mn);
            region_stale[i] = 0;
        }
    }
}

/* the checksum: the pieces' sums, and the regions outside main RAM and the names (the host's few), each hashed
   alone, mixed with its name and summed, so that a change in any of them changes every bit */
static uint32_t sum_of(uint64_t us, uint64_t ns, const uint32_t* rs) {
    uint64_t z = us ^ mix64(ns ^ 0x9E3779B97F4A7C15ull);
    int i;
    for (i = 0; i < nregions; i++) {
        if (summed(i)) {
            z += mix64((uint64_t)name_seed(region[i].name) << 32 | rs[i]);
        }
    }
    z = mix64(z);
    return (uint32_t)(z ^ z >> 32);
}

static uint32_t sum_all(void) {
    return sum_of(units.sum, names.sum, region_sum);
}

/* CVS2_STATE_SUMS: the file opened at the first checksum from CVS2_STATE_SUMS_AT on */
static void sums_open(unsigned frame) {
    if (sums_left > 0 && sums_file == NULL && getenv("CVS2_STATE_SUMS") != NULL &&
        frame >= (getenv("CVS2_STATE_SUMS_AT") != NULL ? strtoul(getenv("CVS2_STATE_SUMS_AT"), NULL, 10) : 0)) {
        sums_file = fopen(getenv("CVS2_STATE_SUMS"), "w");
    }
}

/* CVS2_STATE_SUMS: a checksum's pieces and regions, written */
static void sums_dump(unsigned frame, const void* m, size_t mn) {
    uint32_t k;
    int i;
    if (sums_file == NULL) {
        return;
    }
    fprintf(sums_file, "checksum frame %u\n", frame);
    for (k = 0; k < units.n; k++) {
        if (units.mark[k] != KEPT_NONE) {
            fprintf(sums_file, "ram %04X %08X\n", (unsigned)k, (unsigned)units.hash[k]);
        }
    }
    for (k = 0; k < names.n; k++) {
        fprintf(sums_file, "name %08X %X %08X\n", (unsigned)syms[names.sym[k]].id, (unsigned)names.at[k],
                (unsigned)names.hash[k]);
    }
    for (i = 0; i < nregions; i++) {
        const char* name = region[i].name;
        if (peer_summed(name)) {
            const unsigned char* d = (const unsigned char*)region[i].p;
            fprintf(sums_file, "region %s %lu %08X\n", name, (unsigned long)region[i].n,
                    (unsigned)hash_less(0, d, d, region[i].n, m, mn));
            sums_words(d, region[i].n);
        }
    }
    if (--sums_left == 0) {
        fclose(sums_file);
        sums_file = NULL;
    }
}

/* the pieces whose number is part of parts, hashed again */
static void pieces_part(PIECES* p, unsigned part, unsigned parts, const void* m, size_t mn) {
    uint32_t k, i, n = 0;
    for (k = part; k < p->n; k += parts) {
        if (p->mark[k] != KEPT_NONE) {
            p->redo[n++] = k;
        }
    }
    pieces_update(p, p->redo, n, m, mn);
    for (i = 0; i < n; i++) {
        p->mark[p->redo[i]] = p->mark[p->redo[i]] == KEPT_REDO ? KEPT_NOT : p->mark[p->redo[i]];
    }
}

/* Delay-based play's checksum, where no frame is ever run again: each frame hashes one part in parts of main RAM
   and the names again (the first, all of them), so a checksum costs a part a frame rather than the whole state. Both
   sides hash the same parts at the same frames, so their sums agree while their states do. */
uint32_t state_sum_rolling(unsigned frame, unsigned parts) {
    const void* m;
    size_t mn;
    sums_init();
    sums_open(frame);
    if (!pieces_ok) {
        return 0;
    }
    nl_matrices(&m, &mn);
    if (pieces_whole || m != pieces_m || mn != pieces_mn) {
        pieces_m = m;
        pieces_mn = mn;
        units.sum = pieces_sum(&units, units.hash, m, mn);
        names.sum = pieces_sum(&names, names.hash, m, mn);
        pieces_whole = 0;
    } else {
        pieces_part(&units, frame % parts, parts, m, mn);
        pieces_part(&names, frame % parts, parts, m, mn);
    }
    regions_hash(1, 1, 1, m, mn);
    sums_dump(frame, m, mn);
    return sum_all();
}

static void later_drop(void);

static void min_compare(const STATE* s);

/* The small state's checksum, the same on every host. It covers the port's regions the peers compare and each
   checksummed range (hash_words makes pointers host-independent and drops trailing zero words, since padding before
   the next variable differs by host). Main RAM isn't in it: in a fight only drawing writes there */
static uint32_t min_hash(const STATE* s) {
    /* CVS2_STATE_MIN_PARTS=file: log each range's hash for every frame from CVS2_STATE_MIN_PARTS_AT on (board frames,
       not session frames), or every 500th frame, to compare hosts */
    static FILE* parts;
    static int parts_on = -1;
    static unsigned parts_at;
    const unsigned char* at = s->data;
    uint32_t h = 0, x;
    int i, log;
    syms_init();
    if (parts_on < 0) {
        const char* e = getenv("CVS2_STATE_MIN_PARTS");
        parts = e != NULL ? fopen(e, "w") : NULL;
        parts_on = parts != NULL;
        parts_at = getenv("CVS2_STATE_MIN_PARTS_AT") != NULL ? (unsigned)atoi(getenv("CVS2_STATE_MIN_PARTS_AT")) : 0;
    }
    log = parts_on && (parts_at > 0 ? s->frame >= parts_at : s->frame % 500 == 0);
    for (i = 0; i < nregions; i++) {
        if (kept(i) > 0 && peer_summed(region[i].name)) {
            h = hash_canon(h, at, kept(i));
            if (log) {
                fprintf(parts, "%u r %s %08X\n", s->frame, region[i].name, (unsigned)hash_canon(0, at, kept(i)));
            }
        }
        at += kept(i);
    }
    if (min_live && s->frame != host_frame()) {
        /* the ranges are read in place, so only the frame just saved can be checksummed */
        host_log("state: frame %u's checksum asked at frame %u", s->frame, host_frame());
        abort();
    }
    for (i = 0; i < nmin; i++) {
        if (min_r[i].sum) {
            x = hash_words(min_r[i].seed, min_live ? (const unsigned char*)min_r[i].p : at, min_r[i].n);
            h = (h ^ x) * FNV;
            if (log) {
                fprintf(parts, "%u s %08X %u %08X\n", s->frame, (unsigned)min_r[i].seed, (unsigned)min_r[i].n,
                        (unsigned)x);
            }
        }
        at += min_r[i].n;
    }
    return h;
}

/* state_checksum_later for the small state: each checked frame's checksum is made when it's saved, and the one
   before it is returned */
static uint32_t min_later(const STATE* s, unsigned frame, unsigned before) {
    enum { KEEP = 8 };
    static struct {
        unsigned frame;
        uint32_t sum;
        int set;
    } sums[KEEP];
    uint32_t sum = 0;
    int k, put = -1;
    for (k = 0; k < KEEP; k++) {
        if (sums[k].set && sums[k].frame == before) {
            sum = sums[k].sum;
        }
        if (sums[k].set && sums[k].frame == frame) {
            put = k;            /* saved again, after a load */
        }
    }
    for (k = 0; k < KEEP && put < 0; k++) {
        if (!sums[k].set) {
            put = k;
        }
    }
    if (put < 0) {
        put = 0;
        for (k = 1; k < KEEP; k++) {
            put = sums[k].frame < sums[put].frame ? k : put;
        }
    }
    min_compare(s);
    sums[put].frame = frame;
    sums[put].sum = min_hash(s);
    sums[put].set = 1;
    return sum;
}

/* CVS2_STATE_MIN_CHECK=1: keep each frame's ranges from its first save, and log any range that differs when the
   same frame is saved again. This finds state the trace missed */
static void min_compare(const STATE* s) {
    enum { RING = 32 };
    static struct {
        unsigned frame;
        unsigned char* data;
    } ring[RING];
    static int on = -1, logged;
    int k = (int)(s->frame % RING), i;
    const unsigned char* at = s->data;
    for (i = 0; i < nregions; i++) {
        at += kept(i);
    }
    if (on < 0) {
        on = getenv("CVS2_STATE_MIN_CHECK") != NULL && !min_live;   /* needs the copied ranges */
    }
    if (!on) {
        return;
    }
    if (ring[k].data == NULL) {
        ring[k].data = malloc(fixed_bytes);
        ring[k].frame = NOT_KEPT;
        if (ring[k].data == NULL) {
            return;
        }
    }
    if (ring[k].frame != s->frame) {
        memcpy(ring[k].data, s->data, fixed_bytes);
        ring[k].frame = s->frame;
        return;
    }
    {
        /* the port's regions: log each once, at its first difference */
        static unsigned char told[MAX_REGIONS];
        size_t off = 0, j;
        for (i = 0; i < nregions; i++) {
            for (j = 0; j < kept(i) && !told[i]; j++) {
                if (s->data[off + j] != ring[k].data[off + j]) {
                    told[i] = 1;
                    host_log("state: frame %u again differs in %s +%lu: %02X, first %02X", s->frame, region[i].name,
                             (unsigned long)j, s->data[off + j], ring[k].data[off + j]);
                }
            }
            off += kept(i);
        }
    }
    for (i = 0; i < nmin && logged < 400; i++) {
        size_t j, off = (size_t)(at - s->data);
        for (j = 0; j < min_r[i].n && min_r[i].sum; j++) {
            /* log each byte once, at its first difference */
            static const char* seen[400];
            const char* p = min_r[i].p + j;
            int q;
            if (at[j] == ring[k].data[off + j]) {
                continue;
            }
            for (q = 0; q < logged && seen[q] != p; q++) {
            }
            if (q == logged && logged < 400) {
                seen[logged++] = p;
                host_log("state: frame %u again differs at %p (range %d +%lu): %02X, first %02X", s->frame, (void*)p,
                         i, (unsigned long)j, at[j], ring[k].data[off + j]);
            }
        }
        at += min_r[i].n;
    }
}

uint32_t state_checksum(const STATE* s) {
    const void* m;
    size_t mn;
    uint32_t h;
    int seen, whole;
    if (nmin > 0) {
        min_compare(s);
        return min_hash(s);
    }
    sums_init();
    later_drop();
    sums_open(s->frame);
    nl_matrices(&m, &mn);
    seen = undo && state_undo_changes(page_changed);
    if (!pieces_ok) {
        return 0;
    }
    if (!seen || m != pieces_m || mn != pieces_mn) {
        pieces_whole = 1;
        pieces_m = m;
        pieces_mn = mn;
    }
    whole = pieces_whole;
    if (pieces_whole) {
        units.sum = pieces_sum(&units, units.hash, m, mn);
        names.sum = pieces_sum(&names, names.hash, m, mn);
        pieces_whole = 0;
    } else {
        uint64_t b0 = sums_bytes;
        sums_units += units.nredo;
        sums_names += names.nredo;
        sums_always += names.nalways;
        pieces_update(&names, names.always, names.nalways, m, mn);
        sums_always_bytes += sums_bytes - b0;
        pieces_update(&units, units.redo, units.nredo, m, mn);
        pieces_update(&units, units.always, units.nalways, m, mn);
        pieces_update(&names, names.redo, names.nredo, m, mn);
        sums_made++;
    }
    pieces_redone(&units);
    pieces_redone(&names);
    if (check_every > 0 && s->frame % check_every == 0) {
        pieces_check(s->frame, m, mn);
    }
    regions_hash(1, 1, whole, m, mn);
    h = sum_all();
    sums_dump(s->frame, m, mn);
    return h;
}

/* ---- a checksum made later (netplay's, with every frame saved): at a checked frame's save, the pieces that changed
   since the last are listed and the regions the undo log doesn't keep copied (a few KB); then all of it is hashed in
   shares at the saves up to the next checked frame, from the bytes as they were at that save (the undo log's copies
   of the pages written since, the copy, or as they are now). Each checked frame's save hands the session the sum of
   the checked frame before it, which no rollback can reach by then: so no frame pays for a whole checksum ---- */

#define LATER_KEPT 8

static struct {
    int on;
    unsigned frame, by;             /* the frame summed, and the frame whose save finishes it */
    uint32_t mark;
    const void* m;
    size_t mn;
    uint32_t done[3];               /* the changed units and names, and the names hashed each time, done so far */
} later;
static struct {
    unsigned frame;
    uint32_t sum;
    int set;
} later_sums[LATER_KEPT];           /* the sums made, by frame */
static unsigned char* later_copy;   /* the copied regions the sides sum and the program's, as at the save */
static size_t* region_off;          /* each one's place in it */
static int* copied_by_at;           /* those regions, by address */
static int ncopied;
static unsigned char* then_room2;
static unsigned long laters, later_steps, later_now;
static uint64_t later_save_ticks, later_step_ticks, later_step_most;
static int later_check = -1;        /* CVS2_STATE_LATER_CHECK=1: each made whole at its save too, to compare */
static uint32_t later_whole;
static unsigned long later_checked, later_bad;

/* a copied region the checksum made later reads from its copy */
static int held(int i) {
    return !region[i].live && (summed(i) || strncmp(region[i].name, "program", 7) == 0);
}

/* n bytes at at as at the save being summed: from the copy where a copied region, else as the undo log has them */
static const unsigned char* bytes_then(uintptr_t at, size_t n) {
    size_t done = 0;
    while (done < n) {
        uintptr_t here = at + done;
        size_t k = n - done;
        const unsigned char* src = NULL;
        int a = 0, b = ncopied;
        while (a < b) {         /* the first copied region ending past here */
            int c = (a + b) / 2, i = copied_by_at[c];
            if ((uintptr_t)region[i].p + region[i].n <= here) {
                a = c + 1;
            } else {
                b = c;
            }
        }
        if (a < ncopied) {
            int i = copied_by_at[a];
            uintptr_t lo = (uintptr_t)region[i].p, hi = lo + region[i].n;
            if (here >= lo) {
                src = later_copy + region_off[i] + (here - lo);
                k = hi - here < k ? hi - here : k;
            } else if (lo - here < k) {
                k = lo - here;
            }
        }
        if (src == NULL) {
            src = state_undo_then((const void*)here, k, then_room2);
        }
        if (done == 0 && k == n) {
            return src;
        }
        memcpy(then_room + done, src, k);
        done += k;
    }
    return then_room;
}

static void later_keep(PIECES* p, uint32_t done) {
    memmove(p->redo, p->redo + done, (size_t)(p->nredo - done) * sizeof *p->redo);
    p->nredo -= done;
}

/* a job left (its frame is run again): the changed pieces not yet hashed stay marked for the next */
static void later_drop(void) {
    if (later.on) {
        later_keep(&units, later.done[0]);
        later_keep(&names, later.done[1]);
        later.on = 0;
    }
}

static void later_close(void) {
    free(later_copy);
    free(region_off);
    free(copied_by_at);
    free(then_room);
    free(then_room2);
    later_copy = then_room = then_room2 = NULL;
    region_off = NULL, copied_by_at = NULL;
    ncopied = as_then = 0;
    memset(&later, 0, sizeof later);
    memset(later_sums, 0, sizeof later_sums);
    laters = later_steps = later_now = later_checked = later_bad = 0;
    later_save_ticks = later_step_ticks = later_step_most = 0;
}

/* a sum kept by its frame, in the place of the same frame's or the oldest */
static void later_put(unsigned frame, uint32_t sum) {
    int k, at = 0;
    for (k = 0; k < LATER_KEPT; k++) {
        if (later_sums[k].set && later_sums[k].frame == frame) {
            at = k;
            break;
        }
        if (!later_sums[k].set || (later_sums[at].set && later_sums[k].frame < later_sums[at].frame)) {
            at = k;
        }
    }
    later_sums[at].frame = frame;
    later_sums[at].sum = sum;
    later_sums[at].set = 1;
}

/* a share of what is left, a part in left, by bytes (a piece of main RAM is 4 names' pieces); 1 when all is done */
static int later_share(unsigned left) {
    PIECES* p[3] = { &units, &names, &names };
    uint32_t* list[3] = { units.redo, names.redo, names.always };
    uint32_t n[3], cost = 0, share, i;
    n[0] = units.nredo, n[1] = names.nredo, n[2] = names.nalways;
    for (i = 0; i < 3; i++) {
        n[i] -= later.done[i];
        cost += n[i] * (i == 0 ? 4 : 1);
    }
    share = left > 1 ? (cost + left - 1) / left : cost;
    for (i = 0; i < 3 && share > 0; i++) {
        uint32_t w = i == 0 ? 4 : 1, take = n[i] * w <= share ? n[i] : (share + w - 1) / w, k;
        if (take == 0) {
            continue;
        }
        pieces_update(p[i], list[i] + later.done[i], take, later.m, later.mn);
        for (k = later.done[i]; k < later.done[i] + take && i < 2; k++) {
            p[i]->mark[list[i][k]] = KEPT_NOT;
        }
        later.done[i] += take;
        share = take * w >= share ? 0 : share - take * w;
    }
    if (later.done[0] < units.nredo || later.done[1] < names.nredo || later.done[2] < names.nalways) {
        return 0;
    }
    regions_hash(1, 1, 0, later.m, later.mn);
    units.nredo = names.nredo = 0;
    return 1;
}

static int later_step(unsigned frame) {
    unsigned left = frame >= later.by ? 1 : later.by - frame + 1;
    int done;
    if (!state_undo_then_open(later.mark)) {
        later_drop();       /* gone back past it: its frame is saved again */
        return 0;
    }
    as_then = 1;
    done = later_share(left);
    as_then = 0;
    state_undo_then_close();
    if (done) {
        uint32_t h = sum_all();
        later_put(later.frame, h);
        if (later_check) {
            later_checked++;
            if (h != later_whole && later_bad++ < 10) {
                host_log("state: frame %u's checksum made later %08X, made whole at its save %08X", later.frame,
                         (unsigned)h, (unsigned)later_whole);
            }
        }
        later.on = 0;
        sums_made++;
    }
    return done;
}

static void later_start(const STATE* s, unsigned frame, unsigned by) {
    const void* m;
    size_t mn;
    int i;
    nl_matrices(&m, &mn);
    if (then_room == NULL && undo && pieces_ok) {
        size_t most = UNIT > NAME_PIECE ? UNIT : NAME_PIECE, off = 0;
        region_off = malloc((size_t)(nregions + 1) * sizeof *region_off);
        for (i = 0; i < nregions && region_off != NULL; i++) {
            most = summed(i) && region[i].n > most ? region[i].n : most;
            region_off[i] = off;
            off += held(i) ? region[i].n : 0;
        }
        later_copy = malloc(off + 1);
        copied_by_at = malloc((size_t)(nregions + 1) * sizeof *copied_by_at);
        for (i = 0, ncopied = 0; i < nregions && copied_by_at != NULL; i++) {
            if (held(i)) {
                int k = ncopied++;
                while (k > 0 && (uintptr_t)region[copied_by_at[k - 1]].p > (uintptr_t)region[i].p) {
                    copied_by_at[k] = copied_by_at[k - 1];
                    k--;
                }
                copied_by_at[k] = i;
            }
        }
        then_room2 = malloc(most);
        then_room = region_off != NULL && later_copy != NULL && then_room2 != NULL && copied_by_at != NULL ?
                    malloc(most) : NULL;
    }
    if (later_check < 0) {
        later_check = getenv("CVS2_STATE_LATER_CHECK") != NULL && atoi(getenv("CVS2_STATE_LATER_CHECK")) != 0;
    }
    if (!undo || !pieces_ok || pieces_whole || m != pieces_m || mn != pieces_mn || check_every > 0 ||
        getenv("CVS2_STATE_SUMS") != NULL || by <= frame || then_room == NULL) {
        later_put(frame, state_checksum(s));     /* made now: the first, or what the log can't give */
        later_now++;
        return;
    }
    if (!state_undo_changes(page_changed)) {
        pieces_whole = 1;
        later_put(frame, state_checksum(s));
        later_now++;
        return;
    }
    for (i = 0; i < nregions; i++) {
        if (held(i)) {
            memcpy(later_copy + region_off[i], region[i].p, region[i].n);
        }
    }
    sums_units += units.nredo;
    sums_names += names.nredo;
    sums_always += names.nalways;
    /* main RAM's pieces in copied memory, as they are now (the names there are in the shares, from the copy) */
    pieces_update(&units, units.always, units.nalways, m, mn);
    if (later_check) {
        uint32_t* hu = malloc((units.n + 1) * sizeof *hu);
        uint32_t* hn = malloc((names.n + 1) * sizeof *hn);
        uint32_t rs[MAX_REGIONS];
        for (i = 0; i < nregions; i++) {
            const unsigned char* d = (const unsigned char*)region[i].p;
            rs[i] = summed(i) ? hash_less(0, d, d, region[i].n, m, mn) : 0;
        }
        later_whole = hu != NULL && hn != NULL ? sum_of(pieces_sum(&units, hu, m, mn), pieces_sum(&names, hn, m, mn),
                                                        rs) : 0;
        free(hu);
        free(hn);
    }
    later.on = 1;
    later.frame = frame;
    later.by = by;
    later.mark = s->mark;
    later.m = m;
    later.mn = mn;
    memset(later.done, 0, sizeof later.done);
    laters++;
}

uint32_t state_checksum_later(const STATE* s, unsigned frame, unsigned before, unsigned by) {
    uint64_t t = now_ticks();
    uint32_t sum = 0;
    int k;
    if (nmin > 0) {
        return min_later(s, frame, before);
    }
    sums_init();
    /* the one before, finished now if it isn't */
    while (later.on && later.frame == before && !later_step(by)) {
    }
    later_drop();
    for (k = 0; k < LATER_KEPT; k++) {
        if (later_sums[k].set && later_sums[k].frame == before) {
            sum = later_sums[k].sum;
        }
    }
    later_start(s, frame, by);
    later_save_ticks += now_ticks() - t;
    return sum;
}

void state_checksum_step(unsigned frame) {
    uint64_t t = now_ticks(), took;
    if (!later.on || frame <= later.frame) {
        return;
    }
    later_step(frame);
    took = now_ticks() - t;
    later_step_ticks += took;
    later_step_most = took > later_step_most ? took : later_step_most;
    later_steps++;
}

void state_checksum_later_report(void) {
    if (laters > 0) {
        host_log("state: checksums made later: %lu (and %lu made at once), %.3f ms at the save, %.3f ms a step (most "
                 "%.3f) over %lu steps", laters, later_now, ticks_ms(later_save_ticks) / laters,
                 later_steps ? ticks_ms(later_step_ticks) / later_steps : 0.0, ticks_ms(later_step_most), later_steps);
    }
    if (later_check > 0) {
        host_log("state: checksums made later checked against whole ones: %lu, %lu differ", later_checked, later_bad);
    }
}

/* the program's data and main RAM alone (the regions listed first), the game's own memory */
static uint32_t game_hash(const STATE* s) {
    size_t n = 0;
    int i;
    for (i = 0; i < nregions && (strncmp(region[i].name, "program", 7) == 0 || strcmp(region[i].name, "ram") == 0);
         i++) {
        n += kept(i);
    }
    return hash_bytes(0, s->data, n) ^ s->live_hash;
}

/* ---- the checks ---- */

static uint64_t now_ticks(void) {
#ifdef _WIN32
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (uint64_t)t.QuadPart;
#elif defined(__3DS__)
    return svcGetSystemTick();
#elif defined(__PSP__)
    u64 t;
    sceRtcGetCurrentTick(&t);
    return t;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
#endif
}

uint64_t state_ticks(void) {
    return now_ticks();
}

double state_ticks_ms(uint64_t t) {
    return ticks_ms(t);
}

static double ticks_ms(uint64_t t) {
#ifdef _WIN32
    LARGE_INTEGER f;
    QueryPerformanceFrequency(&f);
    return (double)t * 1000.0 / (double)f.QuadPart;
#elif defined(__3DS__)
    return (double)t / (SYSCLOCK_ARM11 / 1000.0);
#elif defined(__PSP__)
    return (double)t / 1000.0;
#else
    return (double)t / 1e6;
#endif
}

typedef struct {
    uint64_t total, most;
    unsigned n;
} TIMES;

static void timed(TIMES* t, uint64_t ticks) {
    t->total += ticks;
    t->most = ticks > t->most ? ticks : t->most;
    t->n++;
}

#define RING_MOST 10

static int test_n = -1;
static int test_ahead;
static STATE* ring[RING_MOST];
static unsigned ring_n = RING_MOST;    /* the test's N + 2: as few states as it needs */
static STATE* scratch;
static HOST_INPUT ring_in[RING_MOST];
static unsigned at;             /* the frames run, the front end's */
static unsigned have;           /* states in the ring that a load may go back to */
static FILE* log_file;
static FILE* map_file;
static FILE* x_file;
static FILE* dirty_file;
static unsigned long checks, fails, stack_fails, barriers;
static TIMES t_save, t_load, t_resim;
static size_t most_size, least_size = (size_t)-1;

/* CVS2_STATE_LOG's first line, and CVS2_STATE_PEER */
static void log_start(void) {
    uint32_t lo, hi;
    unsigned long a, b;
    const char* e = getenv("CVS2_STATE_PEER");
    state_image(&lo, &hi);
    if (log_file != NULL) {
        fprintf(log_file, "# this executable %08X-%08X\n", (unsigned)lo, (unsigned)hi);
    }
    if (e != NULL && sscanf(e, "%lx-%lx", &a, &b) == 2 && a < b) {
        state_peer_image((uint32_t)a, (uint32_t)b);
    }
}

static int dump_on;

int state_test_on(void) {
    if (test_n < 0) {
        const char* e = getenv("CVS2_STATE_TEST");
        test_n = e != NULL ? atoi(e) : 0;
        test_ahead = getenv("CVS2_STATE_TEST_AHEAD") != NULL ? atoi(getenv("CVS2_STATE_TEST_AHEAD")) : 0;
        test_n = test_n > RING_MOST - 2 ? RING_MOST - 2 : test_n;
        ring_n = test_n > 0 ? (unsigned)test_n + 2 : RING_MOST;
        if (getenv("CVS2_STATE_LOG") != NULL) {
            log_file = fopen(getenv("CVS2_STATE_LOG"), "w");
            log_start();
        }
        if (getenv("CVS2_STATE_MAP") != NULL) {
            map_file = fopen(getenv("CVS2_STATE_MAP"), "wb");
        }
        if (getenv("CVS2_STATE_XLOG") != NULL) {
            x_file = fopen(getenv("CVS2_STATE_XLOG"), "wb");
        }
        if (getenv("CVS2_STATE_DIRTY") != NULL) {
            dirty_file = fopen(getenv("CVS2_STATE_DIRTY"), "w");
        }
        dump_on = getenv("CVS2_STATE_DUMP") != NULL;
        if (test_n > 0 || log_file != NULL || map_file != NULL || x_file != NULL || dirty_file != NULL || dump_on) {
            board_state_on();
        } else {
            test_n = 0;
            return 0;
        }
    }
    return test_n > 0 || log_file != NULL || map_file != NULL || x_file != NULL || dirty_file != NULL || dump_on;
}

static int ready(void) {
    int i;
    if (inited) {
        return 1;
    }
    if (!state_init()) {
        return 0;
    }
    for (i = 0; i < ring_n && test_n > 0; i++) {
        ring[i] = state_new();
    }
    if (test_n > 0 || log_file != NULL || map_file != NULL) {
        scratch = state_new();
        if (scratch == NULL || (test_n > 0 && ring[ring_n - 1] == NULL)) {
            host_log("state: no memory for the states");
            test_n = 0;
            return 0;
        }
    }
    if (ring[0] == NULL) {
        ring[0] = scratch;     /* the log needs one */
    }
    return 1;
}

static void save_timed(STATE* s) {
    uint64_t t = now_ticks();
    size_t n;
    state_save(s);
    timed(&t_save, now_ticks() - t);
    n = state_size(s);
    most_size = n > most_size ? n : most_size;
    least_size = n < least_size ? n : least_size;
}

/* the first region and byte where two states differ */
static void report_diff(const STATE* a, const STATE* b, unsigned frame, int back) {
    size_t off = 0;
    int i;
    if (a->live_hash != b->live_hash) {
        if (fails < 40) {
            host_log("state: frame %u, %d back: main RAM differs (the undo log's)", frame, back);
        }
        fails++;
        return;
    }
    for (i = 0; i < nregions; i++) {
        if (region[i].live) {
            continue;
        }
        if (memcmp(a->data + off, b->data + off, region[i].n) != 0) {
            size_t k = 0;
            while (a->data[off + k] == b->data[off + k]) {
                k++;
            }
            if (fails < 40) {
                host_log("state: frame %u, %d back: differs in %s at %p (+%lX): %02X, straight %02X", frame, back,
                         region[i].name, (void*)(region[i].p + k), (unsigned long)k, a->data[off + k],
                         b->data[off + k]);
            }
            fails++;
            return;
        }
        off += region[i].n;
    }
}

void state_test_before(HOST_INPUT* in, int poked) {
    if (!state_test_on() || !board_waited() || !ready()) {
        return;
    }
    if (test_n > 0) {
        if (have == 0 || poked) {
            save_timed(ring[at % ring_n]);
            have = 1;
        }
        ring_in[at % ring_n] = *in;
    }
}

static void map_frame(void);
static void x_frame(void);

/* the state's pieces that changed since the last frame, found and copied as a delta save would; the regions' sums
   for ram, the program's data, and the host's (the sound's apart) */
static void dirty_frame(void) {
    static STATE* last;
    unsigned n[4][3];
    unsigned char* at;
    uint64_t t;
    int i, k;
    if (last == NULL) {
        last = state_new();
        if (last == NULL) {
            fclose(dirty_file);
            dirty_file = NULL;
            return;
        }
        state_save(last);
        return;
    }
    memset(n, 0, sizeof n);
    t = now_ticks();
    at = last->data;
    for (i = 0; i < nregions; i++) {
        const char* name = region[i].name;
        int kind = strcmp(name, "ram") == 0 ? 0 : strncmp(name, "program", 7) == 0 ? 1
                   : strncmp(name, "sound", 5) == 0 ? 3 : 2;
        uintptr_t p = (uintptr_t)region[i].p, end = p + region[i].n, last_unit[3] = { 0, 0, 0 };
        while (p < end) {
            uintptr_t next = (p | 255) + 1;
            size_t len = (next < end ? next : end) - p;
            if (memcmp((const void*)p, at, len) != 0) {
                memcpy(at, (const void*)p, len);
                for (k = 0; k < 3; k++) {
                    uintptr_t u = (p >> (8 + 2 * k)) + 1;
                    if (u != last_unit[k]) {
                        last_unit[k] = u;
                        n[kind][k]++;
                    }
                }
            }
            at += len;
            p += len;
        }
    }
    t = now_ticks() - t;
    fprintf(dirty_file, "%u %u %u %u %u %u %u %u %u %u %u %u %u %.3f\n", host_frame(), n[0][0], n[0][1], n[0][2],
            n[1][0], n[1][1], n[1][2], n[2][0], n[2][1], n[2][2], n[3][0], n[3][1], n[3][2], ticks_ms(t));
}

void state_dump(unsigned frame) {
    const char* e = getenv("CVS2_STATE_DUMP");
    char name[256];
    FILE* f;
    FILE* t;
    int i;
    while (e != NULL && strtoul(e, NULL, 10) != frame) {
        e = strchr(e, ',');
        e = e != NULL ? e + 1 : NULL;
    }
    if (e == NULL) {
        return;
    }
    const char* dir = getenv("CVS2_STATE_DIR") != NULL ? getenv("CVS2_STATE_DIR") : "";
    snprintf(name, sizeof name, "%sstate_%u.bin", dir, frame);
    f = fopen(name, "wb");
    snprintf(name, sizeof name, "%sstate_%u.txt", dir, frame);
    t = fopen(name, "w");
    for (i = 0; f != NULL && t != NULL && i < nregions; i++) {
        fprintf(t, "%p %lu %s\n", (void*)region[i].p, (unsigned long)region[i].n, region[i].name);
        fwrite(region[i].p, 1, region[i].n, f);
    }
    if (f != NULL) {
        fclose(f);
    }
    if (t != NULL) {
        fclose(t);
    }
}

void state_test_after(HOST_INPUT* in) {
    unsigned back, k, from;
    uint64_t t;
    if (!state_test_on() || !inited) {
        return;
    }
    at++;
    if (test_n > 0 && ring[0] != NULL) {
        STATE* straight = ring[at % ring_n];
        HOST_INPUT now = *in;
        save_timed(straight);
        have = have < ring_n - 1 ? have + 1 : ring_n - 1;
        if (state_stops()) {
            barriers++;
            have = 1;
        }
        back = 1 + at % (unsigned)test_n;
        if (back < have) {
            from = at - back;
            board_resim = 1;
            for (k = 0; k < (unsigned)test_ahead; k++) {
                naomi_run_frame();
            }
            t = now_ticks();
            if (!state_load(ring[from % ring_n])) {
                abort();
            }
            timed(&t_load, now_ticks() - t);
            board_resim = 1;
            for (k = from; k < at; k++) {
                *in = ring_in[k % ring_n];
                t = now_ticks();
                naomi_run_frame();
                timed(&t_resim, now_ticks() - t);
                /* the undo log's marks after the load are gone: the frames run again are saved again */
                if (undo && k + 1 < at) {
                    state_save(ring[(k + 1) % ring_n]);
                }
            }
            board_resim = 0;
            *in = now;
            state_save(scratch);
            checks++;
            if (memcmp(scratch->data, straight->data, fixed_bytes) != 0 || scratch->live_hash != straight->live_hash) {
                report_diff(scratch, straight, at, (int)back);
            } else if (scratch->stack != straight->stack ||
                       memcmp(scratch->data + fixed_bytes, straight->data + fixed_bytes, scratch->stack) != 0) {
                stack_fails++;
            }
            if (undo) {
                /* the straight one's mark is gone with the load: the one just saved takes its place */
                ring[at % ring_n] = scratch;
                scratch = straight;
            }
        }
    }
    if (log_file != NULL) {
        STATE* s = test_n > 0 ? ring[at % ring_n] : scratch;
        if (test_n == 0) {
            state_save(s);
        }
        fprintf(log_file, "%u %u %08X %lu %08X %08X %08X\n", at, host_frame(), (unsigned)state_hash(s),
                (unsigned long)host_fills, (unsigned)hash_bytes(0, s->data + fixed_bytes, s->stack),
                (unsigned)game_hash(s), (unsigned)state_checksum(s));
    }
    if (map_file != NULL) {
        map_frame();
    }
    if (dump_on) {
        state_dump(at);
    }
    if (dirty_file != NULL) {
        dirty_frame();
    }
    if (x_file != NULL) {
        x_frame();
    }
    state_barrier = 0;
}

/* the undo log's counts: a mark's and a load's time in it, its faults and its hot pages */
void state_undo_report(void) {
    STATE_UNDO_STATS u;
    if (cells_loads > 0) {
        host_log("state: %lu loads kept the texture cells' table, %lu cells in all it would have got wrong",
                 cells_loads, cells_stale);
    }
    if (!undo) {
        return;
    }
    state_undo_stats(&u);
    state_checksum_later_report();
    host_log("state: undo log: %lu marks, %.3f ms each; %.2f faults and %.2f hot pages copied a mark "
             "(hot now %u, most %u; %lu made hot, %lu cold again); %lu protects at marks for %lu pages (%lu in all); "
             "%lu loads, %.3f ms and %.1f pages each; most pages a mark %lu, %lu out of room",
             u.marks, u.marks ? ticks_ms(mark_ticks) / u.marks : 0.0, u.marks ? (double)u.faults / u.marks : 0.0,
             u.marks ? (double)u.hot_copies / u.marks : 0.0, u.hot, u.hot_most, u.promoted, u.demoted, u.mark_protects,
             u.protect_pages, u.protects, u.loads, u.loads ? ticks_ms(back_ticks) / u.loads : 0.0,
             u.loads ? (double)u.load_pages / u.loads : 0.0,
             (unsigned long)u.pages_most, u.lost);
    if (ahead.made > 0) {
        host_log("state: marks made ahead of their saves: %lu, %lu used (%lu checked)", ahead.made, ahead.used,
                 ahead.checked);
    }
    if (u.compares > 0) {
        host_log("state: undo compare: %lu (marks and loads), %.3f ms each over %lu KB; %.2f pages changed each", u.compares,
                 ticks_ms(u.compare_ticks) / u.compares, (unsigned long)(u.compare_bytes >> 10),
                 (double)u.compare_pages / u.compares);
    }
}

void state_test_report(void) {
    if (!inited || test_n < 0) {
        return;
    }
    if (log_file != NULL) {
        fclose(log_file);
    }
    if (x_file != NULL) {
        fclose(x_file);
        x_file = NULL;
    }
    if (map_file != NULL) {
        fclose(map_file);
    }
    if (dirty_file != NULL) {
        fclose(dirty_file);
        dirty_file = NULL;
    }
    if (test_n > 0) {
        host_log("state: %lu round trips of 1 to %d frames (%d run on first), %lu differ, %lu differ in the stack alone; "
                 "%lu frames with disc requests not gone back past", checks, test_n, test_ahead, fails, stack_fails,
                 barriers);
    }
    if (t_save.n > 0) {
        host_log("state: %lu to %lu KB; save %.3f ms (most %.3f), load %.3f ms (most %.3f), a frame run again %.3f ms "
                 "(most %.3f, %u)",
                 (unsigned long)(least_size >> 10), (unsigned long)(most_size >> 10),
                 ticks_ms(t_save.total) / t_save.n, ticks_ms(t_save.most),
                 t_load.n ? ticks_ms(t_load.total) / t_load.n : 0.0, ticks_ms(t_load.most),
                 t_resim.n ? ticks_ms(t_resim.total) / t_resim.n : 0.0, ticks_ms(t_resim.most), t_resim.n);
    }
    if (check_every > 0) {
        host_log("state: %u checksums made whole too, %u of them differ", checks_made, checks_bad);
    }
    if (sums_made > 0) {
        host_log("state: a checksum hashed %.1f RAM pieces and %.1f names' again, %.1f KB, %.1f KB of it the %lu "
                 "names' hashed each time", (double)sums_units / sums_made, (double)sums_names / sums_made,
                 (double)sums_bytes / sums_made / 1024, (double)sums_always_bytes / sums_made / 1024,
                 sums_always / sums_made);
    }
    state_undo_report();
}

/* ---- the map: each frame, a bit for each block of main RAM (64 KB) and each piece of the data (256 bytes) that
   changed; the file starts with the places of the program's and the host's data ---- */

extern char host_span_data_begin[], host_span_data_end[], host_span_bss_begin[], host_span_bss_end[];

#define RAM_BLOCK 65536u
#define DATA_PIECE 256u

typedef struct {
    char* p;
    size_t n;
    uint32_t* last;
    unsigned char* bits;
} MAPPED;

static MAPPED mapped[5];

static void map_area(MAPPED* m, char* p, size_t n, size_t piece) {
    size_t i, pieces = (n + piece - 1) / piece;
    memset(m->bits, 0, (pieces + 7) / 8);
    for (i = 0; i < pieces; i++) {
        size_t len = i + 1 < pieces ? piece : n - i * piece;
        uint32_t h = hash_bytes(0, (const unsigned char*)p + i * piece, len);
        if (h != m->last[i]) {
            m->last[i] = h;
            m->bits[i / 8] |= (unsigned char)(1u << (i % 8));
        }
    }
    fwrite(m->bits, 1, (pieces + 7) / 8, map_file);
}

static void map_frame(void) {
    static size_t piece[5] = { RAM_BLOCK, DATA_PIECE, DATA_PIECE, DATA_PIECE, DATA_PIECE };
    static int started;
    const HOST_PROGRAM* p = board_program();
    uint32_t head[2];
    int i;
    if (!started) {
        const char* e = getenv("CVS2_STATE_MAP_BLOCK");
        char* where[5] = { HOST_RAM(SH4_RAM_BASE), p->span.data, p->span.bss, host_span_data_begin,
                           host_span_bss_begin };
        size_t n[5] = { host_ram_size, (size_t)(p->span.data_end - p->span.data),
                        (size_t)(p->span.bss_end - p->span.bss), (size_t)(host_span_data_end - host_span_data_begin),
                        (size_t)(host_span_bss_end - host_span_bss_begin) };
        piece[0] = e != NULL && atoi(e) >= 256 ? (size_t)atoi(e) : RAM_BLOCK;
        fwrite("SMAP", 4, 1, map_file);
        for (i = 0; i < 5; i++) {
            size_t pieces = (n[i] + piece[i] - 1) / piece[i];
            uint32_t w[3] = { (uint32_t)(uintptr_t)where[i], (uint32_t)n[i], (uint32_t)piece[i] };
            fwrite(w, 4, 3, map_file);
            mapped[i].p = where[i];
            mapped[i].n = n[i];
            mapped[i].last = calloc(pieces, 4);
            mapped[i].bits = calloc((pieces + 7) / 8, 1);
        }
        started = 1;
    }
    head[0] = at;
    head[1] = host_fills;
    fwrite(head, 4, 2, map_file);
    for (i = 0; i < 5; i++) {
        map_area(&mapped[i], mapped[i].p, mapped[i].n, piece[i]);
    }
}

/* ---- the hosts compared: each of the program's names in .data and .bss and each 64 KB of main RAM (CVS2_STATE_XRAM=n:
   a nth of them each frame, in turn), hashed with each word that points into main RAM made its SH-4 address and each
   that points into a name or a string made its number and the offset in it. The table (CVS2_STATE_XSYMS, from
   state_x.py syms) has the names hashed ("d|b OFFSET SIZE ID NAME", in the span), the rest pointed at ("t DELTA SIZE
   ID", from the span's data) and the other host's ("o ADDRESS SIZE ID"): a number that is no pointer here but would
   be one there is made that one's number, as the other host makes it, so that the two agree ---- */

typedef struct {
    uintptr_t at;
    uint32_t size, id;
    const unsigned char* text;  /* a string's: hashed from where the pointer points */
} XSYM;

typedef struct {
    XSYM* t;
    unsigned n, most;
    uintptr_t lo, hi;
} XSET;

static XSYM* xsyms;         /* the names hashed, in the file's order */
static unsigned nx, x_ram_every;
static XSET x_own, x_other;

static int by_at(const void* a, const void* b) {
    const XSYM* x = a;
    const XSYM* y = b;
    return x->at < y->at ? -1 : x->at > y->at;
}

static void xset_add(XSET* s, uintptr_t at, uint32_t size, uint32_t id, const unsigned char* text) {
    if (s->n == s->most) {
        s->most = s->most ? s->most * 2 : 4096;
        s->t = realloc(s->t, s->most * sizeof *s->t);
    }
    s->t[s->n].at = at;
    s->t[s->n].size = size;
    s->t[s->n].id = id;
    s->t[s->n].text = text;
    s->n++;
}

static void xset_sort(XSET* s) {
    if (s->n == 0) {
        return;
    }
    qsort(s->t, s->n, sizeof *s->t, by_at);
    s->lo = s->t[0].at;
    s->hi = s->t[s->n - 1].at + s->t[s->n - 1].size;
}

static int xset_find(const XSET* s, uint32_t w, uint32_t* out) {
    unsigned lo = 0, hi = s->n;
    if (w < s->lo || w >= s->hi) {
        return 0;
    }
    while (hi - lo > 1) {
        unsigned mid = (lo + hi) / 2;
        if (s->t[mid].at <= w) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    if (w >= s->t[lo].at && w - s->t[lo].at < s->t[lo].size) {
        const XSYM* t = &s->t[lo];
        uint32_t off = (uint32_t)(w - t->at);
        if (t->text != NULL) {
            uint32_t h = 2166136261u;
            for (; off < t->size && t->text[off] != 0; off++) {
                h = (h ^ t->text[off]) * 16777619u;
            }
            *out = 0xC0000000u ^ h;
        } else {
            /* a routine's (2 bytes: ARM's Thumb ones are pointed at + 1) is its number alone */
            *out = 0xE0000000u ^ (t->id * 2654435761u) ^ (t->size <= 2 ? 0 : off);
        }
        return 1;
    }
    return 0;
}

static uint32_t canon(uint32_t w) {
    uint32_t c;
    if (w - NAOMI_RAM_BASE < host_ram_size) {
        return w - NAOMI_RAM_BASE + SH4_RAM_BASE;
    }
    if (xset_find(&x_own, w, &c) || xset_find(&x_other, w, &c)) {
        return c;
    }
    return w;
}

/* two hashes: with the pointers made the same, and with only main RAM's (a number that both hosts would take for
   a pointer, each its own, is kept by the second) */
static void canon_hash(const unsigned char* p, size_t n, uint32_t out[3]) {
    uint32_t h = 2166136261u, r = 2166136261u, b = 2166136261u;
    size_t i = 0;
    for (; i + 4 <= n; i += 4) {
        uint32_t w;
        memcpy(&w, p + i, 4);
        h = (h ^ canon(w)) * 16777619u;
        r = (r ^ (w - NAOMI_RAM_BASE < host_ram_size ? w - NAOMI_RAM_BASE + SH4_RAM_BASE : w)) * 16777619u;
        b = (b ^ w) * 16777619u;
    }
    for (; i < n; i++) {
        h = (h ^ p[i]) * 16777619u;
        r = (r ^ p[i]) * 16777619u;
        b = (b ^ p[i]) * 16777619u;
    }
    out[0] = h;
    out[1] = r;
    out[2] = b;
}

static int x_load(void) {
    const HOST_PROGRAM* p = board_program();
    FILE* f = getenv("CVS2_STATE_XSYMS") != NULL ? fopen(getenv("CVS2_STATE_XSYMS"), "r") : NULL;
    static char line[1024];
    unsigned most = 0;
    const char* e = getenv("CVS2_STATE_XRAM");
    x_ram_every = e != NULL && atoi(e) > 0 ? (unsigned)atoi(e) : 1;
    if (f == NULL || fgets(line, sizeof line, f) == NULL || strncmp(line, "xsyms 3", 7) != 0) {
        host_log("state: no CVS2_STATE_XSYMS");
        if (f != NULL) {
            fclose(f);
        }
        return 0;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        char kind;
        unsigned long place, size, id;
        uintptr_t at;
        if (line[0] == 'q') {
            /* the other host's string, its bytes in hex */
            unsigned char* text;
            const char* h;
            unsigned i;
            if (sscanf(line, "q %lx %lx", &place, &size) != 2 || (h = strrchr(line, ' ')) == NULL ||
                (text = calloc(size + 1, 1)) == NULL) {
                continue;
            }
            for (i = 0, h++; i < size && h[0] > ' ' && h[1] > ' '; i++, h += 2) {
                unsigned v;
                sscanf(h, "%2x", &v);
                text[i] = (unsigned char)v;
            }
            xset_add(&x_other, (uintptr_t)place, (uint32_t)size, 0, text);
            continue;
        }
        if (sscanf(line, "%c %lx %lx %lx", &kind, &place, &size, &id) != 4) {
            continue;
        }
        if (kind == 'o') {
            xset_add(&x_other, (uintptr_t)place, (uint32_t)size, (uint32_t)id, NULL);
            continue;
        }
        at = kind == 'b' ? (uintptr_t)p->span.bss + place : (uintptr_t)p->span.data + (uint32_t)place;
        xset_add(&x_own, at, (uint32_t)size, (uint32_t)id, kind == 's' ? (const unsigned char*)at : NULL);
        if (kind == 'd' || kind == 'b') {
            if (nx == most) {
                most = most ? most * 2 : 4096;
                xsyms = realloc(xsyms, most * sizeof *xsyms);
            }
            xsyms[nx++] = x_own.t[x_own.n - 1];
        }
    }
    fclose(f);
    xset_sort(&x_own);
    xset_sort(&x_other);
    host_log("state: %u names compared each frame, %u places here and %u there pointed at, a %uth of main RAM a frame "
             "(CVS2_STATE_XLOG)", nx, x_own.n, x_other.n, x_ram_every);
    return nx > 0;
}

static void x_frame(void) {
    uint32_t head[3];
    unsigned i;
    if (xsyms == NULL && !x_load()) {
        fclose(x_file);
        x_file = NULL;
        return;
    }
    head[0] = at;
    head[1] = nx;
    head[2] = host_ram_size / RAM_BLOCK;
    fwrite(head, 4, 3, x_file);
    for (i = 0; i < nx; i++) {
        uint32_t h[3];
        canon_hash((const unsigned char*)xsyms[i].at, xsyms[i].size, h);
        fwrite(h, 4, 3, x_file);
    }
    for (i = 0; i < head[2]; i++) {
        uint32_t h[3] = { 0, 0, 0 };
        if (i % x_ram_every == at % x_ram_every) {
            canon_hash((const unsigned char*)HOST_RAM(SH4_RAM_BASE) + (size_t)i * RAM_BLOCK, RAM_BLOCK, h);
        }
        fwrite(h, 4, 3, x_file);
    }
    if (at % 64 == 0) {
        fflush(x_file);
    }
}
