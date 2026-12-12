/*
 * menu_sdl.c  The F1 menu over the paused game, on tabs: CONTROLS (each player's keys and buttons), SETTINGS (the
 * picture's settings, full screen, the sound's limiter, output, mode and volume, the arcade's free play, unlock all,
 * the Dreamcast's language, the arcade disc (in a build with the US disc's game), the test menu, a restart and exit)
 * and NETPLAY (netmenu_sdl.c)
 */

#include <stdio.h>
#include <string.h>

#include "sdl_front.h"

#include "aica.h"
#include "naomi_host.h"
#include "rd.h"
#include "input_sdl.h"
#include "menu_sdl.h"
#include "menu_font.h"
#include "snd.h"
#ifdef CVS2_NETPLAY
#include "netmenu_sdl.h"
#include "net_play.h"
#endif

enum { SCALE = 2, CW = 6 * SCALE, CH = 16, LEFT = 32, TOP = 16 };     /* 29 lines, more a line closer */

#define WHITE 0xFFFFFFFFu
#define YELLOW 0xFFFFE040u
#define GREY 0xFFA0A0A0u
#define HEAD 0xFF707888u    /* the groups' names and the other pages' */

static uint32_t* dst;
static int dst_w, dst_h, line_h = CH;

static void draw_text(int col, int line, const char* s, uint32_t color) {
    int x = LEFT + col * CW;
    for (; *s != 0 && x + CW <= dst_w - LEFT / 2; s++, x += CW) {
        char c[2] = { *s, 0 };
        menu_text(dst, dst_w, dst_h, x, TOP + line * line_h, c, color, SCALE);
    }
}

static const char* const labels[ACTIONS] = {
    "UP", "DOWN", "LEFT", "RIGHT", "LIGHT PUNCH", "MEDIUM PUNCH", "HEAVY PUNCH",
    "LIGHT KICK", "MEDIUM KICK", "HEAVY KICK", "START", "COIN",
};

/* CONTROLS has the keys and ROW_DEFAULTS, SETTINGS the rest; NETPLAY is netmenu_sdl.c's */
enum {
    PAGE_CONTROLS, PAGE_SETTINGS, PAGE_VIDEO,
#ifdef CVS2_NETPLAY
    PAGE_NETPLAY,
#endif
    PAGES
};
/* the cheats are SETTINGS' rows: each a bit of host_cheats (s_play.c's cheat_apply) and its key in cvs2.cfg */
enum { CHEATS = 5 };
enum {
    ROW_DEFAULTS = ACTIONS, ROW_SOUND, ROW_OUTPUT, ROW_MODE, ROW_VOLUME, ROW_FREEPLAY, ROW_UNLOCK,
#ifdef CVS2_DC
    ROW_LANGUAGE,
#endif
#ifdef CVS2_US
    ROW_DISC,
#endif
    ROW_CHEAT_FIRST,
    ROW_TEST = ROW_CHEAT_FIRST + CHEATS, ROW_RESTART, ROW_DONE, ROW_EXIT, ROWS
};
/* the VIDEO page's rows, after the others' (ROWS itself is the gap after SETTINGS' last): the display, the retro filters
   (post_filter.c) and the hitbox overlay */
enum {
    ROW_RENDERER = ROWS + 1, ROW_PICTURE, ROW_SPRITES, ROW_HUD, ROW_SCALE, ROW_FULL,
    ROW_SCALER, ROW_SCANLINES, ROW_SCANSIZE, ROW_MASK, ROW_CURVE, ROW_HITBOXES, ROW_FRAMEDATA, ROW_INPUTS, VIDEO_ROWS
};
static const struct {
    const char* name;
    int bit;
    const char* key;
} cheats[CHEATS] = {
    { "VITALITY P1", HOST_CHEAT_VITAL_P1, "cheat_vitality_p1" },
    { "VITALITY P2", HOST_CHEAT_VITAL_P2, "cheat_vitality_p2" },
    { "GAUGE P1", HOST_CHEAT_GAUGE_P1, "cheat_gauge_p1" },
    { "GAUGE P2", HOST_CHEAT_GAUGE_P2, "cheat_gauge_p2" },
    { "TIME", HOST_CHEAT_TIME, "cheat_time" },
};

/* the scaling (main_sdl.c's) and the borders round a picture smaller than the window */
static const struct {
    const char* name;
    int mode, pillars;
} scales[] = {
    { "integer, pillars", 1, 1 }, { "integer, black", 1, 0 }, { "fit, pillars", 0, 1 }, { "fit, black", 0, 0 },
    { "stretch", 2, 1 },
};
enum { SCALES = sizeof scales / sizeof scales[0] };

static int scale_now(void) {
    const char* p = config_get("pillars");
    int pillars = p == NULL || strcmp(p, "off") != 0, i;
    for (i = 0; i < SCALES; i++) {
        if (scales[i].mode == scale_mode() && (scales[i].mode == 2 || scales[i].pillars == pillars)) {
            return i;
        }
    }
    return 0;
}

