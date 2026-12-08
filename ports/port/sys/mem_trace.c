/*
 * mem_trace.c  Every read and write the game makes, for working out the smallest state rollback needs
 * (CVS2_MTRACE builds). The game's code and the port's layers are compiled with the thread sanitizer's calls,
 * one for every access, which land here. Where a call comes from says whether it's the game's or the port's.
 *
 * Each byte of main RAM, the program's data and the port's data gets a flags byte. A byte read before anything
 * wrote it in the same frame is live: its value came from an earlier frame. A byte that's live and also changes
 * during play is state. A frame that read a file is a barrier: rollback never goes back past one, so writes made
 * in one don't count as changes.
 *
 * Writes the calls can't see (the kernel's, or uncompiled code's) are found by comparing each frame with a copy.
 *
 *   CVS2_MTRACE=DIR    where the flags go at exit (mtrace.txt lists the regions, mtrace_N.bin holds their flags)
 *   CVS2_MTRACE_FROM=N the first frame counted (default 1)
 *   CVS2_MTRACE_GAME=LO-HI,...  the game's code, as hex offsets from mtrace_frame (port/tools/mtrace.py game)
 */

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "naomi_host.h"
#include "naomi_state.h"
#include "mem_trace.h"

#ifdef _WIN32
#include <intrin.h>
#endif

#define WF 0x01        /* written this frame */
#define LIVE_G 0x02    /* read before written in a frame, by the game */
#define LIVE_H 0x04    /* the same, by the port */
#define WNB 0x08       /* written in a frame that isn't a barrier */
#define CHNB 0x10      /* changed over a frame that isn't a barrier (by any writer, seen or not) */
#define WANY 0x20      /* written at all */
#define RANY 0x40      /* read at all */
#define WB 0x80        /* written in a barrier frame */

#define BLOCK 4096u

/* a second byte for each byte: what the game's drawing (GameTrans, SysTrans2: CVS2_GAMEZ builds) did with it */
#define P_DW 0x01       /* written while drawing */
#define P_DR 0x02       /* read while drawing */
#define P_LR 0x04       /* read outside the drawing */
#define P_DLIVE 0x08    /* read while drawing before anything wrote it that frame */
#define P_LLIVE 0x10    /* read outside the drawing before anything wrote it that frame */
#define P_GR 0x20       /* read outside the drawing by the game's code */
#define P_GLIVE 0x40    /* and before anything wrote it that frame */
#ifdef CVS2_GAMEZ
extern int gamez_drawing;
#else
static const int gamez_drawing = 0;
#endif

/* the C library's own, past the link's wraps: the trace's own copies aren't the game's */
void* __real_memcpy(void* d, const void* s, size_t n);
int __real_memcmp(const void* a, const void* b, size_t n);
#define MAX_REGIONS 8
#define MAX_NAMED 256

typedef struct {
    char* lo;
    char* hi;
    unsigned char* sh;      /* a flags byte for each byte */
    unsigned char* ph;      /* and the drawing's */
    unsigned char* copy;    /* last frame's bytes, to find writes the calls don't see */
    unsigned char* dirty;   /* a byte for each block written this frame */
    const char* name;
} REGION;

typedef struct {
    const char* p;
    size_t n;
    const char* name;
} NAMED;

static REGION reg[MAX_REGIONS];
static int nreg, on, inited;
static NAMED named[MAX_NAMED];
static int nnamed;
static unsigned frame, from = 1;
static unsigned long frames_barrier;
static struct {
    uintptr_t lo, hi;
} game[8];      /* the game's code, to tell its calls from the port's */
static int ngame;
static uintptr_t watch_at;      /* CVS2_MTRACE_WATCH: each access to this byte logged with its caller */
static int watch_left = 200;
#ifdef _WIN32
static unsigned long thread;
#endif

extern char host_span_data_begin[], host_span_data_end[], host_span_bss_begin[], host_span_bss_end[];

static void region(void* lo, void* hi, const char* name) {
    REGION* r;
    size_t n = (size_t)((char*)hi - (char*)lo);
    int i;
    if (n == 0 || nreg == MAX_REGIONS) {
        return;
    }
    for (i = 0; i < nreg; i++) {
        if ((char*)lo < reg[i].hi && (char*)hi > reg[i].lo) {
            host_log("mtrace: %s overlaps %s, left out", name, reg[i].name);
            return;
        }
    }
    r = &reg[nreg++];
    r->lo = lo, r->hi = hi, r->name = name;
    r->sh = calloc(n, 1);
    r->ph = calloc(n, 1);
    r->copy = malloc(n);
    r->dirty = calloc(n / BLOCK + 1, 1);
    if (r->sh == NULL || r->ph == NULL || r->copy == NULL || r->dirty == NULL) {
        host_log("mtrace: no memory for %s", name);
        abort();
    }
    __real_memcpy(r->copy, lo, n);
    host_log("mtrace: %s, %lu KB", name, (unsigned long)(n >> 10));
}

