/*
 * main_3ds.c  The 3DS front end: memory, the frame loop, input, the screens
 *
 * Main RAM is mapped at NAOMI_RAM_BASE, the top of the heap area, before libctru makes its heaps.
 */

#include <errno.h>
#include <fcntl.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <3ds.h>

#include "frame_log.h"
#include "naomi_host.h"
#include "naomi_input.h"
#include "naomi_state.h"
#include "rd.h"
#include "ctr_front.h"
#include "ctr_render.h"
#include "ctr_audio.h"
#include "snd.h"
#include "aica.h"
#include "prof.h"
#include "../sdl/hunt.h"
#ifdef CVS2_NETPLAY
#include "net_play.h"
#endif

uint8_t* aica_sh4_ptr(uint32_t addr);       /* port/snd/aica.h */
uint32_t aica_ram_size(void);

#define HOME CTR_HOME
#define RAM_SIZE NAOMI_RAM_SIZE
#define HEAP_MAX (CTR_PBSS_BASE - OS_HEAP_AREA_BEGIN)
/* On an Old 3DS a 3dsx has 64 MB and the CIA 80: the program about 13, main RAM 32, linear 8, and the heap
   the rest, the ROM cache getting what is left past CACHE_RESERVE */
#define LINEAR_SMALL (8u << 20)
#define LINEAR_LARGE (16u << 20)
#define HEAP_RESERVE (11u << 20)
#define DC_RAM_SIZE (16u << 20)
#define HEAP_FLOOR (3u << 19)   /* the heap kept free past the ROM cache, for what can't do without its memory */
#ifdef CVS2_PROF
#define CACHE_RESERVE (HEAP_RESERVE + (21u << 19) - (64u << 10))  /* a profile build's larger program left room */
#else
#define CACHE_RESERVE (HEAP_RESERVE + (21u << 19))  /* and the arcade's sound RAM, and 2.5 MB: hand play takes about 1.3 of it, at least 1.5 kept free */
#endif

/* the programs' .bss, laid over each other below the game's RAM (programs_bss.ld) */
extern char __cvs2_pbss_end__[];

extern char* fake_heap_start;
extern char* fake_heap_end;
extern u32 __ctru_heap, __ctru_heap_size, __ctru_linear_heap, __ctru_linear_heap_size;
size_t nl_tex_held(void);       /* nl_tex.c */

/* 1 when the heap's free memory, taken or not, is under HEAP_FLOOR: the ROM cache gives some back */
static int heap_short(void) {
    struct mallinfo mi = mallinfo();
    return (u32)mi.fordblks + (__ctru_heap_size - (u32)mi.arena) < HEAP_FLOOR;
}

int ctr_ram_mapped;
static u32 mem_total;

/* libctru's, with main RAM taken first */
void __system_allocateHeaps(void) {
    ResourceLimitType commit = RESLIMIT_COMMIT;
    Handle reslimit = 0;
    s64 limit = 0, used = 0;
    u32 tmp = 0, remaining, heap, linear, pbss = ((u32)__cvs2_pbss_end__ - CTR_PBSS_BASE + 0xFFF) & ~0xFFFu;

    if (R_FAILED(svcGetResourceLimit(&reslimit, CUR_PROCESS_HANDLE))) {
        svcBreak(USERBREAK_PANIC);
    }
    svcGetResourceLimitLimitValues(&limit, reslimit, &commit, 1);
    svcGetResourceLimitCurrentValues(&used, reslimit, &commit, 1);
    svcCloseHandle(reslimit);
    remaining = (u32)(limit - used) & ~0xFFFu;
#ifdef OLD_3DS_TEST
    {
        /* no more than an Old 3DS has */
        s64 old = (s64)(envIsHomebrew() ? 64 : 80) << 20;
        if (limit > old) {
            remaining = (u32)(old - used) & ~0xFFFu;
        }
    }
#endif
    mem_total = remaining;
    if (pbss != 0) {
        if (R_FAILED(svcControlMemory(&tmp, CTR_PBSS_BASE, 0, pbss, MEMOP_ALLOC, MEMPERM_READ | MEMPERM_WRITE))) {
            svcBreak(USERBREAK_PANIC);
        }
        memset((void*)CTR_PBSS_BASE, 0, pbss);
        remaining -= pbss;
    }
    linear = remaining >= RAM_SIZE + 2 * LINEAR_LARGE + HEAP_RESERVE ? LINEAR_LARGE : LINEAR_SMALL;
    if (remaining >= RAM_SIZE + linear + HEAP_RESERVE &&
        R_SUCCEEDED(svcControlMemory(&tmp, NAOMI_RAM_BASE, 0, RAM_SIZE, MEMOP_ALLOC, MEMPERM_READ | MEMPERM_WRITE))) {
        ctr_ram_mapped = 1;
        remaining -= RAM_SIZE;
    } else if (remaining >= DC_RAM_SIZE + linear + HEAP_RESERVE &&
               R_SUCCEEDED(svcControlMemory(&tmp, NAOMI_RAM_BASE, 0, DC_RAM_SIZE, MEMOP_ALLOC, MEMPERM_READ | MEMPERM_WRITE))) {
        /* the Dreamcast's 16 MB alone, and its 2 MB of sound RAM: an Old 3DS's 3dsx plays it */
        ctr_ram_mapped = 1;
        host_ram_size = DC_RAM_SIZE;
        remaining -= DC_RAM_SIZE;
    }
    heap = remaining - linear;
    if (heap > HEAP_MAX) {
        heap = HEAP_MAX;
    }
    __ctru_heap_size = heap;
    __ctru_linear_heap_size = remaining - heap;
    __ctru_heap = OS_HEAP_AREA_BEGIN;
    if (R_FAILED(svcControlMemory(&tmp, __ctru_heap, 0, __ctru_heap_size, MEMOP_ALLOC, MEMPERM_READ | MEMPERM_WRITE)) ||
        R_FAILED(svcControlMemory(&__ctru_linear_heap, 0, 0, __ctru_linear_heap_size, MEMOP_ALLOC_LINEAR,
                                  MEMPERM_READ | MEMPERM_WRITE))) {
        svcBreak(USERBREAK_PANIC);
    }
    mappableInit(OS_MAP_AREA_BEGIN, OS_MAP_AREA_END);
    fake_heap_start = (char*)__ctru_heap;
    fake_heap_end = fake_heap_start + __ctru_heap_size;
}

static PrintConsole console;

static void wait_start(void) {
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        gspWaitForVBlank();
        ctr_render_alive();     /* a screen, not a stop (CVS2_GPU_WATCH) */
    }
}

void ctr_tell(const char* title, const char* text) {
    consoleClear();
    printf("%s\n\n%s\n\nPress START.\n", title, text);
    wait_start();
}

static HOST_INPUT input;
static unsigned presented;
unsigned ctr_presented;     /* frames shown, for CVS2_DUMP */
#define LOG_SETTLE 60       /* frames before the log's thread goes below the game's (ctr_log.c) */
static int switch_req, quit_req, select_used, restart_req, dump_req;
static int hunting, hunt_done;      /* CVS2_HUNT: a script's input and dumps (port/sdl/hunt.c) */

const HOST_INPUT* host_input(void) {
    return &input;
}

/* a netplay session on */
static int netting(void) {
#ifdef CVS2_NETPLAY
    return net_on();
#else
    return 0;
#endif
}

static int coin_req, test_req, net_req, leave_req;

/* CVS2_PRESS=n:key,..., as on the PC: player 1 holds the key for 5 frames from frame n; coin, test and switch happen
   at n, and netplay and leave (the bottom screen's NETPLAY and LEAVE) */