static void change_scale(int way) {
    int now = (scale_now() + way + SCALES) % SCALES;
    if (scales[now].mode != 2) {
        config_set("pillars", scales[now].pillars ? "on" : "off");
    }
    scale_set(scales[now].mode);
}

/* a row left out: the sound's mode but on Windows; the Dreamcast's language with no English patch there */
static int row_hidden(int a) {
#ifdef CVS2_DC
    return (a == ROW_MODE && sdl_audio_mode() < 0) || (a == ROW_LANGUAGE && !host_english_found);
#else
    return a == ROW_MODE && sdl_audio_mode() < 0;
#endif
}

/* the arcade's free play and test menu: greyed out in the Dreamcast version */
static int arcade(void) {
    return strstr(game_title(), "Arcade") != NULL;
}

static int row_off(int a) {
    return (a == ROW_FREEPLAY || a == ROW_TEST) && !arcade();
}

/* SETTINGS' and VIDEO's groups: the name over each group's first row ("" for a gap alone), or NULL */
static const char* group(int a) {
    return a == ROW_SOUND          ? "SOUND"
           : a == ROW_FREEPLAY     ? "GAME"
           : a == ROW_CHEAT_FIRST  ? "CHEATS (OFF IN NETPLAY)"
           : a == ROW_TEST || a == ROW_DONE ? ""
           : a == ROW_RENDERER     ? "DISPLAY"
           : a == ROW_SCALER       ? "RETRO FILTERS"
           : a == ROW_HITBOXES     ? "OVERLAY"
                                   : NULL;
}

/* the line each row is on: CONTROLS' keys, then DEFAULT CONTROLS; SETTINGS' rows in groups, each after a gap and its
   name. A hidden row takes no line. ROWS: the gap after the last */
static int row_line(int a) {
    int i, line = 1;
    if (a < ACTIONS) {
        return 4 + a;
    }
    if (a == ROW_DEFAULTS) {
        return 5 + ACTIONS;
    }
    for (i = a > ROWS ? ROW_RENDERER : ROW_SOUND; i <= a && i < (a > ROWS ? VIDEO_ROWS : ROWS); i++) {
        line += group(i) == NULL ? 0 : group(i)[0] != 0 ? 2 : 1;
        line += i < a && !row_hidden(i);
    }
    return line;
}

static const char* const pictures[] = { "exact", "fast", "lite+fast", "fast+half" };
enum { PICTURES = sizeof pictures / sizeof pictures[0] };

static const char* picture(void) {
    return config_get("render") != NULL ? config_get("render") : "exact";
}

/* the GPU's: its resolution and aa */
static const struct {
    const char *name, *resolution, *aa;
} gpu_pictures[] = {
    { "auto", "auto", "1" }, { "auto, aa 2x", "auto", "2" }, { "auto, aa 3x", "auto", "3" }, { "auto, aa 4x", "auto", "4" },
    { "1x, the arcade's", "1", "1" },
};
enum { GPU_PICTURES = sizeof gpu_pictures / sizeof gpu_pictures[0] };

static int gpu_picture(void) {
    const char* r = config_get("resolution") != NULL ? config_get("resolution") : "auto";
    const char* a = config_get("aa") != NULL ? config_get("aa") : "1";
    int i;
    for (i = 0; i < GPU_PICTURES; i++) {
        if (strcmp(r, gpu_pictures[i].resolution) == 0 && strcmp(a, gpu_pictures[i].aa) == 0) {
            return i;
        }
    }
    return -1;
}

static const char* const sprite_modes[] = { "sharp", "smooth", "pixel", "arcade" };
enum { SPRITE_MODES = sizeof sprite_modes / sizeof sprite_modes[0] };

static int sprites(void) {
    const char* s = config_get("sprites") != NULL ? config_get("sprites") : "sharp";
    int i;
    for (i = 0; i < SPRITE_MODES; i++) {
        if (strcmp(s, sprite_modes[i]) == 0) {
            return i;
        }
    }
    return 0;
}

static void change_sprites(int way) {
    config_set("sprites", sprite_modes[(sprites() + way + SPRITE_MODES) % SPRITE_MODES]);
#ifdef CVS2_SDL3
    view_settings();
#endif
}

static const char* const hud_modes[] = { "arcade", "smooth", "sharp" };
enum { HUD_MODES = sizeof hud_modes / sizeof hud_modes[0] };

static const char* hud(void) {
    return config_get("hud") != NULL ? config_get("hud") : "arcade";
}

static void change_hud(int way) {
    int i, now = 0;
    for (i = 0; i < HUD_MODES; i++) {
        if (strcmp(hud(), hud_modes[i]) == 0) {
            now = i;
        }
    }
    config_set("hud", hud_modes[(now + way + HUD_MODES) % HUD_MODES]);
#ifdef CVS2_SDL3
    view_settings();
#endif
}

