/*
 * main_mister.c  The MiSTer front end: the game on the DE10-Nano's Cortex-A9, drawn by the Pinedra GPU core's OpenGL
 * (rd_gl1), its sound to /dev/MrAudio; each part's time a frame in the log
 */

#define _GNU_SOURCE     /* RUSAGE_THREAD */
#include <dirent.h>
#include <errno.h>
#include <execinfo.h>
#include <fcntl.h>
#include <malloc.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/syscall.h>

#include "mister_front.h"
#include "naomi_host.h"
#include "naomi_input.h"
#include "rd.h"
#include "../nl/nl_port.h"
#include "../sdl/custom_color.h"
#include "../sdl/input_delay.h"
#include "rd_gl1.h"
#include "frame_log.h"
#include "snd.h"
#include "snd_drv.h"
#include "../sdl/hunt.h"
#include "../sdl/menu_font.h"
#include "test_settings.h"
#ifdef CVS2_OSC
#include "../sdl/osc.h"
#endif
#ifdef CVS2_NETPLAY
#include "net_play.h"
#include "net_stats.h"
#include "net_opts.h"
#include "lobby.h"
#endif

int fl_timing;

void snd_close(void);

static HOST_INPUT input;
static unsigned presented;
static int test_run;
static int coin_req, test_req;
static int pause_pressed;     /* CVS2_PRESS's pause: a test's own */
/* CVS2_HUNT: both players' input from a script (port/sdl/hunt.c): a test run's, or a replay the wrapper starts,
   played as the game is (paced, with sound) */
static int hunting, hunt_done;
static int input_kept;     /* a held frame's script input, for the frame after it */

const HOST_INPUT* host_input(void) {
    return &input;
}

uint64_t mister_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

/* CVS2_PRESS=n:key,...: player 1 holds the key for 5 frames from frame n (p2key: player 2); coin at n. Read once. */
static struct {
    unsigned at;
    int side;                       /* 0, 1, or -1 for the coin */
    uint32_t bit;
} *presses;
static int npresses = -1;

static void read_presses(void) {
    static const struct {
        const char* name;
        uint32_t bit;
    } keys[] = {
        { "start", JVS_START }, { "up", JVS_UP }, { "down", JVS_DOWN }, { "left", JVS_LEFT }, { "right", JVS_RIGHT },
        { "b1", JVS_B1 }, { "b2", JVS_B2 }, { "b3", JVS_B3 }, { "b4", JVS_B4 }, { "b5", JVS_B5 }, { "b6", JVS_B6 },
        { "service", JVS_SERVICE },
    };
    const char* p = getenv("CVS2_PRESS");
    int room = 0;
    npresses = 0;
    while (p != NULL && *p != 0) {
        char name[16];
        unsigned at;
        size_t i;
        if (sscanf(p, "%u:%15[a-z0-9]", &at, name) == 2) {
            int side = name[0] == 'p' && name[1] == '2';
            const char* key = side ? name + 2 : name;
            uint32_t bit = 0;
            for (i = 0; i < sizeof keys / sizeof keys[0]; i++) {
                if (strcmp(key, keys[i].name) == 0) {
                    bit = keys[i].bit;
                }
            }
            if (strcmp(name, "coin") == 0) {
                side = -1;
            } else if (strcmp(name, "test") == 0) {
                side = -2;
            } else if (strcmp(name, "pause") == 0) {
                side = -3;
            }
            if (npresses == room) {
                void* q = realloc(presses, (size_t)(room = room * 2 + 64) * sizeof *presses);
                if (q == NULL) {
                    return;
                }
                presses = q;
            }
            presses[npresses].at = at, presses[npresses].side = side, presses[npresses].bit = bit;
            npresses++;
        }
        p = strchr(p, ',');
        p = p != NULL ? p + 1 : NULL;
    }
}

static uint32_t pressed(int side) {
    uint32_t bits = 0;
    int i;
    if (npresses < 0) {
        read_presses();
    }
    for (i = 0; i < npresses; i++) {
        if (side == 0 && presses[i].side == -1 && presented == presses[i].at) {
            coin_req = 1;
        }
        if (side == 0 && presses[i].side == -2 && presented == presses[i].at) {
            test_req = 1;
        }
        if (side == 0 && presses[i].side == -3 && presented == presses[i].at) {
            pause_pressed = 1;
        }
        if (presses[i].side == side && presented >= presses[i].at && presented < presses[i].at + 5) {
            bits |= presses[i].bit;
        }
    }
    return bits;
}

static void pace(void);

/* the pads, and the Test button, which the boot ROM takes to the arcade's test program (naomi_jump) */
/* after a jump to or from the test program, the Test button ignored until it is let go: the board's reboot took
   longer than a press, and the test program takes a press as its own */
static int test_release;
/* what is held as the lobby closes, ignored until it is let go: the press that answered it isn't the game's */
static uint32_t lobby_release[2];

static void read_input(void) {
    int i;
    if (hunting) {
        if (!test_run) {
            HOST_INPUT pads;
            memset(&pads, 0, sizeof pads);
            mister_input_read(&pads);   /* the menu button still quits */
        }
        hunt_done = hunt_frame(&input, presented);
        input.test = 0;
        if (hunt_done && !test_run) {
            hunting = 0;                /* the replay over: the pads play on */
        }
        return;
    }
    input.player[0] = pressed(0);
    input.player[1] = pressed(1);
    input.coin = coin_req;
    input.test = test_req;
    coin_req = 0, test_req = 0;
    if (!test_run) {
        mister_input_read(&input);
    }
#ifdef CVS2_NETPLAY
    if (net_on()) {
        input.test = 0;     /* netplay: no test program, which would stop this side's game */
    }
#endif
    if (test_release) {
        test_release = input.test;
        input.test = 0;
    }
    for (i = 0; i < 2; i++) {
        lobby_release[i] &= input.player[i];
        input.player[i] &= ~lobby_release[i];
    }
}

static uint32_t frame[RD_WIDTH * RD_HEIGHT];

/* The port's pause, from the OSD or a pad's Pause button: the frame it stops on stays shown with PAUSED on it, and no
   game frame runs and no sound is made until it ends. Not in netplay, while a replay or a test plays, or in the test
   program. */
static int paused, pause_grab;
static int watch_stops;             /* a match watched stops after the frame to come: its picture kept */
static int lobby_up;        /* the stopped game has the online lobby over it, or will once it stops */
static uint32_t frozen[RD_WIDTH * RD_HEIGHT];

static unsigned pause_not_now(void) {
#ifdef CVS2_NETPLAY
    if (net_on()) {
        return MISTER_PAUSE_NET;
    }
#endif
    if (hunting || test_run) {
        return MISTER_PAUSE_SCRIPT;
    }
    return naomi_program() != NULL && naomi_program()->test ? MISTER_PAUSE_TEST : 0;
}

/* each turn of the loop: an ask taken (the pause begins at the next frame, keeping the picture already shown), the
   state told */
static void pause_poll(void) {
    static const char* const why[] = { "", "", "netplay", "a replay or a test plays", "the test program is on" };
    static int turns;
    unsigned no = pause_not_now();
    if (pause_pressed && test_run && no == MISTER_PAUSE_SCRIPT) {
        no = 0;     /* the test's own */
    }
    if (paused && test_run && ++turns > (getenv("CVS2_PAUSE_TURNS") ? atoi(getenv("CVS2_PAUSE_TURNS")) : 60)) {
        pause_pressed = 1;
        no = 0;
    }
    if (mister_pause_asked() || pause_pressed) {
        pause_pressed = 0;
        turns = 0;
        if (no != 0) {
            host_log("pause: not now: %s", why[no]);
        } else if (paused) {
            paused = lobby_up = 0;
            host_log("pause: on again at frame %u", host_frame());
        } else {
            pause_grab = !pause_grab;
        }
    }
    mister_pause_state(no != 0 ? no : paused || pause_grab ? MISTER_PAUSE_PAUSED : MISTER_PAUSE_RUNNING);
}

/* a paused turn: the pads still read (the quit, the Pause button), the frame shown again */
static void pause_frame(void) {
    static uint32_t shown[RD_WIDTH * RD_HEIGHT];
    HOST_INPUT in;
    memset(&in, 0, sizeof in);
    mister_input_read(&in);
    memcpy(shown, frozen, sizeof shown);
#ifdef CVS2_NETPLAY
    if (net_watching()) {
        net_watch_pause_draw(shown, RD_WIDTH, RD_HEIGHT);
    } else
#endif
    menu_paused(shown, RD_WIDTH, RD_HEIGHT);
    mister_gl_show(shown);
    pace();
}

