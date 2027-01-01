/*
 * main_sdl.c  The PC front end on SDL3 (with the GPU renderer) or SDL2: the window, the frame loop, input, and the
 * arcade's switch between the game and its test program
 */

#include <math.h>
#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "frame_log.h"
#include "sdl_front.h"
#ifdef CVS2_SDL3
#include <SDL3/SDL_main.h>
#endif

#include "naomi_host.h"
#include "../nl/nl_port.h"
#include "diag.h"
#include "snd.h"
#include "naomi_input.h"
#include "rd.h"
#ifdef CVS2_SDL3
#include "rd_gpu.h"
#include "gl_sdl.h"
#include "rd_gl1.h"
#endif
#include "input_sdl.h"
#include "menu_sdl.h"
#include "front_art.h"
#include "menu_font.h"
#include "menu_look.h"
#include "menu_words.h"
#include "update_check.h"
#include "custom_color.h"
#include "input_delay.h"
#include "pad_fix.h"
#include "hunt.h"
#include "naomi_state.h"
#ifdef CVS2_NETPLAY
#include "netplay.h"
#include "lobby.h"
#include "net_opts.h"
#include "net_stats.h"
#include "netmenu_sdl.h"
#endif
#ifdef CVS2_OSC
#include "osc.h"
#endif
#ifdef _WIN32
#include "console_win32.h"
#include "display_win32.h"
#endif

void sdl_audio_open(void);         /* sdl_audio.c */
void sdl_audio_frame(void);
void sdl_audio_unheard(void);
void sdl_audio_cut(void);
void sdl_audio_close(void);
void sdl_audio_event(const SDL_Event* e);   /* an output unplugged */
void snd_close(void);

static SDL_Window* window;
static SDL_Renderer* renderer;
static SDL_Texture* screen;

#ifdef CVS2_SDL3
static SDL_GPUDevice* gpu;
static SDL_Texture* gpu_screen;
static SDL_Texture* layer;          /* F1's and the pause's, over the GPU's own frame: 640 by 480, see-through */
static int glr;             /* the OpenGL renderer (gl_sdl.c), where SDL_GPU has neither Vulkan nor Direct3D 12 */
#define gl_uploads() (glr ? rd_gl1_stats.uploads : 0)
#define gl_upload_kb() (glr ? rd_gl1_stats.upload_bytes >> 10 : 0)
#else
#define gpu 0
#define glr 0
#define gl_uploads() 0
#define gl_upload_kb() 0u
#endif
static HOST_INPUT input;

const HOST_INPUT* host_input(void) {
    return &input;
}

static unsigned presented;
static int switch_req;      /* F9 */
static int restart_req;     /* F1's RESTART THE GAME */
static int coin_req;
static int test_run;        /* CVS2_FRAMES: the press list is the only input */
static int test_req;        /* CVS2_PRESS's test: the test button pressed this frame */
static int pause_req;       /* CVS2_PRESS's pause: a test's own, the pause kept CVS2_PAUSE_TURNS (60) turns */
static int console_read = 1;    /* stderr outlives the game: a file, a pipe or the terminal it was started from */

/* CVS2_PRESS=n:key,...: player 1 holds the key for 5 frames from frame n (p2key: player 2); coin, test, switch and
   pause happen at n */
static uint32_t pressed(int side) {
    static const struct {
        const char* name;
        uint32_t bit;
    } keys[] = {
        { "start", JVS_START }, { "up", JVS_UP }, { "down", JVS_DOWN }, { "left", JVS_LEFT }, { "right", JVS_RIGHT },
        { "b1", JVS_B1 }, { "b2", JVS_B2 }, { "b3", JVS_B3 }, { "b4", JVS_B4 }, { "b5", JVS_B5 }, { "b6", JVS_B6 },
        { "service", JVS_SERVICE },
    };
    static unsigned pause_at = ~0u;     /* a turn waiting for the other side reads the list again */
    const char* p = getenv("CVS2_PRESS");
    uint32_t bits = 0;
    while (p != NULL && *p != 0) {
        char entry[32], name[16];
        unsigned at;
        size_t i, n = strcspn(p, ",");
        /* an entry at a time: glibc's sscanf measures the whole string it's given, each call */
        snprintf(entry, sizeof entry, "%.*s", (int)(n < sizeof entry ? n : sizeof entry - 1), p);
        if (sscanf(entry, "%u:%15[a-z0-9]", &at, name) == 2) {
            if (presented == at && strcmp(name, "switch") == 0) {
                switch_req = 1;
            }
            if (presented == at && strcmp(name, "coin") == 0) {
                coin_req = 1;
            }
            if (side == 0 && presented == at && strcmp(name, "test") == 0) {
                test_req = 1;
            }
            if (side == 0 && presented == at && strcmp(name, "pause") == 0 && pause_at != at) {
                pause_req = 1;
                pause_at = at;
            }
            if (presented >= at && presented < at + 5) {
                const char* key = side == 0 ? name : name[0] == 'p' && name[1] == '2' ? name + 2 : "";
                for (i = 0; i < sizeof keys / sizeof keys[0]; i++) {
                    if (strcmp(key, keys[i].name) == 0) {
                        bits |= keys[i].bit;
                    }
                }
            }
        }
        p = p[n] == ',' ? p + n + 1 : NULL;
    }
    return bits;
}

static int hunting, hunt_done;
static int input_kept;     /* a held frame's script input, for the frame after it */
/* after a jump to or from the test program, the Test button ignored until it is let go: the board's reboot took
   longer than a press, and the test program takes a press as its own */
static int test_release;
static int netting(void);   /* a netplay session on */

/* P (when no control has it) or Pause: the game stops on its frame, PAUSED on it, its sound held. No game frame runs
   until it ends. Not in netplay, or while a replay plays */
static int paused, pause_turns;

static void pause_ask(void) {
#ifdef CVS2_NETPLAY
    if (net_watching()) {
        net_watch_pause();
        return;
    }
#endif
    if (netting()) {
        host_log("pause: not now: netplay");
        return;
    }
    if (hunting) {
        host_log("pause: not now: a replay plays");
        return;
    }
    paused = !paused;
    pause_turns = 0;
    host_log(paused ? "pause: at frame %u" : "pause: on again at frame %u", presented);
}

static int pause_key(const SDL_Event* e) {
    int pl, a, k;
    if (e->type != SDL_EVENT_KEY_DOWN || e->key.repeat) {
        return 0;
    }
    if (key_scancode(e) == SDL_SCANCODE_PAUSE) {
        return 1;
    }
    if (key_scancode(e) != SDL_SCANCODE_P) {
        return 0;
    }
    for (pl = 0; pl < 2; pl++) {
        for (a = 0; a < ACTIONS; a++) {
            for (k = 0; k < MAX_BINDINGS && bindings[pl][a][k].type != BIND_NONE; k++) {
                if (bindings[pl][a][k].type == BIND_KEY && bindings[pl][a][k].code == SDL_SCANCODE_P) {
                    return 0;
                }
            }
        }
    }
    return 1;
}

static void read_input(void) {
    if (hunting) {
        hunt_done = hunt_frame(&input, presented);
        input.test = 0;
        if (hunt_done && !test_run) {
            hunting = 0;    /* the replay over: the keys and pads play on */
        }
        return;
    }
    input.player[0] = pressed(0);
    input.player[1] = pressed(1);
    input.coin = 0;
    input.test = test_req;
    test_req = 0;
    if (!test_run) {
        input_read(&input);
        if (key_held(SDL_SCANCODE_9)) {
            input.player[0] |= JVS_SERVICE;
        }
        /* F2, the test button: the arcade's test program, whose EXIT goes back to the game */
        input.test |= key_held(SDL_SCANCODE_F2) && !menu_active() && !netting();
    }
    if (coin_req) {
        input.coin = 1;
        coin_req = 0;
    }
    if (test_release) {
        test_release = input.test;
        input.test = 0;
    }
}

static uint32_t frame[RD_WIDTH * RD_HEIGHT];

static void put32(unsigned char* p, uint32_t v) {
    p[0] = v & 0xFF, p[1] = v >> 8 & 0xFF, p[2] = v >> 16 & 0xFF, p[3] = v >> 24;
}

