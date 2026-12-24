/*
 * net_opts.c  Netplay's settings as the players' screens show and change them (net_opts.h): cvs2.cfg's net_mode,
 * net_delay and net_stats
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "naomi_host.h"
#include "net_opts.h"
#include "../sdl/menu_words.h"

static const char* const delays[] = { "auto", "auto_delay", "auto_rollback", "0", "1", "2", "3", "4", "5", "6" };
enum { DELAYS = sizeof delays / sizeof delays[0] };

int net_opt_delay_only(void) {
    return config_get("net_mode") != NULL && strcmp(config_get("net_mode"), "delay") == 0;
}

const char* net_opt_mode(void) {
    return net_opt_delay_only() ? "DELAY" : "ROLLBACK";
}

void net_opt_mode_turn(void) {
    config_set("net_mode", net_opt_delay_only() ? "rollback" : "delay");
}

const char* net_opt_mode_help(void) {
    return net_opt_delay_only() ? "FOR A WIRED LAN. BOTH PLAYERS GET IT" : "BEST FOR ONLINE PLAY";
}

static int delay_now(void) {
    const char* d = config_get("net_delay");
    int i;
    for (i = 0; d != NULL && i < DELAYS; i++) {
        if (strcmp(d, delays[i]) == 0) {
            return i;
        }
    }
    return 0;
}

const char* net_opt_delay(void) {
    int d = delay_now();
    return d == 0 ? "AUTO" : d == 1 ? "AUTO (PREFER DELAY)" : d == 2 ? "AUTO (PREFER ROLLBACK)" : delays[d];
}

void net_opt_delay_turn(int way) {
    config_set("net_delay", delays[(delay_now() + way + DELAYS) % DELAYS]);
}

const char* net_opt_delay_help(void) {
    static char text[96];
    int d = delay_now();
    if (net_opt_delay_only()) {
        return "BOTH PLAYERS GET THE LONGER DELAY";
    }
    snprintf(text, sizeof text, tr("ALWAYS %s FRAMES (ABOUT %d MS)"), delays[d], d > 2 ? atoi(delays[d]) * 17 : 0);
    return d == 0   ? "SET FROM THE PING BEFORE EACH ROUND"
           : d == 1 ? "MORE DELAY, FEWER CORRECTIONS"
           : d == 2 ? "LESS DELAY, MORE CORRECTIONS"
                    : text;
}

static const char* const stats[] = { "off", "names", "ping", "all" };
enum { STATS = sizeof stats / sizeof stats[0] };

int net_opt_stats(void) {
    const char* set = config_get("net_stats");
    int i;
    for (i = 0; set != NULL && i < STATS; i++) {
        if (strcmp(set, stats[i]) == 0) {
            return i;
        }
    }
    return STATS_ALL;
}

const char* net_opt_stats_name(void) {
    static const char* const names[STATS] = { "NONE", "NAMES", "NAMES AND PING", "ALL" };
    return names[net_opt_stats()];
}

void net_opt_stats_turn(int way) {
    config_set("net_stats", stats[(net_opt_stats() + STATS + way) % STATS]);
}

int net_opt_challenges(void) {
    return config_get("net_challenges") == NULL || strcmp(config_get("net_challenges"), "off") != 0;
}

void net_opt_challenges_turn(void) {
    config_set("net_challenges", net_opt_challenges() ? "off" : "on");
}

int net_opt_direct(void) {
    return config_get("net_direct") != NULL && strcmp(config_get("net_direct"), "on") == 0;
}

void net_opt_direct_turn(void) {
    config_set("net_direct", net_opt_direct() ? "off" : "on");
}

uint32_t net_ping_color(int ms) {
    return ms <= 60 ? 0xFF87E05Fu : ms <= 120 ? 0xFFFFE040u : 0xFFFF7060u;
}
