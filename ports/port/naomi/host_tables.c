/*
 * host_tables.c  CVS2_CHECK_TABLES builds: gcc's -fsanitize=kernel-address on the game's C, with this as its
 * runtime. gcc leaves a gap after each of the game's tables and variables and calls here at each read or write
 * it can't prove inside one. Each place that touches a gap is logged once to tables.log (CVS2_TABLES_LOG): what
 * it read past, how far, and the caller's address (with `slide`, to look up in the executable); counts and
 * ranges are written at exit. The gaps read as 0, so a run drifts from a normal build's where the game reads one.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char* file;
    uint32_t line, col;
} LOC;

typedef struct {
    uintptr_t beg, size, size_with_gap;
    const char* name;
    const char* module;
    uintptr_t dynamic_init;
    const LOC* loc;
    void* odr;
} GLOBAL;

typedef struct {
    uintptr_t pc;
    const GLOBAL* g;
    int write, len;
    unsigned count;
    intptr_t lo, hi;
} SITE;

#define SITES 8192
static SITE sites[SITES];
static int nsites;
static const GLOBAL** globals;
static int nglobals, sorted;
static int8_t* shadow; /* a byte for each 8: 0 all in a table, 1-7 that many, -1 none */
static uintptr_t base, span;
static FILE* out;

void __asan_register_globals(const GLOBAL* g, uintptr_t n);

static int by_address(const void* a, const void* b) {
    const GLOBAL* x = *(const GLOBAL* const*)a;
    const GLOBAL* y = *(const GLOBAL* const*)b;
    return x->beg < y->beg ? -1 : x->beg > y->beg;
}

static void tables_report(void) {
    int i;
    if (out == NULL) {
        return;
    }
    fprintf(out, "-- at exit: caller, what, table, count, lowest and highest offset\n");
    for (i = 0; i < nsites; i++) {
        SITE* s = &sites[i];
        fprintf(out, "%08x %s%d %s[%u] n=%u lo=%d hi=%d\n", (unsigned)s->pc, s->write ? "write" : "read", s->len,
                s->g->name, (unsigned)s->g->size, s->count, (int)s->lo, (int)s->hi);
    }
    fclose(out);
    out = NULL;
}

static void build(void) {
    uintptr_t end = 0;
    int i;
    qsort(globals, nglobals, sizeof *globals, by_address);
    base = globals[0]->beg & ~(uintptr_t)7;
    for (i = 0; i < nglobals; i++) {
        if (globals[i]->beg + globals[i]->size_with_gap > end) {
            end = globals[i]->beg + globals[i]->size_with_gap;
        }
    }
    span = end - base;
    shadow = calloc(span / 8 + 2, 1);
    for (i = 0; i < nglobals; i++) {
        const GLOBAL* g = globals[i];
        uintptr_t a = g->beg + g->size - base, e = g->beg + g->size_with_gap - base;
        if (a & 7) {
            shadow[a >> 3] = a & 7;
            a = (a | 7) + 1;
        }
        for (; a < e; a += 8) {
            shadow[a >> 3] = -1;
        }
    }
    sorted = 1;
}

static int gap(uintptr_t a) {
    uintptr_t o = a - base;
    int8_t s;
    if (o >= span) {
        return 0;
    }
    s = shadow[o >> 3];
    return s != 0 && (s < 0 || (int)(o & 7) >= s);
}

/* the index of the table before address a */
static int table_at(uintptr_t a) {
    int lo = 0, hi = nglobals - 1;
    while (lo < hi) {
        int mid = (lo + hi + 1) / 2;
        if (globals[mid]->beg <= a) {
            lo = mid;
        } else {
            hi = mid - 1;
        }
    }
    return lo;
}