static void add_named(void* p, size_t n, const char* name) {
    if (nnamed < MAX_NAMED) {
        named[nnamed].p = p, named[nnamed].n = n, named[nnamed].name = name;
        nnamed++;
    }
}

static void init(void) {
    const HOST_PROGRAM* p = board_program();
    const char* e = getenv("CVS2_MTRACE_FROM");
    inited = 1;
    if (getenv("CVS2_MTRACE") == NULL || p == NULL) {
        return;
    }
    from = e != NULL ? (unsigned)atoi(e) : 1;
    e = getenv("CVS2_MTRACE_WATCH");
    watch_at = e != NULL ? (uintptr_t)strtoul(e, NULL, 16) : 0;
    e = getenv("CVS2_MTRACE_GAME");
    while (e != NULL && *e != 0 && ngame < 8) {
        unsigned long lo, hi;
        if (sscanf(e, "%lx-%lx", &lo, &hi) == 2) {
            game[ngame].lo = (uintptr_t)mtrace_frame + lo;
            game[ngame].hi = (uintptr_t)mtrace_frame + hi;
            ngame++;
        }
        e = strchr(e, ',');
        e = e != NULL ? e + 1 : NULL;
    }
    if (ngame == 0) {
        host_log("mtrace: no CVS2_MTRACE_GAME, so every read counts as the port's");
    }
    region(HOST_RAM(SH4_RAM_BASE), (char*)HOST_RAM(SH4_RAM_BASE) + host_ram_size, "ram");
    region(p->span.data, p->span.data_end, "program data");
    region(p->span.bss, p->span.bss_end, "program bss");
    region(host_span_data_begin, host_span_data_end, "port data");
    region(host_span_bss_begin, host_span_bss_end, "port bss");
    /* the regions the state keeps today, by name, for the report */
    board_state(add_named);
    nla_state(add_named);
    nl_state(add_named);
    snd_state(add_named);
    if (state_program != NULL) {
        state_program(add_named);
    }
#ifdef _WIN32
    thread = __readfsdword(0x24);
#endif
    atexit(mtrace_report);
    on = 1;
}

static inline REGION* find(const char* a) {
    static REGION* last;
    int i;
    if (last != NULL && a >= last->lo && a < last->hi) {
        return last;
    }
    for (i = 0; i < nreg; i++) {
        if (a >= reg[i].lo && a < reg[i].hi) {
            return last = &reg[i];
        }
    }
    return NULL;
}

static inline int here(void) {
#ifdef _WIN32
    return on && __readfsdword(0x24) == thread;
#else
    return on;
#endif
}

static void watched(const void* p, size_t n, const char* what, uintptr_t ret) {
    if (watch_at != 0 && watch_left > 0 && watch_at >= (uintptr_t)p && watch_at < (uintptr_t)p + n) {
        watch_left--;
        host_log("mtrace: frame %u %s %p (%lu) from %p%s", frame, what, p, (unsigned long)n, (void*)ret,
                 gamez_drawing ? ", drawing" : "");
    }
}

static void reads(const void* p, size_t n, int game) {
    const char* a = p;
    const char* end = a + n;
    while (a < end) {
        REGION* r = find(a);
        const char* stop;
        if (r == NULL) {
            a++;
            continue;
        }
        stop = end < r->hi ? end : r->hi;
        for (; a < stop; a++) {
            unsigned char* f = &r->sh[a - r->lo];
            int first = !(*f & WF) && frame >= from;
            if (first) {
                *f |= game ? LIVE_G : LIVE_H;
            }
            *f |= RANY;
            if (frame >= from) {
                r->ph[a - r->lo] |= gamez_drawing ? P_DR | (first ? P_DLIVE : 0)
                                                  : P_LR | (first ? P_LLIVE : 0) | (game ? P_GR | (first ? P_GLIVE : 0) : 0);
            }
        }
    }
}

static void writes(const void* p, size_t n) {
    const char* a = p;
    const char* end = a + n;
    while (a < end) {
        REGION* r = find(a);
        const char* stop;
        if (r == NULL) {
            a++;
            continue;
        }
        stop = end < r->hi ? end : r->hi;
        r->dirty[(a - r->lo) / BLOCK] = 1;
        r->dirty[(stop - 1 - r->lo) / BLOCK] = 1;
        for (; a < stop; a++) {
            r->sh[a - r->lo] |= WF | WANY;
            if (gamez_drawing && frame >= from) {
                r->ph[a - r->lo] |= P_DW;
            }
        }
    }
}

