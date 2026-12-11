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
void netmenu_draw(uint32_t* frame, int w, int h, int line_h, int foot);     /* under the menu's tab bar */
void netmenu_lobby_draw(uint32_t* frame, int w, int h);
int netmenu_lobby_event(const SDL_Event* e);   /* 0: the player gave up */
void netmenu_said_draw(uint32_t* frame, int w, int h, const char* text, int back);
int netmenu_said_event(const SDL_Event* e);    /* 1: read */

/* netplay.c: the game started again from its boot, as --host or --join VALUE, or without netplay (flag NULL) */
void net_relaunch(const char* flag, const char* value);

#endif