/* SDL2's BMP header (BITMAPV4HEADER), so shots match whichever SDL is used */
static void save_bmp(const char* name, const uint32_t* argb, int w, int h) {
    unsigned char hd[122];
    uint32_t* row = malloc((size_t)w * 4);
    FILE* f = row != NULL ? fopen(name, "wb") : NULL;
    int y, x;
    if (f == NULL) {
        free(row);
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
    put32(hd + 70, 0x57696E20);             /* "Win " */
    fwrite(hd, sizeof hd, 1, f);
    for (y = h - 1; y >= 0; y--) {
        for (x = 0; x < w; x++) {
            put32((unsigned char*)&row[x], argb[(size_t)y * w + x]);
        }
        fwrite(row, (size_t)w * 4, 1, f);
    }
    fclose(f);
    free(row);
}

/* the GPU's frame read back, at most once a frame */
#ifdef CVS2_SDL3
static int frame_read;
static char window_shot[32];    /* a shot show() takes from the window this frame */
static int whole_shot;          /* and takes whole */
#endif

#ifdef CVS2_SDL3
static uint32_t print_text[RD_WIDTH * RD_HEIGHT];  /* the frame's debug text, shown over the GPU's or GL's picture */
static int print_on;
#endif

static void read_frame(void) {
#ifdef CVS2_SDL3
    int i;
    if (gpu && !frame_read) {
        frame_read = rd_gpu_read(frame);
    }
    if (glr && !frame_read) {
        gl_read(renderer, frame);
        frame_read = 1;
    }
    /* and the text, as rd_soft's frame has it */
    for (i = 0; i < RD_WIDTH * RD_HEIGHT && (gpu || glr) && print_on; i++) {
        frame[i] = print_text[i] >> 24 != 0 ? print_text[i] : frame[i];
    }
#endif
}

/* CVS2_SHOT=n,m,...: frames saved as shot_n.bmp */
static void screenshot(void) {
    const char* list = getenv("CVS2_SHOT");
    char want[16], name[32];
    if (list == NULL) {
        return;
    }
    snprintf(want, sizeof want, "%u", presented);
    for (;;) {
        size_t n = strcspn(list, ",");
        if (n == strlen(want) && strncmp(list, want, n) == 0) {
            break;
        }
        if (list[n] == 0) {
            return;
        }
        list += n + 1;
    }
    snprintf(name, sizeof name, "shot_%u.bmp", presented);
#ifdef CVS2_SDL3
    /* CVS2_SHOT_SCREEN=1: the whole window at its own size, borders and all */
    whole_shot = getenv("CVS2_SHOT_SCREEN") != NULL && strcmp(getenv("CVS2_SHOT_SCREEN"), "0") != 0;
    if (whole_shot) {
        snprintf(window_shot, sizeof window_shot, "%s", name);
        return;
    }
    /* CVS2_SHOTVIEW=1: the picture as the window shows it */
    if (gpu && getenv("CVS2_SHOTVIEW") != NULL) {
        int w, h;
        uint32_t* big;
        rd_gpu_frame_size(&w, &h);
        big = malloc((size_t)w * h * 4);
        if (big != NULL && rd_gpu_read_view(big)) {
            save_bmp(name, big, w, h);
        }
        free(big);
        return;
    }
    if (gpu) {
        snprintf(window_shot, sizeof window_shot, "%s", name);
        return;
    }
#endif
    read_frame();
    save_bmp(name, frame, RD_WIDTH, RD_HEIGHT);
}

/* the default rate, 59.94 Hz: 858 by 525 at 27 MHz */
#define BOARD_RATE (27000000.0 / (858.0 * 525.0))
static double frame_rate = BOARD_RATE;
static double next_at;      /* the next frame's time, in performance counter ticks */
static double sync_step;    /* exclusive full screen's (sync_judge): ticks a frame, 0 for frame_rate's */
static int sync_keep;       /* after a stall, the frames kept on the display's refreshes */
#ifdef CVS2_SDL3
static void sync_snap(void);
#endif
static double pace_slow;    /* netplay: each frame this much longer (or shorter), to keep in step with the other side */
static int pace_skip;       /* a frame run outside the schedule: no wait, not shown */

#ifdef CVS2_NETPLAY
/* tests: CVS2_NET_FIXED=1 keeps in step as a front at a fixed rate must (the MiSTer's), with frames left out or run
   extra; CVS2_NET_FIXED=2 only leaves frames out, never catching up; CVS2_NET_STALL=every,ms stalls every so many
   frames, as a busy PC does */
static int net_fixed, net_held, net_extra, stall_every, stall_ms, net_frames;
static double net_debt;
static int net_ui;          /* started by the netplay page (--host or --join, not a test): its end goes back to the game */

void net_set_rate(double hz) {
    if (frame_rate > 0) {
        frame_rate = hz;    /* a test run stays unpaced */
        snd_set_rate(frame_rate);
    }
}
#endif

static int netting(void) {
#ifdef CVS2_NETPLAY
    return net_on();
#else
    return 0;
#endif
}

static int holds_only(void) {
#ifdef CVS2_NETPLAY
    return net_fixed == 2;
#else
    return 0;
#endif
}

/* after cvs2.cfg is read: its rate, and each frame's sound as long */
static void pace_init(void) {
    frame_rate = getenv("CVS2_FRAMES") != NULL && getenv("CVS2_FPS") == NULL ? 0 : config_rate();
    snd_set_rate(frame_rate);
}

double pace_part(void) {
    return frame_rate > 0 ? pace_slow : 0;
}

/* sleep most of the way, then spin the last 2 ms; 1 when the frame is a whole frame late (behind after a stall) */
static int pace(void) {
    double freq = (double)SDL_GetPerformanceFrequency(), step, now;
    int late;
    snd_set_rate(frame_rate);   /* again after a restart, which puts the sound's statics back */
    if (pace_skip) {
        return 1;
    }
    if (frame_rate <= 0) {
        return 0;
    }
    if (netting()) {
        /* netplay keeps the timer's steps, a little longer or shorter to keep in step with the other side */
        step = freq / frame_rate * (1.0 + pace_slow);
        now = (double)SDL_GetPerformanceCounter();
        if (next_at == 0 || now > next_at + step * (holds_only() ? 1 : 30)) {
            next_at = now;  /* after a stall, don't catch up (up to half a second, unless it holds only) */
        }
        if (now > next_at && (pace_slow > 0 || (net_watching() && now > next_at + step))) {
            next_at = now;  /* ahead of the other side, or a match watched, which has none: nothing more to make up */
        }
    } else {
        step = sync_step > 0 ? sync_step : freq / frame_rate;
        now = (double)SDL_GetPerformanceCounter();
        if (next_at == 0 || (now > next_at + step * 4 && !sync_keep)) {
            next_at = now;  /* after a stall, don't catch up */
        } else if (now > next_at + step * 4) {
            next_at += floor((now - next_at) / step) * step;
        }
#ifdef CVS2_SDL3
        sync_snap();
#endif
    }
    while (now < next_at) {
        double left_ms = (next_at - now) * 1000 / freq;
#ifdef CVS2_NETPLAY
        if (netting()) {
            static double polled;
            if (now - polled > freq / 2000) {
                net_poll();     /* the other side's packets as they come, half a ms apart */
                polled = now;
            }
            left_ms = left_ms > 3 ? 3 : left_ms;
        }
#endif
        if (left_ms > 2) {
            SDL_Delay((Uint32)(left_ms - 2));
        }
        now = (double)SDL_GetPerformanceCounter();
    }
    late = now >= next_at + step;
    next_at += step;
    return late;
}

#ifdef CVS2_SDL3
/* The timer paces every renderer; vsync only times each present to a refresh. A display slower than the game's
   rate (a 50 Hz TV, or 60 Hz for rate = 61) would hold it back, so there vsync is off: from the display's mode, or
   measured, when the frames come late with it on and in time without (a GL driver waits in the next frame's drawing,
   not the present). cvs2.cfg's vsync = on or off decides it instead */
enum { VSYNC_TRUSTED, VSYNC_TRIED_OFF, VSYNC_KEPT_OFF, VSYNC_NOT_THE_CAUSE };
static int vsync_on = -1, vsync_trial;
static Uint64 watch_last, watch_with;
static Uint64 watch_gaps[120];
static int watch_frames;

/* Exclusive full screen at the board's rate, with vsync. A display with variable refresh (VRR: G-Sync, FreeSync) on
   follows the timer's rate, each frame shown as it comes. One without shows each frame for a whole number N of
   its refreshes, and against the timer one frame in every few hundred for one more (at 240 Hz, every 3 s): there the
   frames are locked to N refreshes (60.02 Hz at 240.08, 60.00 at 60), each present 2 ms before its refresh by the
   compositor's clock, the sound stretched to match (sdl_audio.c). Locked frames on a VRR display come unevenly (the
   clock means nothing there), so they are only for a display known to be without. Which: cvs2.cfg's vrr = on or off,
   else NVIDIA's driver, asked after a second of frames (it says so only for a program presenting), else not known,
   and the timer stays. At another rate the timer paces whichever, and the log says which. The presents themselves
   can't tell: SDL's swapchains queue them, not waiting a refresh each */
enum { SYNC_TIMER, SYNC_ASKING, SYNC_VRR, SYNC_LOCKED };
static int sync_mode, sync_n, sync_frames;
static float sync_hz;
static double sync_lead;    /* ticks before the refresh */

static int vrr_wanted(void) {
    return config_on("vrr");
}

/* the last refresh's time and the period, in performance counter ticks */
static int sync_clock(Uint64* last, Uint64* period) {
#ifdef _WIN32
    return display_vblank(last, period);
#else
    (void)last, (void)period;
    return 0;
#endif
}

static void sync_say(const char* text) {
    static char said[320];
    if (strcmp(said, text) != 0) {
        snprintf(said, sizeof said, "%s", text);
        host_log("%s", text);
    }
}

/* vrr: 1 on, 0 off, -1 not known; how: who says */
static void sync_set(int vrr, const char* how) {
    double freq = (double)SDL_GetPerformanceFrequency();
    char text[320];
    Uint64 last, period;
    sync_mode = SYNC_TIMER, sync_step = 0, sync_keep = 0;
    if (vrr == 1) {
        sync_mode = SYNC_VRR;
        snprintf(text, sizeof text, "pacing: VRR on (%s): the timer at %.2f Hz, the display (%.2f Hz at most) following",
                 how, frame_rate, sync_hz);
    } else if (vrr < 0) {
        snprintf(text, sizeof text, "pacing: VRR not known (%s): the timer at %.2f Hz%s", how, frame_rate,
                 fabs(frame_rate - BOARD_RATE) > 0.001 ? ""
                 : " (vrr = off locks the frames to the refreshes, for a display without)");
    } else if (fabs(frame_rate - BOARD_RATE) > 0.001) {
        snprintf(text, sizeof text, "pacing: no VRR (%s): the timer at %.2f Hz, each frame shown at the refresh after "
                 "it (locked to the refreshes only at the default rate)", how, frame_rate);
    } else if (!sync_clock(&last, &period) || fabs(period * sync_hz / freq - 1) > 0.005) {
        snprintf(text, sizeof text, "pacing: no VRR (%s), and no clock of the refreshes: the timer at %.2f Hz", how,
                 frame_rate);
    } else {
        double now = (double)SDL_GetPerformanceCounter();
        sync_mode = SYNC_LOCKED, sync_keep = 1;
        sync_step = sync_n * (double)period;
        sync_lead = freq * 0.002 < period / 2.0 ? freq * 0.002 : period / 2.0;
        next_at = (double)last + ceil((now - (double)last) / (double)period) * (double)period - sync_lead;
        snprintf(text, sizeof text, "pacing: no VRR (%s): locked to %d refreshes of %.2f Hz a frame, %.3f Hz, each "
                 "present %.1f ms before its refresh; the sound stretched to match", how, sync_n,
                 freq / (double)period, freq / sync_step, sync_lead * 1000 / freq);
    }
    sync_say(text);
}

static void sync_judge(void) {
    const SDL_DisplayMode* m = window != NULL ? SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window)) : NULL;
    int vrr = vrr_wanted();
    sync_hz = m != NULL ? m->refresh_rate : 0;
    sync_mode = SYNC_TIMER, sync_step = 0, sync_keep = 0, sync_frames = 0;
    if (frame_rate <= 0 || vsync_on != 1 || renderer == NULL || fullscreen_kind() != FULL_EXCLUSIVE || sync_hz <= 0 ||
        (sync_n = (int)(sync_hz / BOARD_RATE + 0.5)) < 1) {
        char text[100];
        snprintf(text, sizeof text, "pacing: the timer at %.2f Hz", frame_rate);
        sync_say(text);
        return;
    }
    if (vrr >= 0) {
        sync_set(vrr, "cvs2.cfg's vrr");
        return;
    }
    sync_mode = SYNC_ASKING;    /* the timer meanwhile */
    sync_frames = 0;
}

/* after each present: NVIDIA's driver asked, a second into exclusive full screen, and if it didn't say yes, once more
   ten seconds in (a mode just switched to may not have its variable refresh yet); the log has its bits. Its "on" is
   for presents it sees as the program's own, Direct3D's: with Vulkan's or OpenGL's it said off on a display whose
   own readout showed its refresh following the game. So there its "off" is not known (the timer, unlocked), unless
   the display is in VRR mode, which in exclusive full screen only this program's presents can have made it */
static void sync_presented(void) {
    if (sync_mode == SYNC_ASKING ? ++sync_frames < 60 : sync_frames <= 0 || ++sync_frames != 600) {
        return;
    }
#ifdef _WIN32
    {
        const char* api = gpu != NULL ? SDL_GetGPUDeviceDriver(gpu) : glr ? "opengl" : "";
        int seen = api != NULL && strcmp(api, "direct3d12") == 0;
        unsigned bits = 0;
        int vrr = display_vrr(SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER,
                                                     NULL), &bits);
        int asked = vrr >= 0;
        char how[240];
        snprintf(how, sizeof how, "NVIDIA's driver: on %s, possible %s, requested %s, indicator %s, display in VRR %s%s%s%s",
                 bits & 1 ? "yes" : "no", bits & 2 ? "yes" : "no", bits & 4 ? "yes" : "no", bits & 8 ? "yes" : "no",
                 bits & 16 ? "yes" : "no", vrr == 0 && !(bits & 16) && !seen ? "; it may not see " : "",
                 vrr == 0 && !(bits & 16) && !seen ? api : "",
                 vrr == 0 && !(bits & 16) && !seen ? "'s presents: the display's own refresh readout tells" : "");
        if (vrr == 0 && (bits & 16)) {
            vrr = 1;
        } else if (vrr == 0 && !seen) {
            vrr = -1;
        }
        if (vrr == 1 && sync_mode == SYNC_VRR) {
            return;
        }
        sync_set(vrr, asked ? how : "no NVIDIA driver to ask");
        sync_frames = asked && vrr != 1 && sync_frames < 600 ? sync_frames : 0;
    }
#else
    sync_set(-1, "nothing to ask");
    sync_frames = 0;
#endif
}

/* the frame's time on the refreshes' clock: the refresh nearest it, less the lead */
static void sync_snap(void) {
    Uint64 last, period;
    if (sync_mode == SYNC_LOCKED && sync_clock(&last, &period)) {
        double k = floor((next_at + sync_lead - (double)last) / (double)period + 0.5);
        next_at = (double)last + k * (double)period - sync_lead;
    }
}

static void set_vsync(void) {
    const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
    float hz = m != NULL ? m->refresh_rate : 0;
    int off = vsync_trial == VSYNC_TRIED_OFF || vsync_trial == VSYNC_KEPT_OFF;
    int on = config_on("vsync") >= 0 ? config_on("vsync")
                                      : !off && !(frame_rate > 0 && hz > 0 && hz < frame_rate - 0.05);
    if (on != vsync_on) {
        if (!SDL_SetRenderVSync(renderer, on)) {
            host_log("pacing: vsync not set (%s)", SDL_GetError());
        }
        vsync_on = on;
        watch_frames = 0, watch_last = 0;
        host_log("pacing: a timer at %.2f Hz, vsync %s (the display at %.2f Hz%s)", frame_rate, on ? "on" : "off", hz,
                 vsync_trial == VSYNC_TRIED_OFF   ? "; frames late with it on: tried off"
                 : vsync_trial == VSYNC_KEPT_OFF  ? "; in time only with it off"
                 : vsync_trial == VSYNC_NOT_THE_CAUSE ? "; as late with it off" : "");
    }
    sync_judge();
}

static int by_size(const void* a, const void* b) {
    Uint64 x = *(const Uint64*)a, y = *(const Uint64*)b;
    return x < y ? -1 : x > y;
}

/* each frame: the middle interval of 120, late by 3% with vsync on, tries it off for 120 more; kept off when that
   is in time, and on again, not tried again, when not */
static void watch_vsync(void) {
    Uint64 now = SDL_GetPerformanceCounter(), step, mid;
    sync_presented();
    if (frame_rate <= 0 || vsync_trial == VSYNC_KEPT_OFF || vsync_trial == VSYNC_NOT_THE_CAUSE ||
        sync_mode == SYNC_LOCKED || config_on("vsync") >= 0) {
        watch_frames = 0, watch_last = 0;
        return;
    }
    if (watch_last != 0) {
        watch_gaps[watch_frames++] = now - watch_last;
    }
    watch_last = now;
    if (watch_frames < 120) {
        return;
    }
    watch_frames = 0;
    qsort(watch_gaps, 120, sizeof *watch_gaps, by_size);
    mid = watch_gaps[60];
    step = (Uint64)(SDL_GetPerformanceFrequency() / frame_rate);
    if (vsync_trial == VSYNC_TRUSTED && vsync_on == 1 && mid > step * 103 / 100) {
        watch_with = mid;
        vsync_trial = VSYNC_TRIED_OFF;
        set_vsync();
    } else if (vsync_trial == VSYNC_TRIED_OFF) {
        vsync_trial = mid < watch_with * 97 / 100 ? VSYNC_KEPT_OFF : VSYNC_NOT_THE_CAUSE;
        if (vsync_trial == VSYNC_KEPT_OFF) {
            host_log("pacing: vsync kept off, the frames in time without it");
        }
        set_vsync();
    }
}
#endif

/* the menu's RATE, VSYNC and VRR, at once: cvs2.cfg's rate (not netplay's, nor a test run's), then vsync and the
   pacing judged again */
void pacing_changed(void) {
    if (frame_rate > 0 && !netting()) {
        frame_rate = config_rate();
        snd_set_rate(frame_rate);
    }
#ifdef CVS2_SDL3
    if (renderer != NULL) {
        vsync_trial = VSYNC_TRUSTED;
        vsync_on = -1;
        set_vsync();
    }
#endif
}

