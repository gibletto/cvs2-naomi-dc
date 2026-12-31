/*
 * naomi_board.c  The NAOMI board as the game sees it: main RAM at NAOMI_RAM_BASE (the game keeps fixed
 * addresses there), a program from the image (the game's or the test program's), the program as a coroutine
 * that yields in nlWaitVSync, interrupts, and the boot ROM's jump between the two programs
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <time.h>

#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <errno.h>
#include <sys/mman.h>
#ifndef MAP_FIXED_NOREPLACE
#define MAP_FIXED_NOREPLACE 0x100000    /* an older kernel takes it as a hint, checked below */
#endif
#endif
#ifdef __PSP__
#include <pspthreadman.h>
#endif
#ifdef __3DS__
#include <3ds.h>
#endif

#include "naomi_host.h"
#include "naomi_input.h"
#include "naomi_state.h"
#include "rd.h"
#include "coro.h"
#include "guest.h"
#include "prof.h"
#include "nl_port.h"
#include "snd.h"
#include "frame_log.h"
#ifdef CVS2_GAMEZ
#include "../sys/gamez.h"
#define GZ_IN(zone) gamez_in(zone)
#define GZ_OUT() gamez_out()
#else
#define GZ_IN(zone)
#define GZ_OUT()
#endif
#ifdef CVS2_MTRACE
#include "mem_trace.h"
#endif

FRAME_LOG fl;               /* the frame's counters, for CVS2_FRAMELOG (frame_log.h) */

typedef int (*INTR_FUNC)(void);

static const HOST_PROGRAM* program;
static coro* host_coro;
static coro* game_coro;
static INTR_FUNC intr[8];
static int render_done;
static unsigned frames;
static uint64_t frames_us;          /* the timer at this frame's start: the frames' lengths so far */
static uint32_t this_frame_us = SND_FRAME_US;
static void (*stop_fn)(void);
static void (*frame_fn)(void);
static int arcade;              /* the cartridge's program, not the Dreamcast's */
#ifdef __3DS__
int ctr_log_line(const char* fmt, va_list ap);  /* port/ctr/ctr_log.c: queued for a thread to write */
#endif
#ifdef __PSP__
void psp_log_line(const char* fmt, va_list ap); /* port/psp/psp_log.c: written through to the file */
#endif
#ifdef CVS2_MISTER
int mister_log_line(const char* fmt, va_list ap);   /* port/mister/mister_log.c: queued for a thread to write */
#endif


/* a steady clock in microseconds, for the log's times */
uint64_t host_clock_us(void) {
#if defined(__PSP__)
    return (uint64_t)sceKernelGetSystemTimeWide();
#elif defined(__3DS__)
    return svcGetSystemTick() / (SYSCLOCK_ARM11 / 1000000);
#elif defined(_WIN32)
    static LARGE_INTEGER hz;
    LARGE_INTEGER now;
    if (hz.QuadPart == 0) {
        QueryPerformanceFrequency(&hz);
    }
    QueryPerformanceCounter(&now);
    return (uint64_t)(now.QuadPart / hz.QuadPart) * 1000000u + (uint64_t)(now.QuadPart % hz.QuadPart) * 1000000u / (uint64_t)hz.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
#endif
}

/* one line to the platform's log, as it is */
static void log_out(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    if (host_log_file != NULL) {
        va_list copy;
        va_copy(copy, ap);
        vfprintf(host_log_file, fmt, copy);
        va_end(copy);
        fputc('\n', host_log_file);
        fflush(host_log_file);
    }
#ifdef __3DS__
    if (ctr_log_line(fmt, ap)) {
        va_end(ap);
        return;
    }
#endif
#ifdef __PSP__
    psp_log_line(fmt, ap);
    va_end(ap);
    return;
#endif
#ifdef CVS2_MISTER
    if (mister_log_line(fmt, ap)) {
        va_end(ap);
        return;
    }
#endif
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
}

static uint64_t log_t0;             /* the clock at the log's first line */
static int log_day0 = -1;           /* the time of day then, in seconds; -1 with no wall clock */
static char log_date[32];           /* and the date */

