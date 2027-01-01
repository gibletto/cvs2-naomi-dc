/*
 * netplay.h  The SDL front end's netplay (netplay.c, on port/net/net_play.c)
 */

#ifndef NETPLAY_H
#define NETPLAY_H

#include "net_play.h"
#include "sdl_front.h"

int net_connect(SDL_Window* window, int back);  /* before the game starts: the other side found, and its settings
                                                  agreed; back: a refusal's screen says back to the game */
void net_said(const char* text, int back);      /* why a session ended, till the player has read it */
int net_quit_asked(void);                       /* the window was closed on one of those screens */
int net_asked(void);                            /* 1 once: a screen asked for a session (net_ask) */
void net_window(SDL_Window* window);            /* the window was made again */
int net_begin(SDL_Window* window);              /* that session, with the game stopped: 0 when it didn't start */
int net_left_lobby(void);                       /* the lobby's match ended as the other player left: the lobby says so,
                                                   with no page to read first */
int net_end(void);                              /* one over, left or not started: all as before it. 1: the lobby's */
void net_watch_page(void);                      /* a match watched, on its way to where it starts: how far */
void net_set_rate(double hz);           /* the frames a second both sides keep (main_sdl.c) */

#endif