static void change_picture(int way) {
    int i, now = -1;
#ifdef CVS2_SDL3
    if (renderer_kind() != RENDERER_SOFT) {
        now = gpu_picture();
        now = now < 0 ? 0 : (now + way + GPU_PICTURES) % GPU_PICTURES;
        config_set("resolution", gpu_pictures[now].resolution);
        config_set("aa", gpu_pictures[now].aa);
        view_settings();
        return;
    }
#endif
    for (i = 0; i < PICTURES; i++) {
        if (strcmp(picture(), pictures[i]) == 0) {
            now = i;
        }
    }
    now = now < 0 ? 0 : (now + way + PICTURES) % PICTURES;
    config_set("render", pictures[now]);
    rd_quality(pictures[now]);
}

/* free play, the arcade's, at once; unlock all, from the next game on (each game takes it as it starts); both kept
   in cvs2.cfg */
static void change_freeplay(void) {
    host_set_freeplay(!host_freeplay);
    config_set("freeplay", host_freeplay ? "on" : "off");
}

static void change_unlock(void) {
    host_unlock = !host_unlock;
    config_set("unlock", host_unlock ? "all" : "off");
}

/* the cheats (s_play.c's cheat_apply), at once, both sides, each kept in cvs2.cfg: cheat_vitality, cheat_gauge and
   cheat_time */
static void change_cheat(int bit, const char* key) {
#ifdef CVS2_NETPLAY
    if (net_on()) {
        host_cheats = 0;    /* none in a netplay session */
        return;
    }
#endif
    host_cheats ^= bit;
    config_set(key, host_cheats & bit ? "on" : "off");
}

/* the retro filters, at once, kept in cvs2.cfg as filter (off, sharp, 2xsai, xbr), and scanlines, mask and curve: how much,
   0 (off) to 100 in tens */
static void change_video(int a, int way) {
    static const char* const names[PF_SCALERS] = { "off", "sharp", "2xsai", "xbr" };
    char value[16];
    if (a == ROW_SCALER) {
        config_set("filter", names[(filter_get()->scaler + way + PF_SCALERS) % PF_SCALERS]);
    } else if (a == ROW_SCANSIZE) {
        snprintf(value, sizeof value, "%d", (filter_get()->size - 1 + way + 3) % 3 + 1);
        config_set("scanline_size", value);
    } else if (a == ROW_HITBOXES) {
        host_hitboxes = !host_hitboxes;
        config_set("hitboxes", host_hitboxes ? "on" : "off");
        return;
    } else if (a == ROW_FRAMEDATA) {
        host_framedata = !host_framedata;
        config_set("framedata", host_framedata ? "on" : "off");
        return;
    } else if (a == ROW_INPUTS) {
        host_inputs = !host_inputs;
        config_set("inputs", host_inputs ? "on" : "off");
        return;
    } else {
        int v = a == ROW_SCANLINES ? filter_get()->scanlines : a == ROW_MASK ? filter_get()->mask : filter_get()->curve;
        v = (v / 10 * 10 + way * 10 + 110) % 110;       /* 0, 10 ... 100, round */
        snprintf(value, sizeof value, "%d", v);
        config_set(a == ROW_SCANLINES ? "scanlines" : a == ROW_MASK ? "mask" : "curve", value);
    }
    filter_load();
}

/* the sound's limiter (aica.c), at once, kept in cvs2.cfg as sound_limit; off by default, the board's mix exactly */
static void change_sound(void) {
    aica_set_limit(!aica_limit());
    config_set("sound_limit", aica_limit() ? "on" : "off");
}

/* the sound's output (sdl_audio.c), at once, kept in cvs2.cfg as audio_device: the default, then each output SDL
   lists, by its name */
static const char* output(void) {
    const char* name = config_get("audio_device");
    return name != NULL && name[0] != 0 ? name : "default";
}

static void change_output(int way) {
    int n = sdl_audio_outputs(), i, now = -1;
    for (i = 0; i < n; i++) {
        if (strcmp(output(), sdl_audio_output(i)) == 0) {
            now = i;
        }
    }
    now = (now + 1 + way + n + 1) % (n + 1) - 1;    /* -1, the default */
    config_set("audio_device", sdl_audio_output(now));
    sdl_audio_use(output());
}

/* the sound's mode (sdl_audio.c), at once, kept in cvs2.cfg as audio_exclusive: exclusive (on, the default) or
   shared */
static void change_mode(void) {
    config_set("audio_exclusive", sdl_audio_mode() == AUDIO_SHARED ? "on" : "off");
    sdl_audio_mode_changed();
}

/* the sound's volume, at once, kept in cvs2.cfg as volume: 0 to 100 in steps of 5 */
static void change_volume(int way) {
    snd_save_volume((snd_volume() + 2) / 5 * 5 + way * 5);
}

#ifdef CVS2_US
/* the arcade disc, cvs2.cfg's version, from the arcade's next start: auto (the one found, GDL-0007A when both are),
   GDL-0007A or the US disc's GDL-0008 */
static const char* const discs[] = { "auto", "0007a", "0008" };

