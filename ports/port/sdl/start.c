/*
 * start.c  Which version to run, from the data found (the arcade's GD-ROM and PIC from MAME's set, or its image
 * decrypted; the Japanese Dreamcast disc), and cvs2.cfg
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(CVS2_ARCADE) && !defined(__3DS__) && !defined(__PSP__)
#include <sys/stat.h>
#endif
#ifdef CVS2_MISTER
#include <fcntl.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#endif

#if defined(__3DS__)
#include "ctr_front.h"
#elif defined(__PSP__)
#include "psp_front.h"
#elif defined(CVS2_MISTER)
#include "mister_front.h"
#else
#include "sdl_front.h"
#endif

#include "aica.h"
#include "naomi_host.h"
#ifdef CVS2_DC_HOLD
#include "disc_hold.h"
#endif
#ifdef CVS2_NETPLAY
#include "net_play.h"
#endif

#define CONFIG "cvs2.cfg"

/* the sound's limiter (aica.c) by default: on the handhelds and the MiSTer; not on the PC, whose sound stays the
   board's mix exactly, clipping and all */
#if defined(__3DS__) || defined(__PSP__) || defined(CVS2_MISTER)
#define SOUND_LIMIT 1
#else
#define SOUND_LIMIT 0
#endif

enum { ARCADE, DC, MODES };

static const struct {
    const char* name;
    const char* env;
    const char* folder;
    const char* needs;
} modes[MODES] = {
    { "arcade", "CVS2_ROM", "roms/cvs2",
      "the arcade's GD-ROM and its PIC (MAME's gdl-0007a.chd, or the US disc's gdl-0008.chd, and cvs2gd.zip or "
      "cvs2.zip), or the game's image decrypted (SNKGD_SL.BIN)" },
    { "dc", "CVS2_DC_DISC", "disc",
      "the Japanese Dreamcast disc (T-1249M): an image of it (.chd, .gdi, .cue or .iso), or its files (1ST_READ.BIN and "
      "the rest)" },
};

static const int built[MODES] = {
#ifdef CVS2_ARCADE
    1,
#else
    0,
#endif
#ifdef CVS2_DC
    1,
#else
    0,
#endif
};

static int mode = -1;

#define CONFIG_KEYS 64
static struct {
    char key[32];
    char value[1024];
} config[CONFIG_KEYS];
static int config_n;
static char config_path[1100];
static char folder[MODES][1100];

/* path, or when it is relative, path in the executable's folder */
static const char* beside_exe(const char* path, char* buf, size_t size) {
    static char base[1024];
    if (path[0] == '/' || path[0] == '\\' || (path[0] != 0 && path[1] == ':')) {
        return path;
    }
#if defined(__3DS__) || defined(__PSP__) || defined(CVS2_MISTER)
    (void)base;
    /* each starts in its data folder, sdmc:/3ds/cvs2, ms0:/PSP/GAME/CVS2 or /media/fat/games/cvs2 */
    snprintf(buf, size, "%s", path);
    return buf;
#else
    if (base[0] == 0) {
        const char* appimage = getenv("APPIMAGE");
        const char* slash = appimage != NULL ? strrchr(appimage, '/') : NULL;
        if (slash != NULL) {
            /* an AppImage runs from a mount of its own: the folder that holds it */
            snprintf(base, sizeof base, "%.*s", (int)(slash + 1 - appimage), appimage);
        } else {
#ifdef CVS2_SDL3
            const char* b = SDL_GetBasePath();
#else
            char* b = SDL_GetBasePath();
#endif
            snprintf(base, sizeof base, "%s", b != NULL ? b : "");
#ifndef CVS2_SDL3
            SDL_free(b);
#endif
        }
    }
    snprintf(buf, size, "%s%s", base, path);
    return buf;
#endif
}

const char* host_save_path(const char* name) {
    static char buf[1100];
    return beside_exe(name, buf, sizeof buf);
}

static char* parse_line(char* line, char** value) {
    char* eq = strchr(line, '=');
    char *k, *v, *end;
    if (line[0] == '#' || eq == NULL) {
        return NULL;
    }
    *eq = 0;
    for (k = line; *k == ' ' || *k == '\t'; k++) {
    }
    for (end = eq; end > k && (end[-1] == ' ' || end[-1] == '\t'); end--) {
    }
    *end = 0;
    for (v = eq + 1; *v == ' ' || *v == '\t'; v++) {
    }
    for (end = v + strcspn(v, "\r\n"); end > v && (end[-1] == ' ' || end[-1] == '\t'); end--) {
    }
    *end = 0;
    *value = v;
    return k;
}

static void keep(const char* key, const char* value) {
    int i;
    for (i = 0; i < config_n && strcmp(config[i].key, key) != 0; i++) {
    }
    if (i == CONFIG_KEYS) {
        return;
    }
    if (i == config_n) {
        config_n++;
        snprintf(config[i].key, sizeof config[i].key, "%s", key);
    }
    snprintf(config[i].value, sizeof config[i].value, "%s", value);
}

/* cvs2.cfg's settings on this build, each shown in the file commented out, with its default and a note */
enum { ON_PC = 1, ON_WIN = 2, ON_3DS = 4, ON_PSP = 8, ON_MISTER = 16, ON_HELD = ON_3DS | ON_MISTER, ON_ALL = 31 };
enum { NEEDS_ANY, NEEDS_ARC, NEEDS_DC, NEEDS_BOTH };      /* the versions built in that it needs */
#if defined(__3DS__)
#define ON_HERE ON_3DS
#elif defined(__PSP__)
#define ON_HERE ON_PSP
#elif defined(CVS2_MISTER)
#define ON_HERE ON_MISTER
#elif defined(_WIN32)
#define ON_HERE (ON_PC | ON_WIN)
#else
#define ON_HERE ON_PC
#endif

