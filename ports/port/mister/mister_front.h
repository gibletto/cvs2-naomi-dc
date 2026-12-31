/*
 * mister_front.h  The MiSTer front end: the picture on the Pinedra GPU core (mister_pinedra.c), the sound to
 * /dev/MrAudio (mister_audio.c), the clock
 */

#ifndef MISTER_FRONT_H
#define MISTER_FRONT_H

#include <stdint.h>

#include "naomi_input.h"

uint64_t mister_us(void);                   /* CLOCK_MONOTONIC */
extern int mister_timed;                    /* the frame's parts timed (CVS2_STATS, CVS2_FRAMELOG) */

/* the lists drawn by the Pinedra core's OpenGL */
int mister_gl_init(void);                   /* 0 without the core's library or context */
void mister_gl_draw(void);                  /* the frame's lists, before rd_begin_frame */
void mister_gl_swap(void);                  /* shown from the next vblank, waited for when vsynced */
void mister_gl_hold(void);                  /* netplay's: the next swap a refresh later */
int mister_gl_vsynced(void);
int mister_gl_crop(void);                   /* crop= as taken at the start, or -1 without the core */
void mister_gl_show(const uint32_t* argb);   /* a whole RD_WIDTH x RD_HEIGHT picture, piped or not */
void mister_gl_exit(void);
const void* mister_gl_driver_stats(void);    /* pnd_gl_get_stats', or NULL */
const char* mister_gl_driver_version(void);  /* its GL_VERSION, "" before the open */
#include "rd_gl1.h"
/* piped (CVS2_PIPE): the frame handed to the drawing thread, rd_frame then the next's; the game's next frame from the
   next vblank; the last frame drawn's stats and time, and the GL's memory, as of the hand-off */
int mister_gl_piped(void);
int mister_gl_ordered(void);                /* the driver's thread orders the translucent list, on CPU 1 */
void mister_gl_hand(unsigned frame);
void mister_gl_next(void);
const RD_GL1_STATS* mister_gl_stats(void);
uint32_t mister_gl_draw_us(void);
void mister_gl_memory(RD_GL1_MEMORY* m);
extern void (*mister_gl_drawn)(unsigned frame);     /* on the drawing thread, once a frame is drawn */

/* the sound: 44.1 kHz from the AICA, stretched a little to keep about three frames queued, out at 48 kHz, made on
   a thread of its own */
void mister_audio_open(void);
void mister_audio_cut(void);                /* what is queued faded out, and the next frame in */
extern int mister_audio_unheard;            /* the next frame's sound is made, and not played */
void mister_audio_frame(void);              /* after each frame: its sound begun */
void mister_audio_idle(void);               /* until the frame's sound is made */
void mister_audio_close(void);
extern uint32_t mister_audio_queued;        /* bytes the FPGA had left at the last frame */
extern uint32_t mister_audio_dry, mister_audio_dropped;     /* frames it ran dry at, frames dropped */
extern uint32_t mister_audio_make_us;       /* the last frame's sound's making, in its thread's CPU time */
extern uint32_t mister_audio_wait_us;       /* the game's waits for it, from the start */

/* what else the ARM is doing, for the log (mister_sys.c): the devices and processes at the start, a line for each
   burst of late frames saying what took the time, and a summary at the exit */
void mister_sys_start(void);                /* from the game's thread, once its priority is set */
void mister_sys_late(unsigned frame, unsigned us);  /* a frame shown late */
void mister_sys_stop(unsigned frames);

/* the keyboard's and pads' controls added in (mister_input.c); 1 once the player has asked to quit */
void mister_input_read(HOST_INPUT* in);
int mister_input_quit(void);
void mister_input_stay(void);               /* the quit taken as something else: a lobby's match left */
/* the first start's unpack of name, on the wrapper's OSD */
void mister_unpacking(const char* name, uint32_t done_kb, uint32_t total_kb);
/* a line for the player on the wrapper's OSD (a wrapper that has the room for it) */
void mister_note(const char* text);
/* netplay's state for the wrapper's Netplay page: MISTER_NET_*, the ping in ms (-1 unknown), this side's room code */
enum { MISTER_NET_OFF, MISTER_NET_CONNECTING, MISTER_NET_PLAYING, MISTER_NET_OVER };
#define MISTER_NET_OTHER 0x200   /* connecting: another version seen on this network */
#define MISTER_NET_AUTO 0x400    /* playing: the delay is auto's */
void mister_net_status(unsigned state, int ping, const char* code);
/* the wrapper's OSD: Pause chosen there or on a pad's Pause button (1: an odd number of times since the last call);
   the pause's state for it, MISTER_PAUSE_* */