/* the game stopped with the lobby over it */
static void lobby_show(void) {
    if (!lobby_up) {
        lobby_up = 1;
        pause_grab = !paused;
        mister_lobby_open();
    }
}

/* The OSD's settings page: the arcade's settings as saved, set one at a time as the test menu saves them, crop=,
   volume=, unlock= and country= from cvs2.cfg, a restart to take them, and the test program. The settings, unlock, the test
   program and the restart are off in netplay, while a replay or a test plays, or in the test program; crop and the
   volume can change any time, since they only change how the game is shown and heard. */
static int restart_req, restart_fresh;
static int leave_req;       /* the lobby's match to be left */

#ifdef CVS2_NETPLAY
/* the session is the lobby's: a match, or one watched */
static int from_lobby(void) {
    return lobby_meeting() || net_watch_code()[0] != 0;
}
#endif

/* crop= as cvs2.cfg has it now */
static int crop_saved(void) {
    const char* v = config_get("crop");
    int crop = v != NULL ? atoi(v) : 0;
    return crop < 0 ? 0 : crop > RD_HEIGHT / 4 ? RD_HEIGHT / 4 : crop;
}

static void settings_poll(void) {
    static unsigned turn;
    int8_t values[MISTER_SET_VALUES] = { 0 };
    unsigned state = 0;
    int which, value, i, asked = mister_setting_asked(&which, &value);
    int dc = strstr(game_title(), "Dreamcast") != NULL, arcade = !dc && host_user_eeprom() != NULL;
    int crop = mister_gl_crop();
#ifdef CVS2_NETPLAY
    state |= net_on() ? MISTER_SETS_NET : 0;
#endif
    state |= hunting || test_run ? MISTER_SETS_SCRIPT : 0;
    state |= naomi_program() != NULL && naomi_program()->test ? MISTER_SETS_TEST : 0;
    if (asked && which == MISTER_SET_CROP && crop >= 0) {
        char text[8];
        snprintf(text, sizeof text, "%d", value < 0 ? 0 : value > RD_HEIGHT / 4 ? RD_HEIGHT / 4 : value);
        config_set("crop", text);
        host_log("settings: crop set to %s, taken at the next start", text);
    } else if (asked && which == MISTER_SET_PALETTES && value >= 0 && value < 3) {
        custom_color_turn(value - custom_color_shown());
        host_log("settings: palettes set to %s", custom_color_word());
    } else if (asked && which == MISTER_SET_VOLUME) {
        snd_save_volume(value);
        host_log("settings: volume set to %d", snd_volume());
#ifdef CVS2_NETPLAY
    } else if (asked && which == MISTER_SET_NETSTATS && value >= 0 && value <= STATS_ALL) {
        net_opt_stats_turn(value - net_opt_stats());
    } else if (asked && which == MISTER_SET_LOBBY && value == 0) {
        leave_req = from_lobby();
    } else if (asked && which == MISTER_SET_LOBBY && state == 0) {
        lobby_show();
#endif
    } else if (asked && state != 0) {
        host_log("settings: not now");
    } else if (asked && which == MISTER_SET_UNLOCK) {
        /* each game takes it as it starts */
        host_unlock = value != 0;
        config_set("unlock", host_unlock ? "all" : "off");
        host_log("settings: unlock set to %s, from the next game on", host_unlock ? "all" : "off");
    } else if (asked && which == MISTER_SET_BOSS) {
        host_boss_rush = value != 0;
        config_set("boss_rush", host_boss_rush ? "on" : "off");
        host_log("settings: boss rush set to %s, from the next game on", host_boss_rush ? "on" : "off");
    } else if (asked && which == MISTER_SET_DELAY) {
        input_delay_set(value);
        host_log("settings: input delay set to %d", input_delay());
    } else if (asked && which == MISTER_SET_REGION && !dc && value >= 0 && value < HOST_COUNTRIES) {
        config_set("country", host_country_names[value]);
        host_log("settings: country set to %s, taken at the next start", host_country_names[value]);
    } else if (asked && which == MISTER_SET_TEST && !dc) {
        paused = pause_grab = lobby_up = 0;
        test_req = 1;   /* the Test button, a frame's press */
        host_log("settings: the test program");
    } else if (asked && which == MISTER_SET_RESTART) {
        /* a new crop needs the screen set up again, so the program starts again; otherwise only the game does */
        restart_req = 1;
        restart_fresh = dc || (crop >= 0 && crop_saved() != crop);
    } else if (asked && arcade) {
        host_log("settings: %d set to %d: %s", which, value,
                 (which == MISTER_SET_DEFAULTS ? test_setting_defaults() : test_setting_set(which, value)) ? "saved"
                                                                                                              : "refused");
    }
    if (!asked && turn++ % 16 != 0) {
        return;
    }
    if (arcade) {
        for (i = 0; i < TS_COUNT; i++) {
            values[i] = (int8_t)test_setting(i);
        }
        state |= MISTER_SETS_SHOWN | (test_settings_waiting() ? MISTER_SETS_WAITING : 0);
    }
    state |= dc ? MISTER_SETS_DC : 0;
    values[MISTER_SET_CROP] = (int8_t)(crop >= 0 ? crop_saved() : -1);
    values[MISTER_SET_VOLUME] = (int8_t)snd_volume();
    values[MISTER_SET_UNLOCK] = (int8_t)(host_unlock != 0);
    values[MISTER_SET_BOSS] = (int8_t)(host_boss_rush != 0);
    values[MISTER_SET_DELAY] = (int8_t)input_delay();
    values[MISTER_SET_REGION] = (int8_t)config_country();
    values[MISTER_SET_PALETTES] = (int8_t)custom_color_shown();
#ifdef CVS2_NETPLAY
    values[MISTER_SET_LOBBY] = (int8_t)from_lobby();
    values[MISTER_SET_NETSTATS] = (int8_t)net_opt_stats();
    state |= MISTER_SETS_LOBBY;
#endif
    state |= MISTER_SETS_VOLUME | MISTER_SETS_UNLOCK | MISTER_SETS_BOSS | MISTER_SETS_PALETTES |
             MISTER_SETS_DELAY;
    state |= dc ? 0 : MISTER_SETS_TESTMENU | MISTER_SETS_REGION;
    state |= crop >= 0 && crop_saved() != crop ? MISTER_SETS_WAITING : 0;
    state |= arcade && config_country() != host_arcade.country ? MISTER_SETS_WAITING : 0;
    mister_settings_state(state, values, (int)sizeof values);
}

static void put32(unsigned char* p, uint32_t v) {
    p[0] = v & 0xFF, p[1] = v >> 8 & 0xFF, p[2] = v >> 16 & 0xFF, p[3] = v >> 24;
}

/* the PC's BMP (BITMAPV4HEADER), so shots compare with its */
static void save_bmp(const char* name, const uint32_t* argb, int w, int h) {
    unsigned char hd[122];
    FILE* f = fopen(name, "wb");
    int y;
    if (f == NULL) {
        return;
    }
    memset(hd, 0, sizeof hd);
    hd[0] = 'B', hd[1] = 'M';
    put32(hd + 2, sizeof hd + (uint32_t)(w * h * 4));
    put32(hd + 10, sizeof hd);
    put32(hd + 14, 108);
    put32(hd + 18, (uint32_t)w);
    put32(hd + 22, (uint32_t)h);
    hd[26] = 1, hd[28] = 32, hd[30] = 3;
    put32(hd + 34, (uint32_t)(w * h * 4));
    put32(hd + 54, 0x00FF0000), put32(hd + 58, 0x0000FF00), put32(hd + 62, 0x000000FF), put32(hd + 66, 0xFF000000);
    put32(hd + 70, 0x57696E20);
    fwrite(hd, sizeof hd, 1, f);
    for (y = h - 1; y >= 0; y--) {
        fwrite(&argb[(size_t)y * w], (size_t)w * 4, 1, f);
    }
    fclose(f);
}

/* CVS2_SHOT=n,m,...: frames saved as shot_n.bmp */
static int shot_wanted(unsigned n) {
    const char* list = getenv("CVS2_SHOT");
    char want[16];
    if (list == NULL) {
        return 0;
    }
    snprintf(want, sizeof want, "%u", n);
    for (;;) {
        size_t len = strcspn(list, ",");
        if (len == strlen(want) && strncmp(list, want, len) == 0) {
            return 1;
        }
        if (list[len] == 0) {
            return 0;
        }
        list += len + 1;
    }
}

static void screenshot(const uint32_t* px, const char* kind) {
    char name[40];
    if (shot_wanted(presented)) {
        snprintf(name, sizeof name, "shot_%u%s.bmp", presented, kind);
        save_bmp(name, px, RD_WIDTH, RD_HEIGHT);
    }
}

static double frame_rate;
static uint64_t next_frame;