static uint32_t pressed(void) {
    static const struct {
        const char* name;
        uint32_t bit;
    } keys[] = {
        { "start", JVS_START }, { "up", JVS_UP }, { "down", JVS_DOWN }, { "left", JVS_LEFT }, { "right", JVS_RIGHT },
        { "b1", JVS_B1 }, { "b2", JVS_B2 }, { "b3", JVS_B3 }, { "b4", JVS_B4 }, { "b5", JVS_B5 }, { "b6", JVS_B6 },
        { "service", JVS_SERVICE },
    };
    enum { MAX_PRESSES = 1024, SWITCH = 1u << 31, COIN = 1u << 30, TEST = 1u << 29, NET = 1u << 28, LEAVE = 1u << 27 };
    static const struct {
        const char* name;
        uint32_t bit;
        int* req;
    } once[] = { { "switch", SWITCH, &switch_req }, { "coin", COIN, &coin_req }, { "test", TEST, &test_req },
                 { "netplay", NET, &net_req }, { "leave", LEAVE, &leave_req } };
    static struct {
        unsigned at;
        uint32_t bits;      /* a key's, or SWITCH, COIN or TEST */
    } list[MAX_PRESSES];
    static int n = -1;
    static unsigned seen = ~0u;
    uint32_t bits = 0;
    int k, again = presented == seen && netting();     /* netplay's turns waiting for the other side read again */
    size_t o;
    seen = presented;
    if (n < 0) {        /* read once: a test's list runs to hundreds of presses */
        const char* p = getenv("CVS2_PRESS");
        n = 0;
        while (p != NULL && *p != 0 && n < MAX_PRESSES) {
            char name[16];
            unsigned at;
            size_t i;
            if (sscanf(p, "%u:%15[a-z0-9]", &at, name) == 2) {
                list[n].at = at;
                list[n].bits = 0;
                for (i = 0; i < sizeof once / sizeof once[0]; i++) {
                    if (strcmp(name, once[i].name) == 0) {
                        list[n].bits = once[i].bit;
                    }
                }
                for (i = 0; i < sizeof keys / sizeof keys[0]; i++) {
                    if (strcmp(name, keys[i].name) == 0) {
                        list[n].bits = keys[i].bit;
                    }
                }
                n++;
            }
            p = strchr(p, ',');
            p = p != NULL ? p + 1 : NULL;
        }
    }
    for (k = 0; k < n; k++) {
        for (o = 0; o < sizeof once / sizeof once[0] && list[k].bits != once[o].bit; o++) {
        }
        if (o < sizeof once / sizeof once[0]) {
            if (presented == list[k].at && !again) {
                *once[o].req = 1;
                list[k].bits = 0;       /* once: a restart's turns before its first frame read again */
            }
        } else if (presented >= list[k].at && presented < list[k].at + 5) {
            bits |= list[k].bits;
        }
    }
    return bits;
}

static void read_input(void) {
    static const struct {
        u32 key;
        uint32_t bit;
    } keymap[] = {
        { KEY_UP, JVS_UP }, { KEY_DOWN, JVS_DOWN }, { KEY_LEFT, JVS_LEFT }, { KEY_RIGHT, JVS_RIGHT },
        { KEY_START, JVS_START },
    };
    u32 held = hidKeysHeld(), down = hidKeysDown();
    size_t i;
    if (hunting) {
        hunt_done = hunt_frame(&input, presented);
        input.test = 0;
        quit_req |= hunt_done;
        return;
    }
    input.player[0] = pressed();
    input.player[1] = 0;
    input.coin = 0;
    input.test = test_req || ctr_options_test();
    test_req = 0;
    if (coin_req) {
        input.coin = 1;
        coin_req = 0;
    }
    if (held & KEY_SELECT) {
        if (down & KEY_START) {
            switch_req = 1;
        }
        if (down & KEY_B) {
            quit_req = 1;
        }
        if (down & KEY_Y) {
            dump_req = 1;
        }
        if (held & (KEY_START | KEY_B | KEY_Y)) {
            select_used = 1;
        }
        held &= ~(u32)(KEY_START | KEY_B | KEY_Y);
    } else if (hidKeysUp() & KEY_SELECT) {
        input.coin = !select_used;      /* SELECT let go on its own */
        select_used = 0;
    }
    for (i = 0; i < sizeof keymap / sizeof keymap[0]; i++) {
        if (held & keymap[i].key) {
            input.player[0] |= keymap[i].bit;
        }
    }
    input.player[0] |= ctr_options_keys(held);
}

/* CVS2_REC=file: each of the game's frames' input written there, and the saves and settings as they were at the
   start beside it (file.eeprom, .backup, .cfg, .vmu); CVS2_PLAY=file plays it again, from those, and ends with it */
enum { REC_SWITCH = 1, REC_QUIT = 2, REC_DUMP = 4, REC_RESTART = 8 };
typedef struct {
    uint32_t player;
    uint8_t coin, test, flags, unused;
} REC_FRAME;
static FILE *rec_f, *play_f;

/* a second's frames at a time written and flushed by a thread below the game's priority, so that a crash loses at
   most that and the SD card never holds up a frame */
#define REC_BATCH 60
static REC_FRAME rec_buf[2][REC_BATCH];
static unsigned rec_n, rec_half;
static volatile int rec_pending = -1, rec_quit;
static LightEvent rec_wake;
static Thread rec_thread;

static void rec_writer(void* arg) {
    (void)arg;
    for (;;) {
        LightEvent_Wait(&rec_wake);
        if (rec_pending >= 0) {
            fwrite(rec_buf[rec_pending], sizeof(REC_FRAME), REC_BATCH, rec_f);
            fflush(rec_f);
            __sync_synchronize();
            rec_pending = -1;
        }
        if (rec_quit) {
            return;
        }
    }
}

static void rec_put(const REC_FRAME* r) {
    if (rec_thread == NULL) {
        fwrite(r, sizeof *r, 1, rec_f);
        return;
    }
    rec_buf[rec_half][rec_n++] = *r;
    if (rec_n == REC_BATCH) {
        while (rec_pending >= 0) {
            svcSleepThread(1000000);
        }
        rec_pending = (int)rec_half;
        LightEvent_Signal(&rec_wake);
        rec_half ^= 1;
        rec_n = 0;
    }
}

static void rec_close(void) {
    if (rec_thread != NULL) {
        rec_quit = 1;
        LightEvent_Signal(&rec_wake);
        threadJoin(rec_thread, U64_MAX);
        threadFree(rec_thread);
        rec_thread = NULL;
        fwrite(rec_buf[rec_half], sizeof(REC_FRAME), rec_n, rec_f);
    }
    fclose(rec_f);
    rec_f = NULL;
}

/* a file copied whole: 0 if it couldn't be */
static int copy_file(const char* from, const char* to) {
    FILE* in = fopen(from, "rb");
    FILE* out;
    char buf[4096];
    size_t n;
    int ok;
    if (in == NULL) {
        return 0;
    }
    if ((out = fopen(to, "wb")) == NULL) {
        fclose(in);
        return 0;
    }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0 && fwrite(buf, 1, n, out) == n) {
    }
    ok = !ferror(in) && !ferror(out);
    fclose(in);
    return fclose(out) == 0 && ok;
}

static void rec_open(void) {
    const char* rec = getenv("CVS2_REC");
    const char* play = getenv("CVS2_PLAY");
    char to[1100];
    if (play != NULL) {
        play_f = fopen(play, "rb");
        host_log(play_f != NULL ? "input: played from %s (CVS2_PLAY)" : "input: no %s to play (CVS2_PLAY)", play);
    } else if (rec != NULL) {
        snprintf(to, sizeof to, "%s.eeprom", rec);
        copy_file(host_save_path("eeprom.bin"), to);
        snprintf(to, sizeof to, "%s.backup", rec);
        copy_file(host_save_path("backup.bin"), to);
        snprintf(to, sizeof to, "%s.cfg", rec);
        copy_file(host_save_path("cvs2.cfg"), to);
        snprintf(to, sizeof to, "%s.vmu", rec);
        copy_file(host_save_path("vmu_save_A1.bin"), to);
        rec_f = fopen(rec, "wb");
        if (rec_f != NULL) {
            s32 prio = 0x30;
            svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
            LightEvent_Init(&rec_wake, RESET_ONESHOT);
            rec_thread = threadCreate(rec_writer, NULL, 8 << 10, prio + 2 <= 0x3F ? prio + 2 : 0x3F, 0, false);
        }
        host_log(rec_f != NULL ? "input: recorded to %s, the saves beside it (CVS2_REC)" : "input: %s not written (CVS2_REC)",
                 rec);
    }
}

static void rec_frame(void) {
    REC_FRAME r;
    if (play_f != NULL) {
        if (fread(&r, sizeof r, 1, play_f) != 1) {
            quit_req = 1;
            return;
        }
        input.player[0] = r.player;
        input.coin = r.coin;
        input.test = r.test;
        switch_req = (r.flags & REC_SWITCH) != 0;
        quit_req = (r.flags & REC_QUIT) != 0;
        dump_req = (r.flags & REC_DUMP) != 0;
        restart_req = (r.flags & REC_RESTART) != 0;
    } else if (rec_f != NULL) {
        r.player = input.player[0];
        r.coin = (uint8_t)input.coin;
        r.test = (uint8_t)input.test;
        r.flags = (uint8_t)((switch_req ? REC_SWITCH : 0) | (quit_req ? REC_QUIT : 0) | (dump_req ? REC_DUMP : 0) |
                             (restart_req ? REC_RESTART : 0));
        r.unused = 0;
        rec_put(&r);
    }
}

static uint32_t* frame;      /* a shot's, or rd_soft's */
#ifdef CTR_SOFT
static int soft;            /* CVS2_SOFT, in a CTR_SOFT build */
#else
#define soft 0
#endif

/* the memory as a switch, a restart or a jump to the other program begins and ends */
static void memory_line(const char* when) {
    struct mallinfo mi = mallinfo();
    host_log("memory %s (frame %u): heap %lu KB in use, %lu KB taken from the system of %lu, %lu KB free in it, %lu KB "
             "past its top; linear heap %lu KB free",
             when, presented, (unsigned long)mi.uordblks >> 10, (unsigned long)mi.arena >> 10,
             (unsigned long)__ctru_heap_size >> 10, (unsigned long)mi.fordblks >> 10,
             (unsigned long)(fake_heap_end - (char*)sbrk(0)) >> 10, (unsigned long)linearSpaceFree() >> 10);
}