static const struct {
    const char* key;
    const char* value;
    unsigned char where, needs;
    const char* note;   /* lines, each written after "# " */
} settings[] = {
    { "arcade", "roms/cvs2", ON_PC | ON_HELD, NEEDS_ARC,
      "Where the arcade's data is (gdl-0007a.chd or gdl-0008.chd, and cvs2gd.zip), in this folder or a full path" },
    { "dc", "disc", ON_ALL, NEEDS_DC,
      "Where the Dreamcast disc is (an image, or its files), in this folder or a full path" },
    { "mode", "arcade", ON_PC | ON_3DS, NEEDS_BOTH,
      "Which to start when both are found: arcade or dc (asked the first time)" },
    { "version", "auto", ON_PC | ON_HELD, NEEDS_ARC,
      "The arcade disc when both are there: auto (GDL-0007A), 0007a or 0008" },
    { "country", "auto", ON_PC, NEEDS_ARC,
      "The arcade board's country: auto (GDL-0007A Japan, GDL-0008 the USA), usa, japan (Fightcade's),\n"
      "export, korea or australia.\n"
      "A change resets the arcade's settings once (F1's REGION sets it too)" },
    { "country", "auto", ON_3DS, NEEDS_ARC,
      "The arcade board's country: auto (GDL-0007A Japan, GDL-0008 the USA), usa, japan (Fightcade's),\n"
      "export, korea or australia.\n"
      "A change resets the arcade's settings once" },
    { "country", "auto", ON_MISTER, NEEDS_ARC,
      "The arcade board's country: auto (GDL-0007A Japan, GDL-0008 the USA), usa, japan (Fightcade's),\n"
      "export, korea or australia.\n"
      "A change resets the arcade's settings once (the OSD's Game settings has it as Region)" },
    { "freeplay", "off", ON_PC, NEEDS_ARC,
      "The arcade's free play: on (START starts a game, no coins) or off (F1's FREE PLAY sets it too)" },
    { "freeplay", "off", ON_HELD, NEEDS_ARC, "The arcade's free play: on (START starts a game, no coins) or off" },
    { "unlock", "earned", ON_PC, NEEDS_ANY,
      "Every hidden fighter in every game: all, or earned (as won). On the arcade, Evil Ryu, Orochi Iori, Shin Akuma\n"
      "and God Rugal; on the Dreamcast Shin Akuma, God Rugal, the hidden stages and the options' secrets (F1's UNLOCK\n"
      "sets it there). The memory card keeps only what you really won" },
    { "unlock", "earned", ON_HELD, NEEDS_ANY,
      "Every hidden fighter in every game: all, or earned (as won). On the arcade, Evil Ryu, Orochi Iori, Shin Akuma\n"
      "and God Rugal; on the Dreamcast Shin Akuma, God Rugal, the hidden stages and the options' secrets. The memory\n"
      "card keeps only what you really won" },
    { "unlock", "earned", ON_PSP, NEEDS_ANY,
      "Shin Akuma, God Rugal, the hidden stages and the options' secrets in every game: all, or earned (as won).\n"
      "The memory card keeps only what you really won" },
    { "match_type", "ratio", ON_PC | ON_HELD, NEEDS_ARC,
      "The arcade's match type: ratio (teams that share 4 points), 3on3 (three each, all equal) or single (one each,\n"
      "first to two rounds). In netplay the host's counts" },
    { "boss_rush", "off", ON_ALL, NEEDS_ANY,
      "One player's games are against the bosses, with no continues: on or off. On the Dreamcast, in arcade mode" },
    { "sound_limit", "off", ON_PC, NEEDS_ANY,
      "The sound kept within range where loud voices meet the music: on, or off for the board's own mix, which clips\n"
      "there (F1's SOUND LIMIT sets it too)" },
    { "audio_device", "default", ON_PC, NEEDS_ANY,
      "The sound's output: default (the system's, followed as it changes), or an output by its name, or a part of it\n"
      "only one output's name has (any case). Not found, not opened or unplugged, the default plays and the log\n"
      "lists the outputs or says why (F1's SOUND OUTPUT sets it too)" },
    { "audio_exclusive", "off", ON_WIN, NEEDS_ANY,
      "The sound's output to itself (WASAPI's exclusive mode), for the least delay: on, or off to share it. Other\n"
      "programs on that output are silent while the game holds it, back while it is paused or not in front. Where\n"
      "it's refused (another program holds the output exclusively, or the output can't take the game's rate beside\n"
      "what it already plays) or fails, the output is shared, and the log says why (F1's SOUND MODE sets it too)" },
    { "volume", "100", ON_PC, NEEDS_ANY,
      "The game's volume, 0 (off) to 100 (the arcade's own level). In exclusive mode some sound cards ignore\n"
      "Windows' volume, so turn the game down here (F1's SOUND VOLUME sets it too)" },
    { "sound_limit", "on", ON_HELD | ON_PSP, NEEDS_ANY,
      "The sound kept within range where loud voices meet the music: on, or off for the board's own mix, which clips\n"
      "there" },
    { "volume", "100", ON_3DS, NEEDS_ANY,
      "The game's volume under the console's own slider, 0 (off) to 100 (the arcade's own level)" },
    { "volume", "100", ON_MISTER | ON_PSP, NEEDS_ANY,
      "The game's volume, 0 (off) to 100 (the arcade's own level). The OSD's Game settings or the PSP's options set\n"
      "it too" },
    { "language", "en", ON_PC, NEEDS_DC,
      "The Dreamcast's language with the English translation patch 1.2's .dcp there: en or ja. Unset, the game asks\n"
      "once (F1's DC LANGUAGE sets it too)" },
    { "language", "en", ON_3DS | ON_PSP, NEEDS_DC,
      "The Dreamcast's language with the English translation patch 1.2's .dcp there: en or ja. Unset, the game asks\n"
      "once" },
    { "language", "en", ON_MISTER, NEEDS_DC,
      "The Dreamcast's language with the English translation patch 1.2's .dcp there: en or ja. Unset, the patch is\n"
      "installed when it is found" },
    { "rate", "dc", ON_PC | ON_MISTER, NEEDS_ANY,
      "The game's frames a second, the sound kept in time with them: dc (59.94, the default), arcade (59.79, the\n"
      "arcade board at 31 kHz), arcade15 (59.01, at 15 kHz) or a number from 57 to 61" },
    { "dc_rate", "dc", ON_PC, NEEDS_DC,
      "The Dreamcast version's own rate (F1's RATE sets it there). Unset, it plays at rate too" },
    { "vrr", "auto", ON_MISTER, NEEDS_ANY,
      "Variable refresh: on for a FreeSync TV on HDMI (each frame shown as it comes, the game paced by its own clock);\n"
      "auto and off: the TV's refresh at the game's rate (MiSTer.ini's vsync_adjust=1 or 2 makes HDMI follow it)" },
    { "vsync", "auto", ON_MISTER, NEEDS_ANY,
      "auto or on: the game paced by the TV's refreshes; off: by its own clock" },
    { "crop", "0", ON_MISTER, NEEDS_ANY,
      "Lines cut off the top and the bottom (0 to 120), so HDMI shows the rest of the game bigger. Off on a CRT,\n"
      "where it stretches the picture taller. Taken at the next start" },
    /* the PC's */
    { "scale", "integer", ON_PC, NEEDS_ANY,
      "Scaling: integer (the largest whole multiple of 640 by 480 that fits, so every pixel of the game's art is the\n"
      "same size), fit (as large as fits, at 4:3) or stretch (the whole window)" },
    { "pillars", "on", ON_PC, NEEDS_ANY,
      "Round a picture smaller than the window: on (CvS2's diamonds) or off (black)" },
    { "fullscreen", "off", ON_PC, NEEDS_ANY,
      "Full screen: off, desktop (the whole screen at the desktop's mode) or exclusive (a display mode of its own:\n"
      "the desktop's size at 240 or 120 Hz where the display has them, else 60)" },
    { "fullscreen_kind", "desktop", ON_PC, NEEDS_ANY,
      "The full screen Alt+Enter goes to from a window: desktop or exclusive (the last chosen)" },
    { "refresh", "auto", ON_PC, NEEDS_ANY, "Exclusive full screen's refresh: auto, or 60 for 60 Hz" },
    { "vrr", "auto", ON_PC, NEEDS_ANY,
      "Exclusive full screen's pacing: a display with variable refresh (G-Sync, FreeSync) on follows\n"
      "the game's rate; without, each frame is held to a whole number of refreshes (60.02 Hz at 240 Hz, at the\n"
      "default rate only). auto (NVIDIA's driver says; with no NVIDIA driver, the game's rate as in a window), on, or\n"
      "off for a display without (F1's VRR sets it too)" },
    { "vsync", "auto", ON_PC, NEEDS_ANY,
      "Each picture shown at a refresh: auto (off only where the display is slower than the game's rate and would\n"
      "hold it back), on, or off (no wait for the display; the picture may tear) (F1's VSYNC sets it too)" },
    { "renderer", "gpu", ON_PC, NEEDS_ANY,
      "What draws the picture: gpu (the graphics card; OpenGL where it has neither Vulkan nor Direct3D 12),\n"
      "gl (OpenGL) or soft (the CPU, at the arcade's 640 by 480)" },
    { "render", "exact", ON_PC, NEEDS_ANY,
      "soft's picture: exact, fast, lite, lite+fast, half, fast+half, nofog or nosort (PLAYING.md says what each\n"
      "does)" },
    { "resolution", "auto", ON_PC, NEEDS_ANY,
      "The GPU's and GL's: drawn at auto (the size it is shown at, a whole multiple of 640 by 480) or 1 to 12 times\n"
      "640 by 480" },
    { "aa", "1", ON_PC, NEEDS_ANY, "The GPU's: 1 to 4, auto drawn that many times larger again, filtered down" },
    { "sprites", "sharp", ON_PC, NEEDS_ANY,
      "The GPU's sprites: sharp, smooth, pixel (the nearest texel) or arcade, each from the arcade's 640 by 480" },
    { "hud", "arcade", ON_PC, NEEDS_ANY, "The GPU's HUD: arcade, smooth or sharp" },
    { "console", "no", ON_WIN, NEEDS_ANY,
      "A console beside the game with what it reports, yes or no (started from a terminal, it writes there)" },
    { "log", "on", ON_PC, NEEDS_ANY,
      "The log of each run, cvs2.log, for a bug report: on or off. Off writes no log and no crash dump, and leaves the\n"
      "old ones as they are. Saves and settings are still saved" },
    { "custom_colors", "all", ON_PC | ON_MISTER, NEEDS_ANY,
      "Your own colours for the fighters, from indexed PNGs in the palettes folder beside this file: iori-hp.png is\n"
      "Iori's picked with heavy punch (lp, mp, hp, lk, mk, hk, ppp or kkk), iori.png his for the other buttons.\n"
      "all, mine (not the computer's fighters, or the other player's in netplay) or off. F4 changes it; on the MiSTer,\n"
      "Palettes on the OSD's Game settings" },
    { "update_check", "on", ON_PC, NEEDS_ANY,
      "Whether a newer release is out: on or off. At each start it asks GitHub for the latest\n"
      "release's version (GitHub sees your IP address). A newer one shows in F1 with UPDATE NOW. Nothing is downloaded\n"
      "unless you pick that; then the release's package is checked against its signature before it's used" },
    { "menu_language", "auto", ON_PC | ON_MISTER, NEEDS_ANY,
      "The menus' language: en, ja or auto (the computer's; the MiSTer's is English). F5, or Y on a pad, changes it\n"
      "in the menus, and button 3 in the MiSTer's lobby. The game's own language isn't this one" },
#ifdef CVS2_NETPLAY
    { "net_lobby", "https://decomp-lobby.com", ON_PC | ON_MISTER, NEEDS_ANY,
      "The online lobby's server (PLAY ONLINE on the netplay page). It's only contacted once you open the lobby" },
    { "net_challenges", "on", ON_PC | ON_MISTER, NEEDS_ANY,
      "In the lobby without hosting: other players can challenge you (on), or you show as busy (off)" },
    { "net_direct", "off", ON_PC | ON_MISTER, NEEDS_ANY,
      "The lobby's matches go through its relay, which keeps your IP address from the other player (off). On: straight\n"
      "to the other player, when they have it on too. The ping can be lower, and you can see each other's IP address" },
    { "net_stats", "all", ON_PC | ON_MISTER, NEEDS_ANY,
      "At the top of a match: off, names, ping (names and ping), or all: the frames rolled back (R) and the input delay\n"
      "(D) too. F3 (the MiSTer's: its OSD) changes it in a match" },
#endif
    { "update_remind", "on", ON_PC, NEEDS_ANY,
      "The note at the start when a newer release is out (UPDATE NOW, LATER, DON'T REMIND ME): on or off. F1 shows a\n"
      "newer one either way (F1's REMIND ME sets it too)" },
    { "log", "on", ON_3DS | ON_PSP, NEEDS_ANY,
      "The log of each run, cvs2.log, for a bug report: on or off. Off writes no log and leaves the old one as it is.\n"
      "Saves and settings are still saved" },
    { "log", "on", ON_MISTER, NEEDS_ANY,
      "The logs of each run, logs/last-run.log and logs/wrapper.log, for a bug report: on or off. Off writes no logs\n"
      "and leaves the old ones as they are. Saves and settings are still saved" },
    /* the 3DS's */
    { "scale", "aspect", ON_3DS, NEEDS_ANY,
      "The top screen: aspect draws the game 1:1 in the middle, stretch fills it (the bottom screen's NATIVE and\n"
      "STRETCH)" },
    { "wide", "on", ON_3DS, NEEDS_ANY,
      "on draws on all 800 of the top screen's columns, the game's 640 one to one; off, 400. On by default on a New\n"
      "3DS, off on an Old 3DS (the bottom screen's HI RES and LO RES)" },
    { "pillars", "on", ON_3DS | ON_PSP, NEEDS_ANY,
      "The bars beside the picture: on (CvS2's diamonds) or off (black)" },
    { "keys", "Y,X,L,B,A,R", ON_3DS, NEEDS_ANY,
      "The buttons for light, medium and heavy punch, then light, medium and heavy kick (the bottom screen's\n"
      "CONTROLS sets them)" },
#ifdef CVS2_NETPLAY
    { "net_host", "7000", ON_3DS, NEEDS_ANY,
      "Netplay (delay-based): host a match on this UDP port at each start. Without the line, the game plays alone" },
    { "net_join", "lan", ON_3DS, NEEDS_ANY,
      "Netplay: join a match at each start: lan (the first host on this network), the host's code, or IP:PORT" },
    { "net_delay", "auto", ON_3DS, NEEDS_ANY, "Netplay: frames of input delay, auto (from the ping) or 0 to 10" },
    { "net_last", "203.0.113.10:7000", ON_3DS, NEEDS_ANY,
      "Netplay: the host last joined by code or IP:PORT on the Netplay page, offered there again" },
#endif
    /* the PSP's */
    { "clock", "222", ON_PSP, NEEDS_ANY,
      "The CPU's MHz: 222 (the PSP's own), 266 or 333, from the next start (SELECT + TRIANGLE's options set it too)" },
    { "scale", "normal", ON_PSP, NEEDS_ANY, "The screen: normal keeps 4:3, stretch fills it" },
#ifdef CVS2_OSC
    { "osc", "off", ON_PC | ON_MISTER, NEEDS_ANY,
      "The fight's state sent over UDP as OSC (OSC.md), to a scoreboard or lights: off, or where to send it as\n"
      "HOST or HOST:PORT (port 9000 if none)" },
#endif
};
#define SETTINGS ((int)(sizeof settings / sizeof settings[0]))

