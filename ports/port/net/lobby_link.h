/*
 * lobby_link.h  A connection to the lobby's server (lobby_link.c): short lines of text both ways, over a WebSocket, on
 * threads of its own so the game never waits for it
 */

#ifndef LOBBY_LINK_H
#define LOBBY_LINK_H

#include <stdio.h>

#define LINK_LINE 512       /* a line's most, with its 0 */

typedef struct LINK LINK;
enum { LINK_OPENING, LINK_OPEN, LINK_OVER };

/* server: https://NAME[:PORT], or http:// for one on this machine; token: this device's, or NULL. NULL when the
   address is no good */
LINK* link_open(const char* server, const char* path, const char* token);
int link_state(LINK* l);                    /* LINK_*: OVER once its last line is read */
int link_status(LINK* l);                   /* OVER: the server's answer when it refused (401, 403...), else 0 */
const char* link_why(LINK* l);              /* OVER: its words, or what went wrong */
int link_read(LINK* l, char line[LINK_LINE]);       /* the next line: 1, or 0 when there's none yet */
void link_say(LINK* l, const char* line);
void link_wipe(void* p, size_t n);          /* a secret cleared from memory: a crash report holds each thread's stack */
FILE* link_secret_file(const char* path);   /* to write, for this user only; NULL when it can't be */
void link_close(LINK* l);                   /* ended, and l gone; NULL is fine */

#endif