#ifdef CVS2_NETPLAY
/* netplay's schedule: a frame each vblank of the display, counted by the clock at the boards' rate (the display's is a
   little faster, and a count that runs ahead of it is put back). Netplay holds frames when ahead; with
   CVS2_NET_CATCHUP=1 it also makes up frames run late unshown (up to half a second) and runs net_step's extra ones. */
#define NET_PERIOD_US (858.0 * 525.0 / 27.0)
static double net_debt;
static uint64_t net_t0;
static int64_t net_counted;         /* the frames run and held, against the vblanks since net_t0 */
static unsigned net_held, net_held_last, net_extra, net_late;
static int net_hide;                /* a frame run unshown: nothing drawn or swapped */
static int net_waited;
#ifdef CVS2_NETPLAY
#endif

static int64_t net_behind(void) {
    uint64_t now = mister_us();
    int64_t d;
    if (net_t0 == 0) {
        net_t0 = now;
    }
    d = (int64_t)((double)(now - net_t0) / NET_PERIOD_US) - net_counted;
    if (d < 0 || d > 30) {
        net_counted += d;
        d = 0;
    }
    return d;
}

static void net_hold(void) {
    uint64_t until = mister_us() + (uint64_t)NET_PERIOD_US;
    net_counted++;
    net_held++, net_held_last = host_frame();
    if (net_held <= 200) {
        host_log("netplay: frame %u held", net_held_last);
    }
    mister_gl_hold();
    while (mister_us() < until) {
        usleep(1000);
        net_poll();
    }
}

static void net_unshown(void) {
    int discard = rd_discard;
    net_hide = 1, rd_discard = 1;
    if (net_frame(&input, test_run)) {
        net_counted++;
        mister_audio_frame();
    }
    net_hide = 0, rd_discard = discard;
    if (hunting) {
        read_input();   /* a script's input is a frame's: the next for the frame after */
    }
}
#endif

/* after cvs2.cfg is read: its rate, for the timer, the scan (mister_pinedra.c) and the sound */
static void pace_init(void) {
    frame_rate = test_run && getenv("CVS2_FPS") == NULL ? 0 : config_rate();
}

double mister_rate(void) {
    return frame_rate > 0 ? frame_rate : config_rate();
}

int mister_test_run(void) {
    return test_run;
}

/* by the clock, unless the swap waited for the core's vblank: a sleep to the frame's time, so the game's thread
   (SCHED_FIFO) leaves CPU0 to the others meanwhile */
static void pace(void) {
    static int said;
    uint64_t now, step;
    if (!said) {
        said = 1;
        if (mister_gl_vsynced()) {
            host_log("pacing: the swap at the output's vblank (vsync)");
        } else if (frame_rate > 0) {
            host_log("pacing: the game's timer at %.2f Hz, the swap not waiting for a vblank", frame_rate);
        } else {
            host_log("pacing: none (a test run without vsync or CVS2_FPS: as fast as it goes)");
        }
    }
    if (frame_rate <= 0 || mister_gl_vsynced()) {
        return;
    }
    step = (uint64_t)(1000000.0 / frame_rate);
    now = mister_us();
    if (next_frame == 0 || now > next_frame + step * 4) {
        next_frame = now;
    }
    if (now < next_frame) {
        struct timespec t;
        uint64_t at = next_frame;
        t.tv_sec = (time_t)(at / 1000000u), t.tv_nsec = (long)(at % 1000000u) * 1000;
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL) == EINTR) {
        }
    }
    next_frame += step;
}

/* each part's time a frame, logged every CVS2_STATS frames (in a run of CVS2_FRAMES, 300 unless set; else none) */
typedef struct {
    uint64_t sum, most, last;
} SPAN;

enum { T_GAME, T_CPU, T_DRAW, T_OUT, T_SOUND, T_MAKE, T_WAIT, T_FRAME, T_OSC, T_SPANS };
/* cpu: the game's time on its CPU (the rest of game it waited for one); sound: the game's thread's part; make: the
   sound's own thread's; wait: the game's for it */
static const char* const span_names[T_SPANS] = { "game", "cpu", "draw", "out", "sound", "make", "wait", "frame",
                                                         "osc" };
static SPAN spans[T_SPANS];
static unsigned stat_frames, stat_every;
static uint64_t present_us, present_cpu, stat_start;
static long stat_switches;

static uint64_t cpu_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

/* the game's thread taken off its CPU for another */
static long switches(void) {
    struct rusage r;
    getrusage(RUSAGE_THREAD, &r);
    return r.ru_nivcsw;
}

/* the frame's parts timed: a run that logs its stats or its frames (each clock read is a system call on the A9: none a
   frame in play) */
int mister_timed;

static uint64_t span_us(void) {
    return mister_timed ? mister_us() : 0;
}

static uint64_t span_cpu(void) {
    return mister_timed ? cpu_us() : 0;
}

/* the process's page faults so far: the major ones read a page from the card */
static void faults(long* major, long* minor) {
    struct rusage r;
    if (!mister_timed) {
        *major = *minor = 0;
        return;
    }
    getrusage(RUSAGE_SELF, &r);
    *major = r.ru_majflt;
    *minor = r.ru_minflt;
}

static long draw_major;             /* the last frame's major faults while it was drawn */

static void span_add(int i, uint64_t us) {
    spans[i].sum += us;
    spans[i].most = us > spans[i].most ? us : spans[i].most;
    spans[i].last = us;
}

/* the process's resident memory in KB, or (anon) the part no file backs: what the kernel can't take back */
static unsigned rss_kb(int anon) {
    unsigned long size = 0, resident = 0, shared = 0;
    FILE* f = fopen("/proc/self/statm", "r");
    if (f != NULL) {
        if (fscanf(f, "%lu %lu %lu", &size, &resident, &shared) != 3) {
            resident = shared = 0;
        }
        fclose(f);
    }
    return (unsigned)((anon ? resident - shared : resident) * (unsigned long)sysconf(_SC_PAGESIZE) / 1024);
}

/* the process's other threads (the GL driver's, the sound's, the writers'), each one's CPU time read a frame for the
frame log; sound: the one named SDLAudio */
#define TASKS 24
static struct {
    int tid, sound;
    uint64_t last;
} tasks[TASKS];
static int ntasks;