static int get_frame(void) {
    if (frame == NULL) {
        frame = host_try_malloc(RD_WIDTH * RD_HEIGHT * sizeof *frame);
    }
    return frame != NULL;
}

/* CVS2_SHOT_TAG=t, for test runs one after another: shot_t_n.bmp, and the log kept as cvs2_t.log (test_chain) */
static const char* shot_tag(void) {
    static char tag[20];
    const char* t = getenv("CVS2_SHOT_TAG");
    if (tag[0] == 0 && t != NULL && t[0] != 0 && strlen(t) < 8 && strspn(t, "abcdefghijklmnopqrstuvwxyz0123456789") == strlen(t)) {
        snprintf(tag, sizeof tag, "%s_", t);
    }
    return tag;
}

/* at a test run's own end: with CVS2_SHOT_TAG=t the log kept as cvs2_t.log, and with CVS2_ENV_NEXT=name that file of
   the game's folder put in env.txt's place, so that the next start runs the next test (the last names the player's
   own env.txt, kept under another name) */
static void test_chain(void) {
    const char* next = getenv("CVS2_ENV_NEXT");
    const char* tag = shot_tag();
    char name[32];
    if (tag[0] != 0) {
        snprintf(name, sizeof name, "cvs2_%.*s.log", (int)strlen(tag) - 1, tag);
        copy_file(CTR_LOG, name);
    }
    if (next != NULL && next[0] != 0 && strchr(next, '/') == NULL && strchr(next, ':') == NULL &&
        !copy_file(next, "env.txt")) {
        FILE* f = fopen("env.txt", "w");    /* no such file: an empty env.txt, so the next start plays, not tests */
        if (f != NULL) {
            fclose(f);
        }
    }
}

/* CVS2_SHOT=n,m,... */
static int want_shot(unsigned frame) {
    const char* list = getenv("CVS2_SHOT");
    char want[16];
    if (list == NULL) {
        return 0;
    }
    snprintf(want, sizeof want, "%u", frame);
    for (;;) {
        size_t n = strcspn(list, ",");
        if (n == strlen(want) && strncmp(list, want, n) == 0) {
            return 1;
        }
        if (list[n] == 0) {
            return 0;
        }
        list += n + 1;
    }
}

static void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

/* A BMP written to the SD card in 64 KB pieces, each at a multiple of 64 KB in the file. A real 3DS's card wrote the
   rows at 40 KB/s when they started 54 bytes in, after the header, in one call or in many (a shot took 31 s) */
#define SHOT_PIECE (64u << 10)

static u32 shot_slowest;    /* ticks: the last shot's slowest piece */

static int put_piece(int fd, const uint8_t* b, size_t n) {
    u64 t0 = svcGetSystemTick();
    while (n > 0) {
        ssize_t k = write(fd, b, n);
        if (k <= 0) {
            return 0;
        }
        b += k;
        n -= (size_t)k;
    }
    t0 = svcGetSystemTick() - t0;
    shot_slowest = t0 > shot_slowest ? (u32)t0 : shot_slowest;
    return 1;
}

/* 0 if the file couldn't be written whole. The rows, which a BMP has from the bottom, gathered a piece at a time */
static int save_bmp(const char* name, const uint32_t* px, int w, int h) {
    uint8_t* buf = memalign(32, SHOT_PIECE);
    size_t at = 54, row = (size_t)w * 4, done;
    int fd, ok = 1, y;
    shot_slowest = 0;
    if (buf == NULL || (fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0666)) < 0) {
        free(buf);
        return 0;
    }
    memset(buf, 0, 54);
    buf[0] = 'B';
    buf[1] = 'M';
    put32(buf + 2, 54 + (uint32_t)(w * h * 4));
    put32(buf + 10, 54);
    put32(buf + 14, 40);
    put32(buf + 18, (uint32_t)w);
    put32(buf + 22, (uint32_t)h);
    buf[26] = 1;
    buf[28] = 32;
    for (y = h - 1; y >= 0 && ok; y--) {
        const uint8_t* r = (const uint8_t*)(px + (size_t)y * w);
        for (done = 0; done < row && ok; ) {
            size_t k = row - done < SHOT_PIECE - at ? row - done : SHOT_PIECE - at;
            memcpy(buf + at, r + done, k);
            at += k;
            done += k;
            if (at == SHOT_PIECE) {
                ok = put_piece(fd, buf, at);
                at = 0;
            }
        }
    }
    if (ok && at > 0) {
        ok = put_piece(fd, buf, at);
    }
    ok &= close(fd) == 0;
    free(buf);
    return ok;
}

/* each shot asked for logged, saved (and how long that took) or why not: a test run that finds none can tell which */
static void save_shot(const char* name, uint32_t* px, int w, int h) {
    u64 t0 = svcGetSystemTick();
    if (save_bmp(name, px, w, h)) {
        host_log("shot: %s saved in %lu ms, its slowest 64 KB in %lu ms", name,
                 (unsigned long)((svcGetSystemTick() - t0) / (SYSCLOCK_ARM11 / 1000)),
                 (unsigned long)(shot_slowest / (SYSCLOCK_ARM11 / 1000)));
    } else {
        host_log("shot: %s not saved: %s", name, strerror(errno));
    }
}

/* the bottom screen as drawn, saved as name (tests) */
void ctr_shot_bottom(const char* name) {
    const u16* fb = (const u16*)gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, NULL, NULL);
    uint32_t* px = malloc(320 * 240 * sizeof *px);
    int x, y;
    if (px == NULL) {
        host_log("shot: %s not saved: no memory for the picture", name);
        return;
    }
    for (y = 0; y < 240; y++) {
        for (x = 0; x < 320; x++) {
            u32 v = fb[x * 240 + 239 - y];
            px[y * 320 + x] = (v >> 11) * 255 / 31 << 16 | (v >> 5 & 63) * 255 / 63 << 8 | (v & 31) * 255 / 31;
        }
    }
    save_shot(name, px, 320, 240);
    free(px);
}

#ifdef CTR_SOFT
/* rd_soft's frame halved, in the middle of the top screen */
static void show_soft(void) {
    u16 fw, fh;
    uint8_t* fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, &fw, &fh);
    int x, y;
    memset(fb, 0, (size_t)fw * fh * 3);
    for (x = 0; x < 320; x++) {
        uint8_t* col = fb + (size_t)(x + 40) * fw * 3;
        for (y = 0; y < 240; y++) {
            const uint32_t* s = frame + y * 2 * RD_WIDTH + x * 2;
            uint32_t a = s[0], b = s[1], c = s[RD_WIDTH], d = s[RD_WIDTH + 1];
            uint8_t* p = col + (size_t)(239 - y) * 3;
            p[0] = (uint8_t)(((a & 0xFF) + (b & 0xFF) + (c & 0xFF) + (d & 0xFF)) >> 2);
            p[1] = (uint8_t)(((a >> 8 & 0xFF) + (b >> 8 & 0xFF) + (c >> 8 & 0xFF) + (d >> 8 & 0xFF)) >> 2);
            p[2] = (uint8_t)(((a >> 16 & 0xFF) + (b >> 16 & 0xFF) + (c >> 16 & 0xFF) + (d >> 16 & 0xFF)) >> 2);
        }
    }
    gfxFlushBuffers();
    gfxSwapBuffers();
}
#endif

/* frame times in the log every STATS_FRAMES */
#define STATS_FRAMES 600
static uint64_t t_end, t_window, ticks_game, ticks_draw, ticks_wait;
static unsigned drawn;

static double ms(uint64_t ticks) {
    return (double)ticks * 1000.0 / SYSCLOCK_ARM11 / STATS_FRAMES;
}

static uint32_t linear_least = 0xFFFFFFFFu, window_least = 0xFFFFFFFFu;
static uint32_t heap_window_least = 0xFFFFFFFFu;     /* the heap past malloc's top, the room for a new block */

/* CVS2_FRAMELOG=FILE: a line a frame, kept in memory and written at exit, for CVS2_FRAMES frames (20000 without).
   Small, as it takes from the heap the game's textures want (an Old 3DS's 26 MB): the times in hundredths of a ms,
   the frame's own up to 42949672 ms, the parts' and the counts up to 65535 */
typedef struct {
    uint32_t frame;
    uint32_t game, draw, wait, gap, gd_ms, sync_ms;
    uint16_t conv_ms, tex_ms, lz_ms, open_ms, end_ms, adx_ms, fopen_ms, seek_ms, fclose_ms;
    uint16_t vbl_ms, gpuw_ms, lists_ms, draws_ms, fend_ms;
    uint16_t gd_kb, sync, req, open, conv, gd_wait, discard, luts, lut_words;
} FL_REC;
static FL_REC* fl_recs;
static uint32_t fl_n, fl_max;