enum { MISTER_PAUSE_RUNNING, MISTER_PAUSE_PAUSED, MISTER_PAUSE_NET, MISTER_PAUSE_SCRIPT, MISTER_PAUSE_TEST };
int mister_pause_asked(void);
void mister_pause_state(unsigned state);
/* and its settings page: a setting asked for (1: which, one of the arcade's or MISTER_SET_*, and its value), and the
   settings as saved and whether they can change now, MISTER_SETS_* */
enum { MISTER_SET_UNLOCK = 11, MISTER_SET_VOLUME = 12, MISTER_SET_CROP = 13, MISTER_SET_DEFAULTS = 14,
       MISTER_SET_RESTART = 15, MISTER_SET_TEST = 16, MISTER_SET_REGION = 17, MISTER_SET_LOBBY = 18, MISTER_SET_NETSTATS = 19,
       MISTER_SET_PALETTES = 20, MISTER_SET_BOSS = 21, MISTER_SET_DELAY = 22,
       MISTER_SET_VALUES = 24 };        /* LOBBY: 1 opens the online lobby, 0 leaves its match */
enum { MISTER_SETS_SHOWN = 1, MISTER_SETS_NET = 2, MISTER_SETS_SCRIPT = 4, MISTER_SETS_TEST = 8, MISTER_SETS_WAITING = 16,
       MISTER_SETS_DC = 32, MISTER_SETS_VOLUME = 64, MISTER_SETS_UNLOCK = 128, MISTER_SETS_TESTMENU = 256,
       MISTER_SETS_REGION = 512, MISTER_SETS_LOBBY = 1024, MISTER_SETS_PALETTES = 2048,
       MISTER_SETS_BOSS = 4096, MISTER_SETS_DELAY = 8192 };
int mister_setting_asked(int* which, int* value);
void mister_settings_state(unsigned state, const int8_t* values, int count);
/* the exit status of a run that was netplay's: the wrapper starts the game again as it was */
#define MISTER_NET_EXIT 20
/* and of one that asked for a fresh start (a new crop takes one): the wrapper starts the game again */
#define MISTER_RESTART_EXIT 21
/* SIGTERM or SIGINT came: the run ends */
int mister_stopping(void);
/* netplay (mister_net.c): the other side found and the settings agreed, or 0 */
int mister_net_start(void);
/* a match from the lobby, begun and ended while the program runs. mister_net_match: the other side met and the settings
   agreed, or 0; mister_net_end: over, and the lobby told why */
int mister_net_match(void);
int mister_net_watch(const char* code);     /* or a match to watch: 1 when it can start */
void mister_net_end(void);
/* the lobby (mister_lobby.c): opened; a frame of its screens over the picture under, 0 when the player is done there;
   the screen while a match connects, 0 when the player cancels; the names and ping over a match's frames */
void mister_lobby_open(void);
int mister_lobby_frame(const uint32_t* under, int* coins);
int mister_lobby_connecting(int fresh, int late);
int mister_lobby_watching(int fresh, int far);
void mister_lobby_stats(void);
/* CVS2_NET_CATCHUP=1: frames run late are made up unshown; otherwise netplay only holds frames */
int mister_net_catches_up(void);
/* once a frame in a session: the status for the wrapper, now and then */
void mister_net_frame(void);

/* CVS2_PROF=file: the program counter sampled (mister_prof.c) */
void mister_prof_start(void);
/* CVS2_PIN=1: the calling thread kept on that CPU (the game on 0, the sound's maker on 1) */
int mister_pin(int cpu);    /* 1: pinned */
void mister_on_cpu1(void);  /* the calling thread on CPU1 alone */
double mister_rate(void);   /* the game's frames a second (cvs2.cfg's rate) */
int mister_test_run(void);  /* CVS2_FRAMES: a run that must be the same every time */
/* what the main thread is doing, for the samples: 0 the game, 1 presenting, 2 the sound's frame; others' are 3 */
enum { MISTER_PHASES = 4 };
extern volatile int mister_prof_phase;
void mister_prof_stop(void);
void mister_prof_turn(uint64_t took_us);    /* CVS2_PROF_SLOW: a turn of the main loop over, after took_us */

/* the watch thread (mister_watch.c), started from the game's thread: a freeze and the driver's counters logged */
extern volatile unsigned mister_turns;     /* the main loop's turns, counted by it */
void mister_watch_start(const void* driver_stats, const char* version);
void mister_watch_stop(void);

#endif
