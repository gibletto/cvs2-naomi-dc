/*
 * net_opts.h  Netplay's settings as the players' screens show and change them (net_opts.c)
 */

#ifndef NET_OPTS_H
#define NET_OPTS_H

#include <stdint.h>

int net_opt_delay_only(void);           /* net_mode = delay: no rollback */
const char* net_opt_mode(void);
void net_opt_mode_turn(void);
const char* net_opt_delay(void);        /* net_delay */
void net_opt_delay_turn(int way);
const char* net_opt_mode_help(void);    /* one line on the value chosen */
const char* net_opt_delay_help(void);
enum { STATS_NONE, STATS_NAMES, STATS_PING, STATS_ALL };
int net_opt_stats(void);                /* net_stats: what a match shows, each with the ones before it; ALL adds the
                                           rollback and delay */
const char* net_opt_stats_name(void);
void net_opt_stats_turn(int way);
int net_opt_challenges(void);           /* net_challenges: idle players in the lobby may ask for a match */
void net_opt_challenges_turn(void);
int net_opt_direct(void);               /* net_direct: the lobby's matches without its relay, when the other player
                                           chose that too */
void net_opt_direct_turn(void);
uint32_t net_ping_color(int ms);        /* green, yellow or red */

#endif