int vsync_now(void) {
#ifdef CVS2_SDL3
    return vsync_on;
#else
    return 1;
#endif
}

int vrr_now(void) {
#ifdef CVS2_SDL3
    return sync_mode == SYNC_VRR ? 1 : sync_mode == SYNC_LOCKED ? 0 : -1;
#else
    return -1;
#endif
}

static int scaling = 1; /* 0 fit (4:3), 1 integer (the default: every texel of the game evenly sized), 2 stretch */
static void set_scaling(void);

#ifdef CVS2_SDL3
static SDL_GPUTexture* gpu_wrapped;     /* gpu_screen's */
static int gpu_wrapped_w, gpu_wrapped_h;

/* the GPU's picture settings from cvs2.cfg: resolution (auto or 1 to 12), aa (1 to 4), sprites and hud; a name it
   doesn't know is the default */
static float view_res;
static int view_aa = 1, view_sprites = RD_SPRITES_SHARP, view_hud = RD_HUD_ARCADE;
static const char* const sprite_names[] = { "arcade", "sharp", "pixel", "smooth" };
static const char* const hud_names[] = { "sharp", "smooth", "arcade" };

void view_settings(void) {
    const char* r = config_get("resolution");
    const char* a = config_get("aa");
    const char* sp = config_get("sprites");
    const char* hud = config_get("hud");
    int i;
    view_res = r != NULL && atof(r) >= 1 ? (float)atof(r) : 0;
    view_aa = a != NULL && atoi(a) > 0 ? atoi(a) : 1;
    view_aa = view_aa > 4 ? 4 : view_aa;
    view_sprites = RD_SPRITES_SHARP;
    for (i = 0; i < (int)(sizeof sprite_names / sizeof sprite_names[0]); i++) {
        if (sp != NULL && strcmp(sp, sprite_names[i]) == 0) {
            view_sprites = i;
        }
    }
    view_hud = RD_HUD_ARCADE;
    for (i = 0; i < (int)(sizeof hud_names / sizeof hud_names[0]); i++) {
        if (hud != NULL && strcmp(hud, hud_names[i]) == 0) {
            view_hud = i;
        }
    }
    if (renderer != NULL) {
        set_scaling();
    }
}

/* the game's picture's size in the window, in pixels */
static void view_size(int* w, int* h) {
    SDL_FRect r;
    *w = *h = 0;
    if (SDL_GetRenderLogicalPresentationRect(renderer, &r) && r.w >= 1 && r.h >= 1) {
        *w = (int)(r.w + 0.5f), *h = (int)(r.h + 0.5f);
    }
}

/* the OpenGL renderer's: resolution times the game's 640 by 480, or (auto) enough for h; no aa */
static void gl_size(int h, int* fw, int* fh) {
    float k = view_res > 0 ? view_res : h <= 0 ? 1 : (float)((h + RD_HEIGHT - 1) / RD_HEIGHT);
    k = k < 1 ? 1 : k > RD_GPU_MAX_SCALE ? RD_GPU_MAX_SCALE : k;
    *fh = 3 * (int)(RD_HEIGHT * k / 3 + 0.5f), *fw = *fh / 3 * 4;
}

void view_drawn(int* fw, int* fh) {
    int w, h;
    view_size(&w, &h);
    if (glr) {
        gl_size(h, fw, fh);
        return;
    }
    rd_gpu_view_size(view_res, view_aa, h, fw, fh);
}

/* the frame drawn by OpenGL, shown nearest when at the picture's size and filtered when not */
static SDL_Texture* gl_picture(void) {
    SDL_Texture* t;
    int w, h, fw, fh;
    view_size(&w, &h);
    gl_size(h, &fw, &fh);
    t = gl_frame(renderer, fw, fh);
    if (t == NULL) {
        return screen;
    }
    SDL_SetTextureScaleMode(t, fh == h || h <= 0 ? SDL_SCALEMODE_NEAREST : SDL_SCALEMODE_LINEAR);
    return t;
}

static SDL_Texture* gpu_frame(void) {
    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(gpu);
    SDL_GPUTexture* t;
    int w, h;
    if (cmd == NULL) {
        return gpu_screen;
    }
    view_size(&w, &h);
    rd_gpu_view(view_res, view_aa, w, h, view_sprites);
    rd_gpu_hud(view_hud);
    t = rd_gpu_end_frame(cmd);
    rd_gpu_submit(cmd);
    rd_gpu_frame_size(&w, &h);
    if (gpu_screen != NULL && (t != gpu_wrapped || w != gpu_wrapped_w || h != gpu_wrapped_h)) {
        SDL_DestroyTexture(gpu_screen);
        gpu_screen = NULL;
    }
    if (gpu_screen == NULL && t != NULL) {
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_ABGR8888);
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STATIC);
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
        SDL_SetNumberProperty(props, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
        SDL_SetPointerProperty(props, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, t);
        gpu_screen = SDL_CreateTextureWithProperties(renderer, props);
        SDL_DestroyProperties(props);
        if (gpu_screen != NULL) {
            SDL_SetTextureScaleMode(gpu_screen, SDL_SCALEMODE_NEAREST);
            SDL_SetTextureBlendMode(gpu_screen, SDL_BLENDMODE_NONE);    /* the frame's alpha isn't shown */
        }
        gpu_wrapped = t, gpu_wrapped_w = w, gpu_wrapped_h = h;
    }
    return gpu_screen;
}

/* the frame's debug text (nlPrintf: the test program's screens) over the GPU's picture, as rd_soft's frame has it */
static SDL_Texture* print_tex;

static void print_update(void) {
    uint32_t* text = print_text;
    print_on = nl_print_chars() > 0;
    if (!print_on) {
        nl_print_draw(text, RD_WIDTH);
        return;
    }
    if (print_tex == NULL) {
        print_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, RD_WIDTH, RD_HEIGHT);
        if (print_tex == NULL) {
            print_on = 0;
            return;
        }
        SDL_SetTextureBlendMode(print_tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(print_tex, SDL_SCALEMODE_NEAREST);
    }
    memset(text, 0, sizeof print_text);
    nl_print_draw(text, RD_WIDTH);
    SDL_UpdateTexture(print_tex, NULL, text, RD_WIDTH * 4);
}
#endif

/* F3: the game's and the drawing's time a frame, and the frame rate, averaged over half a second */
enum { TIMES_W = 240, TIMES_H = 12 };
static int times_on;
static SDL_Texture* times_tex;
static Uint64 game_ticks, draw_ticks, present_ticks, times_start;
static unsigned times_frames;

static void times_update(void) {
    static uint32_t text[TIMES_W * TIMES_H];
    char line[64];
    double freq = (double)SDL_GetPerformanceFrequency();
    Uint64 now = SDL_GetPerformanceCounter();
    int i;
    if (times_start == 0) {
        game_ticks = draw_ticks = 0, times_frames = 0, times_start = now;
        return;
    }
    if (now - times_start < freq / 2) {
        return;
    }
    snprintf(line, sizeof line, "GAME %5.1f MS  DRAW %5.1f MS  %5.1f FPS", game_ticks * 1000.0 / freq / times_frames,
             draw_ticks * 1000.0 / freq / times_frames, times_frames * freq / (now - times_start));
    game_ticks = draw_ticks = 0, times_frames = 0, times_start = now;
    if (times_tex == NULL) {
        times_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, TIMES_W, TIMES_H);
        if (times_tex == NULL) {
            return;
        }
        SDL_SetTextureBlendMode(times_tex, SDL_BLENDMODE_BLEND);
#ifdef CVS2_SDL3
        SDL_SetTextureScaleMode(times_tex, SDL_SCALEMODE_NEAREST);
#endif
    }
    for (i = 0; i < TIMES_W * TIMES_H; i++) {
        text[i] = 0xA0000000u;
    }
    menu_text(text, TIMES_W, TIMES_H, 3, 2, line, 0xFFFFFFFFu, 1);
    SDL_UpdateTexture(times_tex, NULL, text, TIMES_W * 4);
}

#ifdef CVS2_NETPLAY
/* A match's names, ping, frames rolled back and delay (net_stats.c), drawn as large as the window needs, so the small
   letters stay sharp */
enum { STATS_MOST = 6 };
static SDL_Texture* stats_tex;
static int stats_now;       /* the frame shown is the match's, not a page */
static Uint64 stats_next;   /* when the numbers are next read */

static int stats_scale(void) {
    int k = 2;
#ifdef CVS2_SDL3
    SDL_FRect r;
    if (SDL_GetRenderLogicalPresentationRect(renderer, &r)) {
        float by = r.w / RD_WIDTH > r.h / RD_HEIGHT ? r.w / RD_WIDTH : r.h / RD_HEIGHT;
        k = (int)SDL_ceilf(by - 0.01f);
    }
#endif
    return k < 1 ? 1 : k > STATS_MOST ? STATS_MOST : k;
}

static void stats_draw(void) {
    static uint32_t px[STATS_W * STATS_H * STATS_MOST * STATS_MOST];
    static int made;
    int k = stats_scale(), fresh = 0, at, of;
    if (!stats_now || !net_stats_shown()) {
        return;
    }
    if (stats_tex != NULL && k != made) {
        SDL_DestroyTexture(stats_tex);
        stats_tex = NULL;
    }
    if (stats_tex == NULL) {
        stats_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, STATS_W * k,
                                      STATS_H * k);
        if (stats_tex == NULL) {
            return;
        }
        SDL_SetTextureBlendMode(stats_tex, SDL_BLENDMODE_BLEND);
        made = k, fresh = 1;
    }
    if (fresh || SDL_GetTicks() >= stats_next || net_watch_progress(&at, &of)) {
        stats_next = SDL_GetTicks() + 500;   /* twice a second, so the numbers can be read */
        if (net_stats_read() || fresh) {
            net_stats_paint(px, k, STATS_GAP);
            SDL_UpdateTexture(stats_tex, NULL, px, STATS_W * k * 4);
        }
    }
    render_at(renderer, stats_tex, STATS_X, 0, STATS_W, STATS_H);
}
#endif

#ifdef CVS2_SDL3
/* the game's picture as the window shows it, at r in the window's pixels, each of the 640 by 480 the average of the
   window's pixels whose centres are in it, saved as window_shot */
static void shot_window(const SDL_FRect* r) {
    static uint32_t shot[RD_WIDTH * RD_HEIGHT];
    SDL_Surface *s, *c = NULL;
    double sx = r->w / RD_WIDTH, sy = r->h / RD_HEIGHT;
    int x, y, i, j;
    SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    s = SDL_RenderReadPixels(renderer, NULL);
    set_scaling();
    if (s != NULL) {
        c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_ARGB8888);
        SDL_DestroySurface(s);
    }
    if (c == NULL) {
        host_log("shot %s: %s", window_shot, SDL_GetError());
        return;
    }
    if (whole_shot) {
        save_bmp(window_shot, c->pixels, c->w, c->h);   /* ARGB8888's rows are packed */
        SDL_DestroySurface(c);
        return;
    }
    for (y = 0; y < RD_HEIGHT; y++) {
        int y0 = (int)ceil(r->y + y * sy - 0.5), y1 = (int)ceil(r->y + (y + 1) * sy - 0.5);
        y0 = y0 < 0 ? 0 : y0, y1 = y1 > c->h ? c->h : y1;
        for (x = 0; x < RD_WIDTH; x++) {
            int x0 = (int)ceil(r->x + x * sx - 0.5), x1 = (int)ceil(r->x + (x + 1) * sx - 0.5);
            uint32_t sum[3] = { 0, 0, 0 }, n;
            x0 = x0 < 0 ? 0 : x0, x1 = x1 > c->w ? c->w : x1;
            n = (uint32_t)((x1 - x0) * (y1 - y0));
            for (j = y0; j < y1; j++) {
                const uint32_t* p = (const uint32_t*)((const uint8_t*)c->pixels + (size_t)j * c->pitch);
                for (i = x0; i < x1; i++) {
                    sum[0] += p[i] >> 16 & 255, sum[1] += p[i] >> 8 & 255, sum[2] += p[i] & 255;
                }
            }
            /* the window shows no alpha */
            shot[y * RD_WIDTH + x] = n == 0 ? 0xFF000000u : 0xFF000000u | (sum[0] + n / 2) / n << 16 |
                                                                (sum[1] + n / 2) / n << 8 | (sum[2] + n / 2) / n;
        }
    }
    SDL_DestroySurface(c);
    save_bmp(window_shot, shot, RD_WIDTH, RD_HEIGHT);
}
#endif

#ifdef CVS2_SDL3
/* the borders round a picture smaller than the window: CvS2's ground and bands, player 1's red diamond in the left bar
   and player 2's blue in the right, yellow and orange ones (front_art.c, as the handhelds' pillars), at the window's
   own pixels; black with pillars = off in cvs2.cfg */
static SDL_Texture* border_tex;
static uint32_t* border_px;
static int border_w, border_h;
static SDL_Rect border_pic;     /* the picture's place they were drawn round */

static void border_plot(void* to, int x, int y, uint32_t rgb, int alpha) {
    uint32_t* p;
    (void)to;
    if (x < 0 || y < 0 || x >= border_w || y >= border_h) {
        return;
    }
    p = &border_px[(size_t)y * border_w + x];
    if (alpha < 255) {
        uint32_t out = 0;
        int k;
        for (k = 0; k < 24; k += 8) {
            int a = (int)(*p >> k & 255), b = (int)(rgb >> k & 255);
            out |= (uint32_t)(a + (b - a) * alpha / 255) << k;
        }
        rgb = out;
    }
    *p = 0xFF000000u | rgb;
}