static uint32_t fl_hund(uint64_t ticks) {
    return (uint32_t)((double)ticks * 100000.0 / SYSCLOCK_ARM11 + 0.5);
}

static uint16_t fl_part(uint64_t ns) {
    uint64_t c = (ns + 5000) / 10000;
    return (uint16_t)(c > 0xFFFF ? 0xFFFF : c);
}

static uint16_t fl_count(uint32_t n) {
    return (uint16_t)(n > 0xFFFF ? 0xFFFF : n);
}

static void fl_record(uint64_t t0, uint64_t t1, uint64_t t2, uint64_t prev_end, uint64_t prev_t2) {
    static int on = -1;
    FL_REC* r;
    if (on < 0) {
        on = getenv("CVS2_FRAMELOG") != NULL;
        fl_max = getenv("CVS2_FRAMES") != NULL && atol(getenv("CVS2_FRAMES")) > 0 ? (uint32_t)atol(getenv("CVS2_FRAMES")) + 1
                                                                                  : 20000;
        fl_recs = on ? malloc(fl_max * sizeof *fl_recs) : NULL;
        on = fl_recs != NULL;
    }
    if (!on || fl_n >= fl_max) {
        memset(&fl, 0, sizeof fl);
        return;
    }
    r = &fl_recs[fl_n++];
    r->frame = presented;
    r->game = prev_end ? fl_hund(t0 - prev_end) : 0;
    r->draw = fl_hund(t1 - t0);
    r->wait = fl_hund(t2 - t1);
    r->gap = prev_t2 ? fl_hund(t2 - prev_t2) : 0;
    r->gd_ms = (uint32_t)((fl.gd_ns + 5000) / 10000);
    r->sync_ms = (uint32_t)((fl.sync_ns + 5000) / 10000);
    r->conv_ms = fl_part(fl.conv_ns);
    r->tex_ms = fl_part(fl.tex_ns);
    r->lz_ms = fl_part(fl.lz_ns);
    r->open_ms = fl_part(fl.open_ns);
    r->end_ms = fl_part(fl.end_ns);
    r->adx_ms = fl_part(fl.adx_ns);
    r->fopen_ms = fl_part(fl.fopen_ns);
    r->seek_ms = fl_part(fl.seek_ns);
    r->fclose_ms = fl_part(fl.fclose_ns);
    r->vbl_ms = fl_part(fl.vbl_ns);
    r->gpuw_ms = fl_part(fl.gpuw_ns);
    r->lists_ms = fl_part(fl.lists_ns);
    r->draws_ms = fl_part(fl.draws_ns);
    r->fend_ms = fl_part(fl.fend_ns);
    r->gd_kb = fl_count(fl.gd_bytes >> 10);
    r->sync = fl_count(fl.gd_sync);
    r->req = fl_count(fl.gd_req);
    r->open = fl_count(fl.gd_open);
    r->conv = fl_count(fl.tex_conv);
    r->gd_wait = fl_count(fl.gd_wait);
    r->discard = (uint16_t)rd_discard;
    r->luts = fl_count(fl.luts);
    r->lut_words = fl_count(fl.lut_words);
    memset(&fl, 0, sizeof fl);
}

/* n, or v to hundredths, and a space, at p: without printf's floats, slow on an Old 3DS */
static char* fl_int(char* p, unsigned long n) {
    char d[12];
    int k = 0;
    do {
        d[k++] = (char)('0' + n % 10);
        n /= 10;
    } while (n != 0);
    while (k > 0) {
        *p++ = d[--k];
    }
    *p++ = ' ';
    return p;
}

/* hundredths of a ms as ms to two places */
static char* fl_ms(char* p, unsigned long c) {
    p = fl_int(p, c / 100);
    p[-1] = '.';
    *p++ = (char)('0' + c / 10 % 10);
    *p++ = (char)('0' + c % 10);
    *p++ = ' ';
    return p;
}

static void fl_write(void) {
    FILE* f;
    uint32_t i;
    if (fl_recs == NULL || (f = fopen(getenv("CVS2_FRAMELOG"), "w")) == NULL) {
        return;
    }
    setvbuf(f, NULL, _IOFBF, 256 << 10);    /* the SD card written in few calls */
    fprintf(f, "frame game draw wait gap gd_ms sync_ms gd_kb sync req open conv conv_ms gd_wait discard tex_ms lz_ms open_ms end_ms adx_ms fopen_ms seek_ms fclose_ms vbl_ms gpuw_ms lists_ms draws_ms fend_ms luts lut_words\n");
    for (i = 0; i < fl_n; i++) {
        FL_REC* r = &fl_recs[i];
        char line[400], *p = line;
        p = fl_int(p, r->frame);
        p = fl_ms(p, r->game);
        p = fl_ms(p, r->draw);
        p = fl_ms(p, r->wait);
        p = fl_ms(p, r->gap);
        p = fl_ms(p, r->gd_ms);
        p = fl_ms(p, r->sync_ms);
        p = fl_int(p, r->gd_kb);
        p = fl_int(p, r->sync);
        p = fl_int(p, r->req);
        p = fl_int(p, r->open);
        p = fl_int(p, r->conv);
        p = fl_ms(p, r->conv_ms);
        p = fl_int(p, r->gd_wait);
        p = fl_int(p, r->discard);
        p = fl_ms(p, r->tex_ms);
        p = fl_ms(p, r->lz_ms);
        p = fl_ms(p, r->open_ms);
        p = fl_ms(p, r->end_ms);
        p = fl_ms(p, r->adx_ms);
        p = fl_ms(p, r->fopen_ms);
        p = fl_ms(p, r->seek_ms);
        p = fl_ms(p, r->fclose_ms);
        p = fl_ms(p, r->vbl_ms);
        p = fl_ms(p, r->gpuw_ms);
        p = fl_ms(p, r->lists_ms);
        p = fl_ms(p, r->draws_ms);
        p = fl_ms(p, r->fend_ms);
        p = fl_int(p, r->luts);
        p = fl_int(p, r->lut_words);
        p[-1] = '\n';
        fwrite(line, 1, (size_t)(p - line), f);
    }
    fclose(f);
}