static int disc(void) {
    int v = naomi_version_parse(config_get("version"));
    return v < 0 ? NAOMI_AUTO : v;
}

static void change_disc(int way) {
    config_set("version", discs[(disc() + way + 3) % 3]);
}

/* the arcade playing, and the setting another disc for its next start */
static int disc_waiting(void) {
    return arcade() && naomi_rom_version() != NAOMI_AUTO && disc() != NAOMI_AUTO && disc() != naomi_rom_version();
}
#endif

#ifdef CVS2_DC
/* the Dreamcast's language, cvs2.cfg's language, from its next start: ja, or en with Derek Pascarella's English patch
   (port/dc/dc_eng.c: installed then from a .dcp beside the disc or the program) */
static int english_set(void) {
    const char* l = config_get("language");
    return l != NULL && strcmp(l, "en") == 0;
}

static void change_language(void) {
    config_set("language", english_set() ? "ja" : "en");
}

/* the Dreamcast playing, and the setting the other language for its next start */
static int language_waiting(void) {
    return host_english_found && !arcade() && english_set() != host_english;
}
#endif

/* a row whose change waits for a restart: its "*", and "(NEW)" while the change waits */
static int row_star(int a) {
#ifdef CVS2_DC
    if (a == ROW_LANGUAGE) {
        return 1;
    }
#endif
#ifdef CVS2_US
    if (a == ROW_DISC) {
        return 1;
    }
#endif
    (void)a;
    return 0;
}

static int row_new(int a) {
#ifdef CVS2_DC
    if (a == ROW_LANGUAGE) {
        return language_waiting();
    }
#endif
#ifdef CVS2_US
    if (a == ROW_DISC) {
        return disc_waiting();
    }
#endif
    (void)a;
    return 0;
}

static int changes_waiting(void) {
    int a;
    for (a = ROW_SOUND; a < ROWS; a++) {
        if (!row_hidden(a) && row_new(a)) {
            return 1;
        }
    }
    return 0;
}

static const char* renderer_note;

/* GPU, GL and SOFT in turn (dir 1 or -1); the GPU falls to OpenGL and OpenGL to SOFT where they can't start */
static void change_renderer(int dir) {
#ifdef CVS2_SDL3
    int want = (renderer_kind() + (dir < 0 ? 1 : 2)) % 3;
    int now = renderer_set(want);
    config_set("renderer", now == RENDERER_SOFT ? "soft" : want == RENDERER_GL ? "gl" : "gpu");
    renderer_note = now == want           ? NULL
                    : now == RENDERER_GL  ? "NO VULKAN OR D3D12"
                    : want == RENDERER_GL ? "NO OPENGL"
                                          : "NO GPU OR OPENGL";
#else
    (void)dir;
    renderer_note = "THE SDL3 BUILD'S";
#endif
}