/* a bar's three diamonds, laid out as on the PSP's 59 by 272 bar and scaled to this one, x0 to x0 + bw */
static void border_diamonds(int x0, int bw, int h, int right) {
    static const struct {
        int x, y, r;
    } at[2][3] = { { { 30, 186, 26 }, { 22, 52, 12 }, { 44, 104, 8 } }, { { 29, 86, 26 }, { 37, 220, 12 }, { 15, 168, 8 } } };
    static const uint32_t colour[2][3] = { { FRONT_RED, FRONT_YELLOW, FRONT_ORANGE }, { FRONT_BLUE, FRONT_ORANGE, FRONT_YELLOW } };
    double s = (double)bw / 59 < (double)h / 272 ? (double)bw / 59 : (double)h / 272;
    int i;
    for (i = 0; i < 3; i++) {
        front_diamond(border_plot, NULL, x0 + bw / 2 + (int)((at[right][i].x - 29.5) * s), at[right][i].y * h / 272,
                      (int)(at[right][i].r * s), colour[right][i]);
    }
}

static void draw_borders(const SDL_FRect* r) {
    const char* v = config_get("pillars");
    SDL_Rect pic = { (int)(r->x + 0.5f), (int)(r->y + 0.5f), (int)(r->w + 0.5f), (int)(r->h + 0.5f) };
    int w, h;
    if ((v != NULL && strcmp(v, "off") == 0) || !SDL_GetRenderOutputSize(renderer, &w, &h) ||
        (pic.x <= 0 && pic.y <= 0) || pic.w < 1 || pic.h < 1) {
        return;
    }
    if (border_tex == NULL || w != border_w || h != border_h || memcmp(&pic, &border_pic, sizeof pic) != 0) {
        uint32_t* px = realloc(border_px, (size_t)w * h * 4);
        int right = pic.x + pic.w, below = pic.y + pic.h;
        if (px == NULL) {
            return;
        }
        border_px = px, border_w = w, border_h = h, border_pic = pic;
        memset(px, 0, (size_t)w * h * 4);
        front_ground(border_plot, NULL, 0, 0, pic.x, h);
        front_ground(border_plot, NULL, right, 0, w - right, h);
        front_ground(border_plot, NULL, pic.x, 0, pic.w, pic.y);
        front_ground(border_plot, NULL, pic.x, below, pic.w, h - below);
        if (pic.x >= 24) {
            border_diamonds(0, pic.x, h, 0);
            border_diamonds(right, w - right, h, 1);
        }
        if (border_tex != NULL && (border_tex->w != w || border_tex->h != h)) {
            SDL_DestroyTexture(border_tex);
            border_tex = NULL;
        }
        if (border_tex == NULL) {
            border_tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, w, h);
            if (border_tex == NULL) {
                return;
            }
            SDL_SetTextureBlendMode(border_tex, SDL_BLENDMODE_NONE);
            SDL_SetTextureScaleMode(border_tex, SDL_SCALEMODE_NEAREST);
        }
        SDL_UpdateTexture(border_tex, NULL, px, w * 4);
    }
    SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_RenderTexture(renderer, border_tex, NULL, NULL);
    set_scaling();
}

#endif

/* in netplay a late frame isn't shown, so that it doesn't wait for the vsync: the time a stall cost is made up,
   and the side that fell behind catches up. Every fourth late frame in a row is shown all the same, so that a long
   catch-up doesn't freeze the picture */
static int page_now;    /* a page of the front's own (page_show): drawn once, so never left out */

static unsigned left_out, minute_left_out;      /* frames run but not shown, for the log */

static int shown_now(int late) {
    static int unshown;     /* in a row */
    if (page_now || !late || !netting() || holds_only() || unshown >= 3) {
        unshown = 0;
        return 1;
    }
    unshown++;
    left_out++, minute_left_out++;
    return 0;
}

/* t, and over (a 640 by 480 layer, or NULL) on top of it in the same place */
static void show_over(SDL_Texture* t, SDL_Texture* over) {
    int unseen;
#ifdef CVS2_SDL3
    SDL_FRect r = { 0, 0, 0, 0 };
#endif
    SDL_RenderClear(renderer);
#ifdef CVS2_SDL3
    SDL_GetRenderLogicalPresentationRect(renderer, &r);
    draw_borders(&r);
    SDL_RenderTexture(renderer, t, NULL, NULL);
    if ((gpu || glr) && t != screen && print_on && print_tex != NULL) {     /* screen has the text in it */
        SDL_RenderTexture(renderer, print_tex, NULL, NULL);
    }
    if (over != NULL) {
        SDL_RenderTexture(renderer, over, NULL, NULL);
    }
#else
    (void)over;
    SDL_RenderTexture(renderer, t, NULL, NULL);
#endif
#ifdef CVS2_NETPLAY
    stats_draw();
#endif
    if (times_on && times_tex != NULL) {
        render_at(renderer, times_tex, 4, 4, TIMES_W, TIMES_H);
    }
#ifdef CVS2_SDL3
    if (window_shot[0] != 0) {
        shot_window(&r);
        window_shot[0] = 0;
    }
#endif
    unseen = 0;
#ifdef CVS2_NETPLAY
    unseen = stats_now && net_watch_paused();   /* a watched match on its way to its pause: that's shown next */
#endif
    if (shown_now(pace()) && !unseen) {
        SDL_RenderPresent(renderer);
    }
#ifdef CVS2_SDL3
    watch_vsync();
#endif
}

static void show(SDL_Texture* t) {
    show_over(t, NULL);
}

static Uint64 fl_draw;     /* CVS2_FRAMELOG */
static uint32_t fl_hash;

/* Late frames: a gap from the last present over 1.5 of the game's frames. A line for each minute that had one,
   and the run's summary at the exit */
static struct {
    Uint64 last, minute_at, played, game, draw;
    unsigned frames, late, worst_at, minute_late, minute_worst_at;
    double worst_ms, minute_worst_ms;
} run;

/* a menu, a pause or a restart: the gap after it isn't a late frame */
static void frames_idle(void) {
    run.last = 0;
}

static void frames_mark(Uint64 now) {
    double freq = (double)SDL_GetPerformanceFrequency();
    if (run.last != 0) {
        double ms = (double)(now - run.last) * 1000.0 / freq;
        run.played += now - run.last;
        run.frames++;
        if (frame_rate > 0 && ms > 1.5 * 1000.0 / frame_rate && presented > 60) {     /* not the start's first second */
            run.late++, run.minute_late++;
            if (ms > run.worst_ms) {
                run.worst_ms = ms, run.worst_at = presented;
            }
            if (ms > run.minute_worst_ms) {
                run.minute_worst_ms = ms, run.minute_worst_at = presented;
            }
        }
    }
    run.last = now;
    if (run.minute_at == 0) {
        run.minute_at = now;
    } else if ((double)(now - run.minute_at) >= 60.0 * freq) {
        if (run.minute_late != 0) {
            host_log("frames: %u late in the last minute, the worst %.1f ms at frame %u", run.minute_late,
                     run.minute_worst_ms, run.minute_worst_at);
        }
        if (minute_left_out != 0) {
            host_log("frames: %u run but not shown in the last minute, to catch up", minute_left_out);
            minute_left_out = 0;
        }
        run.minute_late = 0, run.minute_worst_ms = 0, run.minute_at = now;
    }
}

static void frames_report(void) {
    double freq = (double)SDL_GetPerformanceFrequency(), s = (double)run.played / freq, n = presented ? presented : 1;
    char worst[80] = "";
    if (run.late != 0) {
        snprintf(worst, sizeof worst, " (the worst %.1f ms at frame %u)", run.worst_ms, run.worst_at);
    }
    host_log("exit: played %d:%02d, %u frames, %.2f a second, %u late%s; a frame's game %.2f ms, draw %.2f ms, "
             "present and wait %.2f ms on average", (int)s / 60, (int)s % 60, presented, s > 0 ? run.frames / s : 0.0,
             run.late, worst, (double)run.game * 1000.0 / freq / n, (double)run.draw * 1000.0 / freq / n,
             (double)(present_ticks - run.draw) * 1000.0 / freq / n);
    if (left_out != 0) {
        host_log("exit: %u frames run but not shown, to catch up", left_out);
    }
    if (nl_tex_clashes != 0) {
        host_log("textures: %u hash matches told apart by their bytes", nl_tex_clashes);
    }
}

void host_present(void) {
    SDL_Texture* t = screen;
    Uint64 start = SDL_GetPerformanceCounter();
    diag_at(DIAG_PRESENT);
    frames_mark(start);
#ifdef CVS2_SDL3
    if (gpu) {
        t = gpu_frame();
        frame_read = 0;
        print_update();
    } else if (glr) {
        t = gl_picture();
        frame_read = 0;
        print_update();
    } else
#endif
    {
        rd_end_frame(frame, RD_WIDTH);
        nl_print_draw(frame, RD_WIDTH);
    }
    rd_begin_frame();
    presented++;
    screenshot();
    if (!gpu && !glr) {
        SDL_UpdateTexture(screen, NULL, frame, RD_WIDTH * 4);
    }
    if (getenv("CVS2_FRAMELOG")) {
        uint32_t h = 2166136261u;
        int i;
        for (i = 0; i < RD_WIDTH * RD_HEIGHT; i += 7) {
            h = (h ^ frame[i]) * 16777619u;
        }
        fl_hash = h;
    }
    draw_ticks += SDL_GetPerformanceCounter() - start;
    fl_draw = SDL_GetPerformanceCounter() - start;
    run.draw += fl_draw;
    times_frames++;
    if (times_on) {
        times_update();
    }
#ifdef CVS2_NETPLAY
    stats_now = 1;
    show(t);
    stats_now = 0;
#else
    show(t);
#endif
    present_ticks += SDL_GetPerformanceCounter() - start;
    diag_at(DIAG_GAME);
}

#ifdef CVS2_SDL3
#define FULLSCREEN SDL_WINDOW_FULLSCREEN    /* at the desktop's size */
#else
#define FULLSCREEN SDL_WINDOW_FULLSCREEN_DESKTOP
#endif

static const char* const scalings[] = { "fit", "integer", "stretch" };     /* fit was aspect */
static int keep_settings;

int scale_mode(void) {
    return scaling;
}

/* F10 and F1's SCALE */
void scale_set(int mode) {
    scaling = mode;
    set_scaling();
    if (keep_settings) {
        config_set("scale", scalings[scaling]);
    }
}

static void set_scaling(void) {
    int w, h, small;
#ifdef CVS2_SDL3
    static const SDL_RendererLogicalPresentation mode[] = { SDL_LOGICAL_PRESENTATION_LETTERBOX,
                                                           SDL_LOGICAL_PRESENTATION_INTEGER_SCALE,
                                                           SDL_LOGICAL_PRESENTATION_STRETCH };
    SDL_GetRenderOutputSize(renderer, &w, &h);     /* the window's, not the picture's in it */
    small = w < RD_WIDTH || h < RD_HEIGHT;
    SDL_SetRenderLogicalPresentation(renderer, RD_WIDTH, RD_HEIGHT, mode[scaling == 1 && small ? 0 : scaling]);
#else
    SDL_GetRendererOutputSize(renderer, &w, &h);
    small = w < RD_WIDTH || h < RD_HEIGHT;
    SDL_RenderSetLogicalSize(renderer, scaling == 2 ? 0 : RD_WIDTH, scaling == 2 ? 0 : RD_HEIGHT);
    SDL_RenderSetIntegerScale(renderer, scaling == 1 && !small);
#endif
}

/* the largest whole multiple of 640 by 480 in nine tenths of the desktop */
static void first_size(int* w, int* h) {
    SDL_Rect r;
    int k = 2;
#ifdef CVS2_SDL3
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &r)) {
#else
    if (SDL_GetDisplayUsableBounds(0, &r) == 0) {
#endif
        k = r.w * 9 / 10 / RD_WIDTH < r.h * 9 / 10 / RD_HEIGHT ? r.w * 9 / 10 / RD_WIDTH : r.h * 9 / 10 / RD_HEIGHT;
        k = k < 1 ? 1 : k;
    }
    *w = RD_WIDTH * k, *h = RD_HEIGHT * k;
}

#ifdef CVS2_SDL3
/* SDL_GPU's renderer; when a step fails, nothing is kept */
static int open_gpu(void) {
    /* Vulkan first: Direct3D 12 makes each new texture and buffer on its own, and a hyper combo's can stall a
       frame by 20 ms or more, enough to run the sound dry */
    static const char* const drivers[] = { "vulkan", NULL };
    int i;
    for (i = 0; i < 2; i++) {
        gpu = SDL_CreateGPUDevice(RD_GPU_SHADER_FORMATS | SDL_GPU_SHADERFORMAT_DXIL | SDL_GPU_SHADERFORMAT_SPIRV |
                                      SDL_GPU_SHADERFORMAT_MSL, false, drivers[i]);
        if (gpu != NULL) {
            if (rd_gpu_init(gpu)) {
                renderer = SDL_CreateGPURenderer(gpu, window);
                if (renderer != NULL) {
                    host_log("renderer: gpu (%s, %s)", SDL_GetGPUDeviceDriver(gpu), SDL_GetCurrentVideoDriver());
                    return 1;
                }
            }
            rd_gpu_quit();
            SDL_DestroyGPUDevice(gpu);
            gpu = NULL;
        }
    }
    host_log("renderer: no gpu (%s)", SDL_GetError());
    return 0;
}