static void stats(uint64_t t0, uint64_t t1, uint64_t t2) {
    static uint64_t fl_prev_t2;
    uint32_t lin = linearSpaceFree(), heap = (uint32_t)(fake_heap_end - (char*)sbrk(0));
    linear_least = lin < linear_least ? lin : linear_least;
    window_least = lin < window_least ? lin : window_least;
    heap_window_least = heap < heap_window_least ? heap : heap_window_least;
    if (t_end != 0) {
        PROF_ADD(PZ_GAME, t0 - t_end);
        ticks_game += t0 - t_end;
        ticks_draw += t1 - t0;
        ticks_wait += t2 - t1;
    }
    fl_record(t0, t1, t2, t_end, fl_prev_t2);
    fl_prev_t2 = t2;
    t_end = t2;
    if (t_window == 0) {
        t_window = t2;
    } else if (presented % STATS_FRAMES == 0) {
        uint64_t r[CTR_TICKS];
        uint32_t c[CTR_COUNTS];
        ctr_render_stats(r, c);
        host_log("frames %u-%u: %.1f a second, %u drawn; game %.2f ms, drawing %.2f ms (GPU sync %.2f, lists %.2f of "
                 "which textures %.2f, translucent sort %.2f and list %.2f; draws %.2f, end %.2f), vblank wait %.2f ms", presented - STATS_FRAMES + 1, presented,
                 STATS_FRAMES * (double)SYSCLOCK_ARM11 / (double)(t2 - t_window), drawn, ms(ticks_game), ms(ticks_draw),
                 ms(r[CTR_TICKS_SYNC]), ms(r[CTR_TICKS_LISTS]), ms(r[CTR_TICKS_TEX]), ms(r[CTR_TICKS_SORT]), ms(r[CTR_TICKS_TRANS]), ms(r[CTR_TICKS_DRAW]),
                 ms(r[CTR_TICKS_END]), ms(ticks_wait));
        host_log("  a frame drawn: %.0f triangles in %.0f draws; %.1f textures made (%.0f texels), %.1f taken back as kept, %.1f let go for room",
                 (double)c[CTR_COUNT_TRIS] / (drawn ? drawn : 1), (double)c[CTR_COUNT_DRAWS] / (drawn ? drawn : 1),
                 (double)c[CTR_COUNT_MADE] / (drawn ? drawn : 1), (double)c[CTR_COUNT_TEXELS] / (drawn ? drawn : 1),
                 (double)c[CTR_COUNT_KEPT] / (drawn ? drawn : 1), (double)c[CTR_COUNT_FREED] / (drawn ? drawn : 1));
        host_log("  heap free %lu KB (least %lu KB), the textures holding %lu KB and the ROM cache %lu KB; the triangle "
                 "pool's parts laid out again %lu times, %lu triangles not drawn",
                 (unsigned long)heap >> 10, (unsigned long)heap_window_least >> 10, (unsigned long)(nl_tex_held() >> 10),
                 (unsigned long)(naomi_rom_held() >> 10), (unsigned long)c[CTR_COUNT_MOVED], (unsigned long)c[CTR_COUNT_DROPPED]);
        heap_window_least = 0xFFFFFFFFu;
        {
            static uint32_t deep_seen;
            uint32_t size, used;
            ctr_render_meshes(&size, &used);
            host_log("  %.1f model groups drawn by the GPU, a slice at a time (of %.1f groups), in %.1f runs, %.0f indices of "
                     "%.0f mesh vertices; their meshes %lu KB of %lu, %.2f made a frame (%.1f KB), %.2f refused for room; "
                     "linear heap free %lu KB (least %lu KB); lists built again after the wait in %lu frames; %.1f translucent "
                     "groups turned here for their depth, %.1f opaque ones flat to the screen (%.0f vertices)",
                     (double)c[CTR_COUNT_GROUPS] / (drawn ? drawn : 1),
                     (double)c[CTR_COUNT_GROUPS_ONCE] / (drawn ? drawn : 1), (double)c[CTR_COUNT_TL_RUNS] / (drawn ? drawn : 1),
                     (double)c[CTR_COUNT_TL_INDICES] / (drawn ? drawn : 1), (double)c[CTR_COUNT_TL_VERTS] / (drawn ? drawn : 1),
                     (unsigned long)used >> 10, (unsigned long)size >> 10, (double)c[CTR_COUNT_MESHES] / (drawn ? drawn : 1),
                     (double)c[CTR_COUNT_MESH_BYTES] / 1024.0 / (drawn ? drawn : 1),
                     (double)c[CTR_COUNT_MESH_FULL] / (drawn ? drawn : 1), (unsigned long)lin >> 10,
                     (unsigned long)window_least >> 10, (unsigned long)c[CTR_COUNT_EARLY_AGAIN],
                     (double)(rd_gpu_tl_deep_left - deep_seen) / (drawn ? drawn : 1),
                     (double)c[CTR_COUNT_FLAT_HERE] / (drawn ? drawn : 1), (double)c[CTR_COUNT_FLAT_VERTS] / (drawn ? drawn : 1));
            deep_seen = rd_gpu_tl_deep_left;
            if (rd_gpu_tl_alpha_pass) {
                static uint32_t alpha_seen;
                host_log("  %.1f translucent groups a frame drawn opaque texels first (CVS2_GPU_TL_ALPHA_PASS)",
                         (double)(rd_gpu_tl_alpha_passed - alpha_seen) / (drawn ? drawn : 1));
                alpha_seen = rd_gpu_tl_alpha_passed;
            }
            if (rd_gpu_tl_nearclip) {
                static uint32_t near_seen;
                host_log("  %.2f groups a frame near-clipped here (CVS2_TL_NEARCLIP)", (double)(rd_gpu_tl_near_left - near_seen) / (drawn ? drawn : 1));
                near_seen = rd_gpu_tl_near_left;
            }
            window_least = 0xFFFFFFFFu;
            if (c[CTR_COUNT_STAGES1] > 0) {
                host_log("  lists: %.2f of their 5 stages a frame on core 1, stages held back for the sound in %lu frames",
                         (double)c[CTR_COUNT_STAGES1] / (drawn ? drawn : 1), (unsigned long)c[CTR_COUNT_HELD]);
            }
        }
#ifdef CVS2_PROF
        {
            uint32_t p[5];
            ctr_flush_probe(p);
            host_log("  memory: %lu blocks, %lu in use; flushes of clean lines: 4 KB %lu to %lu ticks, 64 KB %lu",
                     (unsigned long)p[0], (unsigned long)p[1], (unsigned long)p[2], (unsigned long)p[3], (unsigned long)p[4]);
        }
#endif
        t_window = t2;
        ticks_game = ticks_draw = ticks_wait = 0;
        drawn = 0;
    }
}

/* with CVS2_SKIP set, drawing skipped when more than a frame behind, up to MAX_SKIP running; else every frame drawn */
#define MAX_SKIP 3
static int skip_frame(uint64_t now) {
    static uint64_t due;
    static int skipped, skip = -1;
    const uint64_t frame = (uint64_t)(SYSCLOCK_ARM11 / 59.831);
    if (skip < 0) {
        skip = getenv("CVS2_SKIP") != NULL;
    }
    due += frame;
    if (due + 30 * frame < now || due > now + frame) {
        due = now;      /* half a second behind, or the start */
    }
    if (now > due + frame && skipped < MAX_SKIP && skip) {
        skipped++;
        return 1;
    }
    skipped = 0;
    return 0;
}

/* the next frame skipped or not, before the game makes it: when it will end more than a frame late, by
   this frame's end and its game time again (skipped, its models aren't made) */
static void decide_next(uint64_t t0) {
    static uint64_t t_end;
    uint64_t now = svcGetSystemTick();
    rd_discard = !soft && !want_shot(presented + 1) && skip_frame(now + (t_end != 0 ? t0 - t_end : 0));
    t_end = now;
}

/* shot_n.bmp, and with CVS2_SOFT_SHOT in a CTR_SOFT build rd_soft's soft_n.bmp */
void host_present(void) {
    char name[48];
    int shot;
    uint64_t t0 = svcGetSystemTick(), t1;
#ifdef CVS2_PROF
    static uint32_t game_q[3];      /* CVS2_PERFZONES=2: the game's events, from one present's end to the next's start */
    static int game_on;
    if (game_on) {
        prof_perf_game(1, game_q);
    }
#endif
    PROF_PLACE(PP_PRESENT);
    ctr_presented = ++presented;
    if (presented == LOG_SETTLE) {
        ctr_log_settle();
    }
    ctr_rom_poll();
    shot = want_shot(presented);
    if (rd_discard) {
        rd_begin_frame();
        stats(t0, t0, t0);
        decide_next(t0);
        PROF_FRAME();
        return;
    }
    drawn++;
#ifdef CTR_SOFT
    if ((soft || (shot && getenv("CVS2_SOFT_SHOT") != NULL)) && get_frame()) {
        rd_end_frame(frame, RD_WIDTH);
        if (shot) {
            snprintf(name, sizeof name, soft ? "shot_%s%u.bmp" : "soft_%s%u.bmp", shot_tag(), presented);
            save_shot(name, frame, RD_WIDTH, RD_HEIGHT);
        }
    }
    if (soft) {
        show_soft();
    } else
#endif
    {
#ifdef CVS2_NETPLAY
        net_poll();     /* the other side's packets on either side of the frame's wait for the vertical blank */
#endif
        ctr_render_frame();
#ifdef CVS2_NETPLAY
        net_poll();
#endif
        /* CVS2_SHOT_SCREEN=1: the top screen's 400x240 (800x240 wide), as the display transfer makes it */
        int screen = getenv("CVS2_SHOT_SCREEN") != NULL && strcmp(getenv("CVS2_SHOT_SCREEN"), "0") != 0;
        if (shot && !get_frame()) {
            host_log("shot: shot_%u.bmp not saved: no memory for the picture", presented);
        } else if (shot && !ctr_render_read(frame, screen)) {
            host_log("shot: shot_%u.bmp not saved: the picture couldn't be read (no linear memory, or as logged)",
                     presented);
        } else if (shot) {
            snprintf(name, sizeof name, "shot_%s%u.bmp", shot_tag(), presented);
            ctr_render_step("taking a shot: saving it");
            save_shot(name, frame, screen ? ctr_render_top_w() : RD_WIDTH, screen ? 240 : RD_HEIGHT);
            ctr_render_step(NULL);
        }
    }
    rd_begin_frame();
    t1 = svcGetSystemTick();
    if (soft) {
        gspWaitForVBlank();
    }
    stats(t0, t1, svcGetSystemTick());
    PROF_ADD(PZ_PRESENT, t1 - t0);
    decide_next(t0);
    PROF_FRAME();
#ifdef CVS2_PROF
    prof_perf_game(0, game_q);
    game_on = 1;
#endif
}

/* CVS2_RAMMAP: the megabytes of each RAM the game has written */
static void ram_map(const char* name, const uint8_t* base, uint32_t size) {
    char map[(32u << 20 >> 18) + 1];
    uint32_t page, top = 0;
    size = size < 32u << 20 ? size : 32u << 20;
    for (page = 0; page < size >> 12; page++) {
        const uint32_t* w = (const uint32_t*)(base + (page << 12));
        int i, used = 0;
        for (i = 0; i < 1024 && !used; i++) {
            used = w[i] != 0;
        }
        if ((page & 63) == 0) {
            map[page >> 6] = '.';
        }
        if (used) {
            map[page >> 6] = '#';
            top = (page + 1) << 12;
        }
    }
    map[size >> 18] = 0;
    host_log("%s written (256 KB a mark): %s; up to +0x%lX", name, map, (unsigned long)top);
}

