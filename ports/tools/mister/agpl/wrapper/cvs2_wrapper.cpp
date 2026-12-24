// MiSTer_CVS2: Main_MiSTer with a loop that runs the ARM build of Capcom vs.
// SNK 2 under the CVS2 core, or under the user's Pinedra core loaded as
// "CVS2 Pinedra" (an .mgl's setname). It keeps the OSD and the pads (passed to
// the game through shared memory), turns the CVS2 core's frame reader on, and
// goes back to the menu core when the game ends.

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/kd.h>
#include <sched.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "cfg.h"
#include "file_io.h"
#include "fpga_io.h"
#include "frame_timer.h"
#include "input.h"
#include "menu.h"
#include "offload.h"
#include "osd.h"
#include "user_io.h"
#include "video.h"
#include "support.h"
#include "cvs2_joy_shm.h"

const char *version = "$VER:" VDATE;

volatile sig_atomic_t g_child_pid = -1;
void cvs2_release_console();

namespace {

constexpr const char *kCoreName  = "CVS2";
constexpr const char *kGLName    = "CVS2 Pinedra";
constexpr const char *kHome      = "/media/fat/games/cvs2";
constexpr const char *kGame      = "/media/fat/games/cvs2/cvs2";
constexpr const char *kGameGL    = "/media/fat/games/cvs2/cvs2-pinedra";
constexpr const char *kTestRun   = "/tmp/cvs2-run";
constexpr const char *kLogDir    = "/media/fat/games/cvs2/logs";
constexpr const char *kLog       = "/media/fat/games/cvs2/logs/wrapper.log";
constexpr const char *kRunLog    = "/media/fat/games/cvs2/logs/last-run.log";
constexpr const char *kPrevLog   = "/media/fat/games/cvs2/logs/prev-run.log";   // the run before (a session's, after it)
constexpr off_t       kCtrlPhys  = 0x3A000000;

constexpr int kBitEnable  = 9;
constexpr int kBitRestart = 20;
constexpr int kBitExit    = 22;

FILE *g_log;
const char *g_mode;     // --arcade or --dc, from the .mgl's <file path="arcade"> or "dc"; else cvs2.cfg's mode
const char *g_version;  // the arcade disc, from path="arcade-0008" (the US disc's entry); else cvs2.cfg's version
char g_replay[128];     // replays/NAME.txt, a Fightcade replay's script played on the US disc, from path="replay/NAME"
volatile uint32_t *g_ctrl;
MisterJoyShm *g_joy;
volatile sig_atomic_t g_signal;
bool g_gl;
int g_vt_fd = -1;

// cvs2.cfg's "log = off" (or env.txt's CVS2_LOG=off or 0): no logs written, the old ones left as they are. The
// words the game takes for off (start.c's config_flag): off, no, false or 0, in any case
bool value_off(const char *v)
{
	while (*v == ' ' || *v == '\t') v++;
	size_t n = strcspn(v, " \t\r\n#");
	for (const char *w : {"off", "no", "false", "0"})
		if (n == strlen(w) && !strncasecmp(v, w, n)) return true;
	return false;
}

bool logs_off()
{
	char line[256];
	bool off = false;
	FILE *f = fopen("/media/fat/games/cvs2/cvs2.cfg", "re");
	while (f && fgets(line, sizeof line, f))
	{
		char *k = line;
		while (*k == ' ' || *k == '\t') k++;
		if (strncmp(k, "log", 3)) continue;
		k += 3;
		while (*k == ' ' || *k == '\t') k++;
		if (*k == '=') off = value_off(k + 1);
	}
	if (f) fclose(f);
	f = fopen("/media/fat/games/cvs2/env.txt", "re");
	while (f && fgets(line, sizeof line, f))
		if (!strncmp(line, "CVS2_LOG=", 9)) off = value_off(line + 9);
	if (f) fclose(f);
	return off;
}

void logf(const char *fmt, ...)
{
	if (!g_log) return;
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	fprintf(g_log, "[%ld.%03ld] ", (long)ts.tv_sec, ts.tv_nsec / 1000000);
	va_list ap;
	va_start(ap, fmt);
	vfprintf(g_log, fmt, ap);
	va_end(ap);
	fputc('\n', g_log);
	fflush(g_log);
}

void on_signal(int sig)
{
	g_signal = sig;
	pid_t child = (pid_t)g_child_pid;
	if (child > 0) kill(child, SIGTERM);
}

void ctrl_open()
{
	int fd = open("/dev/mem", O_RDWR | O_SYNC | O_CLOEXEC);
	if (fd < 0) return;
	void *p = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, fd, kCtrlPhys);
	close(fd);
	if (p != MAP_FAILED) g_ctrl = (volatile uint32_t *)p;
}

// no frame: the core shows black until the game posts one
void ctrl_clear()
{
	if (g_ctrl) g_ctrl[0] = 0;
}

// keep fbcon from drawing into fb0, where the game puts its frames
void acquire_console()
{
	int fd = open("/dev/tty0", O_RDWR | O_NOCTTY | O_CLOEXEC);
	if (fd < 0) return;
	int mode;
	if (ioctl(fd, KDGETMODE, &mode))
	{
		logf("KDGETMODE failed: %s", strerror(errno));
		close(fd);
		return;
	}
	// A VT already in graphics mode belongs to the program that set it.
	if (mode != KD_TEXT)
	{
		close(fd);
		return;
	}
	if (ioctl(fd, KDSETMODE, KD_GRAPHICS))
	{
		logf("KD_GRAPHICS failed: %s", strerror(errno));
		close(fd);
		return;
	}
	g_vt_fd = fd;
}