/* the OpenGL renderer (gl_sdl.c) */
static int open_gl(void) {
    renderer = gl_open(window);
    glr = renderer != NULL;
    if (glr) {
        host_log("renderer: gl (%s, %s)", gl_name(), SDL_GetCurrentVideoDriver());
    } else {
        host_log("renderer: no gl (%s)", SDL_GetError());
    }
    return glr;
}

/* rd_gpu.c's state starts again with the other program */
static void gpu_restart(int stop) {
    static int stopped;
    if (!gpu || stop == stopped) {
        return;
    }
    stopped = stop;
    if (stop) {
        SDL_DestroyTexture(gpu_screen);
        gpu_screen = NULL;
        rd_gpu_quit();
    } else if (!rd_gpu_init(gpu)) {
        host_log("rd_gpu: could not start again");
    }
}
#else
#define gpu_restart(stop)
#endif

/* want: RENDERER_GPU tries SDL_GPU, then OpenGL; RENDERER_GL OpenGL; and where those fail, or RENDERER_SOFT, rd_soft
   draws, shown by SDL's own renderer */
static int make_renderer(int want) {
#ifdef CVS2_SDL3
    int up = want == RENDERER_GPU && open_gpu();
    up = up || (want != RENDERER_SOFT && open_gl());
    if (!up) {
        host_log("renderer: soft%s", want == RENDERER_SOFT ? " (as asked)" : "");
    }
    if (renderer == NULL) {
        renderer = SDL_CreateRenderer(window, NULL);
    }
    if (renderer == NULL) {
        return 0;
    }
    vsync_on = -1;
    set_vsync();
#else
    (void)want;
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (renderer == NULL) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC);     /* no GPU: SDL's own */
    }
    if (renderer == NULL) {
        return 0;
    }
#endif
    screen = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, RD_WIDTH, RD_HEIGHT);
    SDL_SetTextureBlendMode(screen, SDL_BLENDMODE_NONE);
#ifdef CVS2_SDL3
    SDL_SetTextureScaleMode(screen, SDL_SCALEMODE_NEAREST);     /* SDL3's default is linear */
    layer = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, RD_WIDTH, RD_HEIGHT);
    if (layer != NULL) {
        SDL_SetTextureBlendMode(layer, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(layer, SDL_SCALEMODE_NEAREST);
    }
#endif
    set_scaling();
    return screen != NULL;
}

int renderer_gpu(void) {
    return gpu != 0;
}

int renderer_kind(void) {
    return gpu ? RENDERER_GPU : glr ? RENDERER_GL : RENDERER_SOFT;
}

/* the renderer closed, with what it holds */
static void close_renderer(void) {
#ifdef CVS2_SDL3
    SDL_Texture** own[] = { &times_tex, &screen, &gpu_screen, &print_tex, &border_tex, &layer };
    size_t i;
    for (i = 0; i < sizeof own / sizeof own[0]; i++) {
        if (*own[i] != NULL) {
            SDL_DestroyTexture(*own[i]);
            *own[i] = NULL;
        }
    }
#ifdef CVS2_NETPLAY
    if (stats_tex != NULL) {
        SDL_DestroyTexture(stats_tex);
        stats_tex = NULL;
    }
#endif
    if (glr) {
        gl_close(renderer);
        glr = 0;
    }
    SDL_DestroyRenderer(renderer);
    renderer = NULL;
    if (gpu != NULL) {
        rd_gpu_quit();
        SDL_DestroyGPUDevice(gpu);
        gpu = NULL;
    }
#endif
}

#if defined(CVS2_SDL3) && defined(_WIN32)
/* Windows gives Vulkan and Direct3D no swapchain in a window that OpenGL has drawn in after one of theirs (access
   denied), so the renderer after OpenGL gets a new window, as SDL gives OpenGL itself: the same place, size and
   full screen */
static void window_again(void) {
    SDL_Window* old = window;
    SDL_Window* made;
    int kind = fullscreen_kind(), x, y, w, h;
    if (kind != FULL_OFF) {
        SDL_SetWindowFullscreen(old, false);
        SDL_SyncWindow(old);
    }
    SDL_GetWindowPosition(old, &x, &y);
    SDL_GetWindowSize(old, &w, &h);
    made = SDL_CreateWindow(SDL_GetWindowTitle(old), w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN |
                                                               (SDL_GetWindowFlags(old) & SDL_WINDOW_MAXIMIZED));
    if (made != NULL) {
        SDL_SetWindowMinimumSize(made, RD_WIDTH / 2, RD_HEIGHT / 2);
        SDL_SetWindowPosition(made, x, y);
        SDL_DestroyWindow(old);
        window = made;
#ifdef CVS2_NETPLAY
        net_window(window);
#endif
    }
    if (kind != FULL_OFF) {
        fullscreen_set(kind);
    }
    SDL_ShowWindow(window);
    SDL_RaiseWindow(window);
    SDL_SyncWindow(window);
}
#else
#define window_again()
#endif

int renderer_set(int want) {
#ifdef CVS2_SDL3
    int was_gl = glr;
    if (want == renderer_kind()) {
        return want;
    }
    read_frame();
    close_renderer();
    if (was_gl) {
        window_again();
    }
    if (!make_renderer(want)) {
        host_log("no renderer: %s", SDL_GetError());
    }
    if (was_gl || glr) {
        SDL_ResetKeyboard();    /* a new window: a key let go as it was made may have told the old one */
    }
    frame_read = 1;     /* frame holds the last picture */
    return renderer_kind();
#else
    (void)want;
    return RENDERER_SOFT;
#endif
}

/* full screen: FULL_DESKTOP a window over the whole display at the desktop's mode, FULL_EXCLUSIVE a display mode of
   its own (SDL3's; SDL restores the desktop's when the window goes, loses the focus or is minimized); full_kind is
   the one Alt+Enter goes to */
static int full_kind = FULL_DESKTOP;

static int full_named(const char* v) {
    return v == NULL                                                       ? -1
           : strcmp(v, "off") == 0 || strcmp(v, "no") == 0                 ? FULL_OFF
           : strcmp(v, "desktop") == 0 || strcmp(v, "yes") == 0            ? FULL_DESKTOP
           : strcmp(v, "exclusive") == 0                                   ? FULL_EXCLUSIVE
                                                                           : -1;
}

int fullscreen_kind(void) {
    return !(SDL_GetWindowFlags(window) & FULLSCREEN) ? FULL_OFF
#ifdef CVS2_SDL3
           : SDL_GetWindowFullscreenMode(window) != NULL ? FULL_EXCLUSIVE
#endif
                                                         : FULL_DESKTOP;
}

#ifdef CVS2_SDL3
/* the exclusive mode: the desktop's size, at the most refreshes a frame of the game's 59.94 Hz that a whole number
   divides (240 or 120 Hz, nearest a multiple: 59.94 before 60), or at 60 alone with cvs2.cfg's refresh = 60; the
   desktop's own mode when none is */
static int exclusive_mode(SDL_DisplayMode* out) {
    SDL_DisplayID d = SDL_GetDisplayForWindow(window);
    const SDL_DisplayMode* desk = SDL_GetDesktopDisplayMode(d);
    const char* r = config_get("refresh");
    int only60 = r != NULL && strcmp(r, "60") == 0, n = 0, i, best_k = 0;
    float best_off = 1;
    SDL_DisplayMode** modes;
    if (desk == NULL) {
        return 0;
    }
    *out = *desk;
    modes = SDL_GetFullscreenDisplayModes(d, &n);
    for (i = 0; modes != NULL && i < n; i++) {
        const SDL_DisplayMode* m = modes[i];
        float k = m->refresh_rate / (float)(27000000.0 / (858.0 * 525.0));
        int whole = (int)(k + 0.5f);
        float off = fabsf(k - (float)whole) / (float)(whole > 0 ? whole : 1);
        if (m->w != desk->w || m->h != desk->h || whole < 1 || off > 0.005f || (only60 && whole != 1)) {
            continue;
        }
        if (whole > best_k || (whole == best_k && off < best_off)) {
            *out = *m, best_k = whole, best_off = off;
        }
    }
    SDL_free(modes);
    return 1;
}
#endif

static const char* const full_names[] = { "off", "desktop", "exclusive" };

/* kind (FULL_OFF, _DESKTOP or _EXCLUSIVE), kept in cvs2.cfg unless a test run's: fullscreen the state, and
   fullscreen_kind the kind last asked for, which Alt+Enter goes to from a window, at the next start too */