/* scale = stretch (or CVS2_STRETCH=1): the game across the top screen's 400 */
static int stretched(void) {
    const char* e = getenv("CVS2_STRETCH");
    if (e != NULL) {
        return strcmp(e, "0") != 0;
    }
    return config_get("scale") != NULL && strcmp(config_get("scale"), "stretch") == 0;
}

/* render = exact (or CVS2_RDQUALITY): 640x480 halved; else 320x240 */
static int full_size(void) {
    const char* q = getenv("CVS2_RDQUALITY") != NULL ? getenv("CVS2_RDQUALITY") : config_get("render");
    return q != NULL && strcmp(q, "exact") == 0;
}

/* wide = on or off (or CVS2_WIDE): the top screen's 800 columns, on by default on a New 3DS; -1 on the original
   2DS, which has no wide mode */
static int wide(int n3ds) {
    const char* e = getenv("CVS2_WIDE") != NULL ? getenv("CVS2_WIDE") : config_get("wide");
    u8 model = CFG_MODEL_3DS;
    if (R_SUCCEEDED(cfguInit())) {
        CFGU_GetSystemModel(&model);
        cfguExit();
    }
    if (model == CFG_MODEL_2DS) {
        return -1;
    }
    return e == NULL ? n3ds : strcmp(e, "1") == 0 || strcmp(e, "on") == 0;
}

/* env.txt's NAME=value lines, for test runs; "o3ds:NAME=value" only on an Old 3DS (or the Old 3DS test build),
   "n3ds:NAME=value" only on a New 3DS */
static void read_env(int old) {
    static char line[16 << 10];     /* a press list runs to kilobytes */
    FILE* f = fopen("env.txt", "r");
    while (f != NULL && fgets(line, sizeof line, f) != NULL) {
        char* name = line;
        char* eq = strchr(line, '=');
        int skip = 0;
        if (line[0] == '#' || eq == NULL) {
            continue;
        }
        if (strncmp(line, "o3ds:", 5) == 0 || strncmp(line, "n3ds:", 5) == 0) {
            skip = (line[0] == 'o') != old;
            name += 5;
        }
        *eq = 0;
        eq[1 + strcspn(eq + 1, "\r\n")] = 0;
        host_log("env: %s%s=%.48s%s%s", name == line ? "" : line[0] == 'o' ? "(o3ds) " : "(n3ds) ", name, eq + 1,
                 strlen(eq + 1) > 48 ? "..." : "", skip ? ", skipped on this model" : "");
        if (!skip) {
            setenv(name, eq + 1, 1);
        }
    }
    if (f != NULL) {
        fclose(f);
    }
}

/* the switches set by default on every model, from the console runs; env.txt's own value (=0: off) is kept */
static void set_defaults(void) {
    static const char* const on[][2] = { { "CVS2_LISTS_CORE1", "1" }, { "CVS2_LISTS1_ABOVE", "1" },
                                         { "CVS2_TEX_SEEN", "1" }, { "CVS2_GROUP_INFO", "1" },
                                         { "CVS2_LZ_CACHE", "1" }, { "CVS2_TEX_CURRENT", "1" },
                                         { "CVS2_RAW_BACK", "1" }, { "CVS2_LISTS1_STAGES", "5" },
                                         { "CVS2_MIXSIMD", "2" }, { "CVS2_PILLARS_ONCE", "1" },
                                         { "CVS2_PILLARS_LINE", "1" }, { "CVS2_MAP_SAME", "1" },
                                         { "CVS2_FRAG_INLINE", "1" }, { "CVS2_RAW_FRONT", "1" },
                                         { "CVS2_VRAM_FB", "1" }, { "CVS2_PREP_FAST", "1" },
                                         { "CVS2_PREP_FAST2", "1" }, { "CVS2_TEX_VRAM", "1" },
                                         { "CVS2_GPU_SPLIT", "1" }, { "CVS2_DRAW_COPY", "1" },
                                         { "CVS2_MEMCPY_FAST", "1" }, { "CVS2_SNDROOM", "1" },
                                         { "CVS2_ROM_ROLL", "1" }, { "CVS2_TEX_FROM_SERIAL", "1" },
                                         { "CVS2_ADX_AHEAD", "1" },
                                         { "CVS2_TEX_LEAN", "1" }, { "CVS2_SNDNATIVE", "3" },
                                         { "CVS2_ARMSMALL", "2" }, { "CVS2_GPU_WATCH", "1" },
                                         { "CVS2_FAR_CUT", "256" },
                                         { "CVS2_SLICE_CUT", "all" }, { "CVS2_RAW_BUFS", "1" },
                                         { "CVS2_TEX_UNPARK", "1" }, { "CVS2_LISTS1_YIELD", "14" },
                                         { "CVS2_GD_ASYNC", "1" }, { "CVS2_GD_AHEAD", "1" },
                                         { "CVS2_GD_NOBUF", "1" }, { "CVS2_ADX_THREAD", "1" },
                                         { "CVS2_ADX_FILL", "1" },
                                         { "CVS2_TEX_AHEAD", "1" }, { "CVS2_GD_NEXT", "1" },
                                         { "CVS2_TEX_KEEP_FREED", "1" }, { "CVS2_GD_STEP_KB", "256" },
                                         { "CVS2_GD_KEEP", "1" }, { "CVS2_GD_PROGS", "1" },
                                         { "CVS2_GD_TEAM", "1" },    /* the next fighters' packs read ahead */
                                         { "CVS2_GD_LOADS", "1" },   /* the game's queued loads on the reader */
                                         { "CVS2_ROM_DIRECT", "1" } };
    int i;
    for (i = 0; i < (int)(sizeof on / sizeof *on); i++) {
        if (getenv(on[i][0]) == NULL) {
            setenv(on[i][0], on[i][1], 0);
            host_log("default: %s=%s", on[i][0], on[i][1]);
        }
    }
}

volatile int ctr_ending;

/* the reason on the bottom screen until START, except in a test run (CVS2_FRAMES or CVS2_SHOT), which ends */
static int render_on;    /* ctr_render_init done, ctr_render_exit not yet */

static int fail(const char* text) {
    int test = getenv("CVS2_FRAMES") != NULL || getenv("CVS2_SHOT") != NULL;
    ctr_ending = 1;
    host_log("stopped: %s", text);
    if (!test) {
        ctr_tell("Capcom vs. SNK 2", text);
    }
    /* citro3d stopped before the screens it draws to */
    if (render_on) {
        ctr_render_exit();
        render_on = 0;
    }
    if (test) {
        /* a test run ends here, whatever else is still running */
        ctr_log_flush();
        fflush(stderr);
        svcExitProcess();
    }
    gfxExit();
    return 1;
}

void ctr_stop(const char* text) {
    ctr_save_flush();
    ctr_log_flush();
    ctr_audio_exit();
    fail(text);
    exit(1);
}

/* CVS2_GPU_WATCH: the sound stopped, the log closed and the reason shown until START (or for a minute), then the GPU
   reset for the HOME Menu, which APT is told to bring back. citro3d is left as it is: stopping it waits for the GPU.
   When a thread may be stuck too, the sound is only turned down, as stopping it waits for its thread. The wait reads
   the buttons only: APT's HOME would need the GPU. No stdio or atexit work at the end: another thread may hold its
   locks. A test run ends at once, and so does one already ending, whose buttons, screens and GPU may be gone */
void ctr_hung(const char* text, int cpu_too) {
    int i;
    if (ctr_ending || hidSharedMem == NULL) {
        svcExitProcess();
    }
    ctr_log_flush();
    fflush(stderr);
    if (getenv("CVS2_FRAMES") != NULL || getenv("CVS2_SHOT") != NULL) {
        fclose(stderr);
        svcExitProcess();
    }
    if (cpu_too) {
        ctr_audio_quiet();
    } else {
        ctr_audio_exit();
    }
    host_log("stopped: the GPU hung");
    ctr_log_flush();
    fflush(stderr);
    fsync(fileno(stderr));
    consoleClear();
    printf("Capcom vs. SNK 2\n\n%s\n\nPress START.\n", text);
    ctr_render_note();
    for (i = 0; i < 60 * 60; i++) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        svcSleepThread(16666667LL);
    }
    GSPGPU_ResetGpuCore();
    aptExit();
    svcExitProcess();
}

/* VRAM keeps what the last program left there: the top screen's two buffers black until the game draws, and the
   bottom's text flushed with them */
/* a switch or restart puts the layers' data back as it began: what this front end set in them, kept through it */
static void restarting(int after) {
    static uint32_t cache_bytes, ram_size;
    static int (*rom_short)(void);
#ifdef CVS2_PROF
    static void (*perf)(int at);
#endif
    if (render_on) {
        ctr_render_restart(after);
    }
    if (!after) {
        ctr_leaks_report(switch_req ? "at the switch" : "at the restart");
        cache_bytes = naomi_rom_cache_bytes;
        ram_size = host_ram_size;
        rom_short = naomi_rom_short;
#ifdef CVS2_PROF
        perf = aica_perf;
#endif
    } else {
        naomi_rom_cache_bytes = cache_bytes;
        host_ram_size = ram_size;     /* the Dreamcast's 16 MB alone, when that is all that was mapped */
        naomi_rom_short = rom_short;
#ifdef CVS2_PROF
        aica_perf = perf;
#endif
        ctr_rom_start();    /* the read-ahead as the ROM's reader */
    }
}

