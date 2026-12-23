/*
 * menu_sdl.h  The F1 menu (menu_sdl.c)
 */

#ifndef MENU_SDL_H
#define MENU_SDL_H

#include <stdint.h>

#include "sdl_front.h"
#include "menu_font.h"

int menu_active(void);
int menu_event(const SDL_Event* e);         /* 1 when it took the event */
void menu_open_join(const char* code);      /* netplay's page over the game, the code filled in */
void menu_open_lobby(void);                 /* the online lobby over the game, or over this menu */
int menu_lobby_ready(void);                 /* it can open now */
void menu_shut(void);                       /* a match begins: the menu closed, on any of its pages */
void menu_open_update(int now);             /* the note at the start: a newer release is out; now: UPDATE NOW */
enum { MENU_ASK_NONE, MENU_ASK_TEST, MENU_ASK_RESTART };
int menu_take_ask(void);                    /* what the menu asked for as it closed, once: MENU_ASK_* */
enum { RENDERER_SOFT, RENDERER_GL, RENDERER_GPU };
int renderer_gpu(void);                     /* main_sdl.c */
int renderer_kind(void);                    /* RENDERER_SOFT, _GL or _GPU */
int renderer_set(int want);                 /* RENDERER_GPU: SDL_GPU, else OpenGL, else soft; what started */
void view_settings(void);                   /* the GPU's picture, from cvs2.cfg */
void view_drawn(int* fw, int* fh);          /* the size the GPU draws it at, in this window */
int scale_mode(void);                       /* 0 fit, 1 integer, 2 stretch */
void scale_set(int mode);
enum { FULL_OFF, FULL_DESKTOP, FULL_EXCLUSIVE };
int fullscreen_kind(void);                  /* FULL_OFF, _DESKTOP or _EXCLUSIVE */
void fullscreen_set(int kind);              /* exclusive where it can be (not on Wayland), else the desktop's */
void pacing_changed(void);                  /* cvs2.cfg's rate, vsync and vrr, at once */
int vsync_now(void);                        /* vsync as it is: 1 on, 0 off, -1 not set */
int vrr_now(void);                          /* the pacing's VRR: 1 on, 0 off (locked), -1 not known or not used */
void menu_draw(uint32_t* frame, int w, int h);
void menu_mouse_event(SDL_Event* e);        /* main_sdl.c: a mouse event's place in the picture's 640 by 480 */
int sdl_audio_outputs(void);                /* sdl_audio.c: the outputs, listed again */
const char* sdl_audio_output(int i);        /* each one's name */
void sdl_audio_use(const char* name);       /* at once; NULL or "default", the system's default */
int sdl_audio_on_default(void);             /* 1 when audio_device's output isn't there */
enum { AUDIO_SHARED, AUDIO_EXCLUSIVE, AUDIO_REFUSED };
int sdl_audio_mode(void);                   /* AUDIO_*, as audio_exclusive asks and as it went; -1 not offered */
void sdl_audio_mode_changed(void);          /* audio_exclusive, at once */
void sdl_audio_turn(int paused);            /* main_sdl.c, each turn: the menu open over the game, or not */
void page_show(const uint32_t* pixels);     /* main_sdl.c: a screen of the front end's own, RD_WIDTH by RD_HEIGHT */
int page_window_event(const SDL_Event* e);  /* the window's keys and changes on such a screen: 1 when it took one */

#endif
