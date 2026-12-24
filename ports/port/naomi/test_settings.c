/*
 * test_settings.c  The test menu's GAME CONFIGRATION settings one at a time, outside the menu (the MiSTer's OSD):
 * read from the game's settings in the EEPROM and saved as the menu's SAVE & EXIT saves them
 */

#include <string.h>

#include "system.h"
#include "naomi_host.h"
#include "test_settings.h"

static const int maxes[TS_COUNT] = { 7, 3, 3, 4, 1, 1, 1, 1, 1, 1, 2 };
static SYS_SET taken;       /* the settings the game started with */
static int have_taken;

/* the game's settings, once it has read them */
static SYS_SET* game_set(void) {
    return host_user_eeprom();
}

static Sint8* field(SYS_SET* s, int which) {
    switch (which) {
    case TS_DIFFICULTY:
        return &s->difficulty;
    case TS_DAMAGE:
        return &s->damage_level;
    case TS_TIMER:
        return &s->time_speed;
    case TS_SPEED:
        return &s->game_speed;
    case TS_CONTINUE:
        return &s->cont_enable;
    case TS_JOIN:
        return &s->no_challenge_flag;
    case TS_EVENT:
        return &s->event_flag;
    case TS_SOUND:
        return &s->stereo;
    case TS_DEMO:
        return &s->demo_sound_half;
    default:
        return &s->battle_type;
    }
}

/* cvs2.cfg's match type, or the test menu's when that isn't set */
static int battle(const SYS_SET* s) {
    int m = config_match_type();
    return m >= 0 ? m : s->pass_lv != 0 ? s->battle_type : 0;
}

int test_setting(int which) {
    SYS_SET* s = game_set();
    if (which == TS_FREEPLAY) {
        return host_freeplay;
    }
    if (s == NULL || which < 0 || which >= TS_COUNT) {
        return 0;
    }
    if (which == TS_BATTLE) {
        return battle(s);
    }
    return *field(s, which);
}

int test_setting_max(int which) {
    return which >= 0 && which < TS_COUNT ? maxes[which] : 0;
}

static SYS_SET* ready(void) {
    SYS_SET* s = game_set();
    if (s != NULL && !have_taken) {
        taken = *s;
        have_taken = 1;
    }
    return s;
}

int test_setting_set(int which, int value) {
    SYS_SET* s = ready();
    int max = test_setting_max(which);
    if (s == NULL || which < 0 || which >= TS_COUNT || max < 0) {
        return 0;
    }
    value = value < 0 ? max : value > max ? 0 : value;
    if (which == TS_FREEPLAY) {
        host_set_freeplay(value);
        config_set("freeplay", value ? "on" : "off");
        return 1;
    }
    if (which == TS_BATTLE) {
        config_set("match_type", host_match_names[value]);
        return 1;
    }
    *field(s, which) = (Sint8)value;
    if (s->event_flag) {
        s->cont_enable = 0;     /* as the menu: no continues in an event */
    }
    nlaUpdateUserEEPROM();
    return 1;
}

int test_setting_defaults(void) {
    SYS_SET* s = ready();
    if (s == NULL) {
        return 0;
    }
    /* the game's own for every country (system.c's sys_set_tbl), but a harder start in Korea */
    s->stereo = 1;
    s->demo_sound_half = 0;
    s->cont_enable = 1;
    s->difficulty = s->country == 3 ? 3 : 1;
    s->damage_level = 1;
    s->time_speed = 1;
    s->game_speed = 2;
    s->event_flag = 0;
    s->no_challenge_flag = 0;
    nlaUpdateUserEEPROM();
    host_set_freeplay(0);
    config_set("freeplay", "off");
    config_set("match_type", "ratio");
    return 1;
}

int test_match_waiting(void) {
    SYS_SET* s = game_set();
    return s != NULL && battle(s) != (host_match_type >= 0 ? host_match_type : s->pass_lv != 0 ? s->battle_type : 0);
}

int test_settings_waiting(void) {
    SYS_SET* s = game_set();
    int i;
    if (test_match_waiting()) {
        return 1;
    }
    if (!have_taken || s == NULL) {
        return 0;
    }
    for (i = 0; i < TS_COUNT; i++) {
        if (i != TS_FREEPLAY && i != TS_BATTLE && *field(s, i) != *field(&taken, i)) {
            return 1;
        }
    }
    return 0;
}

void test_settings_started(void) {
    have_taken = 0;
}
