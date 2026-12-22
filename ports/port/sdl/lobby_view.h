/*
 * lobby_view.h  The online lobby's screens (lobby_view.c), drawn into a 640 by 480 frame and worked with a stick and
 * two buttons, so they do for a PC's menu and for a cabinet
 */

#ifndef LOBBY_VIEW_H
#define LOBBY_VIEW_H

#include <stdint.h>

void lobby_view_open(void);
void lobby_view_draw(uint32_t* frame, int w, int h, double now_ms);
int lobby_view_act(int up, int down, int left, int right, int ok, int back);     /* 0: the player left the lobby's screens */
/* while a match connects and the relay is off (lobby_meet_asks): play directly, or don't. act's 0: they won't */
void lobby_view_ask_draw(uint32_t* frame, int w, int h);
int lobby_view_ask_act(int move, int ok, int back);
int lobby_view_typing(void);                /* a private lobby's code is being put in: keys go to lobby_view_type */
void lobby_view_type(int c);                /* a letter, or 8 to take one back */
int lobby_view_moves(void);                 /* its combo is: the players' own buttons go to lobby_view_move */
void lobby_view_move(uint32_t pressed);     /* JVS_* bits just pressed; START takes one back */
const char* lobby_view_copy(void);          /* the private lobby's code and combo, to paste in a chat (UTF-8) */
void lobby_view_paste(const char* text);    /* either of those, from a chat: ready to join */
int lobby_view_point(int x, int y);         /* a mouse there: the row under it chosen; 1 when there's one */

#endif
