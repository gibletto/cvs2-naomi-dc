/*
 * lobby_relay.h  Both players' packets through the lobby's relay (lobby_relay.c), so neither sees the other's address.
 * It knows nothing of the game: its packets go in and come out as they were, up to LANE_MOST bytes.
 *
 * Every packet starts "DL" and a type:
 *   HELLO  to the relay    version, this side's ticket (41), zeros to 48 bytes
 *   PROVE  from the relay  8 bytes to send back, which shows this address is really ours
 *   PROOF  to the relay    those 8 bytes and a zero
 *   READY  from the relay  packets pass from now on
 *   DATA   both ways       the game's bytes
 *   BYE    both ways       over
 *   AGAIN  from the relay  it doesn't know this address (it changed, or was quiet too long): HELLO again
 *   KEEP   to the relay    a zero: still here
 */

#ifndef LOBBY_RELAY_H
#define LOBBY_RELAY_H

#include <stdint.h>

#include "gekkonet.h"

#define LANE_TICKET 82          /* a ticket's letters: 41 bytes in hex */
#define LANE_MOST 1197          /* the relay takes no packet larger than 1200 */

/* inner's packets through the relay at "ip:port", which is then the other side's address; packets from anywhere else
   are dropped. NULL when the address or the ticket is no good */
GekkoNetAdapter* lane_wrap(GekkoNetAdapter* inner, const char* relay, const char* ticket);
int lane_tick(double now_ms);               /* often: 1 when let in, 0 not yet, -1 when the relay won't or doesn't answer */
void lane_place(uint32_t* ip, uint16_t* port);
void lane_close(void);

#endif