/* how the file starts, or the part added to an older one */
#define TEMPLATE_HOW "To change a setting, remove the # at the start of its line and set its value"
#if !defined(__3DS__) && !defined(__PSP__) && !defined(CVS2_MISTER)
#define TEMPLATE_MORE "# The game keeps the controls (F1) and the window's size here too.\n"
#else
#define TEMPLATE_MORE ""
#endif

static int setting_here(int i) {
    int n = settings[i].needs;
    return (settings[i].where & ON_HERE) && (n != NEEDS_ARC || built[ARCADE]) && (n != NEEDS_DC || built[DC]) &&
           (n != NEEDS_BOTH || (built[ARCADE] && built[DC]));
}

/* the line names the key, commented out or not */
static int mentions(const char* line, const char* key) {
    size_t n = strlen(key);
    line += strspn(line, " \t#");
    if (strncmp(line, key, n) != 0) {
        return 0;
    }
    line += n;
    line += strspn(line, " \t");
    return *line == '=';
}

/* cvs2.cfg made from the settings, or each setting the file doesn't name added at its end, commented out: the
   player's own lines are kept as they are */
static void config_template(void) {
    char line[1100];
    char seen[SETTINGS];
    int marked = 0, missing = 0, ended = 1, exists, i;
    FILE* f = fopen(config_path, "r");
    memset(seen, 0, sizeof seen);
    exists = f != NULL;
    while (f != NULL && fgets(line, sizeof line, f) != NULL) {
        size_t n = strlen(line);
        marked |= strstr(line, TEMPLATE_HOW) != NULL;
        for (i = 0; i < SETTINGS; i++) {
            seen[i] |= mentions(line, settings[i].key);
        }
        ended = n > 0 && line[n - 1] == '\n';
    }
    if (f != NULL) {
        fclose(f);
    }
    for (i = 0; i < SETTINGS; i++) {
        missing += setting_here(i) && !seen[i];
    }
    if (missing == 0 || (f = fopen(config_path, exists ? "a" : "w")) == NULL) {
        return;
    }
    if (!ended) {
        fputs("\n", f);
    }
    if (!exists) {
        fputs("# cvs2.cfg: the game's settings, one \"key = value\" a line; a line that starts with # is a note.\n"
              "# " TEMPLATE_HOW ". Each is shown with its default.\n" TEMPLATE_MORE,
              f);
    } else if (!marked) {
        fputs("\n# The settings this version reads, each with its default.\n# " TEMPLATE_HOW ".\n", f);
    }
    for (i = 0; i < SETTINGS; i++) {
        if (setting_here(i) && !seen[i]) {
            const char* s = settings[i].note;
            fputs("#\n", f);
            while (*s != 0) {
                size_t n = strcspn(s, "\n");
                fprintf(f, "# %.*s\n", (int)n, s);
                s += n + (s[n] == '\n');
            }
            if (!exists && strcmp(settings[i].key, "dc_rate") == 0) {
                /* set in a new file; an older one's Dreamcast version stays at its rate */
                fprintf(f, "%s = %s\n", settings[i].key, settings[i].value);
                keep(settings[i].key, settings[i].value);
            } else {
                fprintf(f, "# %s = %s\n", settings[i].key, settings[i].value);
            }
        }
    }
    fclose(f);
    host_log(exists ? "%s: %d settings it didn't name added, commented out" : "%s: made, its %d settings commented out",
             config_path, missing);
}

/* a yes or no setting, as players write it: its own words (all and earned, on and off), on, yes, true or 1, and off,
   no, false or 0, in any case; anything else is said in the log and taken as def */
static int word_is(const char* v, const char* w) {
    for (; *v != 0 && *w != 0; v++, w++) {
        if (tolower((unsigned char)*v) != *w) {
            return 0;
        }
    }
    return *v == 0 && *w == 0;
}

static int config_flag(const char* key, const char* yes, const char* no, int def) {
    const char* v = config_get(key);
    if (v == NULL) {
        return def;
    }
    if (word_is(v, yes) || word_is(v, "on") || word_is(v, "yes") || word_is(v, "true") || word_is(v, "1")) {
        return 1;
    }
    if (word_is(v, no) || word_is(v, "off") || word_is(v, "no") || word_is(v, "false") || word_is(v, "0")) {
        return 0;
    }
    host_log("%s: \"%s\" is neither %s nor %s; %s", key, v, yes, no, def ? yes : no);
    return def;
}

static void read_config(void) {
    char line[1100];
    FILE* f;
    beside_exe(CONFIG, config_path, sizeof config_path);
    f = fopen(config_path, "r");
    while (f != NULL && fgets(line, sizeof line, f) != NULL) {
        char* v;
        char* k = parse_line(line, &v);
        if (k != NULL) {
            keep(k, v);
        }
    }
    if (f != NULL) {
        fclose(f);
    }
}

/* for log = off and the PC's console = yes, before the data is looked for */
void config_read(void) {
    read_config();
}

/* log = off in cvs2.cfg, or CVS2_LOG=off (or 0) for a run: no log written (env.txt sets it on the 3DS and PSP) */
int config_log_off(void) {
    const char* e = getenv("CVS2_LOG");
    if (e != NULL) {
        return word_is(e, "off") || word_is(e, "0");
    }
    return !config_flag("log", "on", "off", 1);
}

/* the arcade board's countries, cvs2.cfg's country words */
const char* const host_country_names[HOST_COUNTRIES] = { "auto", "usa", "japan", "export", "korea", "australia" };

int host_country_parse(const char* s) {
    int i;
    for (i = 0; s != NULL && i < HOST_COUNTRIES; i++) {
        if (strcmp(s, host_country_names[i]) == 0) {
            return i;
        }
    }
    return -1;
}

/* the arcade's match types, cvs2.cfg's match_type words */
const char* const host_match_names[HOST_MATCHES] = { "ratio", "3on3", "single" };

