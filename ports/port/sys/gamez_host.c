/* gamez_host.c  CVS2_GAMEZ: the game's frame timed by its routines on any host but the 3DS (gamez_wrap.c wraps them
   inside each game program), frames run again after a load kept apart from the rest. Each routine's time in all and
   its own (less the routines it calls), a frame's average, logged at exit; the frame's own is the port's and the
   routines' not wrapped. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#include "naomi_host.h"
#include "naomi_state.h"
#include "gamez.h"

#define DEPTH 16

#define GAMEZ_NAME(name) #name,
static const char* const fixed_names[] = { "GameTrans", "SysTrans2", "(frame_fn)", "(vblank in)", "(stack clear)",
                                           "(textures, present)", GAMEZ(GAMEZ_NAME) };
#define FRAME (GZH_COUNT)      /* naomi_run_frame, all of it */

typedef struct {
    uint64_t all, own;
    uint32_t calls;
} Zone;

typedef struct {
    int zone;
    uint64_t t0, inner;
} Call;

static Zone zones[2][GZH_COUNT + 1];     /* [0] frames shown, [1] frames run again */
static uint32_t frames[2];
static Call stack[DEPTH];
static int depth, started;
int gamez_drawing;      /* inside GameTrans or SysTrans2 (the memory trace's) */

static uint64_t now_ns(void) {
#ifdef _WIN32
    static LARGE_INTEGER f;
    LARGE_INTEGER c;
    if (f.QuadPart == 0) {
        QueryPerformanceFrequency(&f);
    }
    QueryPerformanceCounter(&c);
    return (uint64_t)((double)c.QuadPart * 1e9 / (double)f.QuadPart);
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
#endif
}

static const char* zone_name(int z, char* buf) {
    if (z == FRAME) {
        return "the frame";
    } else if (z >= GZH_TRANS) {
        sprintf(buf, "Work_trans %d", z - GZH_TRANS);
    } else if (z >= GZH_HITCK) {
        sprintf(buf, "Hitck_move %d", z - GZH_HITCK);
    } else if (z >= GZH_MOVE) {
        sprintf(buf, "Work_move %d", z - GZH_MOVE);
    } else if (z < (int)(sizeof fixed_names / sizeof fixed_names[0])) {
        return fixed_names[z];
    } else {
        return "?";
    }
    return buf;
}

static void report(void) {
    char buf[32];
    int k, z;
    for (k = 0; k < 2; k++) {
        double n = frames[k] ? frames[k] : 1;
        host_log("game zones, %s: %u frames, ms a frame (in all, its own)", k ? "frames run again" : "frames shown",
                 frames[k]);
        for (z = GZH_COUNT; z >= 0; z--) {
            const Zone* q = &zones[k][z];
            if (q->calls != 0) {
                host_log("  %-18s %8.1f calls %7.3f %7.3f", zone_name(z, buf), q->calls / n, q->all / n / 1e6,
                         q->own / n / 1e6);
            }
        }
    }
}

void gamez_in(int zone) {
    Call* c;
    if (!started) {
        started = 1;
        atexit(report);
    }
    if (depth >= DEPTH) {
        depth++;
        return;
    }
    gamez_drawing += zone == GZH_GameTrans || zone == GZH_SysTrans2;
    c = &stack[depth++];
    c->zone = zone;
    c->inner = 0;
    c->t0 = now_ns();
}

/* naomi_run_frame's start and end: what a load or a restart left open is dropped */
void gamez_frame(int start) {
    if (start) {
        depth = 0;
        gamez_drawing = 0;
        frames[board_resim != 0]++;
        gamez_in(FRAME);
    } else {
        while (depth > 1) {
            gamez_out();
        }
        gamez_out();
    }
}

void gamez_out(void) {
    uint64_t all;
    Call* c;
    Zone* q;
    if (depth == 0 || --depth >= DEPTH) {
        return;
    }
    c = &stack[depth];
    gamez_drawing -= c->zone == GZH_GameTrans || c->zone == GZH_SysTrans2;
    all = now_ns() - c->t0;
    q = &zones[board_resim != 0][c->zone];
    q->all += all;
    q->own += all > c->inner ? all - c->inner : 0;
    q->calls++;
    if (depth > 0) {
        stack[depth - 1].inner += all;
    }
}