static uint64_t task_cpu_us(int tid) {
    struct timespec t;
    clockid_t c = (clockid_t)(~(unsigned)tid << 3 | 6);     /* the kernel's per-thread CPU clock (CPUCLOCK_SCHED) */
    if (clock_gettime(c, &t) != 0) {
        return 0;
    }
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

static void tasks_find(void) {
    DIR* d = opendir("/proc/self/task");
    struct dirent* e;
    int me = (int)syscall(SYS_gettid);
    ntasks = 0;
    while (d != NULL && (e = readdir(d)) != NULL && ntasks < TASKS) {
        char path[64], name[32] = "";
        FILE* f;
        int tid = atoi(e->d_name);
        if (tid <= 0 || tid == me) {
            continue;
        }
        snprintf(path, sizeof path, "/proc/self/task/%d/comm", tid);
        f = fopen(path, "r");
        if (f != NULL) {
            if (fgets(name, sizeof name, f) == NULL) {
                name[0] = 0;
            }
            fclose(f);
        }
        tasks[ntasks].tid = tid;
        tasks[ntasks].sound = strncmp(name, "SDLAudio", 8) == 0;
        tasks[ntasks].last = task_cpu_us(tid);
        ntasks++;
    }
    if (d != NULL) {
        closedir(d);
    }
}

/* the other threads' CPU time since the last call, and the sound thread's part of it */
static void tasks_cpu(unsigned* others, unsigned* sound) {
    int i;
    *others = *sound = 0;
    for (i = 0; i < ntasks; i++) {
        uint64_t now = task_cpu_us(tasks[i].tid), d = now >= tasks[i].last ? now - tasks[i].last : 0;
        tasks[i].last = now;
        *others += (unsigned)d;
        *sound += tasks[i].sound ? (unsigned)d : 0;
    }
}

/* from the kernel's schedstat: the game thread's time waiting for a CPU it could have run on, and the wrapper's
   (MiSTer_CVS2, which reads the pads into shared memory every 8 ms) turns on a CPU and its time waiting for one */
static int sched_fd = -1, pad_fd = -1;

static void schedstat(int fd, uint64_t* wait_us, uint64_t* turns) {
    char b[96];
    unsigned long long run, wait, n_turns;
    ssize_t n = fd >= 0 ? pread(fd, b, sizeof b - 1, 0) : 0;
    *wait_us = *turns = 0;
    if (n > 0) {
        b[n] = 0;
        if (sscanf(b, "%llu %llu %llu", &run, &wait, &n_turns) == 3) {
            *wait_us = wait / 1000, *turns = n_turns;
        }
    }
}

/* the wrapper's process, 0 when the game runs without it */
static int wrapper_pid(void) {
    DIR* d = opendir("/proc");
    struct dirent* e;
    int pid = 0;
    while (d != NULL && pid == 0 && (e = readdir(d)) != NULL) {
        char path[300], name[32] = "";
        FILE* f;
        if (atoi(e->d_name) <= 0) {
            continue;
        }
        snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
        if ((f = fopen(path, "r")) != NULL) {
            if (fgets(name, sizeof name, f) != NULL && strncmp(name, "MiSTer_CVS2", 11) == 0) {
                pid = atoi(e->d_name);
            }
            fclose(f);
        }
    }
    if (d != NULL) {
        closedir(d);
    }
    return pid;
}

static int wrapper_schedstat(void) {
    char path[64];
    int pid = wrapper_pid();
    snprintf(path, sizeof path, "/proc/%d/schedstat", pid);
    return pid > 0 ? open(path, O_RDONLY) : -1;
}

/* CVS2_TASKS=file: every task on the system with its CPU, its run time and its time waiting for a CPU (in
   microseconds, from schedstat), at the frame log's 300th frame and at the end: who else ran in between */
static void tasks_snapshot(const char* when) {
    const char* path = getenv("CVS2_TASKS");
    DIR *d, *t;
    struct dirent *e, *k;
    FILE* f = path != NULL ? fopen(path, "a") : NULL;
    if (f == NULL) {
        return;
    }
    fprintf(f, "snapshot %s %u\n", when, presented);
    {
        static const char* const whole[] = { "/proc/stat", "/proc/interrupts", "/proc/softirqs" };
        size_t i;
        for (i = 0; i < sizeof whole / sizeof *whole; i++) {
            FILE* g = fopen(whole[i], "r");
            char line[512];
            while (g != NULL && fgets(line, sizeof line, g) != NULL) {
                fprintf(f, "%s %s", whole[i], line);
            }
            if (g != NULL) {
                fclose(g);
            }
        }
    }
    for (d = opendir("/proc"); d != NULL && (e = readdir(d)) != NULL;) {
        char dir[288];
        if (atoi(e->d_name) <= 0) {
            continue;
        }
        snprintf(dir, sizeof dir, "/proc/%s/task", e->d_name);
        for (t = opendir(dir); t != NULL && (k = readdir(t)) != NULL;) {
            char file[576], line[512], comm[64] = "?";
            unsigned long long run = 0, wait = 0;
            int cpu = -1;
            char* q2;
            FILE* g;
            if (atoi(k->d_name) <= 0) {
                continue;
            }
            snprintf(file, sizeof file, "%s/%s/schedstat", dir, k->d_name);
            if ((g = fopen(file, "r")) != NULL) {
                if (fscanf(g, "%llu %llu", &run, &wait) != 2) {
                    run = wait = 0;
                }
                fclose(g);
            }
            snprintf(file, sizeof file, "%s/%s/stat", dir, k->d_name);
            if ((g = fopen(file, "r")) != NULL) {
                if (fgets(line, sizeof line, g) != NULL) {
                    char *open = strchr(line, '('), *close = strrchr(line, ')');
                    if (open != NULL && close != NULL && close > open) {
                        int i;
                        char* q = close + 2;
                        snprintf(comm, sizeof comm, "%.*s", (int)(close - open - 1), open + 1);
                        for (i = 3; i < 39 && q != NULL; i++) {     /* field 39: the CPU it last ran on */
                            q = strchr(q, ' ');
                            q = q != NULL ? q + 1 : NULL;
                        }
                        cpu = q != NULL ? atoi(q) : -1;
                    }
                }
                fclose(g);
            }
            for (q2 = comm; *q2 != 0; q2++) {
                *q2 = *q2 == ' ' ? '_' : *q2;
            }
            fprintf(f, "%s %s %s %d %llu %llu\n", e->d_name, k->d_name, comm, cpu, run / 1000, wait / 1000);
        }
        if (t != NULL) {
            closedir(t);
        }
    }
    if (d != NULL) {
        closedir(d);
    }
    fclose(f);
}

/* CVS2_FRAMELOG=file: each frame's parts in microseconds, the sound queue and the memory, to see where its time goes;
   then the GL's part of draw (with CVS2_GL_TIMES=1 its state, textures and draw calls timed), what it sent, the times
   the game's thread was put off its CPU, and the other threads' CPU time */
static FILE* frame_file;

static void frame_log(void) {
    FILE* f;
    static int tried;
    static unsigned rss, anon, heap;
    int i;
    if (!tried) {
        const char* path = getenv("CVS2_FRAMELOG");
        tried = 1;
        frame_file = path != NULL ? fopen(path, "w") : NULL;
        if (frame_file != NULL) {
            /* written at the end: the card is mounted sync, and each of glibc's own 8 KB writes held the game's
               thread 5 to 13 ms, a frame lost every 2 s. A buffer of its own, as glibc takes no size without one */
            char* buf = malloc(1 << 22);
            if (buf != NULL) {
                setvbuf(frame_file, buf, _IOFBF, 1 << 22);
            }
            f = frame_file;
            fprintf(f, "n");
            for (i = 0; i < T_SPANS; i++) {
                fprintf(f, " %s", span_names[i]);
            }
            fprintf(f, " queued dry dropped rss_kb anon_kb heap_kb build state tex calls uploads up_kb cluts remakes"
                       " batches tris offcpu others sound_cpu present_cpu waited pad_turns pad_wait\n");
            sched_fd = open("/proc/thread-self/schedstat", O_RDONLY);
            pad_fd = wrapper_schedstat();
        }
    }
    f = frame_file;
    if (f == NULL) {
        return;
    }
    if (presented % 300 == 1) {
        tasks_find();   /* threads come and go: the driver's, the writers' */
    }
    if (presented == 300) {
        tasks_snapshot("start");
    }
    /* every 30 s: mallinfo walks malloc's free lists, and with /proc's reads took a turn 1 to 3 ms */
    if (presented % 1800 == 0 || rss == 0) {
        struct mallinfo m = mallinfo();
        rss = rss_kb(0);
        anon = rss_kb(1);
        heap = (unsigned)(m.uordblks + m.hblkhd) / 1024;   /* malloc's blocks in use, the heap's and mapped */
    }
    fprintf(f, "%u", presented);
    for (i = 0; i < T_SPANS; i++) {
        fprintf(f, " %u", (unsigned)spans[i].last);
    }
    fprintf(f, " %u %u %u %u %u %u", mister_audio_queued, mister_audio_dry, mister_audio_dropped, rss, anon, heap);
    {
        static long last_off;
        static uint64_t last_present, last_wait, last_pad_wait, last_pad_turns;
        const RD_GL1_STATS* g = mister_gl_stats();
        unsigned others, sound;
        long off = switches();
        uint64_t wait, turns, pad_wait, pad_turns;
        tasks_cpu(&others, &sound);
        schedstat(sched_fd, &wait, &turns);
        schedstat(pad_fd, &pad_wait, &pad_turns);
        fprintf(f, " %u %u %u %u %d %u %d %d %d %d %ld %u %u %u %u %u %u\n", g->us_build, g->us_state, g->us_tex,
                g->us_calls, g->uploads, g->upload_bytes / 1024, g->cluts, g->remakes, g->batches, g->tris,
                off - last_off, others, sound, (unsigned)(present_cpu - last_present), (unsigned)(wait - last_wait),
                (unsigned)(pad_turns - last_pad_turns), (unsigned)(pad_wait - last_pad_wait));
        last_off = off, last_present = present_cpu, last_wait = wait;
        last_pad_turns = pad_turns, last_pad_wait = pad_wait;
    }
}

static RD_GL1_STATS gl_sum;     /* the frames' since the last log */

/* what holds the memory: malloc's (its main arena), the ROM cache, the textures, rd_gl1's */
static void memory_line(void) {
    struct mallinfo m = mallinfo();
    char gl[96];
    RD_GL1_MEMORY g;
    mister_gl_memory(&g);
    snprintf(gl, sizeof gl, ", GL %d textures %.1f MB, arrays %.1f MB", g.textures, g.texels / 1048576.0,
             g.arrays / 1048576.0);
    host_log("memory: %u MB (%u anonymous); malloc arena %.1f in use %.1f free %.1f mapped %.1f MB; ROM cache %.1f MB, "
             "textures %.1f MB%s", rss_kb(0) / 1024, rss_kb(1) / 1024, m.arena / 1048576.0, m.uordblks / 1048576.0,
             m.fordblks / 1048576.0, m.hblkhd / 1048576.0, naomi_rom_held() / 1048576.0, nl_tex_held() / 1048576.0,
             gl);
}

/* a frame over 50 ms, as it happens: its parts, its page faults, its GL uploads, and with CVS2_LOAD_TIMES its
   texture loads, unpacks and decompression */
static void slow_frame(uint64_t took, long major, long minor) {
    const RD_GL1_STATS* g = mister_gl_stats();
    FRAME_LOG f = fl;
    memset(&fl, 0, sizeof fl);
    if (took < 50000 || stat_every == 0) {
        return;
    }
    if (fl_timing) {
        host_log("slow frame %u: loads %u (%u unpacked) %.1f ms, unpacks %.1f ms, lz %.1f ms, disc %.1f ms", presented,
                 f.tex_calls, f.tex_conv, f.tex_ns / 1e6, f.conv_ns / 1e6, f.lz_ns / 1e6, f.gd_ns / 1e6);
    }
    host_log("slow frame %u: %.1f ms: game %.1f cpu %.1f draw %.1f out %.1f sound %.1f make %.1f wait %.1f; "
             "faults %ld major (%ld drawing), %ld minor; gl %d uploads %u KB, build %.1f draw %.1f ms",
             presented, took / 1000.0, spans[T_GAME].last / 1000.0, spans[T_CPU].last / 1000.0,
             spans[T_DRAW].last / 1000.0, spans[T_OUT].last / 1000.0, spans[T_SOUND].last / 1000.0,
             spans[T_MAKE].last / 1000.0, spans[T_WAIT].last / 1000.0, major, draw_major, minor, g->uploads,
             g->upload_bytes / 1024, g->us_build / 1000.0, g->us_draw / 1000.0);
}

/* the time between one frame's measured part and the next's, over CVS2_STALL_MS (50 unless set): whether the game's
   thread ran (its CPU time), waited (its voluntary switches: a read, a lock), was put off its CPU for another, or read
   pages from the card. Only in a run that logs its stats: the clock reads are system calls on the A9 */
typedef struct {
    uint64_t at, cpu;
    long waits, preempted, major;
} GAP;

static uint64_t stall_us = 50000;

static void gap_mark(GAP* g) {
    struct rusage r;
    long minor;
    if (stat_every == 0) {
        return;
    }
    g->at = mister_us();
    g->cpu = cpu_us();
    getrusage(RUSAGE_THREAD, &r);
    g->waits = r.ru_nvcsw;
    g->preempted = r.ru_nivcsw;
    faults(&g->major, &minor);
}

static void gap_check(const GAP* from) {
    GAP now;
    if (from->at == 0 || stat_every == 0) {
        return;
    }
    gap_mark(&now);
    if (now.at - from->at >= stall_us) {
        host_log("stall before frame %u: %.1f ms between frames: the game's thread on its CPU %.1f ms, %ld waits, put off "
                 "its CPU %ld times, %ld pages read", presented + 1, (now.at - from->at) / 1000.0,
                 (now.cpu - from->cpu) / 1000.0, now.waits - from->waits, now.preempted - from->preempted,
                 now.major - from->major);
    }
}

static void stats_frame(void) {
    char line[600];
    int i, n;
    uint64_t now;
    if (stat_every == 0) {
        memset(&gl_sum, 0, sizeof gl_sum);
        memset(spans, 0, sizeof spans);
        return;
    }
    now = mister_us();
    if (stat_start == 0) {
        stat_start = now;
    }
    if (++stat_frames < stat_every) {
        return;
    }
    n = snprintf(line, sizeof line, "frames %u-%u:", presented - stat_frames, presented);
    for (i = 0; i < T_SPANS; i++) {
        n += snprintf(line + n, sizeof line - n, " %s %.2f (%.2f)", span_names[i],
                      spans[i].sum / 1000.0 / stat_frames, spans[i].most / 1000.0);
    }
    snprintf(line + n, sizeof line - n, " ms, %.2f fps, sound queued %u, taken off its CPU %.1f times a frame, %u MB",
             stat_frames * 1e6 / (double)(now - stat_start), mister_audio_queued,
             (double)(switches() - stat_switches) / stat_frames, rss_kb(0) / 1024);
    stat_switches = switches();
    host_log("%s", line);
    host_log("gl: build %.2f draw %.2f ms, %.1f uploads %.0f batches %.0f tris %.0f verts a frame",
             gl_sum.us_build / 1000.0 / stat_frames, gl_sum.us_draw / 1000.0 / stat_frames,
             (double)gl_sum.uploads / stat_frames,
             (double)gl_sum.batches / stat_frames, (double)gl_sum.tris / stat_frames, (double)gl_sum.verts / stat_frames);
    memset(&gl_sum, 0, sizeof gl_sum);
    if (presented % 1800 < stat_every) {
        memory_line();  /* every 30 s, with the frame log's: see frame_log */
    }
    memset(spans, 0, sizeof spans);
    stat_frames = 0;
    stat_start = now;
}

static void gl_sum_add(const RD_GL1_STATS* g) {
    gl_sum.us_build += g->us_build, gl_sum.us_draw += g->us_draw;
    gl_sum.uploads += g->uploads;
    gl_sum.batches += g->batches, gl_sum.tris += g->tris;
    gl_sum.verts += g->verts;
}

/* piped: frame n's shot read once the next is drawn, on the drawing thread */
static void gl_shot(unsigned n) {
    static unsigned pending;
    static uint32_t px[RD_WIDTH * RD_HEIGHT];
    char name[40];
    if (pending != 0) {
        rd_gl1_read_shown(px);
        snprintf(name, sizeof name, "shot_%u.bmp", pending);
        save_bmp(name, px, RD_WIDTH, RD_HEIGHT);
        pending = 0;
    }
    if (shot_wanted(n)) {
        pending = n;
    }
}

/* the frame handed to the drawing thread (its shot made by rd_soft here first), the last one's stats taken, then
   the next vblank waited for */
static void present_piped(uint64_t start) {
    uint64_t handed;
    presented++;
    if (shot_wanted(presented)) {
        rd_end_frame(frame, RD_WIDTH);
        screenshot(frame, "_soft");
    }
    mister_gl_hand(presented);
    gl_sum_add(mister_gl_stats());
    handed = span_us();
    span_add(T_DRAW, mister_gl_draw_us());
    mister_gl_next();
    span_add(T_OUT, span_us() - handed);
    present_us += span_us() - start;
}

static unsigned gl_pending;      /* the frame whose shot the GL frame gives next time */

/* the shot of the frame shown before, read back from the GL frame (the driver reads it while the new one is drawn) */
static void read_pending(void) {
    char name[40];
    if (gl_pending != 0) {
        rd_gl1_read_shown(frame);
        snprintf(name, sizeof name, "shot_%u.bmp", gl_pending);
        save_bmp(name, frame, RD_WIDTH, RD_HEIGHT);
        gl_pending = 0;
    }
}

/* a frame with the library's text (the arcade's test program): drawn by rd_soft, the text over it, and shown whole */
static void present_text(uint64_t start) {
    int wanted;
    presented++;
    wanted = shot_wanted(presented);
    rd_end_frame(frame, RD_WIDTH);
    nl_print_draw(frame, RD_WIDTH);
    if (wanted) {
        screenshot(frame, "_soft");
    }
    rd_gl1_show(frame);
    read_pending();
    if (wanted) {
        gl_pending = presented;
    }
    rd_begin_frame();
    span_add(T_DRAW, span_us() - start);
    mister_gl_swap();
    pace();
    present_us += span_us() - start;
}

/* the lists drawn by the core's GPU; a shot drawn by rd_soft too, and read back a frame later (the driver reads the
   frame shown before, the new one being drawn yet) */
static void present_gl(uint64_t start) {
    uint64_t drawn;
    long major, minor, after;
    if (nl_print_chars() > 0) {
        present_text(start);
        return;
    }
    faults(&major, &minor);
    mister_gl_draw();
    faults(&after, &minor);
    draw_major = after - major;
    gl_sum_add(&rd_gl1_stats);
    presented++;
    read_pending();
    if (shot_wanted(presented)) {
        rd_end_frame(frame, RD_WIDTH);
        screenshot(frame, "_soft");
        gl_pending = presented;
    }
    rd_begin_frame();
    drawn = span_us();
    span_add(T_DRAW, drawn - start);
#ifdef CVS2_NETPLAY
    net_poll();     /* the other side's packets on either side of the swap's wait for the vblank, not a frame later */
    if (!host_read_busy()) {
        net_ahead();    /* the frame's work is done (no disc read in flight writes main RAM): a kept frame's mark */
    }
#endif
    mister_gl_swap();
#ifdef CVS2_NETPLAY
    net_poll();
#endif
    span_add(T_OUT, span_us() - drawn);
    pace();
    present_us += span_us() - start;
}

/* CVS2_STATELOG=file: a hash of each frame's program data, and every 60th frame's main RAM too, to show that a setting
   changes nothing the game does */
static void state_log(void) {
    static FILE* f;
    static int tried;
    const HOST_PROGRAM* const programs[] = {
#ifdef CVS2_ARCADE
        &arc_program,
#endif
#ifdef CVS2_US
        &us_program,
#endif
        &dc_program
    };
    uint32_t h[4] = { 0, 0, 0, 0 };
    size_t i, k;
    if (!tried) {
        tried = 1;
        f = getenv("CVS2_STATELOG") != NULL ? fopen(getenv("CVS2_STATELOG"), "w") : NULL;
    }
    if (f == NULL) {
        return;
    }
    for (k = (presented + 1) % 60 == 0 ? 0 : 1; k < 1 + 2 * sizeof programs / sizeof programs[0]; k++) {
        const uint32_t *w, *end;
        if (k == 0) {
            w = HOST_RAM(SH4_RAM_BASE), end = w + host_ram_size / 4;
        } else {
            const HOST_SPAN* sp = &programs[(k - 1) / 2]->span;
            w = (const uint32_t*)(k & 1 ? sp->data : sp->bss);
            end = (const uint32_t*)(k & 1 ? sp->data_end : sp->bss_end);
        }
        for (; w + 4 <= end; w += 4) {
            for (i = 0; i < 4; i++) {
                h[i] = (h[i] ^ w[i]) * 0x01000193u;
            }
        }
    }
    fprintf(f, "%u %08x%08x%08x%08x\n", presented + 1, h[0], h[1], h[2], h[3]);
}

/* Late frames: a gap between frames over 1.5 of the game's, by one clock read a frame. A line for each minute that
   had one, and the run's summary at the exit */
static struct {
    uint64_t last, minute_at, played;
    unsigned frames, late, worst_at, minute_late, minute_worst_at;
    uint32_t worst_us, minute_worst_us;
} run;

/* a pause or a restart: the gap after it isn't a late frame */
static void frames_idle(void) {
    run.last = 0;
}

static void frames_mark(void) {
    uint64_t now = mister_us();
    if (run.last != 0) {
        uint32_t us = (uint32_t)(now - run.last);
        run.played += now - run.last;
        run.frames++;
        if (us > 1.5e6 / mister_rate() && presented > 60) {     /* not the start's first second */
            run.late++, run.minute_late++;
            mister_sys_late(presented, us);
            if (us > run.worst_us) {
                run.worst_us = us, run.worst_at = presented;
            }
            if (us > run.minute_worst_us) {
                run.minute_worst_us = us, run.minute_worst_at = presented;
            }
        }
    }
    run.last = now;
    if (run.minute_at == 0) {
        run.minute_at = now;
    } else if (now - run.minute_at >= 60000000u) {
        if (run.minute_late != 0) {
            host_log("frames: %u late in the last minute, the worst %.1f ms at frame %u", run.minute_late,
                     run.minute_worst_us / 1000.0, run.minute_worst_at);
        }
        run.minute_late = 0, run.minute_worst_us = 0, run.minute_at = now;
    }
}

static void frames_report(void) {
    double s = run.played / 1e6;
    char worst[80] = "";
    if (run.late != 0) {
        snprintf(worst, sizeof worst, " (the worst %.1f ms at frame %u)", run.worst_us / 1000.0, run.worst_at);
    }
    host_log("exit: played %d:%02d, %u frames, %.2f a second, %u late%s", (int)s / 60, (int)s % 60, presented,
             s > 0 ? run.frames / s : 0.0, run.late, worst);
    if (nl_tex_clashes != 0) {
        host_log("textures: %u hash matches told apart by their bytes", nl_tex_clashes);
    }
}

void host_present(void) {
    uint64_t start = span_us(), cpu = span_cpu();
#ifdef CVS2_NETPLAY
    if (net_hide) {
        rd_begin_frame();
        return;
    }
#endif
    state_log();
    if (pause_grab && !watch_stops && !mister_gl_piped()) {
        /* the pause starts on the frame the player sees now: read back from the core, which gives the frame shown
           before the one just handed to it. That new frame is never shown, so the picture doesn't step on. After a
           skip in a match watched it would be the old place, so there the new frame is drawn, below */
        mister_gl_draw();
        rd_gl1_read(frozen);
        rd_begin_frame();
        pause_grab = 0;
        paused = 1;
        host_log("pause: at frame %u", host_frame());
        return;
    }
    if (pause_grab) {
        rd_end_frame(frozen, RD_WIDTH);
        pause_grab = 0;
        paused = 1;
        host_log("pause: at frame %u", host_frame());
#ifdef CVS2_NETPLAY
        if (watch_stops) {      /* its pause is shown next, over this */
            rd_begin_frame();
            return;
        }
#endif
    }
    mister_prof_phase = 1;
    if (mister_gl_piped()) {
        present_piped(start);
    } else {
        present_gl(start);
    }
    present_cpu += span_cpu() - cpu;
    mister_prof_phase = 0;
}

int mister_pin(int cpu) {
    cpu_set_t set;
    if (getenv("CVS2_PIN") == NULL || atoi(getenv("CVS2_PIN")) == 0) {
        return 0;
    }
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof set, &set) != 0) {
        host_log("pin: CPU %d: %s", cpu, strerror(errno));
        return 0;
    }
    return 1;
}