void joy_open()
{
	int fd = open(CVS2_JOY_SHM_PATH, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (fd < 0) return;
	if (ftruncate(fd, sizeof(MisterJoyShm)) == 0)
	{
		void *p = mmap(nullptr, sizeof(MisterJoyShm), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
		if (p != MAP_FAILED) g_joy = (MisterJoyShm *)p;
	}
	close(fd);
	if (!g_joy) return;
	memset(g_joy, 0, sizeof(*g_joy));
	g_joy->magic = CVS2_JOY_SHM_MAGIC;
	g_joy->version = CVS2_JOY_SHM_VERSION;
}

// Under Pinedra's core the OSD asks for the game's own buttons, in the game's order (bits 4-13), then a second
// heavy punch and kick (14, 15) and Pause (16), in place of the core's names (A B X Y L R Select Start L2 R2 L3 R3):
// Main_MiSTer's override, as an MRA's <buttons names>. A pad not defined yet takes them from its menu map, Y X L
// over B A R as the punches over the kicks, Select the coin (the menu map has no L2, R2, L3 or R3). Their maps have
// their own name, as a map by Pinedra's names gives its bits other buttons.
char g_buttons[]  = "LP,MP,HP,LK,MK,HK,Coin,Start,Test,Service,HP2,HK2,Pause";
char g_defaults[] = "Y,X,L,B,A,R,Select,Start,,,,,";
constexpr const char *kMapName = "CVS2 Buttons";
constexpr const char *kOldMap  = "CVS2 Pinedra_input_";

// the game's order but Start before Coin, HP2 and HK2 as HP and HK, and Pause as bit 14
uint32_t pinedra_to_cvs2(uint32_t m)
{
	return (m & 0x33FFu) | (m >> 1 & 0x400) | (m << 1 & 0x800) | (m >> 8 & 0x40) | (m >> 6 & 0x200) | (m >> 2 & 0x4000);
}

// a pad's map by Pinedra's names (CVS2 Pinedra's before, or another Pinedra entry's copied as it, MISTER.md)
// moved once to the game's buttons, the old map only read: Y X L B A R Select Start L3 R3 L2 R2 as LP MP HP LK MK HK
// Coin Start Test Service HP2 HK2
void maps_move()
{
	static const uint8_t from[] = { 7, 6, 8, 5, 4, 9, 10, 11, 14, 15, 12, 13 };
	DIR *d = opendir(getFullPath(CONFIG_DIR "/inputs"));
	if (!d) return;
	size_t n = strlen(kOldMap);
	while (struct dirent *e = readdir(d))
	{
		size_t l = strlen(e->d_name);
		if (strncmp(e->d_name, kOldMap, n) || l < n + 7 || strcmp(e->d_name + l - 7, "_v3.map")) continue;
		char was[300], now[300];
		uint32_t map[NUMBUTTONS], out[NUMBUTTONS];
		snprintf(was, sizeof(was), "inputs/%s", e->d_name);
		snprintf(now, sizeof(now), "inputs/%s_input_%s", kMapName, e->d_name + n);
		if (FileLoadConfig(now, nullptr, 0) > 0 || FileLoadConfig(was, nullptr, 0) != (int)sizeof(map) ||
		    FileLoadConfig(was, map, sizeof(map)) != (int)sizeof(map))
			continue;
		memcpy(out, map, sizeof(out));
		for (int i = 0; i < 12; i++) out[4 + i] = map[from[i]];
		if (FileSaveConfig(now, out, sizeof(out))) logf("buttons: %s moved to the game's buttons as %s", was, now);
	}
	closedir(d);
}

// The user's Pinedra Config settings (pinedra/settings/all.cfg) that Pinedra's
// settings.sh gives its games: the CRT visible area and the logo, to the driver
// through its environment, and the size the game opens at for that area.
void pinedra_settings()
{
	int area = 0;
	bool splash = true;
	FILE *f = fopen("/media/fat/pinedra/settings/all.cfg", "re");
	if (f)
	{
		char line[128];
		while (fgets(line, sizeof(line), f))
		{
			int v;
			if (sscanf(line, "crt_area=%d", &v) == 1 && v >= 50 && v <= 99) area = v;
			else if (!strncmp(line, "splash=0", 8)) splash = false;
		}
		fclose(f);
	}
	// MiSTer's main restarts itself with its environment as each core loads, so a setting taken back must be
	// cleared here too, or an old area would last until a reboot
	if (area)
	{
		char v[16];
		snprintf(v, sizeof(v), "%d", area);
		setenv("PND_SAFE", v, 1);
		snprintf(v, sizeof(v), "%dx%d", ((640 * area + 50) / 100) & ~1, ((480 * area + 50) / 100) & ~1);
		setenv("CVS2_PND_SIZE", v, 1);
	}
	else
	{
		unsetenv("PND_SAFE");
		unsetenv("CVS2_PND_SIZE");
	}
	if (!splash) setenv("PND_SPLASH", "0", 1);
	else unsetenv("PND_SPLASH");
	logf("pinedra: area %d, logo %d", area, splash);
}

void joy_close()
{
	if (g_joy) munmap(g_joy, sizeof(MisterJoyShm));
	g_joy = nullptr;
	unlink(CVS2_JOY_SHM_PATH);
}

void game_stop()
{
	ctrl_clear();
	if (!g_gl) user_io_status_set("[9]", 0);
	cvs2_release_console();
}

[[noreturn]] void back_to_menu()
{
	logf("back to menu");
	game_stop();
	joy_close();
	input_switch(0);
	sync();
	if (fpga_load_rbf_no_restart("menu.rbf"))
	{
		logf("menu.rbf failed to load");
		reboot(1);
	}
	const char *menu = getFullPath("MiSTer");
	if (g_log) fclose(g_log);
	execl(menu, menu, "menu.rbf", "", nullptr);
	reboot(1);
	for (;;) pause();
}

// msg: up to four lines
[[noreturn]] void fail(const char *msg, unsigned seconds = 5)
{
	logf("error: %s", msg);
	OsdSetTitle(kCoreName, 0);
	OsdSetSize(8);
	OsdEnable(0);
	for (int i = 0; i < 8; i++) OsdWrite(i, "", 0, 0);
	OsdWrite(1, " Capcom vs. SNK 2", 0, 0);
	char line[64];
	for (int row = 3; *msg && row < 7; row++)
	{
		size_t n = strcspn(msg, "\n");
		snprintf(line, sizeof(line), "%.*s", (int)n, msg);
		OsdWrite(row, line, 0, 0);
		msg += n + (msg[n] == '\n');
	}
	OsdUpdate();
	sleep(seconds);
	OsdDisable();
	back_to_menu();
}

// The game's first start unpacking its data (the arcade's CHD, a disc image),
// shown as Main's ProgressMessage shows a load: the name and a bar, here with
// the size. Drawn again each second, or the message's own timeout hides it.
int g_unpack_step = -1;
uint64_t g_unpack_drawn;

uint64_t now_ms()
{
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void unpack_show()
{
	static const char glyph[] = { '\x8C', '\x8E', '\x8F', '\x90', '\x91', '\x7F' };
	const int cells = 27, n = (int)sizeof(glyph), steps = cells * n - 1;
	if (!g_joy || !g_joy->unpack_kb_total) return;
	uint32_t total = g_joy->unpack_kb_total, done = g_joy->unpack_kb;
	if (done > total) done = total;
	int step = (int)((uint64_t)done * steps / total);
	uint64_t now = now_ms();
	if (g_unpack_step == steps || (step == g_unpack_step && now - g_unpack_drawn < 1000)) return;
	bool first = g_unpack_step < 0;
	g_unpack_step = step;
	g_unpack_drawn = now;

	char name[28], bar[cells + 1] = {};
	snprintf(name, sizeof(name), "%s", (const char *)g_joy->unpack_name);
	for (int i = 0; i <= step / n; i++) bar[i] = i < step / n ? '\x7F' : glyph[step % n];
	char text[160];
	snprintf(text, sizeof(text), "\n\n %s\n %s\n\n %u of %u MB\n Only at the first start", name, bar,
		(unsigned)(done >> 10), (unsigned)(total >> 10));
	InfoMessage(text, step < steps ? 2000 : 500, "Unpacking");
	if (first || step == steps) logf("unpacking %s: %u of %u KB", name, (unsigned)done, (unsigned)total);
}

// Main's video poll, every 500 ms as user_io_poll runs it: the core's mode read
// and acted on (vsync_adjust, vscale_mode, the filters), and the S-Video and
// composite encoder set for it (vga_mode=svideo or cvbs)
void video_poll()
{
	static uint64_t next;
	static uint32_t width, height;
	uint64_t now = now_ms();
	if (now < next) return;
	next = now + 500;
	video_mode_adjust();
	const VideoInfo &vi = current_video_info;
	if (vi.width == width && vi.height == height) return;
	width = vi.width;
	height = vi.height;
	logf("video %ux%u%s, %.2f Hz, %.3f MHz, vga_mode %s", vi.width, vi.height, vi.interlaced ? "i" : "",
		vi.vtime ? 100000000.0 / vi.vtime : 0.0, vi.ptime ? vi.ctime * 100.0 / vi.ptime : 0.0,
		cfg.vga_mode[0] ? cfg.vga_mode : "rgb");
}

// a replay's name: letters, digits, spaces, '_', '-' and '.', not starting with '.'
bool replay_name(const char *s)
{
	size_t n = strlen(s);
	if (n == 0 || n > 100 || s[0] == '.') return false;
	for (; *s; s++)
		if (!isalnum((unsigned char)*s) && !strchr(" _-.", *s)) return false;
	return true;
}

// Netplay, from the OSD's core page (F12): the game started again from its boot as the host or joining one, its
// settings in games/cvs2/netplay.txt; a session's end starts it again as it was
enum { NET_NONE, NET_HOST, NET_LAN, NET_CODE };
constexpr const char *kNetCfg = "/media/fat/games/cvs2/netplay.txt";
constexpr const char *kCodeChars = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
int g_net = NET_NONE;        // this run's
int g_net_next = -1;         // asked for: the run ended and started again as it
bool g_net_delay_based = false;
// the input delay: the game's net_delay values, and how the page shows them
constexpr const char *kDelays[] = { "auto", "auto_delay", "auto_rollback", "0", "1", "2", "3", "4", "5", "6" };
constexpr const char *kDelayNames[] = { "Auto", "Auto (prefer delay)", "Auto (prefer rollback)", "0", "1", "2", "3",
	"4", "5", "6" };
constexpr int kDelayChoices = sizeof(kDelays) / sizeof(kDelays[0]);
int g_net_delay;             // kDelays's
constexpr int kCodeLength = 18;      // a code's characters, without its two dashes
char g_net_code[21] = "000000-000000-000000";
bool g_net_editing;
int g_net_cursor;
char g_net_said[96];         // why the last session ended
bool g_net_cfg_off;          // cvs2.cfg's net_host or net_join has had its session: the game started again without
uint64_t g_net_cfg_drawn;
uint32_t g_net_shown_state, g_net_shown_ping;
char g_net_shown_code[24];

void net_load()
{
	FILE *f = fopen(kNetCfg, "r");
	if (!f) return;
	char line[64];
	bool v2 = false;     // a file from before rollback and auto were the defaults keeps only its code
	while (fgets(line, sizeof(line), f))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (!strcmp(line, "v=2")) v2 = true;
		else if (!strcmp(line, "mode=rollback") && v2) g_net_delay_based = false;
		else if (!strcmp(line, "mode=delay") && v2) g_net_delay_based = true;
		else if (!strncmp(line, "delay=", 6) && v2)
		{
			for (int i = 0; i < kDelayChoices; i++)
				if (!strcmp(line + 6, kDelays[i])) g_net_delay = i;
		}
		else if (!strncmp(line, "code=", 5) && strlen(line + 5) == 20 && line[11] == '-' && line[18] == '-')
		{
			bool ok = true;
			for (int i = 0; i < 20; i++)
				if (i != 6 && i != 13 && !strchr(kCodeChars, line[5 + i])) ok = false;
			if (ok) strcpy(g_net_code, line + 5);
		}
	}
	fclose(f);
}

void net_save()
{
	FILE *f = fopen(kNetCfg, "w");
	if (!f) return;
	fprintf(f, "v=2\nmode=%s\ndelay=%s\ncode=%s\n", g_net_delay_based ? "delay" : "rollback", kDelays[g_net_delay],
		g_net_code);
	fclose(f);
}

// the run ends; the main loop starts the game again as kind
void net_restart(int kind)
{
	g_net_next = kind;
	g_net_said[0] = 0;
	pid_t child = (pid_t)g_child_pid;
	if (child > 0) kill(child, SIGTERM);
	logf("netplay: %s", kind == NET_HOST ? "host" : kind == NET_LAN ? "join on the network" :
		kind == NET_CODE ? "join with a code" : "leave");
}

void put_line(char *line, const char *left, const char *right)
{
	snprintf(line, 32, " %s", left);
	int n = (int)strlen(line), r = (int)strlen(right);
	if (n + r > 28) r = 28 - n > 0 ? 28 - n : 0;
	while (n < 28 - r) line[n++] = ' ';
	snprintf(line + n, 32 - n, "%.*s", r, right);
}

// s as two lines of up to 27 characters, broken at a space where it can be
void split_said(const char *s, char *first, char *second)
{
	int n = (int)strlen(s), cut = n;
	if (n > 27)
	{
		for (cut = 27; cut > 0 && s[cut] != ' '; cut--) {}
		if (cut == 0) cut = 27;
	}
	snprintf(first, 32, "%.*s", cut, s);
	snprintf(second, 32, "%.27s", s + cut + (s[cut] == ' '));
}

int set_value(int which);
void set_ask(int which, int value);

// the online lobby is the game's own screen; its matches run in the same game, so g_net stays NET_NONE
bool lobby_match() { return g_net == NET_NONE && g_joy && (g_joy->set_state & CVS2_SETS_LOBBY) && set_value(CVS2_SET_LOBBY); }

enum { NROW_NONE, NROW_LOBBY, NROW_HOST, NROW_LAN, NROW_CODE, NROW_MODE, NROW_DELAY, NROW_STATS };
int g_net_row[16];       // what each line of the page is: an NROW_*

int net_rows(char (*line)[32], int max, menu_page_t *page)
{
	int n = 0;
	if (g_net_editing)
	{
		page->raw = 1;
		strcpy(line[n++], " The host's code:");
		line[n++][0] = 0;
		snprintf(line[n++], 32, "    %s", g_net_code);
		memset(line[n], ' ', 31);
		int at = 4 + g_net_cursor + g_net_cursor / 6;   // the dashes are places of their own on the line
		line[n][at] = '^';
		line[n++][at + 1] = 0;
		line[n++][0] = 0;
		strcpy(line[n++], " Up, down: letter");
		strcpy(line[n++], " Left, right: move");
		strcpy(line[n++], " A: join   B: back");
		return n;
	}
	if (g_net == NET_NONE && !lobby_match())
	{
		auto pick = [&](int what) { g_net_row[n] = what; page->pick |= 1u << n; };
		static const char *const kStats[] = { "None", "Names", "Names, ping", "All" };
		bool lobby = g_joy && (g_joy->set_state & CVS2_SETS_LOBBY);
		memset(g_net_row, 0, sizeof(g_net_row));
		if (lobby)
		{
			pick(NROW_LOBBY);
			strcpy(line[n++], " Play online (the lobby)");
		}
		pick(NROW_HOST);
		strcpy(line[n++], " Host a game");
		pick(NROW_LAN);
		strcpy(line[n++], " Join on this network");
		pick(NROW_CODE);
		strcpy(line[n++], " Join with a code");
		snprintf(line[n++], 32, "    %s", g_net_code);
		line[n++][0] = 0;
		if (lobby)
		{
			int v = set_value(CVS2_SET_NETSTATS);
			pick(NROW_STATS);
			put_line(line[n++], "On screen:", v >= 0 && v < 4 ? kStats[v] : "?");
		}
		pick(NROW_MODE);
		put_line(line[n++], "Mode:", g_net_delay_based ? "Delay" : "Rollback");
		pick(NROW_DELAY);
		strcpy(line[n++], " Input delay:");
		snprintf(line[n++], 32, "    %s", kDelayNames[g_net_delay]);
		line[n++][0] = 0;
		if (g_net_delay_based)
		{
			strcpy(line[n++], " Delay: both play the");
			strcpy(line[n++], " longer of the two delays.");
		}
		else if (g_net_delay == 0)
		{
			strcpy(line[n++], " Set from the ping before");
			strcpy(line[n++], " each round.");
		}
		else
		{
			if (g_net_delay == 1) strcpy(line[n++], " More delay, fewer");
			else if (g_net_delay == 2) strcpy(line[n++], " Less delay, more");
			else snprintf(line[n++], 32, " Always %d frames (%d ms):", g_net_delay - 3, (g_net_delay - 3) * 17);
			strcpy(line[n++], g_net_delay <= 2 ? " corrections, on your side." : " your side only.");
		}
		if (g_net_said[0] && n + 3 <= max)
		{
			line[n++][0] = 0;
			char a[32], b[32];
			split_said(g_net_said, a, b);
			snprintf(line[n++], 32, " %s", a);
			if (b[0]) snprintf(line[n++], 32, " %s", b);
		}
		else if (n + 4 <= max)
		{
			line[n++][0] = 0;
			strcpy(line[n++], " Both players start a new");
			strcpy(line[n++], " game, with the host's");
			strcpy(line[n++], " settings and no saves.");
		}
		return n;
	}
	uint32_t st = g_joy ? g_joy->net_state : 0, ping = g_joy ? g_joy->net_ping : ~0u;
	const char *code = g_joy ? (const char *)g_joy->net_code : "";
	char v[32];
	if ((st & 0xFF) == CVS2_NET_PLAYING)
	{
		strcpy(line[n++], " Playing");
		line[n++][0] = 0;
		snprintf(v, sizeof(v), ping != ~0u ? "%u ms" : "-", (unsigned)ping);
		put_line(line[n++], "Ping:", v);
		put_line(line[n++], "Mode:", st & 0x100 ? "Delay" : "Rollback");
		snprintf(v, sizeof(v), st & 0x400 ? "%u (auto)" : "%u", (unsigned)(st >> 16 & 0xFF));
		put_line(line[n++], "Input delay:", v);
	}
	else if (g_net == NET_HOST)
	{
		strcpy(line[n++], " Waiting for the other");
		strcpy(line[n++], " player (UDP port 7000)");
		line[n++][0] = 0;
		if (code[0])
		{
			strcpy(line[n++], " Your code:");
			snprintf(line[n++], 32, "    %s", code);
		}
		else strcpy(line[n++], " On this network, they join");
		if (!code[0]) strcpy(line[n++], " with \"Join on this network\"");
		if (st & CVS2_NET_OTHER)
		{
			line[n++][0] = 0;
			strcpy(line[n++], " A player here has another");
			strcpy(line[n++], " version: both need the");
			strcpy(line[n++], " same release");
		}
	}
	else if (g_net == NET_LAN)
	{
		strcpy(line[n++], " Looking for a game on");
		strcpy(line[n++], " this network");
		if (st & CVS2_NET_OTHER)
		{
			line[n++][0] = 0;
			strcpy(line[n++], " A game here runs another");
			strcpy(line[n++], " version: both need the");
			strcpy(line[n++], " same release");
		}
	}
	else
	{
		strcpy(line[n++], " Joining");
		snprintf(line[n++], 32, "    %s", g_net_code);
		if (code[0])
		{
			line[n++][0] = 0;
			strcpy(line[n++], " If the host can't reach");
			strcpy(line[n++], " you, your code:");
			snprintf(line[n++], 32, "    %s", code);
		}
	}
	line[n++][0] = 0;
	memset(g_net_row, 0, sizeof(g_net_row));
	page->pick = 1u << n;
	if (g_joy && (g_joy->set_state & CVS2_SETS_LOBBY) && (st & 0xFF) == CVS2_NET_PLAYING)
	{
		static const char *const kStats[] = { "None", "Names", "Names, ping", "All" };
		int v = set_value(CVS2_SET_NETSTATS);
		page->pick |= 1u << (n + 1);
		g_net_row[n + 1] = NROW_STATS;
		put_line(line[n + 1], "On screen:", v >= 0 && v < 4 ? kStats[v] : "?");
	}
	else line[n + 1][0] = 0;
	strcpy(line[n++], (st & 0xFF) == CVS2_NET_PLAYING ? " Leave the game" : " Cancel");
	return line[n][0] ? n + 1 : n;
}

int net_act(int row, int key)
{
	if (g_net_editing)
	{
		int at = g_net_cursor + g_net_cursor / 6;
		const char *c = strchr(kCodeChars, g_net_code[at]);
		int k = c ? (int)(c - kCodeChars) : 0, len = (int)strlen(kCodeChars);
		if (key == MENU_KEY_UP) g_net_code[at] = kCodeChars[(k + 1) % len];
		else if (key == MENU_KEY_DOWN) g_net_code[at] = kCodeChars[(k + len - 1) % len];
		else if (key == MENU_KEY_LEFT) g_net_cursor = (g_net_cursor + kCodeLength - 1) % kCodeLength;
		else if (key == MENU_KEY_RIGHT) g_net_cursor = (g_net_cursor + 1) % kCodeLength;
		else if (key == MENU_KEY_BACK) g_net_editing = false;
		else if (key == MENU_KEY_SELECT)
		{
			g_net_editing = false;
			net_save();
			net_restart(NET_CODE);
		}
		return MENU_EXTRA_DRAW;
	}
	int what = row >= 0 && row < 16 ? g_net_row[row] : NROW_NONE;
	if (what == NROW_STATS)
	{
		set_ask(CVS2_SET_NETSTATS, (set_value(CVS2_SET_NETSTATS) + (key == MENU_KEY_LEFT ? 3 : 1)) % 4);
		return MENU_EXTRA_DRAW;
	}
	if (lobby_match())
	{
		if (key == MENU_KEY_SELECT) set_ask(CVS2_SET_LOBBY, 0);
		return MENU_EXTRA_CLOSE;
	}
	if (g_net != NET_NONE)
	{
		net_restart(NET_NONE);
		return MENU_EXTRA_DRAW;
	}
	switch (what)
	{
	case NROW_LOBBY:
		if (key != MENU_KEY_SELECT) break;
		set_ask(CVS2_SET_LOBBY, 1);
		return MENU_EXTRA_CLOSE;
	case NROW_HOST: if (key == MENU_KEY_SELECT) net_restart(NET_HOST); break;
	case NROW_LAN: if (key == MENU_KEY_SELECT) net_restart(NET_LAN); break;
	case NROW_CODE: if (key == MENU_KEY_SELECT) { g_net_editing = true; g_net_cursor = 0; } break;
	case NROW_MODE: g_net_delay_based = !g_net_delay_based; net_save(); break;
	case NROW_DELAY:
		g_net_delay = (g_net_delay + (key == MENU_KEY_LEFT ? kDelayChoices - 1 : 1)) % kDelayChoices;
		net_save();
		break;
	}
	return MENU_EXTRA_DRAW;
}

// the page drawn again when the game's state or the ping moves
int net_poll()
{
	if (g_joy && (g_joy->set_state & CVS2_SETS_LOBBY))
	{
		static int was;
		int now = lobby_match() * 16 + set_value(CVS2_SET_NETSTATS);
		if (now != was)
		{
			was = now;
			return MENU_EXTRA_DRAW;
		}
	}
	if ((g_net == NET_NONE && !lobby_match()) || !g_joy) return MENU_EXTRA_STAY;
	uint32_t st = g_joy->net_state, ping = g_joy->net_ping;
	if (st == g_net_shown_state && ping == g_net_shown_ping && !strcmp((const char *)g_joy->net_code, g_net_shown_code))
		return MENU_EXTRA_STAY;
	g_net_shown_state = st, g_net_shown_ping = ping;
	snprintf(g_net_shown_code, sizeof(g_net_shown_code), "%s", (const char *)g_joy->net_code);
	return MENU_EXTRA_DRAW;
}

// a session cvs2.cfg starts (net_host, net_join) has no page of the OSD's: while it connects, a note says so
void net_cfg_show()
{
	if (g_net != NET_NONE || !g_joy || (g_joy->net_state & 0xFF) != CVS2_NET_CONNECTING) return;
	uint64_t now = now_ms();
	if (now - g_net_cfg_drawn < 1000) return;
	g_net_cfg_drawn = now;
	char text[200];
	const char *code = (const char *)g_joy->net_code;
	snprintf(text, sizeof(text), "\n\n Waiting for the other\n player\n%s%s%s\n Hold Start + Coin to\n play alone",
		code[0] ? "\n Your code:\n    " : "", code, code[0] ? "\n" : "");
	InfoMessage(text, 2000, "Netplay");
}

// The port's pause, a line of the OSD's core page: the game stops on the frame it shows (the pad's Pause button does the
// same). Not in netplay, while a replay plays, or in the test program: the OSD says so instead.
char g_pause_label[32] = " Pause";
const char *g_said;          // a message for after the OSD has closed
const char *g_said_title;

void pause_label()
{
	uint32_t st = g_joy ? g_joy->pause_state : 0;
	const char *l = st == CVS2_PAUSE_PAUSED ? " Resume" : g_net != NET_NONE || st == CVS2_PAUSE_NET ?
		" Pause: off in online play" : " Pause";
	if (strcmp(g_pause_label, l)) snprintf(g_pause_label, sizeof(g_pause_label), "%s", l);
}

int pause_act(int, int)
{
	uint32_t st = g_joy ? g_joy->pause_state : 0;
	g_said_title = "Pause";
	if (!g_joy) g_said = "\n\n The game can't be paused";
	else if (g_net != NET_NONE || st == CVS2_PAUSE_NET) g_said = "\n\n No pause in online play";
	else if (st == CVS2_PAUSE_SCRIPT) g_said = "\n\n No pause while a replay\n plays";
	else if (st == CVS2_PAUSE_TEST) g_said = "\n\n No pause in the test menu";
	else
	{
		g_said = nullptr;
		g_joy->pause_asked++;
		logf("pause asked (%s)", st == CVS2_PAUSE_PAUSED ? "on again" : "pause");
	}
	return MENU_EXTRA_CLOSE;
}

// The arcade's settings, as its test menu keeps them, on two pages of their own: each saved as the test menu's SAVE &
// EXIT saves it. The game takes most of them at its start, so those have a "*" and the pages have a restart; free
// play changes at once, boss rush (boss_rush=) from the next game on. Off in netplay (both sides play the host's), a
// replay or the test menu. Match type is cvs2.cfg's match_type=. Volume (cvs2.cfg's volume=, at once) and crop (crop=, lines cut at the
// top and the bottom for HDMI) can change any time, and so can palettes (custom_colors=: whose colours are shown); unlock (unlock=all: the hidden fighters, from the next game
// on) is there in both versions. Region is the arcade board's country (country=), from its next start.
struct SetLine { const char *name; int max; const char *const *words; int plus; bool restart; };
const char *const kOffOn[] = { "Off", "On" };
const char *const kOnOff[] = { "On", "Off" };
const char *const kSounds[] = { "Mono", "Stereo" };
const char *const kDemo[] = { "Full", "Half" };
const char *const kBattles[] = { "Ratio", "3 on 3", "Single" };
const char *const kRegions[] = { "Auto", "USA", "Japan", "Export", "Korea", "Australia" };
enum { REGIONS = 6 };
const char *const kPalettes[] = { "All", "Mine", "Off" };
enum { PALETTES = 3 };
const SetLine kSetLines[CVS2_SET_UNLOCK + 1] = {
	{ "Difficulty", 7, nullptr, 1, true },
	{ "Damage", 3, nullptr, 1, true },
	{ "Timer speed", 3, nullptr, 1, true },
	{ "Game speed", 4, nullptr, 1, true },
	{ "Continue", 1, kOffOn, 0, true },
	{ "Join-in", 1, kOnOff, 0, true },
	{ "Event", 1, kOffOn, 0, true },
	{ "Sound", 1, kSounds, 0, true },
	{ "Demo sound", 1, kDemo, 0, true },
	{ "Free play", 1, kOffOn, 0, false },
	{ "Match type", 2, kBattles, 0, true },
	{ "Unlock bosses", 1, kOffOn, 0, false },
};

// each page's lines: CVS2_SET_*s, gaps, and the line to the other page
enum { SET_GAP = -1, SET_OTHER = -3 };      // apart from MENU_ROW_BACK
const int kSetPage1[] = { CVS2_SET_DIFFICULTY, CVS2_SET_DAMAGE, CVS2_SET_TIMER, CVS2_SET_SPEED, CVS2_SET_BATTLE, CVS2_SET_BOSS, SET_GAP,
	CVS2_SET_FREEPLAY, CVS2_SET_CONTINUE, CVS2_SET_JOIN, CVS2_SET_EVENT, SET_GAP, SET_OTHER };
const int kSetPage2[] = { CVS2_SET_SOUND, CVS2_SET_DEMO, CVS2_SET_VOLUME, SET_GAP, CVS2_SET_PALETTES,
	CVS2_SET_UNLOCK, CVS2_SET_CROP,
	CVS2_SET_REGION, CVS2_SET_TEST, CVS2_SET_DEFAULTS, SET_GAP, SET_OTHER };
const int kSetPageDC[] = { CVS2_SET_VOLUME, CVS2_SET_PALETTES, CVS2_SET_UNLOCK, CVS2_SET_BOSS, CVS2_SET_CROP };

uint32_t g_set_serial;
int g_set_pending = -1, g_set_pending_value;
uint32_t g_set_shown;
int g_set_page, g_set_pages = 1;
int g_set_cursor = -1;            // after a page turn: SET_OTHER's line, or MENU_ROW_BACK
int8_t g_set_start[CVS2_SET_VALUES]; // the values the game runs with, to mark the ones changed since
bool g_set_started;

int set_value(int which)
{
	if (which == g_set_pending && g_joy && (g_joy->set_taken & 0xFFFF) != (g_set_serial & 0xFFFF))
		return g_set_pending_value;
	return g_joy ? g_joy->set_value[which] : 0;
}

void set_ask(int which, int value)
{
	if (!g_joy) return;
	g_set_serial = (g_set_serial + 1) & 0xFFFF;
	g_set_pending = which < CVS2_SETS && kSetLines[which].max < 0 ? -1 : which, g_set_pending_value = value;
	g_joy->set_asked = g_set_serial << 16 | (uint32_t)which << 8 | (uint8_t)value;
	logf("settings: %d asked for as %d", which, value);
}

int g_set_row[16];                // what each line of the page is: a CVS2_SET_*, SET_OTHER, or SET_GAP

// a setting's line: its name, "*" when it waits for a restart, and its value, "(new)" when it's changed and waiting;
// true for a "*"
bool set_line(char *line, int which, uint32_t st)
{
	char name[24], w[24];
	int v = set_value(which);
	bool restart = which == CVS2_SET_CROP || which == CVS2_SET_REGION ||
		(which <= CVS2_SET_UNLOCK && kSetLines[which].restart);
	if (which == CVS2_SET_VOLUME) snprintf(name, sizeof(name), "Volume");
	else if (which == CVS2_SET_CROP) snprintf(name, sizeof(name), "Crop*");
	else if (which == CVS2_SET_BOSS) snprintf(name, sizeof(name), "Boss rush");
	else if (which == CVS2_SET_REGION) snprintf(name, sizeof(name), "Region*");
	else if (which == CVS2_SET_PALETTES) snprintf(name, sizeof(name), "Palettes");
	else snprintf(name, sizeof(name), "%s%s", kSetLines[which].name, restart ? "*" : "");
	if (which == CVS2_SET_VOLUME) snprintf(w, sizeof(w), v ? "%d" : "Off", v);
	else if (which == CVS2_SET_CROP) snprintf(w, sizeof(w), v ? "%d lines" : "Off", v);
	else if (which == CVS2_SET_BOSS) snprintf(w, sizeof(w), "%s", kOffOn[v != 0]);
	else if (which == CVS2_SET_REGION) snprintf(w, sizeof(w), "%s", v >= 0 && v < REGIONS ? kRegions[v] : "?");
	else if (which == CVS2_SET_PALETTES) snprintf(w, sizeof(w), "%s", v >= 0 && v < PALETTES ? kPalettes[v] : "?");
	else if (kSetLines[which].words)
	{
		int top = kSetLines[which].max >= 0 ? kSetLines[which].max : 2;
		snprintf(w, sizeof(w), "%s", v >= 0 && v <= top ? kSetLines[which].words[v] : "?");
	}
	else snprintf(w, sizeof(w), "%d", v + kSetLines[which].plus);
	if (restart && (st & CVS2_SETS_WAITING) && g_set_started && v != g_set_start[which])
		strncat(w, " (new)", sizeof(w) - strlen(w) - 1);
	put_line(line, name, w);
	return restart;
}

int set_rows(char (*line)[32], int max, menu_page_t *page)
{
	uint32_t st = g_joy ? g_joy->set_state : 0;
	bool off = (st & (CVS2_SETS_NET | CVS2_SETS_SCRIPT | CVS2_SETS_TEST)) || g_net != NET_NONE;
	bool dc = st & CVS2_SETS_DC;
	bool star = false;
	int n = 0, other = -1, crop = set_value(CVS2_SET_CROP);
	for (int i = 0; i < 16; i++) g_set_row[i] = SET_GAP;
	if (!(st & (CVS2_SETS_SHOWN | CVS2_SETS_DC)))
	{
		strcpy(line[n++], " Not ready yet");
		return n;
	}
	// what the game runs with: the values whenever nothing waits
	if (g_joy && !(st & CVS2_SETS_WAITING) && (g_joy->set_taken & 0xFFFF) == (g_set_serial & 0xFFFF))
	{
		for (int i = 0; i < CVS2_SET_VALUES; i++) g_set_start[i] = g_joy->set_value[i];
		g_set_started = true;
	}
	const int *list = kSetPageDC;
	int count = sizeof(kSetPageDC) / sizeof(kSetPageDC[0]);
	g_set_pages = dc ? 1 : 2;
	if (g_set_page >= g_set_pages) g_set_page = 0;
	if (dc)
	{
		strcpy(line[n++], " The Dreamcast version keeps");
		strcpy(line[n++], " its game settings in its");
		strcpy(line[n++], " own Options menu.");
		line[n++][0] = 0;
	}
	else if (g_set_page == 0) list = kSetPage1, count = sizeof(kSetPage1) / sizeof(kSetPage1[0]);
	else list = kSetPage2, count = sizeof(kSetPage2) / sizeof(kSetPage2[0]);
	for (int i = 0; i < count && n < max - 3; i++)
	{
		int which = list[i];
		bool can = !off;
		if (which == SET_GAP)
		{
			if (n > 0 && line[n - 1][0]) line[n++][0] = 0;
			continue;
		}
		if (which == SET_OTHER)
		{
			put_line(line[n], g_set_page == 0 ? "Sound, unlock, test menu" : "Game rules, credits", "\x16");
			other = n;
			page->pick |= 1u << n;
			g_set_row[n++] = SET_OTHER;
			continue;
		}
		if (which < CVS2_SETS && set_value(which) < 0) continue;
		if (which == CVS2_SET_VOLUME && !(st & CVS2_SETS_VOLUME)) continue;
		if (which == CVS2_SET_CROP && crop < 0) continue;
		if (which == CVS2_SET_UNLOCK && !(st & CVS2_SETS_UNLOCK)) continue;
		if (which == CVS2_SET_BOSS && !(st & CVS2_SETS_BOSS)) continue;
		if (which == CVS2_SET_REGION && !(st & CVS2_SETS_REGION)) continue;
		if (which == CVS2_SET_TEST && !(st & CVS2_SETS_TESTMENU)) continue;
		if (which == CVS2_SET_PALETTES && !(st & CVS2_SETS_PALETTES)) continue;
		if (which == CVS2_SET_TEST) strcpy(line[n], " Test menu");
		else if (which == CVS2_SET_DEFAULTS) strcpy(line[n], " Default settings");
		else star |= set_line(line[n], which, st);
		// volume, palettes and crop only change how the game is shown and heard
		if (which == CVS2_SET_VOLUME || which == CVS2_SET_PALETTES || which == CVS2_SET_CROP) can = true;
		if (can) page->pick |= 1u << n;
		else page->dim |= 1u << n;
		g_set_row[n++] = which;
	}
	if (n > 0 && line[n - 1][0]) line[n++][0] = 0;
	const char *page_no = g_set_pages > 1 ? (g_set_page ? "2/2" : "1/2") : "";
	if (off)
		put_line(line[n++], g_net != NET_NONE || (st & CVS2_SETS_NET) ? "Off in online play" :
			st & CVS2_SETS_SCRIPT ? "Off during a replay" : "Off in the test menu", page_no);
	else if (star || page_no[0]) put_line(line[n++], star ? "* needs a restart" : "", page_no);
	// in netplay the restart leaves the session
	if (!off || g_net != NET_NONE)
	{
		page->pick |= 1u << n;
		g_set_row[n] = CVS2_SET_RESTART;
		strcpy(line[n++], st & CVS2_SETS_WAITING ? " Restart to take the changes" : " Restart the game");
	}
	if (g_set_pages > 1) page->arrows = g_set_page ? OSD_ARROW_LEFT : OSD_ARROW_RIGHT;
	if (g_set_cursor == SET_OTHER) page->cursor = other;
	else if (g_set_cursor == MENU_ROW_BACK) page->cursor = n;
	g_set_cursor = -1;
	return n;
}

int set_act(int row, int key)
{
	int which = row == MENU_ROW_BACK ? MENU_ROW_BACK : row >= 0 && row < 16 ? g_set_row[row] : SET_GAP;
	// left or right where there's no value, or the other page's line chosen: the other page
	bool turn = which == SET_OTHER || (key != MENU_KEY_SELECT && (which == MENU_ROW_BACK || which == CVS2_SET_TEST ||
		which == CVS2_SET_DEFAULTS || which == CVS2_SET_RESTART));
	if (turn)
	{
		if (g_set_pages < 2) return MENU_EXTRA_STAY;
		g_set_page = (g_set_page + 1) % g_set_pages;
		g_set_cursor = which == MENU_ROW_BACK ? MENU_ROW_BACK : SET_OTHER;
		return MENU_EXTRA_DRAW;
	}
	if (which >= 0 && which <= CVS2_SET_UNLOCK)
	{
		int v = set_value(which), top = kSetLines[which].max + 1;
		if (top <= 0) v += key == MENU_KEY_LEFT ? -1 : 1;	// the game goes round
		else v = key == MENU_KEY_LEFT ? (v + top - 1) % top : (v + 1) % top;
		set_ask(which, v);
	}
	else if (which == CVS2_SET_VOLUME)
	{
		// 5 a step, 0 to 100, not round: full volume never comes after none
		int v = set_value(which) / 5 * 5 + (key == MENU_KEY_LEFT ? -5 : 5);
		set_ask(which, v < 0 ? 0 : v > 100 ? 100 : v);
	}
	else if (which == CVS2_SET_CROP)
	{
		// 8 lines a step, 0 to 120, round
		int v = set_value(which);
		v = key == MENU_KEY_LEFT ? (v == 0 ? 120 : (v - 1) / 8 * 8) : (v >= 120 ? 0 : v / 8 * 8 + 8);
		set_ask(which, v);
	}
	else if (which == CVS2_SET_BOSS) set_ask(which, !set_value(which));
	else if (which == CVS2_SET_REGION)
	{
		int v = set_value(which);
		set_ask(which, key == MENU_KEY_LEFT ? (v + REGIONS - 1) % REGIONS : (v + 1) % REGIONS);
	}
	else if (which == CVS2_SET_PALETTES)
	{
		int v = set_value(which);
		set_ask(which, key == MENU_KEY_LEFT ? (v + PALETTES - 1) % PALETTES : (v + 1) % PALETTES);
	}
	else if (which == CVS2_SET_DEFAULTS) set_ask(CVS2_SET_DEFAULTS, 0);
	else if (which == CVS2_SET_TEST)
	{
		set_ask(CVS2_SET_TEST, 0);
		return MENU_EXTRA_CLOSE;
	}
	else if (which == CVS2_SET_RESTART)
	{
		if (g_net != NET_NONE) net_restart(NET_NONE);
		else set_ask(CVS2_SET_RESTART, 0);
		return MENU_EXTRA_CLOSE;
	}
	return MENU_EXTRA_DRAW;
}

// the main page's Restart the game: the same as the settings page's, with why not when it can't. In netplay it
// leaves the session, as the Netplay page's Leave does, and the game starts again on its own.
int restart_act(int, int)
{
	uint32_t st = g_joy ? g_joy->set_state : 0;
	g_said_title = "Restart";
	if (g_net != NET_NONE)
	{
		g_said = nullptr;
		net_restart(NET_NONE);
	}
	else if (!g_joy) g_said = "\n\n The game can't be restarted";
	else if (st & CVS2_SETS_NET) g_said = "\n\n No restart in online play";
	else if (st & CVS2_SETS_SCRIPT) g_said = "\n\n No restart while a replay\n plays";
	else if (st & CVS2_SETS_TEST) g_said = "\n\n No restart in the test menu";
	else
	{
		g_said = nullptr;
		set_ask(CVS2_SET_RESTART, 0);
	}
	return MENU_EXTRA_CLOSE;
}

// the page drawn again when the game's settings or their state move
int set_poll()
{
	if (!g_joy) return MENU_EXTRA_STAY;
	uint32_t h = g_joy->set_state * 31 + g_joy->set_taken;
	for (int i = 0; i < CVS2_SET_VALUES; i++) h = h * 31 + (uint8_t)g_joy->set_value[i];
	if (h == g_set_shown) return MENU_EXTRA_STAY;
	g_set_shown = h;
	return MENU_EXTRA_DRAW;
}

pid_t game_start()
{
	if (g_joy) g_joy->unpack_kb_total = 0, g_joy->pause_state = 0, g_joy->set_state = 0;
	g_unpack_step = -1;
	int log;
	if (logs_off()) log = open("/dev/null", O_WRONLY | O_CLOEXEC);
	else
	{
		mkdir(kLogDir, 0755);	// turned on since the core started
		rename(kRunLog, kPrevLog);
		log = open(kRunLog, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	}
	pid_t pid = fork();
	if (pid == 0)
	{
		prctl(PR_SET_PDEATHSIG, SIGTERM);
		cpu_set_t all;
		CPU_ZERO(&all);
		CPU_SET(0, &all);
		CPU_SET(1, &all);
		sched_setaffinity(0, sizeof(all), &all);
		signal(SIGINT, SIG_DFL);
		signal(SIGTERM, SIG_DFL);
		signal(SIGHUP, SIG_DFL);

		int null = open("/dev/null", O_RDONLY);
		if (null >= 0) dup2(null, 0);
		if (log >= 0)
		{
			dup2(log, 1);
			dup2(log, 2);
		}
		if (chdir(kHome)) _exit(126);
		setenv("CVS2_JOY_SHM", CVS2_JOY_SHM_PATH, 1);
		setenv("CVS2_MISTER", "1", 1);
		if (g_gl) setenv("CVS2_VIDEO", "pinedra", 1);
		if (g_version) setenv("CVS2_ARC_VERSION", g_version, 1);
		if (g_replay[0])
		{
			setenv("CVS2_HUNT", g_replay, 1);
			setenv("CVS2_FREEPLAY", "1", 1);   // a side may join mid-fight, with coins the replay does not show
		}
		if (g_net != NET_NONE)
		{
			setenv("CVS2_NET_MODE", g_net_delay_based ? "delay" : "rollback", 1);
			setenv("CVS2_NET_DELAY", kDelays[g_net_delay], 1);
		}
		// a test binary can stand in for the game until the next boot
		char alt[256] = {};
		FILE *f = fopen(kTestRun, "r");
		if (f)
		{
			if (fgets(alt, sizeof(alt), f)) alt[strcspn(alt, "\r\n")] = 0;
			fclose(f);
		}
		const char *exe = alt[0] ? alt : g_gl ? kGameGL : kGame;
		const char *argv[6] = { exe };
		int argc = 1;
		if (g_mode && !alt[0]) argv[argc++] = g_mode;
		if (g_net == NET_HOST) argv[argc++] = "--host", argv[argc++] = "7000";
		if (g_net == NET_LAN) argv[argc++] = "--join", argv[argc++] = "lan";
		if (g_net == NET_CODE) argv[argc++] = "--join", argv[argc++] = g_net_code;
		if (g_net == NET_NONE && g_net_cfg_off) argv[argc++] = "--net", argv[argc++] = "off";
		execv(exe, (char *const *)argv);
		_exit(127);
	}
	if (log >= 0) close(log);
	return pid;
}

// the pads read about twice a frame (the game reads them once a frame); more often only costs the game's CPU
const useconds_t kPollUs = 8000;

// runs the OSD and the pads until the game exits; returns its wait status
int game_wait(pid_t pid, bool *restart, bool *quit)
{
	int status = 0;
	for (;;)
	{
		pid_t rc = waitpid(pid, &status, WNOHANG);
		if (rc == pid) return status;
		if (rc < 0 && errno != EINTR) return -1;

		if (is_fpga_ready(1))
		{
			video_poll();
			frame_timer();
			input_poll(0);
			if (g_joy)
			{
				uint32_t mask[CVS2_JOY_PLAYERS];
				input_get_joy_mask(mask, CVS2_JOY_PLAYERS);
				for (int i = 0; i < CVS2_JOY_PLAYERS; i++)
					g_joy->joy_mask[i] = g_gl ? pinedra_to_cvs2(mask[i]) : mask[i];
			}
		}
		unpack_show();
		net_cfg_show();
		pause_label();
		if (g_said && menu_present() == 0)
		{
			InfoMessage(g_said, 2500, g_said_title);
			g_said = nullptr;
		}
		if (g_net != NET_NONE && g_joy)
		{
			static uint32_t was;
			uint32_t st = g_joy->net_state & 0xFF;
			if (st == CVS2_NET_PLAYING && was != CVS2_NET_PLAYING)
			{
				char text[96];
				snprintf(text, sizeof(text), "\n\n Connected\n\n Ping %u ms, %s", (unsigned)g_joy->net_ping,
					g_joy->net_state & 0x100 ? "no rollback" : "rollback");
				InfoMessage(text, 2500, "Netplay");
			}
			was = st;
		}
		HandleUI();
		OsdUpdate();

		// the Pinedra core's OSD and status bits are its own
		uint32_t t = g_gl ? 0 : user_io_status_trigger_take();
		if (t & ((1u << kBitRestart) | (1u << kBitExit)))
		{
			if (t & (1u << kBitRestart)) *restart = true;
			if (t & (1u << kBitExit)) *quit = true;
			logf("%s requested", *quit ? "exit" : "restart");
			kill(pid, SIGTERM);
		}
		usleep(kPollUs);
	}
}

}  // namespace

// Called on game exit and before Main replaces this process on a core change.
void cvs2_release_console()
{
	if (g_vt_fd < 0) return;
	if (ioctl(g_vt_fd, KDSETMODE, KD_TEXT))
		logf("KD_TEXT failed: %s", strerror(errno));
	close(g_vt_fd);
	g_vt_fd = -1;
}

int main(int argc, char *argv[])
{
	cpu_set_t set;
	CPU_ZERO(&set);
	CPU_SET(1, &set);
	sched_setaffinity(0, sizeof(set), &set);

	offload_start();
	fpga_io_init();

	if (!logs_off())
	{
		mkdir(kLogDir, 0755);
		g_log = fopen(kLog, "we");
	}
	logf("MiSTer_CVS2 %s, core %s, %s", version + 5, argc > 1 ? argv[1] : "?", argc > 2 ? argv[2] : "no mgl");

	if (!is_fpga_ready(1))
	{
		logf("FPGA not ready");
		return 1;
	}

	FindStorage();
	user_io_init(argc > 1 ? argv[1] : "", argc > 2 ? argv[2] : nullptr);
	g_gl = !strcasecmp(user_io_get_core_name(), kGLName);
	if (!g_gl && strcasecmp(user_io_get_core_name(), kCoreName))
	{
		logf("core is %s, not %s", user_io_get_core_name(), kCoreName);
		back_to_menu();
	}
	if (cfg.spd_quirk) logf("spd_quirk=%d", cfg.spd_quirk);
	for (int i = 0; i < mgl_get()->count; i++)
	{
		const char *p = mgl_get()->item[i].path;
		if (!strcasecmp(p, "arcade")) g_mode = "--arcade";
		else if (!strcasecmp(p, "arcade-0008")) g_mode = "--arcade", g_version = "0008";
		else if (!strcasecmp(p, "dc")) g_mode = "--dc";
		else if (!strncasecmp(p, "replay/", 7) && replay_name(p + 7))
		{
			snprintf(g_replay, sizeof(g_replay), "replays/%s.txt", p + 7);
			g_mode = "--arcade", g_version = "0008";    // Fightcade's disc, which the script was made on
		}
	}
	mgl_get()->done = 1;

	struct sigaction sa = {};
	sa.sa_handler = on_signal;
	sigaction(SIGINT, &sa, nullptr);
	sigaction(SIGTERM, &sa, nullptr);
	sigaction(SIGHUP, &sa, nullptr);

	if (g_gl && !FileExists(kTestRun, 0) && !FileExists(kGameGL, 0))
		fail(" Pinedra version: coming soon");
	if (!g_gl && !FileExists(kGame, 0)) fail(" Missing games/cvs2/cvs2");
	if (g_gl)
		for (int i = 0; i < 256; i++)
			if (user_io_get_confstr(i)) logf("confstr %d: %s", i, user_io_get_confstr(i));

	if (!g_gl)
	{
		ctrl_open();
		if (!g_ctrl) fail(" Cannot map the frame control");
		ctrl_clear();
	}
	joy_open();
	if (g_gl)
	{
		set_ovr_buttons(g_buttons, 0);
		set_ovr_buttons(g_defaults, 1);
		set_ovr_buttons(g_defaults, 2);
		parse_buttons();  // the names in the autofire message too
		input_set_map_name(kMapName);
		maps_move();
		pinedra_settings();
		menu_core_entry = 1;  // the OSD's way out: Pinedra's core has no Exit
	}
	net_load();
	menu_extra[0].label = g_pause_label;
	menu_extra[0].act = pause_act;
	menu_extra[1].label = " Game settings             \x16";
	menu_extra[1].title = "Game settings";
	menu_extra[1].rows = set_rows;
	menu_extra[1].act = set_act;
	menu_extra[1].poll = set_poll;
	menu_extra[2].label = " Netplay                   \x16";
	menu_extra[2].title = "Netplay";
	menu_extra[2].rows = net_rows;
	menu_extra[2].act = net_act;
	menu_extra[2].poll = net_poll;
	menu_extra[3].label = " Restart the game";
	menu_extra[3].act = restart_act;
	menu_extra[3].gap = 1;
	acquire_console();
	if (!g_gl) user_io_status_set("[9]", 1);
	input_set_joy_passthrough(1);

	// the OSD and pad loop stays on CPU 1, set above: the game's thread runs SCHED_FIFO on CPU 0, where the loop
	// would wait for the game to wait (in a heavy stretch it never does: 13 frames without the pads read)

	for (;;)
	{
		pid_t pid = game_start();
		if (pid < 0) fail(" Cannot start the game");
		g_child_pid = pid;
		logf("game pid %d", pid);

		bool restart = false, quit = false;
		int status = game_wait(pid, &restart, &quit);
		g_child_pid = -1;

		if (WIFEXITED(status)) logf("game exit %d", WEXITSTATUS(status));
		else if (WIFSIGNALED(status)) logf("game signal %d", WTERMSIG(status));
		ctrl_clear();

		if (g_signal)
		{
			logf("wrapper signal %d", (int)g_signal);
			back_to_menu();
		}
		if (WIFEXITED(status) && WEXITSTATUS(status) == 127) fail(" Cannot start the game");
		// main_mister.c's 10 + PICK_: the data missing or unreadable (logs/last-run.log has the whole of it)
		if (WIFEXITED(status) && WEXITSTATUS(status) == 11)
			fail(" No game data found. Put\n the GD-ROM in games/cvs2/\n roms/cvs2, or the disc\n in games/cvs2/disc", 10);
		if (WIFEXITED(status) && WEXITSTATUS(status) == 12)
			fail(" No arcade GD-ROM in\n games/cvs2/roms/cvs2\n (gdl-0007a.chd and\n cvs2gd.zip)", 10);
		if (WIFEXITED(status) && WEXITSTATUS(status) == 13)
			fail(" No Dreamcast disc in\n games/cvs2/disc", 10);
		if (WIFEXITED(status) && WEXITSTATUS(status) == 14)
			fail(" The disc in games/cvs2/disc\n could not be read, or it\n is not the Japanese disc", 10);
		if (WIFEXITED(status) && WEXITSTATUS(status) == 15)
			fail(" Could not write\n SNKGD_SL.BIN (152 MB)\n beside the CHD or on\n the SD card", 10);
		if (quit) back_to_menu();
		if (g_net_next >= 0)
		{
			g_net = g_net_next;
			g_net_next = -1;
			if (g_joy) g_joy->net_state = 0, g_joy->net_code[0] = 0;
			continue;
		}
		if (WIFEXITED(status) && WEXITSTATUS(status) == CVS2_NET_EXIT)
		{
			g_net_cfg_off = g_net_cfg_off || g_net == NET_NONE;
			// the session over, or never made: the game as it was, and why on the page and a note
			snprintf(g_net_said, sizeof(g_net_said), "%s", g_joy ? (const char *)g_joy->note : "");
			if (!g_net_said[0]) strcpy(g_net_said, "The other player left.");
			logf("netplay over: %s", g_net_said);
			g_net = NET_NONE;
			if (g_joy) g_joy->net_state = 0, g_joy->net_code[0] = 0;
			char text[160], a[32], b[32];
			split_said(g_net_said, a, b);
			snprintf(text, sizeof(text), "\n\n %s\n %s", a, b);
			InfoMessage(text, 4000, "Netplay");
			continue;
		}
		if (WIFEXITED(status) && WEXITSTATUS(status) == CVS2_RESTART_EXIT)
		{
			logf("the game asked to start again");
			continue;
		}
		if (!restart) back_to_menu();
	}
}