/* CVS2_MATCH, or cvs2.cfg's match_type (not in a test run); -1 when it isn't set: the test menu's */
int config_match_type(void) {
    const char* v = getenv("CVS2_MATCH") != NULL ? getenv("CVS2_MATCH")
                    : getenv("CVS2_FRAMES") == NULL ? config_get("match_type")
                                                    : NULL;
    int i;
    for (i = 0; v != NULL && i < HOST_MATCHES; i++) {
        if (word_is(v, host_match_names[i])) {
            return i;
        }
    }
    return -1;
}

int config_boss_rush(void) {
    return getenv("CVS2_BOSS") != NULL ? atoi(getenv("CVS2_BOSS")) != 0
                                       : getenv("CVS2_FRAMES") == NULL && config_flag("boss_rush", "on", "off", 0);
}

/* for the menus' REGION */
int config_country(void) {
    int c = host_country_parse(config_get("country"));
    return c < 0 ? HOST_COUNTRY_AUTO : c;
}

const char* config_get(const char* key) {
    int i;
    for (i = 0; i < config_n; i++) {
        if (strcmp(config[i].key, key) == 0) {
            return config[i].value[0] != 0 ? config[i].value : NULL;
        }
    }
    return NULL;
}

/* the PC's Dreamcast version has a rate of its own, dc_rate; without one it plays at rate too */
const char* config_rate_word(void) {
    const char* dc = (ON_HERE & ON_PC) && mode == DC ? config_get("dc_rate") : NULL;
    return dc != NULL ? dc : config_get("rate");
}

void config_rate_set(const char* value) {
    config_set((ON_HERE & ON_PC) && mode == DC ? "dc_rate" : "rate", value);
}

/* rate: arcade (the board at 31 kHz, Kamui's JAMMA 31 kHz mode: 852 by 530 at 27 MHz), arcade15 (at 15 kHz: 852 by
   537 interlaced at 13.5 MHz, a frame each field), dc (the Dreamcast's VGA, 858 by 525 at 27 MHz, the default) or 57
   to 61; CVS2_FPS, for a test, any (0 as fast as it goes) */
double config_rate(void) {
    const char* fps = getenv("CVS2_FPS");
    const char* r = config_rate_word();
    double hz;
    if (fps != NULL) {
        return atof(fps);
    }
    if (r != NULL && strcmp(r, "arcade") == 0) {
        return 27000000.0 / (852.0 * 530.0);
    }
    if (r != NULL && strcmp(r, "arcade15") == 0) {
        return 2 * 13500000.0 / (852.0 * 537.0);
    }
    hz = r != NULL ? atof(r) : 0;
    return hz >= 57 && hz <= 61 ? hz : 27000000.0 / (858.0 * 525.0);
}

int config_on(const char* key) {
    const char* v = config_get(key);
    return v != NULL && strcmp(v, "on") == 0 ? 1 : v != NULL && strcmp(v, "off") == 0 ? 0 : -1;
}

/* the line added to text, with its newline */
static int add_line(char** text, size_t* len, const char* line) {
    size_t n = strlen(line);
    char* grown = realloc(*text, *len + n + 2);
    if (grown == NULL) {
        return 0;
    }
    *text = grown;
    memcpy(*text + *len, line, n + 1);
    *len += n;
    if ((*text)[*len - 1] != '\n') {
        (*text)[(*len)++] = '\n';
        (*text)[*len] = 0;
    }
    return 1;
}

/* the key's line is changed in place; else it goes after its line commented out (the template's), or at the end. A
   missing file starts as the template */
void config_set(const char* key, const char* value) {
    char* text = NULL;
    size_t len = 0;
    char line[1100], copy[1100], tmp[1110], set[1100];
    int done = 0, noted = -1, short_of = 0, i;
    FILE* f;
    keep(key, value);
    snprintf(set, sizeof set, "%s = %s\n", key, value);
    if ((f = fopen(config_path, "r")) == NULL) {
        config_template();
    } else {
        fclose(f);
    }
    f = fopen(config_path, "r");
    for (i = 0; f != NULL && fgets(line, sizeof line, f) != NULL; i++) {
        char* v;
        snprintf(copy, sizeof copy, "%s", line);
        if (parse_line(copy, &v) == NULL && noted < 0 && line[strspn(line, " \t")] == '#' && mentions(line, key)) {
            noted = i;
        }
    }
    if (f != NULL) {
        fclose(f);
    }
    f = fopen(config_path, "r");
    for (i = 0; f != NULL && fgets(line, sizeof line, f) != NULL; i++) {
        char* v;
        char* k;
        snprintf(copy, sizeof copy, "%s", line);
        k = parse_line(copy, &v);
        if (k != NULL && strcmp(k, key) == 0) {
            if (done) {
                continue;
            }
            snprintf(line, sizeof line, "%s", set);
            done = 1;
        }
        if (!add_line(&text, &len, line)) {
            short_of = 1;
            break;
        }
    }
    if (f != NULL) {
        fclose(f);
    }
    if (!done && noted >= 0) {
        /* again, the new line after the commented one, if the key had no line of its own */
        free(text);
        text = NULL;
        len = 0;
        f = fopen(config_path, "r");
        for (i = 0; f != NULL && fgets(line, sizeof line, f) != NULL; i++) {
            if (!add_line(&text, &len, line) || (i == noted && !add_line(&text, &len, set))) {
                short_of = 1;
                break;
            }
        }
        if (f != NULL) {
            fclose(f);
        }
        done = 1;
    }
    snprintf(tmp, sizeof tmp, "%s.new", config_path);
    f = short_of ? NULL : fopen(tmp, "w");     /* no memory for it all: the file left as it is */
    if (f != NULL) {
        int whole = len == 0 || fputs(text, f) >= 0;
        if (!done) {
            whole = fputs(set, f) >= 0 && whole;
        }
        if (fclose(f) == 0 && whole) {
            remove(config_path);
            rename(tmp, config_path);
        } else {
            remove(tmp);    /* a full disk: the old settings kept */
        }
    }
    free(text);
}

/* the first file missing or of the wrong size, or NULL */
static const char* check(int mode, const char* dir) {
    if (!built[mode]) {
        return "(not built in)";
    }
#ifdef CVS2_ARCADE
    if (mode == ARCADE) {
        return naomi_rom_check(dir);
    }
#endif
#ifdef CVS2_DC
    if (mode == DC) {
        return dc_disc_check(dir);
    }
#endif
    return "(not built in)";
}

static char told[4000];
static int why;

int pick_why(void) {
    return why;
}

static void front_tell(const char* title, const char* text) {
    host_log("%s\n%s", title, text);
    snprintf(told, sizeof told, "%s", text);
#ifdef __3DS__
    if (getenv("CVS2_FRAMES") == NULL) {   /* a test run shows no boxes */
        ctr_tell(title, text);
    }
#elif defined(__PSP__)
    psp_tell(title, text);
#endif
}

const char* pick_message(void) {
    return told;
}

/* -1 to quit */
static int ask(const char* const path[MODES]) {
    char text[3000];
    snprintf(text, sizeof text,
             "Both are here: the arcade's GD-ROM in %s and the Dreamcast's disc in %s.\n\n"
             "Which do you want to play? " CONFIG " keeps the choice (mode=); --arcade or --dc picks one for a run.",
             path[ARCADE], path[DC]);
    if (getenv("CVS2_FRAMES") != NULL) {
        host_log("%s", text);
        return -1;
    }
#if defined(__3DS__)
    return ctr_ask(text);
#elif defined(__PSP__)
    return psp_ask(text);
#elif defined(CVS2_MISTER)
    return DC;      /* no menu yet: mode = arcade in cvs2.cfg for the other */
#else
    return sdl_ask(text);  /* 0 ARCADE, 1 DC, -1 */
#endif
}

static const char* path[MODES];
#ifdef CVS2_ARCADE
/* the arcade's folder as found: once a disc's image is found or made, path[ARCADE] is that image */
static const char* arc_given;
#endif
static const char* arg_version;     /* --version: the arcade disc, over cvs2.cfg's */
static int found[MODES];
#ifdef CVS2_NETPLAY
static int net_game = -1;   /* the game agreed with the other side (a GAME_), or -1; read while a session is on */
#endif

