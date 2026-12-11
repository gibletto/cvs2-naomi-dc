/*
 * mister_watch.c  A thread on CPU1 that looks in on the game once a second, at no cost to the game's thread: a
 * freeze (no turn of the main loop for 5 s, then 30 s) logged with where the game's thread is, as addresses for
 * addr2line on the build's unstripped binary, and the Pinedra driver's trouble counters logged when they change.
 */

#define _GNU_SOURCE     /* pthread_setname_np, process_vm_readv */

#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <sys/uio.h>

#include "mister_front.h"
#include "naomi_host.h"

volatile unsigned mister_turns;

extern char __executable_start[], etext[];

static pthread_t game, watcher;
static int watching;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t woken = PTHREAD_COND_INITIALIZER;

/* ---- a freeze: the game's thread asked where it is ---- */

static volatile sig_atomic_t caught;
static volatile uintptr_t got_pc, got_lr, got_sp;

/* on the game's thread: its registers copied, nothing else (the stack is read from the watcher) */
static void on_peek(int sig, siginfo_t* info, void* context) {
    const ucontext_t* u = context;
    (void)sig, (void)info;
    got_pc = u->uc_mcontext.arm_pc, got_lr = u->uc_mcontext.arm_lr, got_sp = u->uc_mcontext.arm_sp;
    caught = 1;
}

static int in_program(uintptr_t a) {
    return a >= (uintptr_t)__executable_start && a < (uintptr_t)etext;
}

/* the words on its stack that point into the program, the callers among them; read so that a bad address is an
   error, not a fault */
static void log_stack(uintptr_t sp) {
    uintptr_t words[256];
    char line[200];
    struct iovec here = { words, sizeof words }, there = { (void*)sp, sizeof words };
    ssize_t got = process_vm_readv(getpid(), &here, 1, &there, 1, 0);
    int i, n = 0, len = snprintf(line, sizeof line, "watchdog:  stack");
    for (i = 0; got > 0 && i < (int)(got / sizeof *words) && n < 12; i++) {
        if (in_program(words[i])) {
            len += snprintf(line + len, sizeof line - len, " %08lx", (unsigned long)words[i]);
            n++;
        }
    }
    host_log("%s", n != 0 ? line : "watchdog:  no program addresses on its stack");
}

static void peek(unsigned turn, int seconds) {
    int i;
    caught = 0;
    host_log("watchdog: no turn of the game's loop for %d s (turn %u, frame %u)", seconds, turn, host_frame());
    if (pthread_kill(game, SIGUSR2) != 0) {
        return;
    }
    for (i = 0; i < 50 && !caught; i++) {
        usleep(2000);
    }
    if (!caught) {
        host_log("watchdog:  its thread didn't answer (held in the kernel)");
        return;
    }
    host_log("watchdog:  at %08lx%s, from %08lx (addr2line -f -e cvs2)", (unsigned long)got_pc,
             in_program(got_pc) ? "" : " (outside the program: a library)", (unsigned long)got_lr);
    log_stack(got_sp);
}

/* ---- the Pinedra driver's counters ---- */

/* pnd_gl_get_stats' struct as driver 0.5.27 and later have it. Only its first word is the driver's interface, so it
   is read only from a driver that says it is one of those */
typedef struct {
    uint32_t frame, fence;
    uint64_t draws, triangles_in, triangles_out, clipped, vertex_bytes, state_packets;
    uint64_t tex_uploads, tex_upload_bytes, tex_binds, clears;
    uint64_t unsupported;
    uint32_t snapshots, short_queues, bin_overflow, tri_frame_max, tri_frame_max_at;
    uint64_t vtx_frame_max;
    uint32_t tex_heap_top, tex_heap_waits, vtx_borrows;
    uint64_t vtx_dropped;
} PND_STATS;

#define SNAPSHOTS_HIGH 3500     /* of the 4,096 a frame the core holds */

static const volatile PND_STATS* stats;
static PND_STATS seen;
static int counters_wait;   /* seconds before a change is logged again: a line a minute at most */

static void driver_check(void) {
    PND_STATS s;
    if (stats == NULL) {
        return;
    }
    if (counters_wait > 0) {
        counters_wait--;
    }
    s.unsupported = stats->unsupported, s.bin_overflow = stats->bin_overflow;
    s.tex_heap_waits = stats->tex_heap_waits, s.vtx_dropped = stats->vtx_dropped, s.snapshots = stats->snapshots;
    if (counters_wait == 0 && (s.unsupported != seen.unsupported || s.bin_overflow != seen.bin_overflow ||
                               s.tex_heap_waits != seen.tex_heap_waits || s.vtx_dropped != seen.vtx_dropped)) {
        counters_wait = 60;
        host_log("driver: %llu calls ignored, %llu draws dropped, %u texture waits, bin heap overflow at frame %u "
                 "(frame %u)", (unsigned long long)s.unsupported, (unsigned long long)s.vtx_dropped, s.tex_heap_waits,
                 s.bin_overflow, host_frame());
        seen.unsupported = s.unsupported, seen.bin_overflow = s.bin_overflow;
        seen.tex_heap_waits = s.tex_heap_waits, seen.vtx_dropped = s.vtx_dropped;
    }
    if (s.snapshots > SNAPSHOTS_HIGH && s.snapshots > seen.snapshots) {
        host_log("driver: %u state snapshots in a frame (the core holds 4,096; frame %u)", s.snapshots, host_frame());
        seen.snapshots = s.snapshots;
    }
}

/* ---- the thread ---- */

static void* watch(void* arg) {
    unsigned last = mister_turns;
    int quiet = 0, told = 0;
    (void)arg;
    mister_on_cpu1();
    pthread_mutex_lock(&lock);
    while (watching) {
        struct timespec t;
        clock_gettime(CLOCK_REALTIME, &t);
        t.tv_sec++;
        pthread_cond_timedwait(&woken, &lock, &t);
        if (!watching) {
            break;
        }
        pthread_mutex_unlock(&lock);
        driver_check();
        if (mister_turns != last) {
            if (told) {
                host_log("watchdog: turning again after %d s", quiet);
            }
            last = mister_turns, quiet = 0, told = 0;
        } else {
            quiet++;
        }
        if ((told == 0 && quiet == 5) || (told == 1 && quiet == 30)) {
            told++;
            peek(last, quiet);
        }
        pthread_mutex_lock(&lock);
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

/* from the game's thread, once the driver is open: version its GL_VERSION, "1.4 Pinedra 0.5.78" */
void mister_watch_start(const void* driver_stats, const char* version) {
    struct sigaction sa;
    const char* p = version != NULL ? strstr(version, "Pinedra ") : NULL;
    int major, minor, patch;
    if (driver_stats != NULL && p != NULL && sscanf(p + 8, "%d.%d.%d", &major, &minor, &patch) == 3 &&
        major * 10000 + minor * 100 + patch >= 527) {
        stats = driver_stats;
    }
    game = pthread_self();
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_peek;
    sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGUSR2, &sa, NULL);
    watching = 1;
    if (pthread_create(&watcher, NULL, watch, NULL) != 0) {
        watching = 0;
        return;
    }
    pthread_setname_np(watcher, "watch");
}

void mister_watch_stop(void) {
    pthread_mutex_lock(&lock);
    if (!watching) {
        pthread_mutex_unlock(&lock);
        return;
    }
    watching = 0;
    pthread_cond_signal(&woken);
    pthread_mutex_unlock(&lock);
    pthread_join(watcher, NULL);
}