/* a thread started from the game's has its CPU, which Pinedra's driver pins to CPU0: the threads that write to the
   card go to CPU1, where their bursts don't hold the game */
void mister_on_cpu1(void) {
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(1, &set);
    sched_setaffinity(0, sizeof set, &set);
}

#ifndef SCHED_RESET_ON_FORK
#define SCHED_RESET_ON_FORK 0x40000000
#endif

/* The game thread runs SCHED_FIFO at priority 10 (CVS2_GAME_FIFO=P another, 0 none), so no ordinary task takes CPU0
   from it while it runs: the driver's thread there and the kernel's workers run while it waits for the swap, as about
   7 ms of each frame (the kernel's real-time limit still leaves them 5% of each second). It halved q6398-1's frames
   over 18 ms. The threads it starts after are ordinary ones (SCHED_RESET_ON_FORK: the image's read ahead took it
   298 ms as one of its own priority). Not while the wrapper's pad loop can run only on CPU0 (an older MiSTer_CVS2):
   in a heavy stretch the game never waits, and the pads went unread for 13 frames. Without FIFO it runs at nice -10
   (CVS2_GAME_NICE=N another). After the game's start, so a first start's unpacking runs as an ordinary task. */
static void game_priority(void) {
    const char* fifo = getenv("CVS2_GAME_FIFO");
    const char* nice = getenv("CVS2_GAME_NICE");
    int p = fifo != NULL ? atoi(fifo) : 10, w = wrapper_pid();
    cpu_set_t on;
    if (p > 0 && w > 0 && sched_getaffinity(w, sizeof on, &on) == 0 && CPU_ISSET(0, &on) && !CPU_ISSET(1, &on)) {
        host_log("game thread: not SCHED_FIFO: the wrapper's pads are read on CPU0 only");
        p = 0;
    }
    if (p > 0) {
        struct sched_param sp;
        sp.sched_priority = p;
        if (sched_setscheduler(0, SCHED_FIFO | SCHED_RESET_ON_FORK, &sp) == 0) {
            host_log("game thread: SCHED_FIFO %d", p);
            return;
        }
        host_log("game thread: SCHED_FIFO %d: %s", p, strerror(errno));
    }
    p = nice != NULL ? atoi(nice) : -10;
    if (setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), p) != 0) {
        host_log("game thread: nice %d: %s", p, strerror(errno));
    }
}