int pick_game(int argc, char** argv) {
    const char* missing[MODES];
    const char* arg = NULL;
    int flag = -1, i;
    mode = -1;
    told[0] = 0;
    why = PICK_QUIT;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--arcade") == 0) {
            flag = ARCADE;
        } else if (strcmp(argv[i], "--dc") == 0) {
            flag = DC;
        } else if (strcmp(argv[i], "--version") == 0 && i + 1 < argc) {
            arg_version = argv[++i];
        } else {
            arg = argv[i];
        }
    }
    read_config();
    config_template();
    for (i = 0; i < config_n; i++) {
        if (strchr(config[i].key, ' ') == NULL) {   /* the settings, not the PC's controls */
            host_log("%s: %s = %s", CONFIG, config[i].key, config[i].value);
        }
    }
    for (i = 0; i < MODES; i++) {
        path[i] = getenv(modes[i].env) != NULL ? getenv(modes[i].env)
                  : beside_exe(config_get(modes[i].name) != NULL ? config_get(modes[i].name) : modes[i].folder, folder[i],
                                               sizeof folder[i]);
        if (arg != NULL && (flag == i || flag < 0)) {
            path[i] = arg;
        }
        missing[i] = check(i, path[i]);
        found[i] = missing[i] == NULL;
    }
    if (flag >= 0 && !built[flag]) {
        front_tell("Capcom vs. SNK 2", "This build has no such mode.");
        return 0;
    }
    /* main RAM too small for the arcade's program: the Dreamcast's */
    if (host_ram_size < SH4_RAM_SIZE && built[ARCADE] && flag != DC) {
        if (flag == ARCADE || missing[DC] != NULL) {
            front_tell("Capcom vs. SNK 2", "Arcade mode needs more memory than this build has: play the Dreamcast "
                                           "version.");
            return 0;
        }
        flag = DC;
    }
    if (flag >= 0) {
        mode = flag;
    } else if (missing[ARCADE] == NULL && missing[DC] == NULL && getenv("CVS2_FRAMES") != NULL) {
        mode = ARCADE;
    } else if (missing[ARCADE] == NULL && missing[DC] == NULL) {
        for (i = 0; i < MODES; i++) {
            if (config_get("mode") != NULL && strcmp(config_get("mode"), modes[i].name) == 0) {
                mode = i;
            }
        }
        if (mode < 0) {
            mode = ask(path);
            if (mode < 0) {
                return 0;
            }
            config_set("mode", modes[mode].name);
        }
    } else {
        mode = missing[ARCADE] == NULL ? ARCADE : missing[DC] == NULL ? DC : -1;
    }
    if (mode < 0 || missing[mode] != NULL) {
        char text[4000];
        why = mode < 0 ? PICK_NO_DATA : mode == ARCADE ? PICK_NO_ARCADE : PICK_NO_DC;
        int n = snprintf(text, sizeof text, "%s", mode < 0 ? "No game data was found.\n" : "");
        for (i = 0; i < MODES; i++) {
            if (built[i] && (mode < 0 || mode == i) && n < (int)sizeof text) {
                n += snprintf(text + n, sizeof text - n,
                              "\n%s mode needs %s, in %s (or set %s= in " CONFIG ", or %s). %s is missing there, "
                              "or the wrong size.\n",
                              i == ARCADE ? "Arcade" : "Dreamcast", modes[i].needs, path[i], modes[i].name,
                              modes[i].env, missing[i]);
            }
        }
        front_tell("Capcom vs. SNK 2", text);
        return 0;
    }
    host_log("%s mode, from %s", modes[mode].name, path[mode]);
    return 1;
}

#ifdef CVS2_DC
#ifdef CVS2_MISTER
static const char* unpacking;

static void unpack_progress(uint32_t done, uint32_t total) {
    static uint32_t shown = ~0u;
    uint32_t pct = total > 0 ? (uint32_t)((uint64_t)done * 100 / total) : 0;
    if (pct / 10 != shown) {
        shown = pct / 10;
        host_log("unpacking the disc's files: %u%%", (unsigned)pct);
    }
    mister_unpacking(unpacking, done, total);
}
#elif !defined(__3DS__) && !defined(__PSP__)
static char progress_text[600];     /* the screen's text, for the job under way */

/* a screen with a bar, and the window's title, say how far it is; the window keeps answering */
static void unpack_progress(uint32_t done, uint32_t total) {
    static uint32_t shown = ~0u;
    uint32_t pct = total > 0 ? (uint32_t)((uint64_t)done * 100 / total) : 0;
    SDL_Window* w = SDL_GetKeyboardFocus();
    char title[100];
    sdl_progress(progress_text, done, total);
    if (pct != shown && w != NULL) {
        shown = pct;
        snprintf(title, sizeof title, "Capcom vs. SNK 2: unpacking the disc's files, %u%%", (unsigned)pct);
        SDL_SetWindowTitle(w, title);
    }
}
#endif

#if defined(__PSP__) || defined(__3DS__)
#ifdef __3DS__
#define CARD "SD card"
#define unpack_screen ctr_unpack_screen
#define unpack_progress ctr_unpack_progress
#define card_free_mb ctr_card_free_mb
#define card_pause ctr_pause
#define CARD_ON_IMAGE 1
#else
#define CARD_ON_IMAGE 0
#define CARD "memory stick"
#define unpack_screen psp_unpack_screen
#define unpack_progress psp_unpack_progress
#define card_free_mb psp_card_free_mb
#define card_pause psp_pause
#endif

/* the disc's files packed into one file when the card has the room for it, but with CVS2_DISC_PACK=0, in a test run
   (CVS2_FRAMES) without CVS2_DISC_PACK=1, or once a pack has failed there (PACK_NO, deleted to try again). Without
   the room it is said for a few seconds, and tried again at the next start; from an image (from_image) it is left
   to the caller, as there are no files to read meanwhile */
#define PACK_MB 230
#define PACK_NO "CVS2DISC.NO"
static int pack_room_mb = -1;       /* the card's free MB where the pack had no room, else -1 */
static int pack_on(const char* dir, int from_image) {
    const char* e = getenv("CVS2_DISC_PACK");
    char no[1100];
    FILE* f;
    int free_mb;
    snprintf(no, sizeof no, "%s/%s", dir, PACK_NO);
    if (e != NULL ? atoi(e) == 0 : getenv("CVS2_FRAMES") != NULL) {
        return 0;
    }
    if ((f = fopen(no, "rb")) != NULL) {
        fclose(f);
        host_log("disc: no pack made: one failed before (%s)", no);
        return 0;
    }
    dc_pack_clear(dir);     /* its room is the new pack's */
    if ((free_mb = card_free_mb()) >= 0 && free_mb < PACK_MB) {
        static char text[600];
        host_log("disc: no pack made: %d MB free on the " CARD ", %d MB wanted", free_mb, PACK_MB);
        pack_room_mb = free_mb;
        if (getenv("CVS2_FRAMES") == NULL && !from_image) {
            snprintf(text, sizeof text,
                     "Capcom vs. SNK 2\n\nNO ROOM FOR THE DISC PACK\n\nThe disc's files are packed into one\nfile, "
                     "%s, so the game can\nopen them quickly. That needs %d MB\nfree on the " CARD ", and it "
                     "has %d MB.\n\nThis start reads the files as they\nare. The pack is made at a later start\nonce "
                     "there is room.\n",
                     dc_pack_name, PACK_MB, free_mb);
            unpack_screen(text);
            card_pause(6000);
            unpack_screen(NULL);
        }
        return 0;
    }
    return 1;
}

/* a pack that failed, and why, in PACK_NO; not one that failed writing, as the card may only have been full */
static void pack_failed(const char* dir, const char* why) {
    char no[1100];
    FILE* f;
    if (dc_pack_full) {
        host_log("disc: the pack is tried again at the next start");
        return;
    }
    snprintf(no, sizeof no, "%s/%s", dir, PACK_NO);
    if ((f = fopen(no, "w")) != NULL) {
        fprintf(f, "The disc's pack could not be made: %s\nDelete this file to try again.\n", why);
        fclose(f);
    }
}

/* the folder's files packed once into one file, which is opened once: the PSP's memory stick takes about 23 ms to
   open each of them, an Old 3DS's SD card 50-130 ms. The folder's files are kept, and read as before if the pack
   can't be made; once it is made, the player is told they can be deleted */
static void pack_disc(const char* dir) {
    static char text[1500];
    const char* err;
#ifdef __3DS__
    snprintf(text, sizeof text,
             "Capcom vs. SNK 2\n\nONE-TIME DISC PACK\n\nThe disc's files in\n%.36s\nare copied into one file there,\n"
             "%s (220 MB), so the game\ncan open them quickly, and checked.\n\nIt takes a few minutes, and happens\n"
             "only once. Please don't turn off the\n3DS or take out the SD card.\n",
             dir, dc_pack_name);
#else
    snprintf(text, sizeof text,
             "ONE-TIME DISC PACK\n\nThe disc's files in %.50s are copied\ninto one file there, %s (220 MB),\n"
             "so the game can open them quickly, and checked.\n\nIt takes a few minutes and happens only once. Please\n"
             "don't turn off the PSP or take out the Memory Stick.\n",
             dir, dc_pack_name);
#endif
    unpack_screen(text);
    err = dc_image_pack(dir, unpack_progress);
    unpack_screen(NULL);
    if (err != NULL || !dc_gd_mount(dir)) {
        err = err != NULL ? err : "it could not be read";
        host_log("disc: no pack made (%s): the folder's files read as they are", err);
        pack_failed(dir, err);
        return;
    }
    host_log("disc: the files in %s but %s may now be deleted", dir, dc_pack_name);
    if (getenv("CVS2_FRAMES") == NULL) {
        snprintf(text, sizeof text,
                 "The disc's files are now in one file,\n%s/%s.\n\nThe game reads only that file now. To\nfree "
                 "210 MB, delete everything else\nin %s (all but %s).",
                 dir, dc_pack_name, dir, dc_pack_name);
#ifdef __3DS__
        ctr_tell("Capcom vs. SNK 2", text);
#else
        psp_tell("Capcom vs. SNK 2", text);
#endif
    }
}
#endif

