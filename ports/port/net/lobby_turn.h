/*
 * lobby_turn.h  Both players' packets through a TURN service near each of them (lobby_turn.c): each has an address there,
 * and sees only the other's. Used as lobby_relay.h is, when the lobby gives a login for one instead of a ticket.
 */

#ifndef LOBBY_TURN_H
#define LOBBY_TURN_H

#include <stdint.h>

#include "gekkonet.h"

#define TWAY_LOGIN 384          /* "USER PASSWORD", with its 0 */

/* inner's packets through the service at "ip:port", which is then the other side's address; NULL when it's no good */
GekkoNetAdapter* tway_wrap(GekkoNetAdapter* inner, const char* server, const char* login);
int tway_tick(double now_ms);               /* often: 1 when this side has its address, 0 not yet, -1 when it won't get one */
void tway_place(uint32_t* ip, uint16_t* port);      /* what the game sees as the other side */
void tway_own(uint32_t* ip, uint16_t* port);        /* this side's address there, for the other side */
void tway_peer(uint32_t ip, uint16_t port);         /* the other side's */
/* The service ends a connection when the login it began with runs out. A newer login begins another beside it; the two
   players tell each other where theirs is, and move over once both can be heard there */
void tway_login(const char* user, const char* pass);
int tway_wants(void);           /* the other player has a newer one, so this side needs one now */
int tway_moves(void);           /* how often it has moved over */
void tway_close(void);
int tway_works(void);           /* 0 once it has failed here, till the program ends: the lobby's relay does instead */

#endif