static const char* setting(int a, char* buf, size_t size) {
    size_t i;
    if (a == ROW_RENDERER) {
        static const char* const kinds[] = { "SOFT", "GL", "GPU" };
        snprintf(buf, size, "%s%s%s", kinds[renderer_kind()], renderer_note != NULL ? "  " : "",
                 renderer_note != NULL ? renderer_note : "");
    } else if (a == ROW_SPRITES) {
        snprintf(buf, size, "%s%s", sprite_modes[sprites()], renderer_gpu() ? "" : "  (GPU ONLY)");
    } else if (a == ROW_HUD) {
        snprintf(buf, size, "%s%s", hud(), renderer_gpu() ? "" : "  (GPU ONLY)");
    } else if (a == ROW_SCALE) {
        snprintf(buf, size, "%s", scales[scale_now()].name);
    } else if (a == ROW_FULL) {
        static const char* const kinds[] = { "OFF", "DESKTOP", "EXCLUSIVE" };
        snprintf(buf, size, "%s", kinds[fullscreen_kind()]);
    } else if (a == ROW_FREEPLAY) {
        snprintf(buf, size, "%s", host_freeplay ? "ON" : "OFF");
    } else if (a == ROW_UNLOCK) {
        snprintf(buf, size, "%s", host_unlock ? "ON" : "OFF");
    } else if (a == ROW_SCALER) {
        static const char* const names[PF_SCALERS] = { "OFF", "SHARP BILINEAR", "2XSAI", "XBR" };
        snprintf(buf, size, "%s", names[filter_get()->scaler]);
    } else if (a == ROW_SCANSIZE) {
        snprintf(buf, size, "%dX", filter_get()->size);
    } else if (a == ROW_SCANLINES || a == ROW_MASK || a == ROW_CURVE) {
        int v = a == ROW_SCANLINES ? filter_get()->scanlines : a == ROW_MASK ? filter_get()->mask : filter_get()->curve;
        if (v > 0) {
            snprintf(buf, size, "%d%%", v);
        } else {
            snprintf(buf, size, "OFF");
        }
    } else if (a == ROW_HITBOXES) {
        snprintf(buf, size, "%s", host_hitboxes ? "ON" : "OFF");
    } else if (a == ROW_FRAMEDATA) {
        snprintf(buf, size, "%s", host_framedata ? "ON" : "OFF");
    } else if (a == ROW_INPUTS) {
        snprintf(buf, size, "%s", host_inputs ? "ON" : "OFF");
    } else if (a >= ROW_CHEAT_FIRST && a < ROW_TEST) {
        snprintf(buf, size, "%s", host_cheats & cheats[a - ROW_CHEAT_FIRST].bit ? "ON" : "OFF");
    } else if (a == ROW_SOUND) {
        snprintf(buf, size, "%s", aica_limit() ? "ON" : "OFF");
    } else if (a == ROW_OUTPUT) {
        /* N/A: not there or didn't open, the default playing; cut to the screen's width */
        size_t fit = (size_t)((dst_w - LEFT - LEFT / 2) / CW - 14 - 4);
        snprintf(buf, size, "%s%s", sdl_audio_on_default() ? "N/A: " : "", output());
        if (fit >= 3 && fit < size && strlen(buf) > fit) {
            strcpy(buf + fit - 2, "..");
        }
    } else if (a == ROW_MODE) {
        static const char* const modes[] = { "SHARED", "EXCLUSIVE", "SHARED (exclusive refused)" };
        snprintf(buf, size, "%s", modes[sdl_audio_mode()]);
    } else if (a == ROW_VOLUME) {
        snprintf(buf, size, "%d%s", snd_volume(), snd_volume() == 0 ? "  (OFF)" : "");
#ifdef CVS2_DC
    } else if (a == ROW_LANGUAGE) {
        snprintf(buf, size, "%s", english_set() ? "ENGLISH" : "JAPANESE");
#endif
#ifdef CVS2_US
    } else if (a == ROW_DISC) {
        snprintf(buf, size, "%s", disc() == NAOMI_AUTO ? "AUTO" : naomi_version_name(disc()));
#endif
    } else if (renderer_kind() != RENDERER_SOFT) {
        /* OpenGL: the resolution, not the aa */
        int i = gpu_picture(), w = 0, h = 0;
        int aa_off = renderer_kind() == RENDERER_GL && i >= 0 && strcmp(gpu_pictures[i].aa, "1") != 0;
#ifdef CVS2_SDL3
        view_drawn(&w, &h);
#endif
        snprintf(buf, size, "%s: %d by %d%s", i >= 0 ? gpu_pictures[i].name : "cvs2.cfg's", w, h,
                 aa_off ? "  (AA GPU ONLY)" : "");
    } else {
        snprintf(buf, size, "%s", picture());
    }
    for (i = 0; buf[i] != 0; i++) {
        buf[i] = buf[i] >= 'a' && buf[i] <= 'z' ? buf[i] - 'a' + 'A' : buf[i];
    }
    return buf;
}

static int open_, page, player, row, waiting;
static int ask;             /* MENU_ASK_*, for main_sdl.c */
static int nav_axis[2];     /* so a push moves once */

int menu_active(void) {
    return open_;
}

#ifdef CVS2_NETPLAY
void menu_open_join(const char* code) {
    open_ = 1, page = PAGE_NETPLAY, player = 0, row = 0, waiting = 0;
    netmenu_open_code(code);
}
#endif

/* a controller's buttons by their usual letters */
static const char* shown(const BINDING* b, char* buf, size_t size) {
    static const char* const buttons[SDL_GAMEPAD_BUTTON_COUNT] = {
        "A", "B", "X", "Y", "BACK", "GUIDE", "START", "L STICK", "R STICK", "LB", "RB",
        "D-UP", "D-DOWN", "D-LEFT", "D-RIGHT",
    };
    static const char* const axes[SDL_GAMEPAD_AXIS_COUNT][2] = {
        { "STICK LEFT", "STICK RIGHT" }, { "STICK UP", "STICK DOWN" },
        { "R STICK LEFT", "R STICK RIGHT" }, { "R STICK UP", "R STICK DOWN" }, { "LT", "LT" }, { "RT", "RT" },
    };
    if (b->type == BIND_KEY) {
        snprintf(buf, size, "%s", SDL_GetScancodeName(b->code));
    } else if (b->type == BIND_BUTTON && b->code < SDL_GAMEPAD_BUTTON_COUNT && buttons[b->code] != NULL) {
        snprintf(buf, size, "PAD %s", buttons[b->code]);
    } else if (b->type == BIND_AXIS && b->code < SDL_GAMEPAD_AXIS_COUNT) {
        snprintf(buf, size, "PAD %s", axes[b->code][b->dir > 0]);
    } else {
        binding_name(b, buf, size);
    }
    return buf;
}