void fullscreen_set(int kind) {
    int asked = kind;
#ifdef CVS2_SDL3
    SDL_DisplayMode m;
    if (kind == FULL_EXCLUSIVE && strcmp(SDL_GetCurrentVideoDriver(), "wayland") == 0) {
        host_log("fullscreen: Wayland has no exclusive mode; the desktop's");
        kind = FULL_DESKTOP;
    }
    if (kind == FULL_EXCLUSIVE && exclusive_mode(&m)) {
        if (!SDL_SetWindowFullscreenMode(window, &m)) {
            host_log("fullscreen: no exclusive mode (%s); the desktop's", SDL_GetError());
            kind = FULL_DESKTOP;
        } else {
            host_log("fullscreen: exclusive, %d by %d at %.2f Hz", m.w, m.h, m.refresh_rate);
        }
    }
    if (kind != FULL_EXCLUSIVE) {
        SDL_SetWindowFullscreenMode(window, NULL);
    }
    SDL_SetWindowFullscreen(window, kind != FULL_OFF);
#else
    SDL_SetWindowFullscreen(window, kind != FULL_OFF ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
#endif
    full_kind = asked != FULL_OFF ? asked : full_kind;
#ifdef CVS2_SDL3
    sync_judge();
#endif
    if (keep_settings) {
        const char* was = config_get("fullscreen_kind");
        config_set("fullscreen", full_names[asked]);     /* as asked: exclusive again where it can be */
        if (asked != FULL_OFF && (was == NULL || strcmp(was, full_names[asked]) != 0)) {
            config_set("fullscreen_kind", full_names[asked]);
        }
    }
}

/* the desktop's mode back however the game ends: at exit, and (where the system doesn't, as X11) on a crash */
static void full_restore(void) {
    if (window != NULL && SDL_WasInit(SDL_INIT_VIDEO) && (SDL_GetWindowFlags(window) & FULLSCREEN)) {
        SDL_SetWindowFullscreen(window, 0);
    }
}

#ifndef _WIN32
#include <signal.h>
static void full_crash(int sig) {
    diag_fatal(sig);
    full_restore();
    signal(sig, SIG_DFL);
    raise(sig);
}
#endif

/* sizes in pixels, so a whole multiple stays sharp at any display scaling */
static int open_window(void) {
    const char* size = config_get("window");
    const char* full = config_get("fullscreen");
    const char* scale = config_get("scale");
    const char* r;
    int w, h, i, kind;
    keep_settings = getenv("CVS2_FRAMES") == NULL;
    if (!keep_settings) {
        full = NULL;
    } else if (full == NULL && getenv("GAMESCOPE_WAYLAND_DISPLAY") != NULL) {
        /* Steam's Game Mode scales a window up to the screen: full screen unless cvs2.cfg says */
        full = "desktop";
    }
    full = getenv("CVS2_FULLSCREEN") != NULL ? getenv("CVS2_FULLSCREEN") : full;
    kind = full_named(full) < 0 ? FULL_OFF : full_named(full);
    full_kind = full_named(config_get("fullscreen_kind")) > FULL_OFF ? full_named(config_get("fullscreen_kind"))
                                                                     : full_kind;
    if (size == NULL || sscanf(size, "%dx%d", &w, &h) != 2) {
        first_size(&w, &h);
    }
    w = w < RD_WIDTH / 2 ? RD_WIDTH / 2 : w;
    h = h < RD_HEIGHT / 2 ? RD_HEIGHT / 2 : h;
#ifdef CVS2_SDL3
    /* hidden until full screen is set, so a window doesn't show first */
    window = SDL_CreateWindow(game_title(), w, h, SDL_WINDOW_RESIZABLE | (kind != FULL_OFF ? SDL_WINDOW_HIDDEN : 0));
    if (window == NULL) {
        return 0;
    }
    SDL_SetWindowMinimumSize(window, RD_WIDTH / 2, RD_HEIGHT / 2);
    if (kind != FULL_OFF) {
        fullscreen_set(kind);
        SDL_ShowWindow(window);
        SDL_SyncWindow(window);
    }
#else
    window = SDL_CreateWindow(game_title(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h,
                              SDL_WINDOW_RESIZABLE | (kind != FULL_OFF ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0));
    if (window == NULL) {
        return 0;
    }
    SDL_SetWindowMinimumSize(window, RD_WIDTH / 2, RD_HEIGHT / 2);
#endif
    full_kind = kind != FULL_OFF ? kind : full_kind;
    atexit(full_restore);
#ifndef _WIN32
    signal(SIGSEGV, full_crash);
    signal(SIGABRT, full_crash);
    signal(SIGBUS, full_crash);     /* not SIGFPE: that is host_divzero_install's, a division by zero giving 0 */
#endif
    for (i = 0; i < 3; i++) {
        if (scale != NULL && (strcmp(scale, scalings[i]) == 0 || (i == 0 && strcmp(scale, "aspect") == 0))) {
            scaling = i;
        }
    }
    /* the GPU (or OpenGL) unless cvs2.cfg says soft or gl; a test run draws by rd_soft.c's rules unless it says gpu
       or gl */
    r = config_get("renderer");
    return make_renderer(r == NULL ? (test_run ? RENDERER_SOFT : RENDERER_GPU)
                         : strcmp(r, "soft") == 0 ? RENDERER_SOFT
                         : strcmp(r, "gl") == 0   ? RENDERER_GL
                                                  : RENDERER_GPU);
}

/* 1 when the window took the event */
static int window_key(const SDL_Event* e) {
    if (window_resized(e)) {
        set_scaling();
#ifdef CVS2_SDL3
        if (e->type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN || e->type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
            sync_judge();
        }
#endif
        return 0;
    }
#ifdef CVS2_SDL3
    if (e->type == SDL_EVENT_WINDOW_DISPLAY_CHANGED || e->type == SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED) {
        vsync_trial = VSYNC_TRUSTED;   /* another display, or another mode: judged again */
        set_vsync();
        return 0;
    }
#endif
    if (e->type != SDL_EVENT_KEY_DOWN || e->key.repeat) {
        return 0;
    }
    if (key_sym(e) == SDLK_F11 || (key_sym(e) == SDLK_RETURN && key_alt(e))) {
        fullscreen_set(fullscreen_kind() == FULL_OFF ? full_kind : FULL_OFF);
        return 1;
    }
    if (key_sym(e) == SDLK_F3) {
#ifdef CVS2_NETPLAY
        if (net_play()) {
            net_opt_stats_turn(1);      /* a match's F3 is its names and connection */
            stats_next = 0;
            return 1;
        }
#endif
        times_on = !times_on;
        times_start = 0;
        return 1;
    }
    if (key_sym(e) == SDLK_F4 && !key_alt(e)) {
        custom_color_turn(1);
        return 1;
    }
    if (key_sym(e) == SDLK_F10) {
        scale_set(scaling == 1 ? 0 : scaling == 0 ? 2 : 1);     /* integer, fit, stretch */
        return 1;
    }
    return 0;
}

static void save_window(void) {
    char size[32];
    const char* was = config_get("window");
    int w, h;
    if (!keep_settings || (SDL_GetWindowFlags(window) & (FULLSCREEN | SDL_WINDOW_MAXIMIZED))) {
        return;
    }
    SDL_GetWindowSize(window, &w, &h);
    snprintf(size, sizeof size, "%dx%d", w, h);
    if (was == NULL || strcmp(was, size) != 0) {
        config_set("window", size);
    }
}

/* F1's screen or the pause's (draw), over the frame the game stopped on: with the GPU, as a layer over its own frame
   as it was shown, so that stays sharp; else over the frame read back at 640 by 480. clear: the layer where draw
   darkened it to black (its alpha: how much of the frame is hidden) */
static void present_over(void (*draw)(uint32_t* frame, int w, int h), uint32_t clear) {
    static uint32_t shown[RD_WIDTH * RD_HEIGHT];
    int i;
#ifdef CVS2_SDL3
    if (gpu && gpu_screen != NULL && layer != NULL) {
        memset(shown, 0, sizeof shown);
        draw(shown, RD_WIDTH, RD_HEIGHT);
        for (i = 0; i < RD_WIDTH * RD_HEIGHT; i++) {
            shown[i] = shown[i] == 0xFF000000u ? clear : shown[i];
        }
        SDL_UpdateTexture(layer, NULL, shown, RD_WIDTH * 4);
        show_over(gpu_screen, layer);
        return;
    }
#endif
    read_frame();
    for (i = 0; i < RD_WIDTH * RD_HEIGHT; i++) {
        shown[i] = frame[i] | 0xFF000000u;      /* OpenGL's black reads back as 0 */
    }
    draw(shown, RD_WIDTH, RD_HEIGHT);
    SDL_UpdateTexture(screen, NULL, shown, RD_WIDTH * 4);
    show(screen);
}

static void present_menu(void) {
    present_over(menu_draw, LOOK_CLEAR);
}

void menu_mouse_event(SDL_Event* e) {
#ifdef CVS2_SDL3
    SDL_ConvertEventToRenderCoordinates(renderer, e);
#else
    (void)e;    /* SDL2 gives it in the logical size already */
#endif
}

#ifdef CVS2_NETPLAY
/* the mouse in a watched match, only while it's paused: its bar clicked or dragged, and the wheel steps */
static int watch_mouse(SDL_Event* e) {
    static int dragging;
    double part;
    if (e->type == SDL_EVENT_MOUSE_WHEEL) {
        if (e->wheel.y != 0 && net_watch_paused()) {
            net_watch_step(e->wheel.y > 0 ? 1 : -1);
        }
        return 1;
    }
    if (e->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        if (dragging && e->button.button == SDL_BUTTON_LEFT) {
            menu_mouse_event(e);
            net_watch_point(net_watch_bar_at(RD_WIDTH, RD_HEIGHT, (int)e->button.x, (int)e->button.y, 1), 0);
            dragging = 0;
        }
        return 1;
    }
    if (e->type == SDL_EVENT_MOUSE_MOTION) {
        if (dragging) {
            dragging = (e->motion.state & SDL_BUTTON_LMASK) != 0;   /* let go where we didn't hear of it */
            menu_mouse_event(e);
            net_watch_point(net_watch_bar_at(RD_WIDTH, RD_HEIGHT, (int)e->motion.x, (int)e->motion.y, 1), dragging);
        }
        return 1;
    }
    if (e->type != SDL_EVENT_MOUSE_BUTTON_DOWN) {
        return 0;
    }
    if (e->button.button == SDL_BUTTON_LEFT) {
        menu_mouse_event(e);
        part = net_watch_paused() ? net_watch_bar_at(RD_WIDTH, RD_HEIGHT, (int)e->button.x, (int)e->button.y, 0) : -1;
        dragging = part >= 0;
        if (dragging) {
            net_watch_point(part, 1);
        }
    }
    return 1;
}
#endif

static void present_paused(void) {
#ifdef CVS2_NETPLAY
    if (net_watching()) {
        present_over(net_watch_pause_draw, 0xC0000000u);
        return;
    }
#endif
    present_over(menu_paused, 0xC0000000u);   /* a quarter shows */
}

/* ---- the player's own screens: which game to play, what data is missing, and why the game stops. They are drawn
   in the window and work with a controller, the keyboard or the mouse, never a system dialog, which Steam's Game Mode
   gives no controller. CvS2's yellow diamonds behind them (front_ground.c), its logo, and its font when it can be
   read, else the menus' own ---- */

static int screen_font;     /* the game's font read */
static uint64_t main_thread;

static void screen_plot(void* to, int x, int y, uint32_t rgb, int alpha) {
    uint32_t* p;
    (void)to;
    if (x < 0 || y < 0 || x >= RD_WIDTH || y >= RD_HEIGHT) {
        return;
    }
    p = &frame[y * RD_WIDTH + x];
    if (alpha < 255) {
        uint32_t out = 0;
        int k;
        for (k = 0; k < 24; k += 8) {
            int a = (int)(*p >> k & 255), b = (int)(rgb >> k & 255);
            out |= (uint32_t)(a + (b - a) * alpha / 255) << k;
        }
        rgb = out;
    }
    *p = 0xFF000000u | rgb;
}

static int screen_small;    /* text too long for the large letters: smaller ones */
#define SCREEN_SIZE (screen_small ? 11 : 16)    /* the text's height */
#define SCREEN_LINE (screen_small ? 14 : 22)

static int screen_text_width(const char* s) {
    return screen_font ? front_text_width(s, SCREEN_SIZE) : (int)strlen(s) * (screen_small ? 6 : 12);
}

static void screen_text(int x, int y, const char* s, uint32_t rgb) {
    char line[256], *c;
    snprintf(line, sizeof line, "%s", s);
    for (c = line; *c != 0; c++) {
        *c = *c == '\\' ? '/' : *c;     /* the game's font has a heart there */
    }
    s = line;
    if (screen_font) {
        front_text(screen_plot, NULL, x, y, s, rgb, SCREEN_SIZE, 0);
    } else {
        menu_text(frame, RD_WIDTH, RD_HEIGHT, x, y + 1, s, 0xFF000000u | rgb, screen_small ? 1 : 2);
    }
}

static void screen_centred(int y, const char* s, uint32_t rgb) {
    screen_text((RD_WIDTH - screen_text_width(s)) / 2, y, s, rgb);
}

/* text broken into lines at most w wide (at spaces, or inside a word too long for one line), drawn from y when draw;
   the y below it */
static int screen_wrapped(int x, int y, int w, const char* text, uint32_t rgb, int draw) {
    char line[256];
    while (*text != 0) {
        int n = 0, fit = 0, space = 0;
        while (text[n] != 0 && text[n] != '\n' && n < (int)sizeof line - 1) {
            memcpy(line, text, (size_t)n + 1);
            line[n + 1] = 0;
            if (screen_text_width(line) > w) {
                break;
            }
            n++;
            fit = n;
            space = text[n - 1] == ' ' ? n : space;
        }
        if (text[n] != 0 && text[n] != '\n' && space > 0) {
            fit = space;
        }
        fit = fit > 0 ? fit : 1;
        snprintf(line, sizeof line, "%.*s", fit, text);
        if (draw) {
            screen_text(x, y, line, rgb);
        }
        y += SCREEN_LINE;
        text += fit;
        while (*text == ' ') {
            text++;
        }
        if (*text == '\n') {
            y += text[1] == '\n' ? SCREEN_LINE / 2 : 0;
            text += text[1] == '\n' ? 2 : 1;
        }
    }
    return y;
}

/* the ground and the logo, and text on a dark panel below it, with room left for below pixels over the hint; text
   too long for that is drawn without the logo, then smaller. The y below the text */
static int screen_back(const char* text, int below) {
    int y = 160, bottom = y, logo = 1, limit = RD_HEIGHT - 52 - below;
    front_background(screen_plot, NULL, 0, 0, RD_WIDTH, RD_HEIGHT, 0, 0);
    while (*text == '\n') {
        text++;
    }
    screen_small = 0;
    if (*text != 0 && (bottom = screen_wrapped(56, y, RD_WIDTH - 112, text, 0xFFFFFF, 0)) > limit) {
        logo = 0;
        bottom += 24 - y;
        y = 24;
        if (bottom > limit) {
            screen_small = 1;
            bottom = screen_wrapped(56, y, RD_WIDTH - 112, text, 0xFFFFFF, 0);
        }
    }
    if (logo) {
        front_logo(screen_plot, NULL, (RD_WIDTH - front_logo_width(120)) / 2, 14, 120);
    }
    if (*text == 0) {
        return y;
    }
    front_shade(screen_plot, NULL, 40, y - 10, RD_WIDTH - 80, bottom - y + 12);
    y = screen_wrapped(56, y, RD_WIDTH - 112, text, 0xFFFFFF, 1) + 2;
    screen_small = 0;
    return y;
}

static void screen_hint(const char* s) {
    int w = screen_text_width(s);
    front_shade(screen_plot, NULL, (RD_WIDTH - w) / 2 - 10, RD_HEIGHT - 42, w + 20, SCREEN_LINE + 8);
    screen_centred(RD_HEIGHT - 36, s, 0xC0C8D8);
}

static void screen_show(void) {
    SDL_UpdateTexture(screen, NULL, frame, RD_WIDTH * 4);
    show(screen);
}

enum { NAV_NONE, NAV_LEFT, NAV_RIGHT, NAV_OK, NAV_BACK, NAV_OTHER, NAV_POINT, NAV_CLICK, NAV_QUIT };

/* an event as a screen's move: the arrows, the d-pad or the left stick; Enter, Space, A or Start; Escape, B or Back;
   the mouse, at *x, *y in the picture's 640 by 480 */
static int screen_nav(SDL_Event* e, int* x, int* y) {
    static int stick;
    if (window_key(e)) {
        return NAV_NONE;
    }
    switch (e->type) {
    case SDL_EVENT_QUIT:
        return NAV_QUIT;
    case SDL_EVENT_GAMEPAD_ADDED:
    case SDL_EVENT_GAMEPAD_REMOVED:
        input_event(e);     /* the controllers opened, as the game will use them */
        return NAV_NONE;
    case SDL_EVENT_KEY_DOWN:
        switch (key_sym(e)) {
        case SDLK_LEFT:
        case SDLK_UP:
            return NAV_LEFT;
        case SDLK_RIGHT:
        case SDLK_DOWN:
            return NAV_RIGHT;
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
        case SDLK_SPACE:
            return e->key.repeat ? NAV_NONE : NAV_OK;
        case SDLK_ESCAPE:
            return e->key.repeat ? NAV_NONE : NAV_BACK;
        default:
            return e->key.repeat ? NAV_NONE : NAV_OTHER;
        }
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        switch (e->gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
        case SDL_GAMEPAD_BUTTON_DPAD_UP:
            return NAV_LEFT;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
            return NAV_RIGHT;
        case SDL_GAMEPAD_BUTTON_SOUTH:
        case SDL_GAMEPAD_BUTTON_START:
            return NAV_OK;
        case SDL_GAMEPAD_BUTTON_EAST:
        case SDL_GAMEPAD_BUTTON_BACK:
            return NAV_BACK;
        default:
            return NAV_OTHER;
        }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
        if (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
            int way = e->gaxis.value > 24000 ? 1 : e->gaxis.value < -24000 ? -1 : 0, was = stick;
            stick = way;
            return way != 0 && way != was ? (way < 0 ? NAV_LEFT : NAV_RIGHT) : NAV_NONE;
        }
        return NAV_NONE;
    case SDL_EVENT_MOUSE_MOTION:
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
#ifdef CVS2_SDL3
        SDL_ConvertEventToRenderCoordinates(renderer, e);
#endif
        if (e->type == SDL_EVENT_MOUSE_MOTION) {
            *x = (int)e->motion.x, *y = (int)e->motion.y;
            return NAV_POINT;
        }
        *x = (int)e->button.x, *y = (int)e->button.y;
        return e->button.button == SDL_BUTTON_LEFT ? NAV_CLICK : NAV_OTHER;
    default:
        return NAV_NONE;
    }
}

/* a window for the screens before the game's: 0 when none can be opened */
static int screen_window(void) {
    if (window == NULL && !open_window()) {
        return 0;
    }
    if (!screen_font) {
        screen_font = front_font_load();
    }
    return 1;
}

/* a long one-time job's screen (start.c): its text on the start screens' ground, a bar and how far it is. Drawn at
   most about twenty times a second; the window keeps answering meanwhile. No window is opened for it in a test run */
void sdl_progress(const char* text, uint32_t done, uint32_t total) {
    enum { BAR_X = 80, BAR_W = RD_WIDTH - 160, BAR_H = 24 };
    static Uint64 drawn;
    Uint64 now = SDL_GetTicks();
    unsigned pct = total > 0 ? (unsigned)((uint64_t)done * 100 / total) : 0;
    SDL_Event e;
    char line[16];
    int x, y, lit;
    while (SDL_PollEvent(&e)) {
        screen_nav(&e, &x, &y);     /* the window's keys and the controllers; the job goes on */
    }
    if ((done > 0 && done < total && now - drawn < 50) || (window == NULL && getenv("CVS2_FRAMES") != NULL) ||
        !screen_window()) {
        return;
    }
    drawn = now;
    y = screen_back(text, BAR_H + 56) + 10;
    front_shade(screen_plot, NULL, BAR_X - 16, y, BAR_W + 32, BAR_H + 46);
    front_box(screen_plot, NULL, BAR_X, y + 8, BAR_W, BAR_H, 0x181420, FRONT_YELLOW, 2);
    lit = total > 0 ? (int)((uint64_t)(BAR_W - 8) * (done < total ? done : total) / total) : 0;
    if (lit > 0) {
        front_box(screen_plot, NULL, BAR_X + 4, y + 12, lit, BAR_H - 8, FRONT_YELLOW, FRONT_YELLOW, 0);
    }
    snprintf(line, sizeof line, "%u OF 100", pct);     /* the game's font has no percent sign */
    screen_centred(y + BAR_H + 14, line, 0xFFFFFF);
    screen_show();
}

/* one of two boxes: 0 or 1, or -1 for back */
static int choose(const char* text, const char* const name[2], const char* const note[2], const char* hint) {
    static const uint32_t diamond[2] = { FRONT_RED, FRONT_BLUE };
    enum { BOX_W = 240, BOX_H = 64, GAP = 32, BOX_X = (RD_WIDTH - 2 * BOX_W - GAP) / 2 };
    int chosen = 0;
    if (!screen_window()) {
        host_log("%s\nno window: %s", text, SDL_GetError());
        return -1;
    }
    SDL_SetWindowTitle(window, "Capcom vs. SNK 2");
    for (;;) {
        SDL_Event e;
        int i, y = screen_back(text, 100), box_y = y + 18;
        for (i = 0; i < 2; i++) {
            int x = BOX_X + i * (BOX_W + GAP), on = i == chosen;
            front_box(screen_plot, NULL, x, box_y, BOX_W, BOX_H, 0, on ? FRONT_YELLOW : 0x484058, 3);
            front_diamond(screen_plot, NULL, x + 26, box_y + BOX_H / 2, 12, diamond[i]);
            screen_text(x + 50, box_y + 10, name[i], on ? FRONT_YELLOW : 0x8088A0);
            screen_text(x + 50, box_y + 36, note[i], on ? 0xFFFFFF : 0x8088A0);
        }
        screen_hint(hint);
        screen_show();
        if (getenv("CVS2_ASK_SHOT") != NULL) {     /* a test's look at the question: saved, and no answer */
            save_bmp(getenv("CVS2_ASK_SHOT"), frame, RD_WIDTH, RD_HEIGHT);
            return -1;
        }
        while (SDL_PollEvent(&e)) {
            int mx = -1, my = -1, nav = screen_nav(&e, &mx, &my), at = -1;
            for (i = 0; i < 2; i++) {
                int x = BOX_X + i * (BOX_W + GAP);
                at = mx >= x && mx < x + BOX_W && my >= box_y && my < box_y + BOX_H ? i : at;
            }
            if (nav == NAV_LEFT || nav == NAV_RIGHT) {
                chosen = nav == NAV_LEFT ? 0 : 1;
            } else if (nav == NAV_POINT && at >= 0) {
                chosen = at;
            } else if (nav == NAV_OK || (nav == NAV_CLICK && at >= 0)) {
                return at >= 0 ? at : chosen;
            } else if (nav == NAV_BACK || nav == NAV_QUIT) {
                return -1;
            }
        }
    }
}

/* both versions found: which to play, 0 the arcade, 1 the Dreamcast, -1 to quit (start.c) */
int sdl_ask(const char* text) {
    static const char* const name[2] = { "ARCADE", "DREAMCAST" };
    static const char* const note[2] = { "NAOMI", "Japanese disc" };
    return choose(text, name, note, "A or ENTER: PLAY      B or ESC: QUIT");
}

/* the English patch found: 1 install it, 0 play in Japanese, -1 not now (start.c) */
int sdl_ask_english(const char* text) {
    static const char* const name[2] = { "INSTALL", "PLAY" };
    static const char* const note[2] = { "Patch 1.2", "Japanese" };
    int r;
    if (test_run) {
        return -1;
    }
    r = choose(text, name, note, "A or ENTER: CHOOSE      B or ESC: NOT NOW");
    return r < 0 ? -1 : r == 0;
}

/* why the game stops, in the window until a key, a button or a click; with no window, only on stderr. A test run,
   or a call from another thread, says it on stderr alone */
void sdl_stop(const char* text) {
    host_log("%s", text);
    if (test_run || thread_id() != main_thread) {
        return;
    }
    if (!SDL_WasInit(SDL_INIT_VIDEO) || !screen_window()) {
#ifdef _WIN32
        if (!console_read) {     /* no window to say it in: Windows' own box, the only way left */
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Capcom vs. SNK 2", text, NULL);
        }
#endif
        return;
    }
    for (;;) {
        SDL_Event e;
        screen_back(text, 0);
        screen_hint("PRESS ANY BUTTON TO QUIT");
        screen_show();
        while (SDL_PollEvent(&e)) {
            int mx, my, nav = screen_nav(&e, &mx, &my);
            if (nav != NAV_NONE && nav != NAV_POINT) {
                return;
            }
        }
    }
}

/* a front end's own screen (netplay's), at the game's size */
void page_show(const uint32_t* pixels) {
    SDL_UpdateTexture(screen, NULL, pixels, RD_WIDTH * 4);
    page_now = 1;
    show(screen);
    page_now = 0;
}

int page_window_event(const SDL_Event* e) {
    return window_key(e);
}

/* what data is missing, until A or Enter finds it (1) or B or Escape quits (0) */
static int missing_screen(int argc, char** argv) {
    if (pick_message()[0] == 0 || test_run) {
        return 0;
    }
    if (!screen_window()) {
        host_log("no window: %s", SDL_GetError());
        return 0;
    }
    SDL_SetWindowTitle(window, "Capcom vs. SNK 2");
    for (;;) {
        SDL_Event e;
        screen_back(pick_message(), 0);
        screen_hint("A or ENTER: LOOK AGAIN      B or ESC: QUIT");
        screen_show();
        diag_turn();
        while (SDL_PollEvent(&e)) {
            int mx, my, nav = screen_nav(&e, &mx, &my);
            if (nav == NAV_BACK || nav == NAV_QUIT) {
                return 0;
            }
            if (nav == NAV_OK || nav == NAV_CLICK) {
                if (pick_game(argc, argv)) {
                    return 1;
                }
                if (pick_message()[0] == 0) {
                    return 0;
                }
            }
        }
    }
}

void* host_try_malloc(size_t bytes) {
    return malloc(bytes);
}

void* host_try_calloc(size_t n, size_t size) {
    return calloc(n, size);
}

/* a start that failed, unless the player was already told why */
static void not_started(void) {
    if (pick_why() == PICK_BAD_DISC) {
        return;
    }
    sdl_stop(console_read || test_run ? "The game could not start."
                                      : "The game could not start. With console = yes in cvs2.cfg, the console says why.");
}

/* what the game's layers hold outside them let go, before a restart clears them */
static void layers_stop(void) {
    gpu_restart(1);
    rd_soft_quit();
    sdl_save_flush();
}

/* the game stopped, its layers as they were when the program started */
static void game_stop(void) {
    layers_stop();
    host_restart();
}

/* and started again, or the other version; 0 when it couldn't, the player told */
static int game_again(int switching) {
    int netplay = 0;
#ifdef CVS2_NETPLAY
    netplay = net_on();
#endif
    if (switching ? !switch_game() : !start_game()) {
        not_started();
        return 0;
    }
    gpu_restart(0);
    if (!netplay) {
        if (frame_rate > 0 && config_rate() != frame_rate) {
            pacing_changed();   /* the other version's own rate, or a match's */
        }
        SDL_SetWindowTitle(window, game_title());
    }
    rd_quality(config_get("render"));   /* reset by the stop */
    rd_begin_frame();
    frames_idle();
    return 1;
}

#ifdef CVS2_NETPLAY
/* the match over, left or not begun: the game alone again, with the lobby over it when the match was the lobby's. 0
   when the program can't go on */
static int session_end(void) {
    char left[168] = "";
    int lobby;
    if (net_left_lobby()) {
        snprintf(left, sizeof left, "%s left the match", lobby_meet_name());
    } else if (net_watch_code()[0] != 0 && strcmp(net_over_text(), NET_LEFT) != 0) {
        snprintf(left, sizeof left, "%s", net_over_text());
    }
    lobby = net_end();
    net_ui = 0, net_debt = 0, pace_slow = 0;
    game_stop();
    if (!game_again(0)) {
        return 0;
    }
    if (lobby) {
        menu_open_lobby();
        lobby_say(left);
    }
    return 1;
}

/* the match a screen asked for: the other side found and the game started again with it, all in this window */
static int session_begin(void) {
    menu_shut();
    paused = 0;
    sdl_audio_turn(1);
    game_stop();
    net_ui = 1;
    if (net_begin(window)) {
        return game_again(0);
    }
    return !net_quit_asked() && session_end();
}
#endif

void host_out_of_memory(const char* what, size_t bytes) {
    char text[200];
    snprintf(text, sizeof text, "Out of memory: %s of %lu bytes failed.", what, (unsigned long)bytes);
    host_log("stopped: %s", text);
    sdl_save_flush();
    sdl_stop(text);
    exit(1);
}

/* SDL's own messages in the log */
static void SDLCALL sdl_said(void* data, int category, SDL_LogPriority priority, const char* text) {
    (void)data, (void)category, (void)priority;
    host_log("SDL: %s", text);
}

/* the computer's first language is Japanese */
static int system_japanese(void) {
#ifdef CVS2_SDL3
    SDL_Locale** l = SDL_GetPreferredLocales(NULL);
    int ja = l != NULL && l[0] != NULL && strcmp(l[0]->language, "ja") == 0;
#else
    SDL_Locale* l = SDL_GetPreferredLocales();
    int ja = l != NULL && l[0].language != NULL && strcmp(l[0].language, "ja") == 0;
#endif
    SDL_free(l);
    return ja;
}

int main(int argc, char** argv) {
    int quit = 0;
#ifdef CVS2_NETPLAY
    int leave = 0;
#endif
    long frames_left = getenv("CVS2_FRAMES") ? atol(getenv("CVS2_FRAMES")) : -1;

#ifdef CVS2_NETPLAY
    net_ui = net_args(&argc, argv) && frames_left < 0;
    net_fixed = getenv("CVS2_NET_FIXED") != NULL ? atoi(getenv("CVS2_NET_FIXED")) : 0;
    if (getenv("CVS2_NET_STALL") != NULL) {
        sscanf(getenv("CVS2_NET_STALL"), "%d,%d", &stall_every, &stall_ms);
    }
#endif
    test_run = frames_left >= 0;
    main_thread = thread_id();
#ifdef _WIN32
    console_read = console_start();
#endif
    config_read();
    if (!test_run && !config_log_off()) {
        /* this run's log, cvs2.log beside the game, and the one before it (log = off: neither written) */
        char old[1100];
        snprintf(old, sizeof old, "%s", host_save_path("cvs2.old.log"));
        remove(old);
        rename(host_save_path("cvs2.log"), old);
        host_log_file = fopen(host_save_path("cvs2.log"), "w");
    }
    {
        time_t now = time(NULL);
        char when[40];
        strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", localtime(&now));
        host_log("log: %s started %s", argv[0], when);
    }
    SDL_SetLogOutputFunction(sdl_said, NULL);
    diag_start();
    hunting = hunt_init(!test_run);   /* a test run's script, or a replay to watch, as played */

    if (!naomi_map_ram()) {
        char text[100];
        snprintf(text, sizeof text, "Could not map the game's main RAM at %08X.", NAOMI_RAM_BASE);
        sdl_stop(text);
        return 1;
    }
    host_divzero_install();
#ifdef _WIN32
    if (!test_run) {
        pad_fix();
    }
#endif
#ifdef CVS2_SDL3
#ifdef _WIN32
    SDL_SetWindowsMessageHook(display_keys, NULL);
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | (test_run ? 0 : SDL_INIT_GAMEPAD))) {
#else
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | (test_run ? 0 : SDL_INIT_GAMECONTROLLER)) != 0) {
#endif
        char text[300];
        snprintf(text, sizeof text, "SDL_Init: %s", SDL_GetError());
        sdl_stop(text);
        return 1;
    }
    words_system(system_japanese());