void* host_try_malloc(size_t bytes) {
    return malloc(bytes);
}

void* host_try_calloc(size_t n, size_t size) {
    return calloc(n, size);
}

void host_out_of_memory(const char* what, size_t bytes) {
    host_log("stopped: out of memory: %s of %lu bytes failed", what, (unsigned long)bytes);
    mister_save_flush();
    exit(1);
}

/* the switches set by default, env.txt's own value kept: the sound CPU's driver as C and the mixer's 32x16
   multiplies (the same samples), as on the 3DS and the PSP; the arcade's sound costs 9.7 ms a frame so, 11 ms not.
   And the Dreamcast's files read ahead on the disc's reader (dc_gd.c), the same bytes in the same frames */
static void set_defaults(void) {
    static const char* const on[][2] = { { "CVS2_SNDNATIVE", "3" }, { "CVS2_MIXSIMD", "2" },   { "CVS2_GD_AHEAD", "1" },
                                         { "CVS2_GD_NEXT", "1" },     { "CVS2_GD_KEEP", "1" }, { "CVS2_GD_PROGS", "1" },
                                         { "CVS2_GD_TEAM", "1" } };
    size_t i;
    for (i = 0; i < sizeof on / sizeof *on; i++) {
        if (getenv(on[i][0]) == NULL) {
            setenv(on[i][0], on[i][1], 0);
            if (stat_every != 0) {
                host_log("default: %s=%s", on[i][0], on[i][1]);
            }
        }
    }
}