static const char* row_name(int a) {
    if (a >= ROW_CHEAT_FIRST && a < ROW_TEST) {
        return cheats[a - ROW_CHEAT_FIRST].name;
    }
    switch (a) {
    case ROW_SCALER: return "SCALER";
    case ROW_SCANLINES: return "SCANLINES";
    case ROW_SCANSIZE: return "SCANLINE SIZE";
    case ROW_MASK: return "PHOSPHOR MASK";
    case ROW_CURVE: return "CURVED SCREEN";
    case ROW_HITBOXES: return "SHOW HITBOXES";
    case ROW_FRAMEDATA: return "SHOW FRAME DATA";
    case ROW_INPUTS: return "SHOW INPUTS";
    default: break;
    }
    switch (a) {
    case ROW_RENDERER: return "RENDERER";
    case ROW_PICTURE: return "PICTURE";
    case ROW_SPRITES: return "SPRITES";
    case ROW_HUD: return "HUD";
    case ROW_SCALE: return "SCALE";
    case ROW_FULL: return "FULL SCREEN";
    case ROW_SOUND: return "LIMIT";
    case ROW_OUTPUT: return "OUTPUT";
    case ROW_MODE: return "MODE";
    case ROW_VOLUME: return "VOLUME";
    case ROW_FREEPLAY: return "FREE PLAY";
    case ROW_UNLOCK: return "UNLOCK ALL";
#ifdef CVS2_DC
    case ROW_LANGUAGE: return "DC LANGUAGE*";
#endif
#ifdef CVS2_US
    case ROW_DISC: return "ARCADE DISC*";
#endif
    case ROW_TEST: return "TEST MENU";
    case ROW_RESTART: return changes_waiting() ? "RESTART TO TAKE THE CHANGES" : "RESTART THE GAME";
    case ROW_DONE: return "DONE";
    default: return "EXIT THE GAME";
    }
}

void menu_draw(uint32_t* frame, int w, int h) {
    char line[200], one[60];
    SDL_Gamepad* pad = input_pad(player);
    int i, a, n, star = 0;
    dst = frame, dst_w = w, dst_h = h;
    n = (row_line(ROWS) > row_line(VIDEO_ROWS) ? row_line(ROWS) : row_line(VIDEO_ROWS)) + 3;     /* the last line, the help's second, after the footnote: the same on every tab */
    line_h = TOP + n * CH + 7 * SCALE <= h ? CH : (h - TOP - 7 * SCALE) / n;
    for (i = 0; i < w * h; i++) {
        frame[i] = 0xFF000000u | ((frame[i] >> 4) & 0x0F0F0Fu);     /* a sixteenth, so the menu reads over anything */
    }
    draw_text(0, 0, "CONTROLS", page == PAGE_CONTROLS ? WHITE : HEAD);
    draw_text(10, 0, "SETTINGS", page == PAGE_SETTINGS ? WHITE : HEAD);
    draw_text(20, 0, "VIDEO", page == PAGE_VIDEO ? WHITE : HEAD);
    draw_text(35, 1, "TAB/LB/RB PAGE", GREY);
#ifdef CVS2_NETPLAY
    draw_text(28, 0, "NETPLAY", page == PAGE_NETPLAY ? WHITE : HEAD);
    if (page == PAGE_NETPLAY) {
        netmenu_draw(frame, w, h, line_h, n);
        return;
    }
#endif
    if (page == PAGE_SETTINGS || page == PAGE_VIDEO) {
        int video = page == PAGE_VIDEO, col = video ? 16 : 14;
        for (a = video ? ROW_RENDERER : ROW_SOUND; a < (video ? VIDEO_ROWS : ROWS); a++) {
            uint32_t color = row_off(a) ? GREY : a == row ? YELLOW : WHITE;
            if (group(a) != NULL) {
                draw_text(0, row_line(a) - 1, group(a), HEAD);
            }
            if (row_hidden(a)) {
                continue;
            }
            star |= row_star(a);
            draw_text(1, row_line(a), row_name(a), color);     /* under its group's name */
            if (a == ROW_TEST) {
                draw_text(col, row_line(a), row_off(a) ? "F2  (ARCADE ONLY)" : "F2", color);
            } else if (a == ROW_FREEPLAY && row_off(a)) {
                draw_text(col, row_line(a), "ARCADE ONLY", color);
            } else if (a < ROW_TEST || a > ROWS) {
                snprintf(line, sizeof line, "< %s >%s", setting(a, one, sizeof one), row_new(a) ? "  (NEW)" : "");
                draw_text(col, row_line(a), line, color);
            }
        }
        if (star) {
            draw_text(0, n - 2, "* NEEDS A RESTART", GREY);
        }
        draw_text(0, n - 1, "UP/DOWN CHOOSE   LEFT/RIGHT CHANGE", GREY);
        draw_text(0, n, "ENTER/A SELECT   ESC/B DONE", GREY);
        return;
    }
    snprintf(line, sizeof line, "< PLAYER %d >", player + 1);
    draw_text(0, 2, line, WHITE);
    draw_text(13, 2, pad != NULL ? SDL_GetGamepadName(pad) : "NO CONTROLLER", GREY);
    for (a = 0; a < ACTIONS; a++) {
        uint32_t color = a == row ? YELLOW : WHITE;
        draw_text(0, row_line(a), labels[a], color);
        if (waiting && a == row) {
            draw_text(13, row_line(a), "PRESS A KEY OR BUTTON (ESC: NO CHANGE)", YELLOW);
            continue;
        }
        n = 0;
        line[0] = 0;
        for (i = 0; i < MAX_BINDINGS && bindings[player][a][i].type != BIND_NONE; i++) {
            n += snprintf(line + n, sizeof line - n, "%s%s", i > 0 ? ", " : "",
                          shown(&bindings[player][a][i], one, sizeof one));
        }
        draw_text(13, row_line(a), n > 0 ? line : "-", color);
    }
    draw_text(0, row_line(ROW_DEFAULTS), "DEFAULT CONTROLS", row == ROW_DEFAULTS ? YELLOW : WHITE);
    n = row_line(ROWS) + 3;
    draw_text(0, n - 1, "UP/DOWN CHOOSE   LEFT/RIGHT PLAYER", GREY);
    draw_text(0, n, "ENTER/A SET   DEL/X DEFAULT   ESC/B DONE", GREY);
}