/* each step of the exit in the log, from the one before */
static uint64_t exit_tick;

static void exit_step(const char* what) {
    uint64_t now = svcGetSystemTick();
    host_log("exit: %s, %.1f ms", what, (double)(now - exit_tick) / (SYSCLOCK_ARM11 / 1000.0));
    exit_tick = now;
}

static void clear_top(void) {
    int i;
    for (i = 0; i < 2; i++) {
        u16 w, h;
        u8* fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, &w, &h);
        memset(fb, 0, (size_t)w * h * gspGetBytesPerPixel(gfxGetScreenFormat(GFX_TOP)));
        gfxFlushBuffers();
        gfxScreenSwapBuffers(GFX_TOP, false);
        gspWaitForVBlank();
    }
}

/* a step of the start, in the log at once, before its thread */
static void start_line(const char* what) {
    fprintf(stderr, "start: %s\n", what);
    fflush(stderr);
}

#ifdef CVS2_NETPLAY
/* the game stopped and started again, for the session the page chose or alone (as at a restart): 0 when it can't */
static int start_again(void) {
    if (!start_game() || ctr_rom_error != NULL) {
        return 0;
    }
    memory_line("after netplay's restart");
    rd_begin_frame();
    ctr_options_show();
    return 1;
}

/* the Netplay page (said: why the last session ended or couldn't start, shown first). While it chooses a session,
   the game is stopped, the other side looked for, and the game started again for the session or, when it doesn't
   start, alone and back on the page. 0 when the game couldn't start again */
static int net_page(const char* said) {
    ctr_audio_idle();
    while (ctr_netmenu(said)) {
        int on;
        if ((said = ctr_net_unable()) != NULL) {
            continue;
        }
        memory_line("before netplay's restart");
        host_restart();
        on = ctr_net_chosen();
        if (!start_again()) {
            return 0;
        }
        if (on) {
            return 1;
        }
        said = ctr_net_why();
    }
    ctr_options_show();
    return 1;
}

/* a session over, or left (LEAVE): logged and let go, and the game started again alone, the page saying why it
   ended. 0 to end the program: the game couldn't start again, or a test run without CVS2_NET_MENU, which ends with
   its session as it always has */
static int net_ended(int test_run, int left) {
    if (test_run && !left && !ctr_netmenu_scripted()) {
        return 0;
    }
    ctr_audio_idle();
    ctr_net_end();
    memory_line("before netplay's restart");
    host_restart();
    if (!start_again()) {
        return 0;
    }
    return left || net_page(ctr_net_why());
}
#endif

int ctr_vram_writable;

/* whether the CPU may write VRAM: the CIA maps it so (its .rsf), the Homebrew Launcher's 3dsx process only to be
   read, where the bottom screen's text in VRAM stopped the program at its first character. CVS2_VRAM_RO=1 runs a
   CIA the 3dsx's way */
static int vram_writable(void) {
    MemInfo mi;
    PageInfo pi;
    if (getenv("CVS2_VRAM_RO") != NULL && strcmp(getenv("CVS2_VRAM_RO"), "0") != 0) {
        return 0;
    }
    return !envIsHomebrew() ||
           (R_SUCCEEDED(svcQueryMemory(&mi, &pi, OS_VRAM_VADDR)) && (mi.perm & MEMPERM_WRITE) != 0);
}

int main(int argc, char** argv) {
    long frames_left;
    bool n3ds = false;
    int vram_fb;
    const char* serial_why;
    char* args[3] = { argc > 0 ? argv[0] : "cvs2", NULL, NULL };
#ifdef CVS2_NETPLAY
    int net_failed;
#endif

    /* the log first, each line written at once until its thread starts: a start that stops is seen in it */
    mkdir("sdmc:/3ds", 0777);
    mkdir(HOME, 0777);
    chdir(HOME);
    freopen(HOME "/" CTR_LOG, "w", stderr);
    start_line("the log open; the screens next");
    gfxInitDefault();
    consoleInit(GFX_BOTTOM, &console);
    APT_CheckNew3DS(&n3ds);
#ifndef OLD_3DS_TEST
    if (n3ds) {
        osSetSpeedupEnable(true);
    }
#endif
    start_line("the screens set; env.txt next");
#ifdef OLD_3DS_TEST
    read_env(1);
#else
    read_env(!n3ds);
#endif
    set_defaults();
    start_line("the log's thread next");
    ctr_log_start(stderr);
    host_log("memory %lu KB, heap %lu KB, linear %lu KB, main RAM %s", (unsigned long)(mem_total >> 10),
             (unsigned long)(__ctru_heap_size >> 10), (unsigned long)(__ctru_linear_heap_size >> 10),
             !ctr_ram_mapped ? "not mapped" : host_ram_size < RAM_SIZE ? "mapped (the Dreamcast's 16 MB)" : "mapped");
    /* CVS2_VRAM_FB=1: the screens' framebuffers in VRAM, libctru having no way to move the top's alone */
    vram_fb = getenv("CVS2_VRAM_FB") != NULL && strcmp(getenv("CVS2_VRAM_FB"), "0") != 0;
    ctr_vram_writable = vram_writable();
    if (!ctr_vram_writable) {
        host_log("VRAM: mapped here only to be read, so the screens' framebuffers and textures are written through "
                 "linear memory (CVS2_VRAM_FB and CVS2_TEX_VRAM=2 off)");
        vram_fb = 0;
    }
    if (vram_fb) {
        gfxExit();
        gfxInit(GSP_BGR8_OES, GSP_BGR8_OES, true);
        consoleInit(GFX_BOTTOM, &console);
        clear_top();
        host_log("framebuffers: in VRAM, %lu KB of it (CVS2_VRAM_FB)",
                 (unsigned long)(OS_VRAM_SIZE - vramSpaceFree()) >> 10);
    }
#ifdef OLD_3DS_TEST
    host_log("%s, 268 MHz (the test build has no speed-up)", n3ds ? "a New 3DS" : "an Old 3DS or 2DS");
#else
    host_log("%s, %s", n3ds ? "a New 3DS" : "an Old 3DS or 2DS", n3ds ? "804 MHz with the L2 cache" : "268 MHz");
#endif
    {
        uint32_t fpscr;
        /* round to nearest, flush denormals, default NaN, as the SH-4 */
        __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
        host_log("FPSCR %08lX at the start", (unsigned long)fpscr);
        fpscr = (fpscr & ~0x03C00000u) | 0x03000000u;
        __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr));
    }
    printf("Capcom vs. SNK 2\n");
#ifdef OLD_3DS_TEST
    printf("Old 3DS test build\n");
    host_log("Old 3DS test build");
#endif
    /* core 1: 80% for the sound, or 30% (Azahar's most) for the read-ahead; set before a thread runs there */
    {
        u32 limit = 0;
        if (!snd_enabled() || R_FAILED(APT_SetAppCpuTimeLimit(80)) || R_FAILED(APT_GetAppCpuTimeLimit(&limit)) ||
            limit < 80) {
            APT_SetAppCpuTimeLimit(30);
        }
    }
#ifdef CVS2_PROF
    prof_start();       /* before the ROM cache is sized */
    ctr_xmtr_bench();
#endif
#ifdef OLD_3DS_TEST
    serial_why = "serial: the Old 3DS test build";
#else
    /* Old 3DS: core 1 is the sound's; a New 3DS draws as an Old 3DS does unless CVS2_PIPE=1 */
    serial_why = !n3ds ? "serial: an Old 3DS"
                 : getenv("CVS2_PIPE") == NULL || strcmp(getenv("CVS2_PIPE"), "0") == 0 ? "serial: as an Old 3DS (CVS2_PIPE=1: core 2)"
                                                                                       : NULL;
    if (serial_why == NULL) {
        ctr_render_reserve();
    }
#endif
    {
        struct mallinfo mi = mallinfo();
        u32 free_heap = __ctru_heap_size - (u32)mi.arena;
        naomi_rom_cache_bytes = free_heap > CACHE_RESERVE + CTR_ROM_BUFFERS ? free_heap - CACHE_RESERVE - CTR_ROM_BUFFERS : 0;
        naomi_rom_short = heap_short;
#ifdef CVS2_PROF
        host_log("heap free at start-up %lu KB", (unsigned long)(free_heap >> 10));
#endif
        ctr_rom_start();
        host_log("ROM cache %lu KB", (unsigned long)(naomi_rom_cache_bytes >> 10));
    }
    /* a test's shots' frame out of the game's reserve, after the cache: the cache as it is in play, so that a test
       stops for want of it only when play would */
    if (getenv("CVS2_SHOT") != NULL) {
        get_frame();
    }
    /* the second frame for the lists on core 1 out of the reserve, the ROM cache as it is */
    if (serial_why != NULL && getenv("CVS2_LISTS_CORE1") != NULL && strcmp(getenv("CVS2_LISTS_CORE1"), "0") != 0 &&
        ctr_render_reserve()) {
        serial_why = NULL;
    }
    if (!naomi_map_ram()) {
        return fail("There is not enough memory for the game's RAM. On an Old 3DS, install the CIA, which has "
                    "more than the 3dsx.");
    }