/* SIGTERM (the wrapper's restart) and SIGINT: the run ends at the frame's end, as a quit does */
static volatile sig_atomic_t stop_req;

static void on_stop(int sig) {
    (void)sig;
    stop_req = 1;
}

int mister_stopping(void) {
    return stop_req;
}

/* an abort or a fault: the thread's stack to stderr (the run's log), by address, for addr2line on the build's
   unstripped binary; then the signal as it would have been */
extern char __executable_start[], etext[];

static void say(const char* s, int n) {
    if (n > 0 && write(2, s, (size_t)n) < 0) {
        return;
    }
}

static void on_fatal(int sig, siginfo_t* info, void* context) {
    const uintptr_t* sp = (const uintptr_t*)((const ucontext_t*)context)->uc_mcontext.arm_sp;
    void* at[64];
    char text[64];
    const unsigned long* r = &((const ucontext_t*)context)->uc_mcontext.arm_r0;
    int n = backtrace(at, 64), i;
    mister_log_rescue();
    say(text, snprintf(text, sizeof text, "fatal signal %d at %08lx, its registers:\n", sig,
                       (unsigned long)(uintptr_t)info->si_addr));
    for (i = 0; i < 16; i += 4) {     /* r0-r10, fp, ip, sp, lr, pc */
        say(text, snprintf(text, sizeof text, "  %08lx %08lx %08lx %08lx\n", r[i], r[i + 1], r[i + 2], r[i + 3]));
    }
    say(text, snprintf(text, sizeof text, "its stack:\n"));
    backtrace_symbols_fd(at, n, 2);
    /* the unwinder stops at abort(): the words on the stack that point into the program, the callers among them */
    say(text, snprintf(text, sizeof text, "words on its stack that point into the program:\n"));
    for (i = 0; i < 2048; i++) {
        uintptr_t w = sp[i];
        if (w >= (uintptr_t)__executable_start && w < (uintptr_t)etext) {
            say(text, snprintf(text, sizeof text, "  sp+%d %08lx\n", i * 4, (unsigned long)w));
        }
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

static void fatal_install(void) {
    static const int sigs[] = { SIGABRT, SIGSEGV, SIGBUS, SIGILL };
    struct sigaction sa;
    void* at[4];
    size_t i;
    backtrace(at, 4);   /* libgcc loaded now, not in the handler with the heap broken */
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_fatal;
    sa.sa_flags = SA_SIGINFO;
    for (i = 0; i < sizeof sigs / sizeof *sigs; i++) {
        sigaction(sigs[i], &sa, NULL);
    }
}

/* the game stopped, its layers as they were when the program started; what they hold outside them let go first */
static void game_stop(void) {
    mister_audio_idle();
    mister_save_flush();
    rd_soft_quit();     /* it draws the text screens */
    host_restart();
    malloc_trim(0);     /* what was let go, back to the system: tens of MB after a match */
}

#ifdef CVS2_NETPLAY
/* the game started again: with the match just agreed, or alone as before. 0 when it can't go on */
static int game_again(void) {
    if (!start_game()) {
        return 0;
    }
    test_settings_started();
    rd_begin_frame();
    frames_idle();
    return 1;
}

/* the lobby's match over, left or never begun: the game alone, with the lobby over it */
static int match_end(void) {
    if (net_on()) {
        host_log("netplay: %u frames held (the last at frame %u), %u run unshown to make up for late ones, %u more "
                 "for the other side", net_held, net_held_last, net_late, net_extra);
        net_report();
    }
    mister_input_stay();
    leave_req = 0;
    mister_net_end();
    mister_lobby_stats();
    game_stop();
    if (!game_again()) {
        return 0;
    }
    lobby_show();
    return 1;
}

/* the match the lobby made, or the one to watch */
static int match_begin(const char* watch) {
    paused = pause_grab = lobby_up = 0;
    game_stop();
    net_debt = 0, net_t0 = 0, net_counted = 0, net_waited = 0, input_kept = 0;
    net_held = net_held_last = net_extra = net_late = 0;
    return (watch != NULL ? mister_net_watch(watch) : mister_net_match()) ? game_again() : match_end();
}

/* once a turn: what the others do, a player asking for a match, and the match to begin or end. 1: the game was started
   again, -1: it couldn't be */
static int lobby_poll(void) {
    const char* watch = NULL;
    int in_match = net_on() && from_lobby(), ok;
    if (lobby_state() == LOBBY_OFF && !in_match) {
        return 0;
    }
    lobby_tick((double)mister_us() / 1000.0);
    if (in_match) {
        if (!leave_req && !net_over() && (!mister_input_quit() || stop_req)) {
            return 0;
        }
        ok = match_end();
    } else if (!net_on() && (watch = lobby_watch_wanted()) != NULL) {
        ok = match_begin(watch);
    } else if (net_on() || lobby_state() != LOBBY_MATCHED) {
        /* over the test program too: its question can't wait */
        if (!net_on() && lobby_asked() != NULL && (pause_not_now() == 0 || pause_not_now() == MISTER_PAUSE_TEST)) {
            lobby_show();
        }
        return 0;
    } else {
        ok = match_begin(NULL);
    }
    return ok ? 1 : -1;
}
#endif

int main(int argc, char** argv) {
    long frames_left = getenv("CVS2_FRAMES") ? atol(getenv("CVS2_FRAMES")) : -1;
    uint64_t frame_start = 0;
    GAP gap = { 0 };
    test_run = frames_left >= 0;
#ifdef CVS2_NETPLAY
    /* CVS2_NET="--host PORT" or "--join IP:PORT" (env.txt's, or a test's), as the command line takes them */
    {
        static char line[128], *args[16];
        const char* e = getenv("CVS2_NET");
        int n = 0, i;
        char* w;
        if (e != NULL && strlen(e) < sizeof line && argc < 12) {
            for (i = 0; i < argc; i++) {
                args[n++] = argv[i];
            }
            strcpy(line, e);
            for (w = strtok(line, " "); w != NULL && n < 15; w = strtok(NULL, " ")) {
                args[n++] = w;
            }
            args[n] = NULL;
            argc = n, argv = args;
        }
    }
    net_args(&argc, argv);
#endif
    atexit(mister_log_flush);
    stat_every = test_run ? 300 : 0;
    if (getenv("CVS2_STATS") != NULL) {
        stat_every = (unsigned)atoi(getenv("CVS2_STATS"));
    }
    mister_timed = stat_every != 0 || getenv("CVS2_FRAMELOG") != NULL;
    rd_gl1_timed = mister_timed ? (getenv("CVS2_GL_TIMES") != NULL ? 2 : 1) : 0;
    snd_drv_quiet(stat_every == 0);
    host_stubs_quiet = stat_every == 0;
    set_defaults();
    if (!naomi_map_ram()) {
        fprintf(stderr, "could not map main RAM at %08X\n", NAOMI_RAM_BASE);
        return 1;
    }
    host_divzero_install();
    if (getenv("CVS2_NOSTACK") == NULL) {
        fatal_install();
    }
    signal(SIGTERM, on_stop);
    signal(SIGINT, on_stop);
    /* 10 + PICK_ when the data is missing or unreadable: the wrapper says so on the OSD */
    if (!pick_game(argc, argv)) {
        return pick_why() != PICK_QUIT ? 10 + pick_why() : 1;
    }
    pace_init();
    rd_quality(config_get("render"));
    custom_color_start();
    fl_timing = getenv("CVS2_LOAD_TIMES") != NULL && atoi(getenv("CVS2_LOAD_TIMES")) != 0;
    if (getenv("CVS2_STALL_MS") != NULL) {
        stall_us = (uint64_t)atoi(getenv("CVS2_STALL_MS")) * 1000u;
    }
    nl_tex_later = 1;
    if (!mister_gl_init()) {
        fprintf(stderr, "no Pinedra GPU core to draw on\n");
        return 1;
    }
    mister_audio_open();
    if (mister_gl_piped()) {
        mister_gl_drawn = gl_shot;
    } else {
        mister_pin(0);
    }      /* after the GL driver's own threads were made */
    mister_prof_start();
    host_keep_start();
    rd_begin_frame();
#ifdef CVS2_NETPLAY
    /* CVS2_NET_SOCK_THREAD=1 puts the socket on a thread on CPU1; off, as it waits there behind the driver's thread */
    setenv("CVS2_NET_SOCK_CPU", "1", 0);
    if (mister_net_start() <= 0) {
        return MISTER_NET_EXIT;
    }
#endif
    if (!start_game()) {
        return pick_why() != PICK_QUIT ? 10 + pick_why() : 1;
    }
    game_priority();
    mister_sys_start();
    hunting = hunt_init(!test_run);
#ifdef CVS2_OSC
    osc_init();
#endif
    mister_watch_start(mister_gl_driver_stats(), mister_gl_driver_version());
    for (;;) {
        uint64_t start, presenting, sounded, cpu, cpu_presenting;
        uint32_t waited;
        long major, minor, major_end, minor_end;
        mister_turns++;
        if (mister_turns == 600 && getenv("CVS2_DIAG_TEST") != NULL) {
            /* the log's crash and freeze notes, tried: crash or stall */
            if (strcmp(getenv("CVS2_DIAG_TEST"), "crash") == 0) {
                volatile int* volatile nowhere = NULL;
                *nowhere = 1;
            } else {
                uint64_t t = mister_us();
                while (mister_us() - t < 7000000) {
                    usleep(100000);     /* a sleep the watchdog's signal ends early: 7 s however it comes */
                }
            }
        }
        pause_poll();
        settings_poll();
#ifdef CVS2_NETPLAY
        {
            int again = lobby_poll();
            if (again < 0) {
                return pick_why() != PICK_QUIT ? 10 + pick_why() : 1;
            }
            if (again) {
                frame_start = 0;
                gap.at = 0;
                continue;
            }
        }
#endif
        if (restart_req && restart_fresh) {
            host_log("settings: the program starts again");
            break;
        }
        if (restart_req) {
            restart_req = paused = pause_grab = lobby_up = 0;
            host_log("settings: the game started again");
            game_stop();
            if (!start_game()) {
                return pick_why() != PICK_QUIT ? 10 + pick_why() : 1;
            }
            test_settings_started();
            rd_begin_frame();
            frame_start = 0;
            frames_idle();
        }
#ifdef CVS2_NETPLAY
        host_net_menu = !net_on();
        if (host_net_ask) {     /* the Dreamcast's NETWORK MODE */
            host_net_ask = 0;
            if (!net_on()) {
                lobby_show();
            }
        }
#endif
        if (paused) {
#ifdef CVS2_NETPLAY
            if (lobby_up) {
                if (!mister_lobby_frame(frozen, &coin_req)) {
                    paused = lobby_up = 0;
                    lobby_release[0] = lobby_release[1] = ~0u;
                }
                pace();
            } else
#endif
            {
                pause_frame();
            }
            if (mister_input_quit() || stop_req) {
                break;
            }
            frame_start = 0;
            gap.at = 0;
            frames_idle();
            continue;
        }
        waited = mister_audio_wait_us;
        faults(&major, &minor);
        draw_major = 0;
        if (!input_kept) {
            read_input();
        }
        input_kept = 0;
        gap_check(&gap);
        start = span_us(), presenting = present_us;
        cpu = span_cpu(), cpu_presenting = present_cpu;
#ifdef CVS2_NETPLAY
        if (net_on()) {
            /* once a frame, not each ms of a wait */
            if (!net_waited) {
                double step = mister_net_catches_up() ? net_step() : net_slow();
                net_debt = step != 0 ? net_debt + step : 0;
            }
            net_waited = 0;
            lobby_watch_tick();
            mister_net_frame();
            if (net_debt >= 1) {
                net_debt -= 1;
                net_hold();
                input_kept = hunting;   /* a script's input is a frame's: this one's for the next frame run */
                if (!hunting) {
                    net_keep_presses(&input);
                }
                continue;
            }
            if (net_debt <= -1) {
                net_debt += 1;
                net_extra++;
                net_unshown();
            } else if (mister_net_catches_up() && net_t0 != 0 && net_behind() >= 1) {
                net_late++;
                net_unshown();
            }
            watch_stops = net_watch_paused() == 2;
            pause_grab |= watch_stops;
            if (!net_frame(&input, test_run)) {
                gap.at = 0;     /* a pause or a wait, not a stall */
                if (net_watch_paused() == 1) {
                    pause_frame();
                    frames_idle();
                    net_t0 = 0;
                } else if (net_wait_holds()) {
                    /* a wait on the other side: a held frame, or one the schedule makes up after */
                    net_hold();
                } else {
                    usleep(1000);
                    net_poll();
                    if (net_watch_skipping() >= 0 && !mister_lobby_watching(0, net_watch_skipping())) {
                        leave_req = 1;
                    }
                    net_waited = 1;
                }
                if (!from_lobby() && (net_over() || mister_input_quit())) {
                    break;
                }
                if (stop_req) {
                    break;
                }
                continue;
            }
            paused = paused && !watch_stops;    /* it's the match that stops: it goes on being brought */
            net_counted++;
            if (net_t0 == 0) {
                net_behind();
            }
            custom_color_net();
        } else
#endif
        {
            if (!hunting) {
                input_delay_frame(&input);
            }
            naomi_run_frame();
        }
        sounded = span_us();
        span_add(T_CPU, span_cpu() - cpu - (present_cpu - cpu_presenting));
        mister_prof_phase = 2;
#ifdef CVS2_NETPLAY
        if (net_watch_moved()) {
            mister_audio_cut();
        }
        mister_audio_unheard = net_watch_paused() != 0;
#endif
        mister_audio_frame();
        mister_prof_phase = 0;
        span_add(T_SOUND, span_us() - sounded);
        span_add(T_MAKE, mister_audio_make_us);
        span_add(T_WAIT, mister_audio_wait_us - waited);
#ifdef CVS2_OSC
        if (osc_on()) {
            uint64_t sent = span_us();
            osc_update();
            span_add(T_OSC, span_us() - sent);
        }
#endif
        /* the arcade's test program, or the game again after it: the host's layers and the programs as they
           started */
        if (naomi_jump() != NULL) {
            const HOST_PROGRAM* next = naomi_jump();
            test_settings_started();    /* the test menu may have saved others */
            host_log("frame %u: %s", presented, next->test ? "the test program" : "the game again");
            game_stop();
            rd_begin_frame();
            host_keep_program(next);
            if (!naomi_init(next, game_path())) {
                return 1;
            }
            test_release = 1;
            frame_start = 0;
            frames_idle();
        } else {
            frames_mark();
        }
        span_add(T_GAME, sounded - start - (present_us - presenting));
        if (frame_start != 0) {
            span_add(T_FRAME, start - frame_start);
        }
        frame_start = start;
        faults(&major_end, &minor_end);
        gap_mark(&gap);
        slow_frame(span_us() - start, major_end - major, minor_end - minor);
        mister_prof_turn(span_us() - start);
        frame_log();
        stats_frame();
        if ((frames_left > 0 && --frames_left == 0) || (hunt_done && test_run) || stop_req) {
            break;
        }
#ifdef CVS2_NETPLAY
        if (net_on() && from_lobby()) {
            continue;       /* a match left or over is lobby_poll's */
        }
#endif
        if (mister_input_quit()) {
            break;
        }
#ifdef CVS2_NETPLAY
        if (net_on() && net_over()) {
            break;
        }
#endif
    }
    if (frame_file != NULL) {
        fclose(frame_file);
        tasks_snapshot("end");
    }
#ifdef CVS2_NETPLAY
    int netted = net_play();
    if (net_over()) {
        host_log("netplay: %s", net_over_text());
        mister_note(net_over_text());
        mister_net_status(MISTER_NET_OVER, -1, "");
    }
    if (net_on()) {
        host_log("netplay: %u frames held (the last at frame %u), %u run unshown to make up for late ones, %u more "
                 "for the other side", net_held, net_held_last, net_late, net_extra);
        if (lobby_meeting()) {      /* closed in a match: first of all, as a new core may cut the rest short */
            lobby_meet_cut();
            net_close();
            lobby_meet_end();
        } else {
            net_report();
        }
    }
#endif
    mister_watch_stop();
    frames_report();
    mister_sys_stop(presented);
    mister_save_flush();
    mister_prof_stop();
#ifdef CVS2_OSC
    osc_close();
#endif
    snd_close();
    mister_audio_close();
    mister_gl_exit();
    if (stat_every != 0) {
        host_stub_report();
    }
    if (restart_req && restart_fresh) {
        return MISTER_RESTART_EXIT;
    }
#ifdef CVS2_NETPLAY
    if (netted) {
        return MISTER_NET_EXIT;
    }
#endif
    return 0;
}