static void found(uintptr_t a, uintptr_t n, int write, uintptr_t pc) {
    int at = table_at(a), i;
    const GLOBAL* g = globals[at];
    intptr_t off = (intptr_t)(a - g->beg);
    SITE* s;
    for (i = 0; i < nsites; i++) {
        if (sites[i].pc == pc && sites[i].g == g) {
            break;
        }
    }
    if (out == NULL) {
        const char* name = getenv("CVS2_TABLES_LOG");
        out = fopen(name ? name : "tables.log", "w");
        if (out) {
            fprintf(out, "slide %08x of __asan_register_globals, %d tables\n",
                    (unsigned)(uintptr_t)__asan_register_globals, nglobals);
        }
        atexit(tables_report);
    }
    if (i == nsites) {
        if (nsites == SITES) {
            return;
        }
        s = &sites[nsites++];
        s->pc = pc;
        s->g = g;
        s->write = write;
        s->len = (int)n;
        s->lo = s->hi = off;
        if (out) {
            fprintf(out, "%08x %s%d at %08x: %d past %s[%u] (%s:%u)", (unsigned)pc, write ? "write" : "read", (int)n,
                    (unsigned)a, (int)(off - (intptr_t)g->size), g->name, (unsigned)g->size, g->module,
                    g->loc ? (unsigned)g->loc->line : 0);
            if (at + 1 < nglobals) {
                const GLOBAL* next = globals[at + 1];
                fprintf(out, ", %d before %s[%u] (%s:%u)", (int)(next->beg - a), next->name, (unsigned)next->size,
                        next->module, next->loc ? (unsigned)next->loc->line : 0);
            }
            fprintf(out, "\n");
            fflush(out);
        }
    } else {
        s = &sites[i];
    }
    s->count++;
    if (off < s->lo) {
        s->lo = off;
    }
    if (off > s->hi) {
        s->hi = off;
    }
}

static inline void check(uintptr_t a, uintptr_t n, int write, uintptr_t pc) {
    uintptr_t b;
    if (!sorted) {
        if (nglobals == 0) {
            return;
        }
        build();
    }
    if (n == 0) {
        return;
    }
    if (gap(a)) {
        found(a, n, write, pc);
    } else if (gap(a + n - 1)) {
        found(a + n - 1, n, write, pc);
    } else if (n > 8) {
        for (b = (a | 7) + 1; b < a + n; b += 8) {
            if (gap(b)) {
                found(b, n, write, pc);
                break;
            }
        }
    }
}

void __asan_register_globals(const GLOBAL* g, uintptr_t n) {
    uintptr_t i;
    globals = realloc(globals, (nglobals + n) * sizeof *globals);
    for (i = 0; i < n; i++) {
        globals[nglobals++] = &g[i];
    }
    sorted = 0;
    free(shadow);
    shadow = NULL;
}

void __asan_unregister_globals(const GLOBAL* g, uintptr_t n) {
    (void)g;
    (void)n;
}

#define PC ((uintptr_t)__builtin_return_address(0))
#define ACCESS(N) \
    void __asan_load##N##_noabort(uintptr_t a) { check(a, N, 0, PC); } \
    void __asan_store##N##_noabort(uintptr_t a) { check(a, N, 1, PC); }
ACCESS(1)
ACCESS(2)
ACCESS(4)
ACCESS(8)
ACCESS(16)

void __asan_loadN_noabort(uintptr_t a, uintptr_t n) {
    check(a, n, 0, PC);
}

void __asan_storeN_noabort(uintptr_t a, uintptr_t n) {
    check(a, n, 1, PC);
}

void* __asan_memcpy(void* d, const void* s, size_t n) {
    check((uintptr_t)s, n, 0, PC);
    check((uintptr_t)d, n, 1, PC);
    return memcpy(d, s, n);
}

void* __asan_memmove(void* d, const void* s, size_t n) {
    check((uintptr_t)s, n, 0, PC);
    check((uintptr_t)d, n, 1, PC);
    return memmove(d, s, n);
}

void* __asan_memset(void* d, int c, size_t n) {
    check((uintptr_t)d, n, 1, PC);
    return memset(d, c, n);
}

void __asan_handle_no_return(void) {
}

void __asan_init(void) {
}

void __asan_version_mismatch_check_v8(void) {
}