#ifdef CTR_SOFT
    soft = getenv("CVS2_SOFT") != NULL;
#endif
    frames_left = getenv("CVS2_FRAMES") ? atol(getenv("CVS2_FRAMES")) : -1;
    host_divzero_install();
    /* CVS2_MODE=dc or arcade: the mode to start in, as a test (which else starts in the arcade) or a recording needs */
    if (getenv("CVS2_MODE") != NULL) {
        args[1] = strcmp(getenv("CVS2_MODE"), "dc") == 0 ? "--dc" : "--arcade";
    }
    if (!pick_game(args[1] != NULL ? 2 : 1, args)) {
        return fail("No game data.");
    }
#ifdef OLD_3DS_TEST
    n3ds = false;
#endif
    if (!soft && !ctr_render_init(full_size(), stretched(), wide(n3ds))) {
#ifdef CTR_SOFT
        host_log("no GPU renderer: drawing with rd_soft");
        soft = 1;
#else
        return fail("The GPU renderer could not start.");
#endif
    } else if (!soft) {
        render_on = 1;
        host_log("drawing: %s", serial_why != NULL ? serial_why : ctr_render_mode());
        if (vram_fb) {
            host_log("VRAM: %lu KB left with the render target", (unsigned long)vramSpaceFree() >> 10);
        }
    }
#ifdef CVS2_NETPLAY
    /* the other side found and its settings agreed before the game starts: the host's game is played. If it isn't,
       the game plays alone and the Netplay page says why (a test run without CVS2_NET_MENU ends there) */
    net_failed = !ctr_net_start();
    if (net_failed && frames_left >= 0 && !ctr_netmenu_scripted()) {
        ctr_ending = 1;
        if (render_on) {
            ctr_render_exit();
            render_on = 0;
        }
        ctr_log_flush();
        gfxExit();
        return 0;
    }
#endif
    rec_open();
    host_keep_start();
    host_restart_hook = restarting;
    rd_begin_frame();
    if (!start_game() || ctr_rom_error != NULL) {
        return fail(ctr_rom_error != NULL ? ctr_rom_error : "The game could not start: see " HOME "/" CTR_LOG ".");
    }
    ctr_audio_init();
    memory_line("after the start");
    {
        u32 limit = 0;
        if (R_SUCCEEDED(APT_GetAppCpuTimeLimit(&limit))) {
            host_log("core 1: %lu%% of its time for the game", (unsigned long)limit);
        }
    }
    ctr_options_show();
#ifdef CVS2_NETPLAY
    if (net_failed && !net_page(ctr_net_why())) {
        return fail(ctr_rom_error != NULL ? ctr_rom_error : "The game could not start: see " HOME "/" CTR_LOG ".");
    }
#endif
    hunting = frames_left >= 0 && hunt_init(0);
    state_test_on();    /* CVS2_STATE_TEST and the rest: what rollback's saves and loads cost here */
#ifdef CVS2_PROF
    /* inside PZ_GAME, which runs from one present's end to the next's start */
    uint32_t t_loop = prof_now();
#define LOOP_MARK() (t_loop = prof_now())
#define LOOP_ZONE(zone) do { uint32_t t_ = prof_now(); prof_add((zone), t_ - t_loop); t_loop = t_; } while (0)
#else
#define LOOP_MARK() ((void)0)
#define LOOP_ZONE(zone) ((void)0)
#endif
    while (aptMainLoop() && !quit_req) {
        LOOP_ZONE(PZ_GAME_APT);
        hidScanInput();
        switch (ctr_options_input()) {
        case OPT_SWITCH:
            switch_req = 1;
            break;
        case OPT_RESTART:
            restart_req = 1;
            break;
        case OPT_NET:
            net_req = 1;
            break;
        case OPT_LEAVE:
            leave_req = 1;
            break;
        }
        read_input();
        rec_frame();
        if (dump_req) {
            dump_req = 0;
            ctr_audio_dump();
        }
        LOOP_ZONE(PZ_GAME_INPUT);
        if (netting()) {
            switch_req = restart_req = 0;   /* either would stop this side's game */
        }
        if (switch_req || restart_req) {
            memory_line(switch_req ? "before the switch" : "before the restart");
            ctr_audio_idle();
            if (switch_req ? !switch_game() : (host_restart(), !start_game())) {
                break;
            }
            memory_line(switch_req ? "after the switch" : "after the restart");
            if (ctr_rom_error != NULL) {
                break;
            }
            switch_req = restart_req = 0;
            rd_begin_frame();
            ctr_options_show();
        }
#ifdef CVS2_NETPLAY
        if (leave_req && netting()) {
            leave_req = 0;
            if (!net_ended(frames_left >= 0, 1)) {
                break;
            }
            continue;
        }
        if (net_req && !netting()) {
            net_req = 0;
            if (!net_page(NULL)) {
                break;
            }
            continue;
        }
        net_req = leave_req = 0;
        if (netting()) {
            /* a frame held, or the other side's input not in yet: the next turn */
            if (!ctr_net_frame(&input, frames_left >= 0)) {
                if (net_over() && !net_ended(frames_left >= 0, 0)) {
                    break;
                }
                continue;
            }
        } else
#endif
        {
            state_test_before(&input, 0);
            naomi_run_frame();
            state_test_after(&input);
        }
        /* the arcade's test program, or the game again after it: the host's layers and the programs as they
           started */
        if (naomi_jump() != NULL) {
            const HOST_PROGRAM* next = naomi_jump();
            host_log("frame %u: %s", presented, next->test ? "the test program" : "the game again");
            memory_line("before the jump");
            ctr_audio_idle();
            ctr_save_flush();
            host_restart();
            host_keep_program(next);
            if (!naomi_init(next, game_path()) || ctr_rom_error != NULL) {
                break;
            }
            memory_line("after the jump");
            rd_begin_frame();
            ctr_options_show();
        }
        ctr_options_print();
        if (ctr_alloc_error != NULL) {
            ctr_log_flush();
            fail(ctr_alloc_error);                      /* not ctr_stop: the sound's thread may be the one waiting */
            exit(1);
        }
        LOOP_MARK();
        ctr_audio_frame();
        LOOP_ZONE(PZ_GAME_AUDIO);
        if (frames_left > 0 && --frames_left == 0) {
            break;
        }
#ifdef CVS2_NETPLAY
        if (netting() && net_over() && !net_ended(frames_left >= 0, 0)) {
            break;
        }
#endif
    }
    ctr_ending = 1;
    exit_tick = svcGetSystemTick();
    if (quit_req) {
        consoleClear();
        printf("Capcom vs. SNK 2\n\nClosing...\n");
        ctr_render_note();
    }
    if (rec_f != NULL) {
        rec_close();
    }
    ctr_audio_exit();
    exit_step("the sound stopped");
    ctr_save_flush();
    exit_step("the saves written");
#ifdef CVS2_NETPLAY
    if (netting()) {
        ctr_net_end();
    }
#endif
#ifdef CVS2_PROF
    prof_stop();
#endif
    host_stub_report();
    {
        struct mallinfo mi = mallinfo();
        host_log("heap in use %lu KB (most %lu KB of %lu), linear heap free %lu KB (least %lu KB)",
                 (unsigned long)mi.uordblks >> 10, (unsigned long)mi.arena >> 10, (unsigned long)__ctru_heap_size >> 10,
                 (unsigned long)linearSpaceFree() >> 10, (unsigned long)linear_least >> 10);
    }
    if (ctr_ram_mapped && getenv("CVS2_RAMMAP") != NULL) {
        ram_map("main RAM", (const uint8_t*)NAOMI_RAM_BASE, host_ram_size);
        ram_map("sound RAM", aica_sh4_ptr(0x00800000), aica_ram_size());
    }
    if (frames_left == 0 && !quit_req && getenv("CVS2_ENV_NEXT") != NULL) {
        host_log("test: the next start's env.txt from %s (CVS2_ENV_NEXT)", getenv("CVS2_ENV_NEXT"));
    }
    state_test_report();
    host_log("exit after %u frames", presented);
    exit_step("the reports");
    fl_write();
    exit_step("the frame log written");
    ctr_log_flush();
    exit_step("the log written");
    if (render_on) {
        ctr_render_exit();
        render_on = 0;
        clear_top();
        exit_step("drawing stopped");
    }
    if (ctr_rom_error != NULL) {
        return fail(ctr_rom_error);
    }
    gfxExit();
    exit_step("the screens closed");
    ctr_log_flush();
    if (frames_left == 0 && !quit_req) {
        test_chain();
    }
    return 0;
}