/* the start of each line: the time of day, the seconds since the log started, the frame and a tab, as
   "08:39:17.123    12.345 f1234   \t" ("--:--:--.---" with no clock, "f-" before the first frame). No floating
   point: a thread's first float printed takes blocks of the heap, which on the 3DS left holes mid-game */
int host_log_stamp(char* out, size_t size) {
    uint64_t now = host_clock_us(), t;
    char frame[16];
    if (log_t0 == 0) {
        time_t w = time(NULL);
        struct tm* tm = w != (time_t)-1 ? localtime(&w) : NULL;
        if (tm != NULL && tm->tm_year + 1900 >= 2020 &&
            strftime(log_date, sizeof log_date, "%Y-%m-%d %H:%M:%S", tm) != 0) {
            log_day0 = tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec;
        } else {
            strcpy(log_date, "(no date)");
        }
        log_t0 = now != 0 ? now : 1;
    }
    t = now - log_t0;
    if (frames != 0) {
        snprintf(frame, sizeof frame, "%u", frames);
    } else {
        strcpy(frame, "-");
    }
    if (log_day0 < 0) {
        return snprintf(out, size, "--:--:--.--- %5u.%03u f%-7s\t", (unsigned)(t / 1000000u),
            (unsigned)(t / 1000u % 1000u), frame);
    } else {
        unsigned day = (unsigned)(((uint64_t)log_day0 + t / 1000000u) % 86400u);
        return snprintf(out, size, "%02u:%02u:%02u.%03u %5u.%03u f%-7s\t", day / 3600, day / 60 % 60, day % 60,
            (unsigned)(t / 1000u % 1000u), (unsigned)(t / 1000000u), (unsigned)(t / 1000u % 1000u), frame);
    }
}

/* the line stamped (host_log_stamp), and each line of a message with several; the log's first line says when it
   started */
void host_log(const char* fmt, ...) {
    static int started;
    char msg[2048], stamp[64];
    const char* p = msg;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    host_log_stamp(stamp, sizeof stamp);
    if (!started) {
        started = 1;
        log_out("%slog: started %s; each line starts with the time of day (local), the seconds since this line, "
            "the game's frame and a tab", stamp, log_date);
    }
    for (;;) {
        const char* end = strchr(p, '\n');
        if (end == NULL) {
            log_out("%s%s", stamp, p);
            break;
        }
        log_out("%s%.*s", stamp, (int)(end - p), p);
        p = end + 1;
        if (*p == '\0') {
            break;
        }
    }
}

/* a float returned to a caller expecting an int stays on the x87 stack, which then fills */
static void x87_check(void) {
#if defined(__i386__)
    static int reported;
    unsigned short env[14];
    int i, n = 0;
    __asm__ volatile("fnstenv %0" : "=m"(env));
    __asm__ volatile("fldenv %0" : : "m"(env));
    for (i = 0; i < 8; i++) {
        n += (env[4] >> (i * 2) & 3) != 3;
    }
    if (n != 0) {
        if (reported++ < 10) {
            host_log("x87 stack holds %d at frame %u: a float returned to a caller that takes an int?", n, frames);
        }
        __asm__ volatile("fninit");
    }
#endif
}

static const char* stub_name[1024];
static unsigned stub_calls[1024];
static int nstubs;
#ifdef CVS2_MISTER
int host_stubs_quiet;
#endif

void host_stub(const char* name) {
    int i;
    for (i = 0; i < nstubs; i++) {
        if (stub_name[i] == name) {
            stub_calls[i]++;
            return;
        }
    }
    if (nstubs < 1024) {
        stub_name[nstubs] = name;
        stub_calls[nstubs++] = 1;
    }
#ifdef CVS2_MISTER
    if (host_stubs_quiet) {
        return;
    }
#endif
    host_log("stub: %s (frame %u)", name, frames);
}

void host_stub_report(void) {
    int i;
    for (i = 0; i < nstubs; i++) {
        host_log("calls: %8u %s", stub_calls[i], stub_name[i]);
    }
}