#if defined(__3DS__) || defined(__PSP__)
/* no room for the pack, nor so for the image's files unpacked: said, and the start ends */
static int no_room(const char* dir, int free_mb) {
    static char text[600];
#ifdef __3DS__
    snprintf(text, sizeof text,
             "NO ROOM FOR THE DISC'S FILES\n\nThe disc's image is unpacked once\ninto one file, %.22s/%s,\n"
             "which needs about %d MB free on the\nSD card. It has %d MB.\n\nPlease free some space and start\nagain.",
             dir, dc_pack_name, PACK_MB, free_mb);
#else
    snprintf(text, sizeof text,
             "NO ROOM FOR THE DISC'S FILES\n\nThe disc's image is unpacked once into one file,\n%.40s/%s, which needs "
             "about %d MB free\non the memory stick, and it has %d MB.\n\nPlease free some space and start again.",
             dir, dc_pack_name, PACK_MB, free_mb);
#endif
    host_log("disc: no room for the image's files either (%d MB free, about %d MB wanted): the start ends", free_mb,
             PACK_MB);
    why = PICK_NO_ROOM;
#ifdef __3DS__
    ctr_rom_error = text;
#else
    psp_tell("Capcom vs. SNK 2", text);
#endif
    return 0;
}
#endif

/* the disc's files from the image in dir, once; 0 when they could not be had */
static int unpack_disc(const char* dir) {
    const char* image = dc_image_find(dir);
    const char* err;
    const char* missing;
    static char text[1500];
#ifdef __3DS__
    if (pack_on(dir, 1)) {
        /* into one file, which the 3DS opens once (dc_image.c) */
        snprintf(text, sizeof text,
                 "Capcom vs. SNK 2\n\nONE-TIME DISC UNPACK\n\nThe disc's files are unpacked from\n%.36s\ninto %.22s/%s\n"
                 "(220 MB), so the game can read them\nquickly.\n\nIt takes a few minutes, and happens\n"
                 "only once. Please don't turn off the\n3DS or take out the SD card.\n",
                 image != NULL ? image : "", dir, dc_pack_name);
        ctr_unpack_screen(text);
        err = dc_image_pack(dir, ctr_unpack_progress);
        ctr_unpack_screen(NULL);
        if (err == NULL && dc_gd_mount(dir)) {
            return 1;
        }
        err = err != NULL ? err : "it could not be read";
        host_log("disc: no pack made (%s): its files unpacked instead", err);
        pack_failed(dir, err);
    } else if (pack_room_mb >= 0) {
        return no_room(dir, pack_room_mb);
    }
    snprintf(text, sizeof text,
             "Capcom vs. SNK 2\n\nONE-TIME DISC UNPACK\n\nThe disc's files are unpacked from\n%.36s\ninto %.30s\n"
             "(220 MB), so the game can read them\nquickly.\n\nThis happens only once. Please don't\nturn off the 3DS "
             "or take out the\nSD card.\n",
             image != NULL ? image : "", dir);
    ctr_unpack_screen(text);
    err = dc_image_unpack(dir, ctr_unpack_progress);
    ctr_unpack_screen(NULL);
#elif defined(__PSP__)
    if (pack_on(dir, 1)) {
        /* into one file, which the PSP opens once (dc_image.c) */
        snprintf(text, sizeof text,
                 "ONE-TIME DISC UNPACK\n\nThe disc's files are unpacked from %.40s\ninto %.50s/%s (220 MB),\n"
                 "so the game can read them quickly.\n\nIt takes a few minutes and happens only once. Please\n"
                 "don't turn off the PSP or take out the Memory Stick.\n",
                 image != NULL ? image : "", dir, dc_pack_name);
        psp_unpack_screen(text);
        err = dc_image_pack(dir, psp_unpack_progress);
        psp_unpack_screen(NULL);
        if (err == NULL && dc_gd_mount(dir)) {
            return 1;
        }
        err = err != NULL ? err : "it could not be read";
        host_log("disc: no pack made (%s): its files unpacked instead", err);
        pack_failed(dir, err);
    } else if (pack_room_mb >= 0) {
        return no_room(dir, pack_room_mb);
    }
    snprintf(text, sizeof text,
             "ONE-TIME DISC UNPACK\n\nThe disc's files are unpacked from %.40s\ninto %.50s (220 MB),\n"
             "so the game can read them quickly.\n\nThis happens only once. Please don't turn off the PSP\n"
             "or take out the Memory Stick.\n",
             image != NULL ? image : "", dir);
    psp_unpack_screen(text);
    err = dc_image_unpack(dir, psp_unpack_progress);
    psp_unpack_screen(NULL);
#elif defined(CVS2_MISTER)
    unpacking = image != NULL ? image : "";
    err = dc_image_unpack(dir, unpack_progress);
#else
    snprintf(progress_text, sizeof progress_text,
             "ONE-TIME DISC UNPACK\n\nThe Dreamcast disc's files are unpacked once, from %s into %s, so the game "
             "can read them quickly.\n\nIt takes a moment, and happens only once.",
             image != NULL ? image : "its image", dir);
    err = dc_image_unpack(dir, unpack_progress);
    if (SDL_GetKeyboardFocus() != NULL) {
        SDL_SetWindowTitle(SDL_GetKeyboardFocus(), "Capcom vs. SNK 2");
    }
    if (err != NULL && image != NULL) {
        /* the folder can't be written: read the CHD in place */
        dc_gd_chd_in_place();
        if (dc_gd_mount(dir)) {
            host_log("disc: %s not unpacked (%s): read in place", image, err);
            return 1;
        }
    }
#endif
    missing = err == NULL ? dc_disc_missing(dir) : NULL;
    if (err == NULL && missing == NULL) {
        return 1;
    }
    if (err != NULL) {
        snprintf(text, sizeof text, "The disc image in %s could not be unpacked: %s.", dir, err);
    } else {
        snprintf(text, sizeof text,
                 "The disc image in %s is not the Japanese Dreamcast disc: %s is missing from it, or the wrong size.", dir,
                 missing);
    }
    host_log("%s", text);
    why = PICK_BAD_DISC;
#if defined(__3DS__)
    ctr_rom_error = text;
#elif defined(__PSP__)
    psp_tell("Capcom vs. SNK 2", text);
#elif !defined(CVS2_MISTER)
    sdl_stop(text);     /* in the window */
#endif
    return 0;
}
#endif

#ifdef CVS2_DC
/* the English patch's question: 1 install, 0 no (Japanese, kept in cvs2.cfg), -1 not now */
static int eng_ask(const char* text) {
#if defined(__3DS__)
    return ctr_ask_english(text);
#elif defined(__PSP__)
    return psp_ask_english(text);
#elif defined(CVS2_MISTER)
    (void)text;     /* no menu: a .dcp put there is the request */
    host_log("english: installing it without asking (MiSTer); language = ja in " CONFIG " plays in Japanese");
    return 1;
#else
    return sdl_ask_english(text);
#endif
}

#if !defined(__3DS__) && !defined(__PSP__)
static void eng_progress(uint32_t done, uint32_t total) {
#ifdef CVS2_MISTER
    mister_unpacking("the English patch", done, total);
#else
    SDL_Window* w = SDL_GetKeyboardFocus();
    char title[100];
    sdl_progress(progress_text, done, total);
    if (w != NULL) {
        snprintf(title, sizeof title, "Capcom vs. SNK 2: installing the English patch, %u%%",
                 (unsigned)(total > 0 ? (uint64_t)done * 100 / total : 0));
        SDL_SetWindowTitle(w, title);
    }
#endif
}
#endif

/* the patch's files made and packed, with a screen on the handhelds; NULL when done */
static const char* eng_install(const char* dir, const char* dcp) {
    const char* err;
#if defined(__3DS__) || defined(__PSP__)
    static char text[600];
    snprintf(text, sizeof text,
             "Capcom vs. SNK 2\n\nINSTALLING THE ENGLISH PATCH\n\nDerek Pascarella's English patch 1.2\nis applied to the "
             "disc's files, into\n%s (5 MB).\n\nIt takes a few seconds.\n",
             dc_eng_pack_name);
    unpack_screen(text);
    err = dc_eng_install(dir, dcp, unpack_progress);
    unpack_screen(NULL);
#else
#ifndef CVS2_MISTER
    snprintf(progress_text, sizeof progress_text,
             "INSTALLING THE ENGLISH PATCH\n\nDerek Pascarella's English patch 1.2 is applied to the disc's files, "
             "into %s.\n\nIt takes a few seconds.", dc_eng_pack_name);
#endif
    err = dc_eng_install(dir, dcp, eng_progress);
#ifndef CVS2_MISTER
    if (SDL_GetKeyboardFocus() != NULL) {
        SDL_SetWindowTitle(SDL_GetKeyboardFocus(), "Capcom vs. SNK 2");
    }
#endif
#endif
    return err;
}