#ifdef _WIN32
    if (config_get("console") != NULL && strcmp(config_get("console"), "yes") == 0) {
        console_open();     /* closed with the game: a stop still shows its box */
    }
#endif
    if (!pick_game(argc, argv) && !missing_screen(argc, argv)) {
        return 1;
    }
    if (window != NULL) {
        SDL_SetWindowTitle(window, game_title());
    }
    rd_quality(config_get("render"));   /* CVS2_RDQUALITY overrides it */
    pace_init();
#ifdef CVS2_SDL3
    view_settings();
#endif
    input_init();
    if (window == NULL && !open_window()) {
        char text[300];
        snprintf(text, sizeof text, "No window: %s", SDL_GetError());
        sdl_stop(text);
        return 1;
    }
    if (frames_left < 0 || getenv("CVS2_FL_AUDIO")) {
        sdl_audio_open();
    }
    host_keep_start();
    rd_begin_frame();
    state_test_on();
    update_tidy();
    custom_color_start();
    update_start();
#ifdef CVS2_NETPLAY
    if (!net_connect(window, net_ui)) {
        if (!net_ui || net_quit_asked()) {
            return 1;
        }
        /* given up, or refused: the game alone */
        net_end();
        net_ui = 0;
        game_stop();
        if (!game_again(0)) {
            return 1;
        }
    } else