static int from_game(uintptr_t ret) {
    int i;
    for (i = 0; i < ngame; i++) {
        if (ret >= game[i].lo && ret < game[i].hi) {
            return 1;
        }
    }
    return 0;
}

/* the frame just run is over: its writes noted as barrier or not, and any write the calls missed found */
void mtrace_frame(void) {
    int i, barrier;
    if (!inited) {
        init();
    }
    if (!on) {
        return;
    }
    barrier = state_barrier != 0;
    state_barrier = 0;
    frames_barrier += barrier;
    for (i = 0; i < nreg; i++) {
        REGION* r = &reg[i];
        size_t n = (size_t)(r->hi - r->lo), b, nb = (n + BLOCK - 1) / BLOCK;
        int counted = frame >= from;
        for (b = 0; b < nb; b++) {
            size_t lo = b * BLOCK, hi = lo + BLOCK < n ? lo + BLOCK : n, k;
            int changed = __real_memcmp(r->copy + lo, r->lo + lo, hi - lo) != 0;
            if (r->dirty[b]) {
                for (k = lo; k < hi; k++) {
                    if (r->sh[k] & WF) {
                        r->sh[k] = (unsigned char)((r->sh[k] & ~WF) | (!counted ? 0 : barrier ? WB : WNB));
                    }
                }
                r->dirty[b] = 0;
            }
            if (changed) {
                for (k = lo; k < hi; k++) {
                    if (r->copy[k] != (unsigned char)r->lo[k]) {
                        if (counted && !barrier) {
                            r->sh[k] |= CHNB;
                        }
                        r->copy[k] = (unsigned char)r->lo[k];
                    }
                }
            }
        }
    }
    frame++;
}

void mtrace_report(void) {
    const char* dir = getenv("CVS2_MTRACE");
    char path[512];
    FILE* f;
    int i;
    if (!on) {
        return;
    }
    on = 0;
    snprintf(path, sizeof path, "%s/mtrace.txt", dir);
    f = fopen(path, "w");
    if (f == NULL) {
        host_log("mtrace: can't write %s", path);
        return;
    }
    fprintf(f, "frames %u from %u barrier %lu\n", frame, from, frames_barrier);
    for (i = 0; i < nreg; i++) {
        FILE* b;
        size_t n = (size_t)(reg[i].hi - reg[i].lo), k, live = 0, state = 0;
        for (k = 0; k < n; k++) {
            unsigned char x = reg[i].sh[k];
            live += (x & (LIVE_G | LIVE_H)) != 0;
            state += (x & (LIVE_G | LIVE_H)) && (x & (WNB | CHNB));
        }
        fprintf(f, "region %d %p %lu %s\n", i, (void*)reg[i].lo, (unsigned long)n, reg[i].name);
        host_log("mtrace: %s: %lu KB, %lu bytes live, %lu of them change", reg[i].name, (unsigned long)(n >> 10),
                 (unsigned long)live, (unsigned long)state);
        snprintf(path, sizeof path, "%s/mtrace_%d.bin", dir, i);
        b = fopen(path, "wb");
        if (b != NULL) {
            fwrite(reg[i].sh, 1, n, b);
            fclose(b);
        }
        snprintf(path, sizeof path, "%s/mtrace_ph_%d.bin", dir, i);
        b = fopen(path, "wb");
        if (b != NULL) {
            fwrite(reg[i].ph, 1, n, b);
            fclose(b);
        }
    }
    for (i = 0; i < nnamed; i++) {
        fprintf(f, "named %p %lu %s\n", (const void*)named[i].p, (unsigned long)named[i].n, named[i].name);
    }
    fclose(f);
}

/* ---- the thread sanitizer's calls ---- */

#define RET ((uintptr_t)__builtin_return_address(0))
#define ACCESS(N) \
    void __tsan_read##N(void* p) { if (here()) { watched(p, N, "read", RET); reads(p, N, from_game(RET)); } } \
    void __tsan_write##N(void* p) { if (here()) { watched(p, N, "write", RET); writes(p, N); } } \
    void __tsan_unaligned_read##N(void* p) { if (here()) reads(p, N, from_game(RET)); } \
    void __tsan_unaligned_write##N(void* p) { if (here()) writes(p, N); } \
    void __tsan_volatile_read##N(void* p) { if (here()) reads(p, N, from_game(RET)); } \
    void __tsan_volatile_write##N(void* p) { if (here()) writes(p, N); }

ACCESS(1) ACCESS(2) ACCESS(4) ACCESS(8) ACCESS(16)