static void close_menu(void) {
    open_ = 0;
    input_save(0);
    input_save(1);
}

static void take(const BINDING* b) {
    input_set(player, row, b);
    waiting = 0;
}

/* the next tab (way 1) or the one before (-1), at its first row */
static void turn_page(int way) {
    page = (page + way + PAGES) % PAGES;
    row = page == PAGE_SETTINGS ? ROW_SOUND : page == PAGE_VIDEO ? ROW_RENDERER : 0;
#ifdef CVS2_NETPLAY
    if (page == PAGE_NETPLAY) {
        netmenu_open();
    }
#endif
}

/* Tab or the right shoulder button, or Shift+Tab or the left one back */
static int page_way(const SDL_Event* e) {
    if (e->type == SDL_EVENT_KEY_DOWN && key_scancode(e) == SDL_SCANCODE_TAB && !e->key.repeat) {
        return key_shift(e) ? -1 : 1;
    }
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        return e->gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER    ? -1
               : e->gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ? 1
                                                                        : 0;
    }
    return 0;
}

#ifdef CVS2_NETPLAY
/* Escape, F1 or B: the menu closes */
static int closing(const SDL_Event* e) {
    if (e->type == SDL_EVENT_KEY_DOWN) {
        return (key_scancode(e) == SDL_SCANCODE_ESCAPE || key_scancode(e) == SDL_SCANCODE_F1) && !e->key.repeat;
    }
    return e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e->gbutton.button == SDL_GAMEPAD_BUTTON_EAST;
}
#endif

/* up or down a row on this page, round, past the rows that are hidden or off */
static void move(int way) {
    int first = page == PAGE_CONTROLS ? 0 : page == PAGE_VIDEO ? ROW_RENDERER : ROW_SOUND;
    int count = page == PAGE_CONTROLS ? ROW_DEFAULTS + 1
                : page == PAGE_VIDEO  ? VIDEO_ROWS - ROW_RENDERER
                                      : ROWS - ROW_SOUND;
    do {
        row = first + (row - first + way + count) % count;
    } while (row_hidden(row) || row_off(row));
}

int menu_take_ask(void) {
    int a = ask;
    ask = MENU_ASK_NONE;
    return a;
}

static void act(int up, int down, int left, int right, int enter, int reset, int back) {
    int a;
    if (up || down) {
        move(up ? -1 : 1);
    } else if (back) {
        close_menu();
    } else if (page == PAGE_CONTROLS) {
        if (left || right) {
            player ^= 1;
        } else if (enter && row == ROW_DEFAULTS) {
            for (a = 0; a < ACTIONS; a++) {
                input_defaults(player, a);
            }
        } else if (enter) {
            waiting = 1;
        } else if (reset && row < ACTIONS) {
            input_defaults(player, row);
        }
    } else if ((left || right || enter) && row == ROW_UNLOCK) {
        change_unlock();
    } else if ((left || right || enter) && row >= ROW_SCALER && row < VIDEO_ROWS) {
        change_video(row, left ? -1 : 1);
    } else if ((left || right || enter) && row >= ROW_CHEAT_FIRST && row < ROW_TEST) {
        change_cheat(cheats[row - ROW_CHEAT_FIRST].bit, cheats[row - ROW_CHEAT_FIRST].key);
    } else if (enter && row == ROW_TEST) {
        close_menu();
        ask = MENU_ASK_TEST;
    } else if (enter && row == ROW_RESTART) {
        close_menu();
        ask = MENU_ASK_RESTART;
    } else if ((left || right) && row == ROW_PICTURE) {
        change_picture(right ? 1 : -1);
    } else if ((left || right || enter) && row == ROW_SPRITES) {
        change_sprites(left ? -1 : 1);
    } else if ((left || right || enter) && row == ROW_HUD) {
        change_hud(left ? -1 : 1);
    } else if ((left || right || enter) && row == ROW_SCALE) {
        change_scale(left ? -1 : 1);
    } else if ((left || right || enter) && row == ROW_FULL) {
        fullscreen_set((fullscreen_kind() + (left ? 2 : 1)) % 3);     /* off, desktop, exclusive */
    } else if ((left || right || enter) && row == ROW_FREEPLAY) {
        change_freeplay();
    } else if ((left || right || enter) && row == ROW_SOUND) {
        change_sound();
    } else if ((left || right || enter) && row == ROW_OUTPUT) {
        change_output(left ? -1 : 1);
    } else if ((left || right || enter) && row == ROW_MODE) {
        change_mode();
    } else if ((left || right || reset) && row == ROW_VOLUME) {
        if (reset) {
            snd_save_volume(100);
        } else {
            change_volume(left ? -1 : 1);
        }
#ifdef CVS2_DC
    } else if ((left || right || enter) && row == ROW_LANGUAGE) {
        change_language();
#endif
#ifdef CVS2_US
    } else if ((left || right || enter) && row == ROW_DISC) {
        change_disc(left ? -1 : 1);
#endif
    } else if ((left || right || enter) && row == ROW_RENDERER) {
        change_renderer(left ? -1 : 1);
    } else if (enter && row == ROW_PICTURE) {
        change_picture(1);
    } else if (enter && row == ROW_DONE) {
        close_menu();
    } else if (enter && row == ROW_EXIT) {
        SDL_Event quit = { SDL_EVENT_QUIT };
        close_menu();
        SDL_PushEvent(&quit);
    }
}