/* English or Japanese for this start: CVS2_LANG, else cvs2.cfg's language = en or ja (a test run plays in Japanese
   but with CVS2_LANG=en). The English patch's .dcp found and not installed, with no language set, is asked about
   once; with language = en it is installed without asking */
static void english(const char* dir) {
    const char* env = getenv("CVS2_LANG");
    int test = getenv("CVS2_FRAMES") != NULL;
    const char* lang = env != NULL ? env : test ? "ja" : config_get("language");
    const char* err;
#ifdef CVS2_NETPLAY
    if (net_game >= 0 && net_play()) {
        lang = net_game == GAME_DC_EN ? "en" : "ja";
    }
#endif
    host_english = 0;
    dc_eng_unmount();
#if !defined(__3DS__) && !defined(__PSP__) && !defined(CVS2_MISTER)
    host_english_found = dc_eng_find(dir) != NULL || dc_eng_ready(dir);   /* F1's DC LANGUAGE shown */
#endif
    if (lang != NULL && strcmp(lang, "en") != 0) {
        return;
    }
    if (!dc_eng_ready(dir)) {
        const char* dcp = dc_eng_find(dir);
        static char text[1500];
        if (dcp == NULL) {
            if (lang != NULL) {
                host_log("english: language = en, but no English patch 1.2 (.dcp) in %s or beside the program", dir);
            }
            return;
        }
        if (lang == NULL) {
            int yes;
            snprintf(text, sizeof text,
                     "English patch found\n\nDerek Pascarella's English translation (1.2) puts the Dreamcast version's "
                     "menus, command lists, win quotes and story in English. Install it?\n\n"
                     "It is made once from the disc's files into %s; the disc is not changed. The language can be "
                     "changed later (" CONFIG "'s language, or F1 on a PC).",
                     dc_eng_pack_name);
            host_log("english: %s found", dcp);
            yes = eng_ask(text);
            if (yes <= 0) {
                if (yes == 0) {
                    config_set("language", "ja");
                }
                return;
            }
        }
        if ((err = eng_install(dir, dcp)) != NULL) {
            snprintf(text, sizeof text, "The English patch could not be installed: %s.\n\nThe game plays in Japanese.",
                     err);
            front_tell("Capcom vs. SNK 2", text);
            return;
        }
        if (env == NULL && !test) {
            config_set("language", "en");
        }
    }
    if ((err = dc_eng_start(dir)) != NULL) {
        host_log("english: %s; Japanese", err);
        return;
    }
    host_log("english: Derek Pascarella's English patch 1.2, from %s", dc_eng_pack_name);
}
#endif

#if defined(CVS2_ARCADE) && !defined(__3DS__) && !defined(__PSP__)
/* The CHD decrypted once into SNKGD_SL.BIN, beside it or in roms/cvs2, so a load never decompresses or decrypts in
   the frame. CVS2_ARC_CHD=1 reads the CHD in place. */
#define SD_IMAGE_DIR "roms/cvs2"
static char arc_image[1100], sd_image[1100 + sizeof arc_image];
#ifndef CVS2_MISTER
static char own_dir[1100];
#endif

static int is_file(const char* name) {
    struct stat st;
    return stat(name, &st) == 0 && S_ISREG(st.st_mode);
}

#ifdef _WIN32
#define make_dir(p) mkdir(p)
#else
#define make_dir(p) mkdir((p), 0755)
#endif

#ifdef CVS2_MISTER
static void image_progress(uint32_t done, uint32_t total) {
    mister_unpacking("SNKGD_SL.BIN", done * 64, total * 64);     /* 64 KB blocks */
}
#else
static char image_text[2600];   /* the screen's text */

static void image_progress(uint32_t done, uint32_t total) {
    static uint32_t shown = ~0u;
    uint32_t pct = total > 0 ? (uint32_t)((uint64_t)done * 100 / total) : 0;
    SDL_Window* w = SDL_GetKeyboardFocus();
    char title[100];
    sdl_progress(image_text, done, total);
    if (pct != shown && w != NULL) {
        shown = pct;
        snprintf(title, sizeof title, "Capcom vs. SNK 2: unpacking the arcade disc, %u%%", (unsigned)pct);
        SDL_SetWindowTitle(w, title);
    }
}
#endif

#ifdef CVS2_MISTER

/* the image read into the kernel's cache on a thread of its own while the game starts, so a load later reads memory,
   not the card (the stage's load in a fight: 458 ms from a cold cache, 54 ms from a warm one, at 1000 MHz; the
   152 MB take about 7 s) */
static void* warm_thread(void* name) {
    static char buf[256 << 10];
    struct timespec t0, t1;
    long long got = 0;
    ssize_t n;
    int fd = open(name, O_RDONLY);
    if (fd < 0) {
        return NULL;
    }
    nice(19);
    sleep(2);       /* after the boot's own reads */
    clock_gettime(CLOCK_MONOTONIC, &t0);
    while ((n = read(fd, buf, sizeof buf)) > 0) {
        got += n;
    }
    close(fd);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    host_log("%s read ahead: %lld MB in %ld ms", (const char*)name, got >> 20,
             (long)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000));
    return NULL;
}

static const char* warm(const char* name) {
    pthread_t t;
    if (pthread_create(&t, NULL, warm_thread, (void*)name) == 0) {
        pthread_detach(t);
    }
    return name;
}
#else
/* the PC's file cache does this */
static const char* warm(const char* name) {
    return name;
}
#endif

/* 0 when the image can't be made (the PC reads the CHD in place instead) */
static int unpack_arcade(void) {
    const char* name;
    if (arc_given == NULL) {
        arc_given = path[ARCADE];
    }
    path[ARCADE] = arc_given;   /* so a restart for the other disc finds that disc's */
    if (getenv("CVS2_ARC_CHD") != NULL && atoi(getenv("CVS2_ARC_CHD")) != 0) {
        snprintf(arc_image, sizeof arc_image, "%s/%s", path[ARCADE],
                 host_arcade.version == NAOMI_0008 ? "gdl-0008.chd" : "gdl-0007a.chd");
        if (is_file(arc_image)) {
            path[ARCADE] = arc_image;
        }
        return 1;
    }
    /* no data (naomi_init says so), or the image is what was found */
    if (!naomi_rom_image_path(path[ARCADE], arc_image, sizeof arc_image)) {
        return 1;
    }
    if (is_file(arc_image)) {
        warm(arc_image);
        return 1;
    }
    /* else in the game's own folder, by the disc's name */
    name = strrchr(arc_image, '/') != NULL ? strrchr(arc_image, '/') + 1 : arc_image;
#ifdef CVS2_MISTER
    snprintf(sd_image, sizeof sd_image, "%s/%s", SD_IMAGE_DIR, name);
#else
    beside_exe(SD_IMAGE_DIR, own_dir, sizeof own_dir);
    snprintf(sd_image, sizeof sd_image, "%s/%s", own_dir, name);
#endif
    if (!is_file(sd_image)) {
#ifndef CVS2_MISTER
        snprintf(image_text, sizeof image_text,
                 "ONE-TIME DECRYPTION\n\nThe arcade disc's game is decrypted once, from its CHD into %s, so the "
                 "game can read it quickly.\n\nIt takes a moment, and happens only once.", arc_image);
#endif
        host_log("unpacking the CHD into %s", arc_image);
        if (naomi_rom_make_image(path[ARCADE], arc_image, image_progress)) {
            path[ARCADE] = warm(arc_image);
            return 1;
        }
        host_log("unpacking the CHD into %s", sd_image);
#ifndef CVS2_MISTER
        snprintf(image_text, sizeof image_text,
                 "ONE-TIME DECRYPTION\n\nThe arcade disc's game is decrypted once, from its CHD into %s, so the "
                 "game can read it quickly.\n\nIt takes a moment, and happens only once.", sd_image);
#endif
#ifdef CVS2_MISTER
        make_dir("roms");
        make_dir(SD_IMAGE_DIR);
#else
        {
            char roms[sizeof own_dir];
            make_dir(beside_exe("roms", roms, sizeof roms));
            make_dir(own_dir);
        }
#endif
        if (!naomi_rom_make_image(path[ARCADE], sd_image, image_progress)) {
#ifdef CVS2_MISTER
            why = PICK_NO_ROOM;
            return 0;
#else
            host_log("the CHD read in place: its image could be made nowhere");
            return 1;
#endif
        }
    }
    host_log("the image from %s", sd_image);
    path[ARCADE] = warm(sd_image);
    return 1;
}
#endif

#ifdef CVS2_NETPLAY
/* the arcade disc this side would play: its setting, or with auto the one found (GDL-0007A when both are) */
static int arcade_version(void) {
    const char* v = getenv("CVS2_ARC_VERSION") != NULL ? getenv("CVS2_ARC_VERSION")
                    : arg_version != NULL              ? arg_version
                                                       : config_get("version");
    int version = naomi_version_parse(v);
    if (version == NAOMI_0007A || version == NAOMI_0008) {
        return version;
    }
    return (game_discs() & 1) || game_discs() == 0 ? NAOMI_0007A : NAOMI_0008;
}