void __tsan_read_range(void* p, size_t n) {
    if (here()) {
        reads(p, n, from_game(RET));
    }
}
void __tsan_write_range(void* p, size_t n) {
    if (here()) {
        writes(p, n);
    }
}
void __tsan_init(void) {
}
void __tsan_func_entry(void* p) {
    (void)p;
}
void __tsan_func_exit(void) {
}

/* the port's few atomics (the sound's counters), done as asked */
int __tsan_atomic32_load(const volatile int* a, int mo) {
    (void)mo;
    return __atomic_load_n(a, __ATOMIC_SEQ_CST);
}
int __tsan_atomic32_fetch_add(volatile int* a, int v, int mo) {
    (void)mo;
    return __atomic_fetch_add(a, v, __ATOMIC_SEQ_CST);
}
int __tsan_atomic32_fetch_sub(volatile int* a, int v, int mo) {
    (void)mo;
    return __atomic_fetch_sub(a, v, __ATOMIC_SEQ_CST);
}

/* ---- the C library's copies, which the calls don't cover (the link wraps them) ---- */

void* __real_memcpy(void* d, const void* s, size_t n);
void* __real_memmove(void* d, const void* s, size_t n);
void* __real_memset(void* d, int c, size_t n);
int __real_memcmp(const void* a, const void* b, size_t n);
char* __real_strcpy(char* d, const char* s);
char* __real_strncpy(char* d, const char* s, size_t n);
char* __real_strcat(char* d, const char* s);
int __real_strcmp(const char* a, const char* b);
int __real_strncmp(const char* a, const char* b, size_t n);
size_t __real_strlen(const char* s);
int __real_vsprintf(char* d, const char* f, va_list ap);

void* __wrap_memcpy(void* d, const void* s, size_t n) {
    if (here()) {
        reads(s, n, from_game(RET));
        writes(d, n);
    }
    return __real_memcpy(d, s, n);
}
void* __wrap_memmove(void* d, const void* s, size_t n) {
    if (here()) {
        reads(s, n, from_game(RET));
        writes(d, n);
    }
    return __real_memmove(d, s, n);
}
void* __wrap_memset(void* d, int c, size_t n) {
    if (here()) {
        writes(d, n);
    }
    return __real_memset(d, c, n);
}
int __wrap_memcmp(const void* a, const void* b, size_t n) {
    if (here()) {
        reads(a, n, from_game(RET));
        reads(b, n, from_game(RET));
    }
    return __real_memcmp(a, b, n);
}
char* __wrap_strcpy(char* d, const char* s) {
    if (here()) {
        size_t n = __real_strlen(s) + 1;
        reads(s, n, from_game(RET));
        writes(d, n);
    }
    return __real_strcpy(d, s);
}
char* __wrap_strncpy(char* d, const char* s, size_t n) {
    if (here()) {
        size_t k = __real_strlen(s);
        reads(s, k < n ? k + 1 : n, from_game(RET));
        writes(d, n);
    }
    return __real_strncpy(d, s, n);
}
char* __wrap_strcat(char* d, const char* s) {
    if (here()) {
        size_t a = __real_strlen(d), b = __real_strlen(s) + 1;
        reads(d, a, from_game(RET));
        reads(s, b, from_game(RET));
        writes(d + a, b);
    }
    return __real_strcat(d, s);
}
int __wrap_strcmp(const char* a, const char* b) {
    if (here()) {
        reads(a, __real_strlen(a) + 1, from_game(RET));
        reads(b, __real_strlen(b) + 1, from_game(RET));
    }
    return __real_strcmp(a, b);
}
int __wrap_strncmp(const char* a, const char* b, size_t n) {
    if (here()) {
        size_t x = __real_strlen(a) + 1, y = __real_strlen(b) + 1;
        reads(a, x < n ? x : n, from_game(RET));
        reads(b, y < n ? y : n, from_game(RET));
    }
    return __real_strncmp(a, b, n);
}
size_t __wrap_strlen(const char* s) {
    size_t n = __real_strlen(s);
    if (here()) {
        reads(s, n + 1, from_game(RET));
    }
    return n;
}
int __wrap_sprintf(char* d, const char* f, ...) {
    va_list ap;
    int n;
    va_start(ap, f);
    n = __real_vsprintf(d, f, ap);
    va_end(ap);
    if (here() && n >= 0) {
        writes(d, (size_t)n + 1);
    }
    return n;
}
int __wrap_vsprintf(char* d, const char* f, va_list ap) {
    int n = __real_vsprintf(d, f, ap);
    if (here() && n >= 0) {
        writes(d, (size_t)n + 1);
    }
    return n;
}