/* 1 when it took the event */
int menu_event(const SDL_Event* e) {
    if (!open_) {
        int pl;
        if (e->type == SDL_EVENT_KEY_DOWN && key_scancode(e) == SDL_SCANCODE_F1 && !e->key.repeat) {
            open_ = 1, page = PAGE_CONTROLS, player = 0, row = 0, waiting = 0;
            return 1;
        }
        if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && (pl = input_pad_player(e->gbutton.which)) >= 0 &&
            input_menu_combo(pl)) {
            open_ = 1, page = PAGE_CONTROLS, player = pl, row = 0, waiting = 0;
            return 1;
        }
        return 0;
    }
#ifdef CVS2_NETPLAY
    /* the tab takes all but the page keys and the close, and those too while a code is put together on a pad */
    if (page == PAGE_NETPLAY && (netmenu_editing() || (page_way(e) == 0 && !closing(e)))) {
        return netmenu_event(e);
    }
#endif
    if (waiting) {
        BINDING b = { BIND_NONE, 0, 0 };
        if (e->type == SDL_EVENT_KEY_DOWN && !e->key.repeat) {
            if (key_scancode(e) == SDL_SCANCODE_ESCAPE) {
                waiting = 0;
                return 1;
            }
            b.type = BIND_KEY, b.code = key_scancode(e);
        } else if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
            b.type = BIND_BUTTON, b.code = e->gbutton.button;
        } else if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (e->gaxis.value > 24000 || e->gaxis.value < -24000)) {
            b.type = BIND_AXIS, b.code = e->gaxis.axis, b.dir = e->gaxis.value < 0 ? -1 : 1;
        }
        if (b.type != BIND_NONE) {
            take(&b);
        }
        return e->type != SDL_EVENT_QUIT;
    }
    if (page_way(e) != 0) {
        turn_page(page_way(e));
    } else if (e->type == SDL_EVENT_KEY_DOWN) {
        SDL_Scancode k = key_scancode(e);
        act(k == SDL_SCANCODE_UP, k == SDL_SCANCODE_DOWN, k == SDL_SCANCODE_LEFT, k == SDL_SCANCODE_RIGHT,
            (k == SDL_SCANCODE_RETURN || k == SDL_SCANCODE_KP_ENTER) && !e->key.repeat,
            k == SDL_SCANCODE_DELETE || k == SDL_SCANCODE_BACKSPACE,
            (k == SDL_SCANCODE_ESCAPE || k == SDL_SCANCODE_F1) && !e->key.repeat);
    } else if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        int b = e->gbutton.button;
        act(b == SDL_GAMEPAD_BUTTON_DPAD_UP, b == SDL_GAMEPAD_BUTTON_DPAD_DOWN,
            b == SDL_GAMEPAD_BUTTON_DPAD_LEFT, b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT, b == SDL_GAMEPAD_BUTTON_SOUTH,
            b == SDL_GAMEPAD_BUTTON_WEST, b == SDL_GAMEPAD_BUTTON_EAST);
    } else if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION &&
               (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX || e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY)) {
        int way = e->gaxis.value > 24000 ? 1 : e->gaxis.value < -24000 ? -1 : 0;
        int* last = &nav_axis[e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY];
        if (way != *last && way != 0) {
            int y = e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY;
            act(y && way < 0, y && way > 0, !y && way < 0, !y && way > 0, 0, 0, 0);
        }
        *last = way;
    }
    return e->type != SDL_EVENT_QUIT;
}