int game_offer(void) {
#ifdef CVS2_DC
    if (mode == DC) {
        const char* lang = getenv("CVS2_LANG") != NULL ? getenv("CVS2_LANG")
                           : getenv("CVS2_FRAMES") != NULL ? "ja"
                                                            : config_get("language");
        int en = lang == NULL ? dc_eng_ready(path[DC])
                 : strcmp(lang, "en") == 0 && (dc_eng_ready(path[DC]) || dc_eng_find(path[DC]) != NULL);
        return en ? GAME_DC_EN : GAME_DC;
    }
#endif
    return arcade_version() == NAOMI_0008 ? GAME_0008 : GAME_0007A;
}

static int own_mode = -1;   /* this side's, while it plays the other side's */

int game_take(int game) {
    int m = game >= GAME_DC ? DC : ARCADE;
    if (game < 0 || game >= GAMES || !built[m] || !found[m]) {
        return 0;
    }
#ifndef CVS2_US
    if (game == GAME_0008) {
        return 0;
    }
#endif
    if (m == ARCADE && (game_discs() & (1 << game)) == 0) {
        return 0;
    }
#ifdef CVS2_DC
    if (game == GAME_DC_EN && !dc_eng_ready(path[DC]) && dc_eng_find(path[DC]) == NULL) {
        return 0;
    }
#endif
    if (m != mode) {
        own_mode = own_mode < 0 ? mode : own_mode;
        mode = m;
        host_log("%s mode, from %s, as the other side plays", modes[mode].name, path[mode]);
    }
    net_game = game;
    return 1;
}

/* after the match: this side's own game again */
void game_put_back(void) {
    if (own_mode >= 0) {
        mode = own_mode;
        own_mode = -1;
    }
    net_game = -1;
}

static uint64_t fnv(uint64_t h, const unsigned char* p, size_t n) {
    size_t k;
    for (k = 0; k < n; k++) {
        h = (h ^ p[k]) * 1099511628211ull;
    }
    return h;
}

/* the running game's data: 64 pieces of the arcade's image, or the Dreamcast's 1ST_READ.BIN and its language */
uint64_t game_data_id(void) {
    static unsigned char buf[4096];
    uint64_t h = 1469598103934665603ull;
    uint32_t i;
#ifdef CVS2_ARCADE
    if (mode == ARCADE) {
        uint32_t size = naomi_rom_size();
        for (i = 0; i < 64; i++) {
            if (!naomi_rom_read(size / 64 * i, buf, sizeof buf)) {
                return 0;
            }
            h = fnv(h, buf, sizeof buf);
        }
        return h ^ size;
    }
#endif
#ifdef CVS2_DC
    if (mode == DC) {
        long size = 0, at;
        DC_FILE* f = dc_file_open(dc_gd_path("1ST_READ.BIN"), &size);
        (void)i;
        if (f == NULL) {
            return 0;
        }
        for (at = 0; at < size; at += (long)sizeof buf) {
            h = fnv(h, buf, dc_file_read(f, at, buf, sizeof buf));
        }
        dc_file_close(f);
        return (h ^ (uint64_t)size) + (uint64_t)host_english;
    }
#endif
    (void)i;
    return 0;
}
#endif

const char* game_title(void) {
    return mode == DC ? "Capcom vs. SNK 2 (Dreamcast)" : "Capcom vs. SNK 2 (Arcade)";
}

int start_game(void) {
    const char* unlock = getenv("CVS2_UNLOCK");
    int limit = SOUND_LIMIT;
    /* again at each start: a switch clears it */
    if (unlock != NULL) {
        host_unlock = atoi(unlock) != 0;
    } else {
        host_unlock = getenv("CVS2_FRAMES") == NULL && config_flag("unlock", "all", "earned", 0);
    }
    host_log("unlock: %s", host_unlock ? "all" : "earned");
    if (getenv("CVS2_FREEPLAY") != NULL) {
        host_freeplay = atoi(getenv("CVS2_FREEPLAY")) != 0;
    } else {
        host_freeplay = getenv("CVS2_FRAMES") == NULL && config_flag("freeplay", "on", "off", 0);
    }
    host_match_type = config_match_type();
    host_boss_rush = config_boss_rush();
#ifdef CVS2_NETPLAY
    net_settings(&host_unlock, &host_freeplay, NULL, &host_match_type, &host_boss_rush);
#endif
    /* the limiter: CVS2_SNDLIMIT, or cvs2.cfg's sound_limit = on or off (not in a test run), or the host's default */
    if (getenv("CVS2_SNDLIMIT") != NULL) {
        limit = atoi(getenv("CVS2_SNDLIMIT")) != 0;
    } else if (getenv("CVS2_FRAMES") == NULL) {
        limit = config_flag("sound_limit", "on", "off", limit);
    }
    aica_set_limit(limit);
    host_log("sound: %s",
             limit ? "the mix limited, not clipped (sound_limit = on)" : "the board's mix, clipped (sound_limit = off)");
#ifdef CVS2_ARCADE
    if (mode == ARCADE) {
        /* the disc: CVS2_ARC_VERSION, --version or cvs2.cfg's version (auto, 0007a, 0008) */
        const char* v = getenv("CVS2_ARC_VERSION") != NULL ? getenv("CVS2_ARC_VERSION")
                        : arg_version != NULL              ? arg_version
                                                           : config_get("version");
        host_arcade.version = naomi_version_parse(v);
        if (host_arcade.version < 0) {
            host_log("version: %s is none of auto, 0007a and 0008; auto", v);
            host_arcade.version = NAOMI_AUTO;
        }
#ifdef CVS2_NETPLAY
        if (net_game >= 0 && net_play()) {
            host_arcade.version = net_game == GAME_0008 ? NAOMI_0008 : NAOMI_0007A;   /* the host's */
        }
#endif
        /* the board's country: CVS2_COUNTRY, or cvs2.cfg's country (not in a test run): auto (the disc's: GDL-0007A
           Japan, GDL-0008 the USA), usa, japan, export, korea or australia. The game keeps its settings for one
           country, so a change resets them */
        v = getenv("CVS2_COUNTRY") != NULL ? getenv("CVS2_COUNTRY")
            : getenv("CVS2_FRAMES") == NULL ? config_get("country")
                                            : NULL;
        host_arcade.country = host_country_parse(v);
        if (v != NULL && host_arcade.country < 0) {
            host_log("country: %s is none of auto, usa, japan, export, korea and australia; auto", v);
        }
        if (host_arcade.country < 0) {
            host_arcade.country = HOST_COUNTRY_AUTO;
        }
#ifdef CVS2_NETPLAY
        net_settings(NULL, NULL, &host_arcade.country, NULL, NULL);     /* the host's */
#endif
        host_log("country: %s", host_arcade.country == HOST_COUNTRY_AUTO ? "auto, the disc's"
                                                                         : host_country_names[host_arcade.country]);
#ifdef CVS2_DC_HOLD
        disc_hold_drop();   /* the Dreamcast disc's memory the arcade's */
#endif
#if !defined(__3DS__) && !defined(__PSP__)
        if (!unpack_arcade()) {
            return 0;
        }
#endif
#ifdef CVS2_US
        host_arcade.us = &us_program;
#endif
        host_keep_program(&arc_program);
        return naomi_init(&arc_program, path[mode]);
    }
#endif
#ifdef CVS2_DC
    if (mode == DC) {
        HOST_CRUMB("checking the disc's files");
        /* CVS2_UNPACK_AGAIN=1 (tests): the image unpacked even over its files */
        int again = getenv("CVS2_UNPACK_AGAIN") != NULL && atoi(getenv("CVS2_UNPACK_AGAIN")) != 0 &&
                    dc_image_find(path[mode]) != NULL;
        if (!dc_gd_mount(path[mode]) && (again || dc_disc_missing(path[mode]) != NULL) && !unpack_disc(path[mode])) {
            return 0;
        }
#if defined(__PSP__) || defined(__3DS__)
        /* the folder's files packed, from them or from an image beside them (which the PSP reads in place) */
        if (!dc_image_mounted() && (CARD_ON_IMAGE || dc_image_find(path[mode]) == NULL) && pack_on(path[mode], 0)) {
            pack_disc(path[mode]);
        }
#endif
        english(path[mode]);
        HOST_CRUMB("host_keep_program");
        host_keep_program(&dc_program);
        HOST_CRUMB("dc_init");
        if (!dc_init(&dc_program, path[mode])) {
            return 0;
        }
#ifdef CVS2_DC_HOLD
        disc_hold_start(path[mode]);
#endif
        return 1;
    }
#endif
    return 0;
}

int switch_game(void) {
    int other = mode == ARCADE ? DC : ARCADE;
    if (!found[other]) {
        host_log("no %s data in %s to switch to", modes[other].name, path[other]);
        return 1;
    }
    host_restart();
    mode = other;
    host_log("%s mode, from %s", modes[mode].name, path[mode]);
    return start_game();
}

/* where the running version's data is */
const char* game_path(void) {
    return mode >= 0 ? path[mode] : "";
}

/* the arcade discs found */
int game_discs(void) {
#ifdef CVS2_ARCADE
    return found[ARCADE] ? naomi_rom_discs(arc_given != NULL ? arc_given : path[ARCADE]) : 0;
#else
    return 0;
#endif
}
