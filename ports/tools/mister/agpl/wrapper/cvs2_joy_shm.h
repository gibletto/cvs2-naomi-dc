// Pads shared from MiSTer_CVS2 to the game. joy_mask bits are the game's
// buttons (on Pinedra's core the wrapper maps its buttons to them): 0 right,
// 1 left, 2 down, 3 up, 4 LP, 5 MP, 6 HP, 7 LK, 8 MK, 9 HK, 10 Start, 11 Coin,
// 12 Test, 13 Service. The game's first start unpacking its
// data is shown on the OSD from unpack_*: a game sees them when the page is
// that long. The game's netplay puts its state there too (net_*, a line in
// note), for the wrapper's Netplay page; and the pause and the game's
// settings are asked for and shown there (pause_*, set_*). Bit 14 is the
// pad's Pause button.
#ifndef CVS2_JOY_SHM_H
#define CVS2_JOY_SHM_H

#include <stdint.h>

#define CVS2_JOY_SHM_PATH    "/dev/shm/cvs2-joy"
#define CVS2_JOY_SHM_MAGIC   0x3243564Du   /* "CVS2" */
#define CVS2_JOY_SHM_VERSION 1
#define CVS2_JOY_PLAYERS     2
#define CVS2_SET_VALUES      24

typedef struct {
	uint32_t magic;
	uint32_t version;
	uint32_t joy_mask[CVS2_JOY_PLAYERS];
	int8_t   left_stick_x[CVS2_JOY_PLAYERS];
	int8_t   left_stick_y[CVS2_JOY_PLAYERS];
	int8_t   right_stick_x[CVS2_JOY_PLAYERS];
	int8_t   right_stick_y[CVS2_JOY_PLAYERS];
	uint32_t unpack_kb, unpack_kb_total;   // none while the total is 0
	char     unpack_name[32];
	uint32_t note_serial;
	char     note[96];
	uint32_t net_state;              // CVS2_NET_*, and 0x100 delay-based, 0x200 another version seen, the delay << 16
	uint32_t net_ping;               // ms, ~0 unknown
	char     net_code[24];           // this side's room code, or ""
	uint32_t pause_asked;            // one more each time Pause is chosen on the OSD
	uint32_t pause_state;            // the game's CVS2_PAUSE_*
	uint32_t set_asked;              // a setting asked for: a serial << 16, CVS2_SET_* << 8, the value
	uint32_t set_taken;              // the serial of the last one the game took
	uint32_t set_state;              // the game's CVS2_SETS_* bits
	int8_t   set_value[CVS2_SET_VALUES]; // each CVS2_SET_* as saved
} MisterJoyShm;

enum { CVS2_NET_OFF, CVS2_NET_CONNECTING, CVS2_NET_PLAYING, CVS2_NET_OVER };
#define CVS2_NET_OTHER 0x200         // connecting: another version seen on this network (never which)
#define CVS2_NET_EXIT 20             // a netplay run's exit: the game started again as it was
#define CVS2_RESTART_EXIT 21         // the game asked to be started again (a new crop needs it)

// the pause: running, paused, or not now (netplay, a replay, the test program)
enum { CVS2_PAUSE_RUNNING, CVS2_PAUSE_PAUSED, CVS2_PAUSE_NET, CVS2_PAUSE_SCRIPT, CVS2_PAUSE_TEST };
// the settings page: unlock= (1: all), volume= (0 to 100), crop= (-1: none), then three acts, the defaults, a
// restart and the test menu opened, then country= (0 auto, 1 usa, 2 japan, 3 export, 4 korea, 5 australia)
#define CVS2_SETS 11                 // the arcade's settings, set_value[0] on (the game's test_settings.h, TS_*)
// each as the test menu keeps it (JOIN 1: off; BATTLE -1 until the test menu's password opens it)
enum { CVS2_SET_DIFFICULTY, CVS2_SET_DAMAGE, CVS2_SET_TIMER, CVS2_SET_SPEED, CVS2_SET_CONTINUE, CVS2_SET_JOIN,
	CVS2_SET_EVENT, CVS2_SET_SOUND, CVS2_SET_DEMO, CVS2_SET_FREEPLAY, CVS2_SET_BATTLE };
enum { CVS2_SET_UNLOCK = 11, CVS2_SET_VOLUME = 12, CVS2_SET_CROP = 13, CVS2_SET_DEFAULTS = 14, CVS2_SET_RESTART = 15,
	CVS2_SET_TEST = 16, CVS2_SET_REGION = 17, CVS2_SET_LOBBY = 18, CVS2_SET_NETSTATS = 19,
	CVS2_SET_PALETTES = 20, CVS2_SET_BOSS = 21 };
// LOBBY: 1 opens the online lobby, 0 leaves its match (its value: 1 in one); NETSTATS: 0 none, 1 names, 2 ping, 3 all;
// PALETTES (custom_colors=): 0 all, 1 mine, 2 off
#define CVS2_SETS_SHOWN   1          // set_value holds the arcade's settings
#define CVS2_SETS_NET     2          // not now: netplay (both sides play the host's)
#define CVS2_SETS_SCRIPT  4          // not now: a replay or a test runs
#define CVS2_SETS_TEST    8          // not now: the test program is on
#define CVS2_SETS_WAITING 16         // saved, taken at the game's next start (crop too)
#define CVS2_SETS_DC      32         // the Dreamcast version: its settings are its own
#define CVS2_SETS_VOLUME  64         // set_value has the volume
#define CVS2_SETS_UNLOCK  128        // set_value has unlock and the game takes it (an older game doesn't)
#define CVS2_SETS_TESTMENU 256       // the game opens its test menu when asked
#define CVS2_SETS_REGION  512        // set_value has the region (the arcade's)
#define CVS2_SETS_LOBBY   1024       // the game has the online lobby
#define CVS2_SETS_PALETTES 2048      // set_value has the palettes shown
#define CVS2_SETS_BOSS    4096       // set_value has boss rush and the game takes it

#endif