#endif
    if (!start_game()) {
        not_started();
        return 1;
    }
#ifdef CVS2_NETPLAY
    if (net_link_watch()[0] != 0 && !test_run) {
        net_ask("--watch", net_link_watch());   /* a cvs2://watch/CODE link: a match to watch, live or kept */
    } else if (net_link()[0] != 0 && !test_run) {
        menu_open_join(net_link());     /* a cvs2://join/CODE link: the player chooses to join */
    } else if (net_link_lobby() != NULL && !test_run) {
        lobby_room_join(net_link_lobby());      /* a private lobby's, when it's a code */
        menu_open_lobby();
    }
#endif
#ifdef CVS2_OSC
    osc_init();
#endif
    while (!quit) {
        SDL_Event e;
        diag_turn();
        diag_at(DIAG_EVENTS);
        if (diag_turns == 600 && getenv("CVS2_DIAG_TEST") != NULL) {
            /* the log's crash and stall notes, tried: crash or stall */
            if (strcmp(getenv("CVS2_DIAG_TEST"), "crash") == 0) {
                volatile int* volatile nowhere = NULL;
                *nowhere = 1;
            } else {
                SDL_Delay(7000);
            }
        }
        while (SDL_PollEvent(&e)) {
            if (test_run) {
                quit |= e.type == SDL_EVENT_QUIT;
                continue;
            }
            sdl_audio_event(&e);
            input_event(&e);
            if (window_key(&e)) {
                continue;
            }
            /* netplay: no menu or switch, which would stop this side's game */
            if (!netting() && menu_event(&e)) {
                continue;
            }
#ifdef CVS2_NETPLAY
            if (net_watching() && !menu_active() && watch_mouse(&e)) {
                continue;
            }
#endif
            if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_KEY_DOWN && key_sym(&e) == SDLK_ESCAPE)) {
#ifdef CVS2_NETPLAY
                if (e.type != SDL_EVENT_QUIT && net_ui && (net_play() || net_watching())) {
                    leave = 1;      /* the match, for the game */
                    continue;
                }
#endif
                quit = 1;
            }
            if (e.type == SDL_EVENT_KEY_DOWN && key_sym(&e) == SDLK_F9 && !e.key.repeat && !netting()) {
                switch_req = 1;
            }
            if (!menu_active() && pause_key(&e)) {
                pause_ask();
            }
        }
        if (pause_req) {
            pause_req = 0;
            pause_ask();
        }
        if (!test_run && !netting() && !menu_active() && update_note_due()) {
            /* a newer release: UPDATE NOW, LATER or DON'T REMIND ME; CVS2_UPDATE_NOW=1 (tests) picks the first */
            menu_open_update(getenv("CVS2_UPDATE_NOW") != NULL && atoi(getenv("CVS2_UPDATE_NOW")) != 0);
        }
#ifdef CVS2_NETPLAY
        host_net_menu = !net_on();
        if (host_net_ask) {
            host_net_ask = 0;
            if (!net_on() && !menu_active()) {
                menu_open_net();
            }
        }
        if (!test_run && !net_on() && lobby_state() != LOBBY_OFF) {
            lobby_tick((double)SDL_GetTicks());
            if (lobby_asked() != NULL && menu_lobby_ready()) {
                menu_open_lobby();
            }
            if (lobby_state() == LOBBY_MATCHED) {
                net_ask(NULL, NULL);
            } else {
                const char* watch = lobby_watch_wanted();
                if (watch != NULL) {
                    net_ask("--watch", watch);
                }
            }
        } else if (net_on() && lobby_state() == LOBBY_MATCHED) {
            lobby_tick((double)SDL_GetTicks());     /* what the others do, for the lobby afterwards */
        }
        if (leave || net_asked()) {
            int ok = leave ? session_end() : session_begin();
            leave = 0;
            quit |= !ok;
            continue;
        }
#endif
        if (update_status(NULL, NULL) == UPDATE_READY) {
            quit = 1;   /* the new one is in: this one closes as ever, saves and all, then starts it */
            continue;
        }
        switch (menu_take_ask()) {
        case MENU_ASK_TEST:
            test_req = 1;   /* F2's press */
            paused = 0;
            break;
        case MENU_ASK_RESTART:
            restart_req = 1;
            paused = 0;
            break;
        }
        if (paused && test_run && ++pause_turns > (getenv("CVS2_PAUSE_TURNS") ? atoi(getenv("CVS2_PAUSE_TURNS")) : 60)) {
            pause_ask();
        }
#ifdef CVS2_NETPLAY
        sdl_audio_turn(menu_active() || paused || net_watch_paused());
#else
        sdl_audio_turn(menu_active() || paused);
#endif
        if (menu_active()) {
            present_menu();
            frames_idle();
            continue;
        }
        if (paused) {
            present_paused();
            frames_idle();
            continue;
        }
        if (!input_kept) {
            read_input();
        }
        input_kept = 0;
        if (switch_req || restart_req) {
            int switching = switch_req;
            switch_req = restart_req = 0;
            if (switching) {
                layers_stop();      /* switch_game stops the rest, when there is another version */
            } else {
                game_stop();
            }
            if (!game_again(switching)) {
                quit = 1;
                continue;
            }
        }
#ifdef CVS2_NETPLAY
        if (net_on()) {
            int shown;
            Uint64 waited;
            diag_at(DIAG_NETPLAY);
            if (net_fixed) {
                double s = net_step();
                s = holds_only() && s < 0 ? 0 : s;
                net_debt = s != 0 ? net_debt + s : 0;
            }
            if (net_fixed && net_debt >= 1) {
                net_debt -= 1;
                net_held++;
                pace();     /* a frame left out, as a front at a fixed rate does */
                input_kept = hunting;   /* a script's input is a frame's: this one's for the next frame run */
                if (!hunting) {
                    net_keep_presses(&input);
                }
                continue;
            }
            if (net_fixed && net_debt <= -1) {
                net_debt += 1;
                net_extra++;
                pace_skip = 1;  /* and one more run, not shown */
                if (net_frame(&input, test_run)) {
                    sdl_audio_frame();
                }
                pace_skip = 0;
                if (hunting) {
                    read_input();   /* a script's input is a frame's: the next for the frame after */
                }
            }
            if (stall_every > 0 && ++net_frames % stall_every == 0) {
                SDL_Delay((Uint32)stall_ms);
            }
            waited = SDL_GetPerformanceCounter();
            lobby_watch_tick();
            {
                Uint64 t0 = SDL_GetPerformanceCounter(), presenting = present_ticks;
                shown = net_frame(&input, test_run);
                custom_color_net();
                run.game += SDL_GetPerformanceCounter() - t0 - (present_ticks - presenting);
            }
            if (net_watch_moved()) {
                sdl_audio_cut();
            }
            if (shown) {
#ifdef CVS2_OSC
                if (net_watching()) {
                    osc_update();
                }
#endif
                if (net_watch_paused()) {
                    sdl_audio_unheard();    /* the one frame a paused match moved to: no blip of it */
                } else {
                    sdl_audio_frame();
                }
            } else if (net_watch_paused() == 1) {
                present_paused();
                frames_idle();
            } else {
                /* waiting on the other side: the schedule stays, so that the frames the wait cost are made up,
                   unless the wait is a held frame */
                if (holds_only() || net_wait_holds()) {
                    pace();
                } else {
                    net_poll();
                    net_watch_page();
                    SDL_Delay(1);
                    /* but not when this side is ahead: it can't make the wait up, and would leave its frames
                       unshown till net_pace closed the gap (at a session's start, seconds) */
                    if (next_at != 0 && net_wait_free()) {
                        next_at += (double)(SDL_GetPerformanceCounter() - waited);
                    }
                }
            }
            pace_slow = net_fixed ? 0 : net_pace();
            if (net_over()) {
                if (!test_run) {
                    if (!net_left_lobby() && !(net_ui && net_watch_code()[0] != 0) &&
                        !(net_watching() && strcmp(net_over_text(), NET_LEFT) == 0)) {
                        /* let go first, or the other side waits till this one has read it */
                        char why[320];
                        snprintf(why, sizeof why, "%s", net_over_text());
                        net_close();
                        lobby_meet_cut();       /* and why is kept, should the game be closed at the message */
                        net_said(why, net_ui);
                    }
                    if (net_ui && !net_quit_asked()) {
                        quit |= !session_end();
                        continue;
                    }
                }
                quit = 1;
            }
            if (!shown) {
                continue;
            }
        } else
#endif
        {
            Uint64 start = SDL_GetPerformanceCounter(), presenting = present_ticks;
            if (!hunting) {
                input_delay_frame(&input);
            }
            state_test_before(&input, hunt_poked);
            hunt_poked = 0;
            diag_at(DIAG_GAME);
            naomi_run_frame();
#ifdef CVS2_OSC
            osc_update();
#endif
            diag_at(DIAG_SOUND);
            sdl_audio_frame();
            state_test_after(&input);
            /* the arcade's test program, or the game again after it: the host's layers and the programs as they
               started */
            if (naomi_jump() != NULL) {
                const HOST_PROGRAM* next = naomi_jump();
                host_log("frame %u: %s", presented, next->test ? "the test program" : "the game again");
                game_stop();
                gpu_restart(0);
                rd_quality(config_get("render"));
                rd_begin_frame();
                host_keep_program(next);
                if (!naomi_init(next, game_path())) {
                    not_started();
                    quit = 1;
                    continue;
                }
                test_release = 1;
                frames_idle();
            }
            game_ticks += SDL_GetPerformanceCounter() - start - (present_ticks - presenting);
            run.game += SDL_GetPerformanceCounter() - start - (present_ticks - presenting);
            if (getenv("CVS2_FRAMELOG")) {
                static FILE* f;
                static uint32_t last_hash;
                double ms = 1000.0 / (double)SDL_GetPerformanceFrequency();
                if (f == NULL) {
                    f = fopen(getenv("CVS2_FRAMELOG"), "w");
                    fprintf(f, "frame game_ms draw_ms gd_ms gd_kb sync req open tex_calls conv conv_ms same hash wall_ms gl_up gl_kb\n");
                }
                fprintf(f, "%u %.3f %.3f %.3f %u %u %u %u %u %u %.3f %d %08X %.3f %d %u\n", presented,
                        (double)(SDL_GetPerformanceCounter() - start - (present_ticks - presenting)) * ms,
                        (double)fl_draw * ms, fl.gd_ns / 1e6, fl.gd_bytes >> 10, fl.gd_sync, fl.gd_req, fl.gd_open,
                        fl.tex_calls, fl.tex_conv, fl.conv_ns / 1e6, fl_hash == last_hash, fl_hash, (double)SDL_GetPerformanceCounter() * ms,
                        gl_uploads(), gl_upload_kb());
                last_hash = fl_hash;
                memset(&fl, 0, sizeof fl);
            }
        }
        if ((frames_left > 0 && --frames_left == 0) || (hunt_done && test_run)) {
            quit = 1;
        }
    }
#ifdef CVS2_OSC
    osc_close();
#endif
    save_window();
#ifdef CVS2_NETPLAY
    lobby_meet_cut();       /* closed in a match: into the file before the goodbye, which takes a moment */
    net_report();
    if (net_fixed) {
        host_log("netplay: %d frames left out and %d run extra to keep in step (CVS2_NET_FIXED)", net_held, net_extra);
    }
    if (lobby_meeting()) {      /* closed in a match: the server hears why at the next start */
        net_close();
        lobby_meet_end();
    }
#endif
    diag_at(DIAG_EXIT);
    host_log("exit: asked for, after %u frames shown", presented);
    frames_report();
    diag_stop();
    state_test_report();
    sdl_save_flush();
    snd_close();
    sdl_audio_close();
    host_stub_report();
    if (gpu || glr) {
        close_renderer();
    }
    SDL_Quit();
    update_relaunch(argv);
    return 0;
}