/* first thing in main(), before SDL or a GPU driver takes the addresses */
uint32_t host_ram_size = NAOMI_RAM_SIZE;

int naomi_map_ram(void) {
#ifdef _WIN32
    void* p = VirtualAlloc((void*)(uintptr_t)NAOMI_RAM_BASE, NAOMI_RAM_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (NAOMI_RAM_BASE != SH4_RAM_BASE) {
        /* with the RAM moved, an SH-4 address that was not moved faults */
        VirtualAlloc((void*)(uintptr_t)SH4_RAM_BASE, SH4_RAM_SIZE, MEM_RESERVE, PAGE_NOACCESS);
    }
    return p == (void*)(uintptr_t)NAOMI_RAM_BASE;
#elif defined(__3DS__)
    extern int ctr_ram_mapped;      /* mapped before libctru's heaps (port/ctr/main_3ds.c) */
    return ctr_ram_mapped;
#elif defined(__PSP__)
    extern int psp_ram_mapped;      /* taken before newlib's heap (port/psp/psp_mem.c) */
    return psp_ram_mapped;
#elif defined(__wasm__)
    return 1;       /* the machine's own memory, which the linker keeps clear of there */
#elif defined(__linux__)
    void* want = (void*)(uintptr_t)NAOMI_RAM_BASE;
    void* p = mmap(want, NAOMI_RAM_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == MAP_FAILED) {
        host_log("main RAM: %s at %08X", strerror(errno), NAOMI_RAM_BASE);
        return 0;
    }
    if (p != want) {
        host_log("main RAM: the kernel gave %p, not %08X", p, NAOMI_RAM_BASE);
        munmap(p, NAOMI_RAM_SIZE);
        return 0;
    }
    return 1;
#else
    return 0;
#endif
}

/* as the boot ROM loads a program, from its table in the image's header; then the start-up's clearing of
   B and BSG (strt1.src), which the program's load covers in part */
static int load_program(const HOST_PROGRAM* prog) {
    static uint8_t hdr[0x500];
    int i;
    if (!naomi_rom_read(0, hdr, sizeof hdr) || memcmp(hdr, "NAOMI", 5) != 0) {
        host_log("not a NAOMI image");
        return 0;
    }
    for (i = 0; i < 8; i++) {
        uint32_t src, dst, size;
        memcpy(&src, hdr + prog->table + i * 12, 4);
        memcpy(&dst, hdr + prog->table + 4 + i * 12, 4);
        memcpy(&size, hdr + prog->table + 8 + i * 12, 4);
        if (src == 0xFFFFFFFF) {
            break;
        }
        if (dst < SH4_RAM_BASE || dst + size > SH4_RAM_BASE + NAOMI_RAM_SIZE || !naomi_rom_read(src, HOST_RAM(dst), size)) {
            return 0;
        }
    }
    memset(HOST_RAM(prog->bss), 0, prog->bss_end - prog->bss);
    return 1;
}

/* the data stays where it loaded; its words that point at the C's routines or data are moved */
static void init_data(void) {
    const HOST_RELOC* r;
    for (r = program->reloc; r->at != NULL; r++) {
        uint32_t v = (uint32_t)(uintptr_t)r->to;
        memcpy(r->at, &v, 4);
    }
}

#ifdef __wasm__
/* the coroutine and its stacks are the host's (guest.h) */
static int state_on;
int board_resim;
unsigned board_runs;

static void game_entry(void* arg) {
    (void)arg;
    program->main();
    host_log("the game's main() returned");
    for (;;) {
        w64_coro_wait(0);
    }
}
#else
/* rollback (naomi_state.c): where the game waits for the vertical blank, and how deep its stack is there */
static void* wait_jb[5];
static char* wait_low;
static char* stack_top;
static int state_on, state_jump;
int board_resim;
unsigned board_runs;

static void game_entry(void* arg) {
    (void)arg;
    stack_top = __builtin_frame_address(0);
    HOST_CRUMB("the game's main");
    program->main();
    host_log("the game's main() returned");
    for (;;) {
        coro_switch(host_coro);
    }
}

#endif

/* the game's deepest use is about 29 KB */
#if defined(__3DS__) || defined(__PSP__)
#define GAME_STACK (256u << 10)
#else
#define GAME_STACK (1u << 20)
#endif

void board_start(const HOST_PROGRAM* prog) {
    program = prog;
    HOST_CRUMB("init_data");
    init_data();
#ifdef __wasm__
    w64_coro_make(game_entry, GAME_STACK);
#else
    host_coro = coro_self();
    HOST_CRUMB("coro_create");
    game_coro = coro_create(game_entry, NULL, GAME_STACK);
#endif
    HOST_CRUMB("board started");
}

void board_at_stop(void (*fn)(void)) {
    stop_fn = fn;
}

void board_at_frame(void (*fn)(void)) {
    frame_fn = fn;
}

/* nlaJumpTestMode: the boot ROM takes the board from the game to the test program and back. The program is
   dropped at the front end's next frame, and never runs again */
static const HOST_PROGRAM* jump;

void naomi_jump_to(const HOST_PROGRAM* prog) {
    jump = prog;
    for (;;) {
#ifdef __wasm__
        w64_coro_wait(0);
#else
        coro_switch(host_coro);
#endif
    }
}

const HOST_PROGRAM* naomi_jump(void) {
    return jump;
}

const HOST_PROGRAM* naomi_program(void) {
    return program;
}

const HOST_PROGRAM* naomi_game(void) {
    return host_arcade.game;
}

/* between frames: the program, waiting in nlWaitVSync or in naomi_jump_to, is dropped there */
void board_stop(void) {
    if (stop_fn != NULL) {
        stop_fn();
    }
    frame_fn = NULL;
#ifdef __wasm__
    w64_coro_drop();
#else
    if (game_coro != NULL) {
        coro_delete(game_coro);
        game_coro = NULL;
    }
#endif
    jump = NULL;
    intr[0] = intr[1] = NULL;
    naomi_rom_close();
    nl_tex_free_all();
    nl_obj_free_all();
    nl_surface_free_all();
    snd_free();
    memset((void*)(uintptr_t)NAOMI_RAM_BASE, 0, host_ram_size);
    arcade = 0;
}

int naomi_init(const HOST_PROGRAM* prog, const char* rom_path) {
    if (host_ram_size < SH4_RAM_SIZE) {
        host_log("the arcade program needs 32 MB of RAM: this build maps %u KB", (unsigned)host_ram_size >> 10);
        return 0;
    }
    if (!naomi_rom_open(rom_path)) {
        return 0;
    }
    /* a game: the one for the image's disc */
    if (!prog->test) {
        if (prog != host_arcade.us) {
            host_arcade.arc = prog;
        }
        prog = naomi_rom_version() == NAOMI_0008 ? host_arcade.us : host_arcade.arc;
        if (prog == NULL) {
            host_log("the image is GDL-0008, the US disc: this build plays GDL-0007A's alone");
            naomi_rom_close();
            return 0;
        }
        host_arcade.game = prog;
        host_keep_program(prog);
    }
    if (!load_program(prog)) {
        return 0;
    }
    arcade = 1;
    state_program = NULL;
    state_loaded = NULL;
    state_settle = NULL;
    board_start(prog);
    return 1;
}

/* the game's floats as the SH-4 runs them, the same on every host: rounded to nearest, denormals flushed to zero (x86's
   FTZ and DAZ, ARM's FZ and default NaNs), set at each frame's start on the game's thread, the only one that runs the
   game's code (a coroutine switch and a load leave it alone). CVS2_FLUSH=0 keeps denormals, but not in netplay */
int board_flush = -1;

static void float_mode(void) {
    static int set;     /* 1 once set, 2 once host code was seen to change it */
    uint32_t was = 0, now = 0;
    if (board_flush < 0) {
        board_flush = getenv("CVS2_FLUSH") == NULL || atoi(getenv("CVS2_FLUSH")) != 0;
    }
    if (!board_flush) {
        return;
    }
#if defined(__i386__) || defined(__x86_64__)
    __asm__ volatile("stmxcsr %0" : "=m"(was));
    now = (was & ~0x6000u) | 0x8040u;                   /* to nearest, FTZ, DAZ */
    if (now != was) {
        __asm__ volatile("ldmxcsr %0" : : "m"(now));
    }
#elif defined(__arm__) && defined(__ARM_FP)
    __asm__ volatile("vmrs %0, fpscr" : "=r"(was));
    now = (was & ~0x00C00000u) | 0x03000000u;           /* to nearest, FZ, DN */
    if (now != was) {
        __asm__ volatile("vmsr fpscr, %0" : : "r"(now));
    }
#endif
    if (now != was && set == 1) {
        host_log("board: host code changed the float mode (%08X): set again each frame", (unsigned)was);
        set = 2;
    }
    set += set == 0;
}

void naomi_run_frame(void) {
    int discard = rd_discard;
    PROF_START(t0);
#ifdef CVS2_MTRACE
    mtrace_frame();
#endif
#ifdef CVS2_GAMEZ
    gamez_frame(1);
#endif
    float_mode();
    if (!board_resim) {
        /* the sound made what the game's state asks, after frames run again that asked for other things */
        if (state_settle != NULL) {
            state_settle();
        }
        snd_settle();
    }
    frames++;
    board_runs++;
    this_frame_us =host_frame_us != 0 ? host_frame_us : snd_base_us();
    frames_us += this_frame_us;
    render_done = 0;
    nla_frame_input();
    if (frame_fn != NULL) {
        GZ_IN(GZH_FRAME_FN);
        frame_fn();
        GZ_OUT();
    }
    PROF_STOP(PZ_GAME_SETUP, t0);
    if (intr[1] != NULL) {
        PROF_START(t1);
        GZ_IN(GZH_VBLANK);
        intr[1]();                  /* vertical blank in */
        GZ_OUT();
        PROF_STOP(PZ_GAME_IRQ, t1);
    }
    if (frames == 1) {
        HOST_CRUMB("the first switch to the game");
    }
    if (board_resim) {
        rd_discard = 1;             /* a frame run again is not drawn */
    }
#ifdef __wasm__
    w64_coro_run();
#else
    coro_switch(game_coro);
#endif
    if (board_resim) {
        rd_discard = discard;
    }
#ifdef CVS2_GAMEZ
    gamez_frame(0);
#endif
}

__attribute__((section(".text.nlhot"))) unsigned host_frame(void) {
    return frames;
}

/* the render started at the last nlWaitVSync ends at the game's first poll */
void host_poll(void) {
    if (!render_done) {
        render_done = 1;
        if (intr[0] != NULL) {
            PROF_START(t0);
            intr[0]();
            PROF_STOP(PZ_GAME_IRQ, t0);
        }
    }
}

#ifndef __wasm__
/* the lowest byte of its caller's frame, or near it */
static __attribute__((noinline)) char* stack_low(void) {
    volatile char c = 0;
    uintptr_t a = (uintptr_t)&c;
    __asm__ volatile("" : "+r"(a));
    return (char*)(a - 64);
}

/* the game's wait below the deepest it goes, so that a load can put back the stack above it; wait_deep's frame is
   below the floor */
#define WAIT_FLOOR (96 << 10)

/* A routine that reads a local it never set gets whatever was on the stack. Those known are set in the host's copy of
   the routine (port/data/board_regs.tsv). For the rest, we clear the stack below the wait point each frame so that
   the read is the same every time a frame runs on this host, including after a load. The first time we clear all
   of it down to the floor, then only as deep as frames go, with room to spare (a fight uses under 30 KB).
   CVS2_STATE_FILL=n fills with n instead, to find such reads. */
#define CLEAR_BELOW (40 << 10)
static int stack_fill = -1;

static __attribute__((noinline)) void wait_deep(void) {
    static int cleared;
    char* floor = stack_top - WAIT_FLOOR;
    char* low;
    coro_switch(host_coro);
    low = wait_low - floor > CLEAR_BELOW ? wait_low - CLEAR_BELOW : floor;    /* a load can move the wait point */
    if (stack_fill < 0) {
        stack_fill = getenv("CVS2_STATE_FILL") != NULL ? atoi(getenv("CVS2_STATE_FILL")) & 0xFF : 0;
    }
    if (!cleared) {
        cleared = 1;
        low = floor;
    }
#ifdef CVS2_GAMEZ
    {
        /* check now and then for a frame that used more stack than we clear */
        static unsigned told;
        const char* q = frames % 256 == 0 ? floor : low;
        while (q < low && *q == (char)stack_fill) {
            q++;
        }
        if (q < low && told++ < 8) {
            host_log("stack: frame %u wrote %lu bytes below the wait, past the clear", (unsigned)frames,
                     (unsigned long)(wait_low - q));
        }
    }
#endif
    GZ_IN(GZH_STACK_CLEAR);
    memset(low, stack_fill, (size_t)(wait_low - low));
    GZ_OUT();
    if (state_jump) {
        state_jump = 0;
        __builtin_longjmp(wait_jb, 1);
    }
}

#endif

void nlWaitVSync(void) {
    static int trace_at = -2;
    if (trace_at == -2) {
        const char* e = getenv("CVS2_TRACE_DRAW");
        trace_at = e != NULL ? atoi(e) : -1;
    }
    nl_trace = (int)frames + 1 == trace_at;
    x87_check();
    GZ_IN(GZH_FRAME_END);
    nl_tex_frame();
    if (board_resim) {
        rd_begin_frame();
    } else {
        host_present();
    }
    GZ_OUT();
#ifdef __wasm__
    w64_coro_wait(state_on);
#else
    if (!state_on) {
        coro_switch(host_coro);
        return;
    }
    if (__builtin_setjmp(wait_jb) == 0) {
        size_t pad;
        wait_low = stack_low();
        if (stack_top - wait_low > WAIT_FLOOR - 4096) {
            host_log("state: the game's stack is too deep to keep (%u bytes)", (unsigned)(stack_top - wait_low));
            abort();
        }
        pad = (size_t)(wait_low - (stack_top - WAIT_FLOOR));
        {
            volatile char* below = __builtin_alloca(pad + 1024);
            below[0] = 0;
            wait_deep();
        }
    }
#endif
}

void board_state_on(void) {
    state_on = 1;
}

void board_clear(void) {
    size_t n;
    void* backup = host_board_backup(&n);
    memset((void*)(uintptr_t)NAOMI_RAM_BASE, 0, host_ram_size);
    memset(backup, 0, n);
}

#ifdef __wasm__
int board_waited(void) {
    return w64_coro_waited();
}

size_t board_stack_used(void) {
    return w64_stack_used();
}

size_t board_stack_save(void* to) {
    return w64_stack_save(to);
}

void board_stack_load(const void* from, size_t n) {
    w64_stack_load(from, n);
}
#else
int board_waited(void) {
    return wait_low != NULL;
}

size_t board_stack_used(void) {
    return sizeof wait_jb + (size_t)(stack_top - wait_low);
}

size_t board_stack_save(void* to) {
    size_t n = (size_t)(stack_top - wait_low);
    memcpy(to, wait_jb, sizeof wait_jb);
    memcpy((char*)to + sizeof wait_jb, wait_low, n);
    return sizeof wait_jb + n;
}

void board_stack_load(const void* from, size_t n) {
    n -= sizeof wait_jb;
    memcpy(wait_jb, from, sizeof wait_jb);
    wait_low = stack_top - n;
    memcpy(wait_low, (const char*)from + sizeof wait_jb, n);
    state_jump = 1;
}
#endif

const HOST_PROGRAM* board_program(void) {
    return program;
}

void nlInitInterrupt(void) {
}

void nlSetIntrFunction(int no, INTR_FUNC f) {
    if (no >= 0 && no < 8) {
        intr[no] = f;
    }
}

/* Shinobi's timer, in microseconds: it follows the frames, each as long as its sound (snd_set_rate: 16683 at the
   default rate; in netplay, at the rate both sides agreed), and moves on a little each read, so a run is the same
   every time. On the board it is real time, as
   the sound is, so the opening's scenes and voices, timed by it, keep to the music at any refresh */
static unsigned frame_polls, polls_frame;
uint32_t host_frame_us;

static uint64_t timer_us(void) {
    host_poll();
    if (polls_frame != frames) {
        polls_frame = frames;
        frame_polls = 0;
    }
    if (frame_polls + 683 < this_frame_us) {
        frame_polls++;
    }
    return frames_us + frame_polls;
}

uint64_t host_time_us(void) {
    return frames_us;
}

uint32_t syTmrGetCount(void) {
    return (uint32_t)timer_us();
}

uint32_t syTmrDiffCount(uint32_t start, uint32_t end) {
    return end - start;
}

uint32_t syTmrCountToMicro(uint32_t count) {
    return count;
}

/* the general timer the game counts its play time by: the same time, in the board's peripheral clock (50 MHz) over
   4, 16, 64, 256 or 1024 (clock 0 to 4; the game sets 4, so a second is 48828 counts) */
static int gen_clock = 4;

uint32_t syTmrGenGetCount(void) {
    return (uint32_t)(timer_us() * 50u / (4u << 2 * gen_clock));
}

void syTmrGenSetClock(int32_t clock) {
    gen_clock = clock >= 0 && clock <= 4 ? (int)clock : 4;
}

void syTmrGenStart(void) {
}

/* SHC's interrupt mask built-ins */
static int imask;

int host_get_imask(void) {
    return imask;
}

void host_set_imask(int mask) {
    imask = mask;
}

void cache_inv(void* p, int size) {
    (void)p;
    (void)size;
}

void cache_purge(void* p, int size) {
    (void)p;
    (void)size;
}

void syCacheOCWB(void* p, int size) {
    (void)p;
    (void)size;
}

void syHwInit_NAOMI(void) {
}

void syHwInit2(void) {
}

static int trace_rom(void) {
    static int on = -1;
    if (on < 0) {
        on = getenv("CVS2_TRACE_ROM") != NULL;
    }
    return on;
}

/* the DIMM board serves the image as a cartridge's ROM */
int nlaReadROMDMA(uint32_t offset, char* dst, uint32_t size, int wait) {
    (void)wait;
    if (trace_rom()) {
        host_log("rom %08X -> %08X %X", offset, (uint32_t)(uintptr_t)dst, size);
    }
    host_fills++;
    state_barrier = STATE_READ;
    state_undo_touch(dst, size);    /* an image file's read is the kernel's write into main RAM, which no fault shows */
#ifdef __3DS__
    if (ctr_rom_dma(offset, dst, size)) {
        return 0;
    }
#endif
    if (!naomi_rom_read(offset, dst, size)) {
        host_log("image read past the end: %08X + %X", offset, size);
        return -1;
    }
    return 0;
}

int nlaCheckWaitROMDMA(void) {
    return 1;
}

/* The frame's CPU time so far, in microseconds. The arcade game times a 4 KB read of the ROM and an 8 KB copy with it
   (system.c's load_speed_set) and divides the frame's spare time by those: a fixed 30 makes them both 30, and the load
   queue reads 2 MB of ROM or copies 4 MB a frame. The Dreamcast's program reads its disc apart from it, and is given 0. */
void nlSysMetricsCpuPowerStart(void) {
}

int32_t nlSysMetricsCpuPowerGet(void) {
    return arcade ? 30 : 0;
}

/* the board's own part of the game's state */
void board_state(STATE_ADD add) {
    add(&frames, sizeof frames, "frames");
    add(&frames_us, sizeof frames_us, "frames_us");
    add(&this_frame_us, sizeof this_frame_us, "this_frame_us");
    add(&frame_polls, sizeof frame_polls, "frame_polls");
    add(&polls_frame, sizeof polls_frame, "polls_frame");
    add(&gen_clock, sizeof gen_clock, "gen_clock");
    add(&render_done, sizeof render_done, "render_done");
    add(&imask, sizeof imask, "imask");
    add(intr, sizeof intr, "interrupts");      /* the game sets them as it starts */
    add(&frame_fn, sizeof frame_fn, "frame_fn");
}
