/*
 * netmenu_sdl.h  Netplay's screens (netmenu_sdl.c): its tab in the F1 menu, the screen while connecting, and why a
 * session ended
 */

#ifndef NETMENU_SDL_H
#define NETMENU_SDL_H

#include <stdint.h>

#include "sdl_front.h"

void netmenu_open(void);                    /* the tab shown: its first row, a code on the clipboard taken */
void netmenu_open_code(const char* code);   /* the tab, with a code to join filled in */
int netmenu_editing(void);                  /* a code put together on a pad: its B, Escape and page keys are the field's */
int netmenu_event(const SDL_Event* e);      /* the tab's: 1 when it took the event */
void netmenu_top(void);                     /* the top row chosen */
int menu_news_take(void);                   /* menu_sdl.c: up from the top row, to a newer release's news: 1 if there */
int menu_news_chosen(void);                 /* its news chosen */
void netmenu_mouse(int click, int line, int col);   /* the mouse on the tab: its button (0 a move), the line and column under it */
enum { LOBBY_FROM_TAB, LOBBY_FROM_GAME, LOBBY_FROM_MENU };
/* the online lobby; from: where leaving it goes (from the tab, to the game while hosting) */
void netmenu_open_lobby(int from);
void netmenu_close(void);                   /* a match begins: none of its screens stay */
int netmenu_in_lobby(void);                 /* its screens are up: they take every key */
int netmenu_left(void);                     /* 1 once: the lobby was left for the game, so the menu closes */
void netmenu_lobby_mouse(int click, int x, int y);
void netmenu_draw(uint32_t* frame, int w, int h, int line_h, int foot);     /* under the menu's tab bar */
void netmenu_lobby_draw(uint32_t* frame, int w, int h);
int netmenu_lobby_event(const SDL_Event* e);   /* 0: the player gave up */
void netmenu_said_draw(uint32_t* frame, int w, int h, const char* text, int back);
int netmenu_said_event(const SDL_Event* e);    /* 1: read */

/* netplay.c: a session to begin, --host PORT or --join VALUE, or the lobby's match (flag NULL) */
void net_ask(const char* flag, const char* value);
int net_waited(void);                           /* the lobby's match has been connecting for a while */

#endif
