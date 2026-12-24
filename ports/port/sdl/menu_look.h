/*
 * menu_look.h  The F1 menu's look (menu_look.c): its colours, boxes, tabs, meter and key hints, drawn into a 640 by
 * 480 frame
 */

#ifndef MENU_LOOK_H
#define MENU_LOOK_H

#include <stdint.h>

#define LOOK_TINT 0xFF10131Au       /* the background's tint */
#define LOOK_TAB_OFF 0xFF707888u    /* the other tabs */
#define LOOK_LABEL 0xFFC8CCD4u
#define LOOK_VALUE 0xFFFFFFFFu
#define LOOK_ARROW 0xFF6C7086u      /* a value's < and > */
#define LOOK_OFF 0xFF5A5F6Bu        /* a row that can't change now */
#define LOOK_PICK 0xFFFFE040u       /* the chosen row's value, and the keys in the hints */
#define LOOK_WORD 0xFF8A8FA0u       /* the hints' words */
#define LOOK_WARN 0xFFFF9080u
#define LOOK_SCREEN 0xFF5FD7FFu     /* each group's accent */
#define LOOK_TIMING 0xFFAF87FFu
#define LOOK_SOUND 0xFF87D75Fu
#define LOOK_GAME 0xFFFFAF5Fu
#define LOOK_CONTROLS 0xFF5FAFFFu
#define LOOK_NETPLAY 0xFFFF5F87u
#define LOOK_UPDATE 0xFF5FD7AFu

/* the game's frame darkened to a sixteenth and tinted; a frame of 0 (the GPU's layer) left black, for its own
   see-through tint (look_clear) */
void look_back(uint32_t* f, int w, int h);
#define LOOK_CLEAR 0xF00F1218u      /* main_sdl.c: the GPU layer's black, as look_back's */
/* rgb over the box x0..x1, y0..y1 (inclusive), alpha of 255 */
void look_fill(uint32_t* f, int w, int h, int x0, int y0, int x1, int y1, uint32_t rgb, int alpha);
/* a box with round corners, its title (or NULL) cut into its top line at x0 + 10, in its colour */
void look_box(uint32_t* f, int w, int h, int x0, int y0, int x1, int y1, uint32_t color, const char* title);
/* a tab's name at x, y: on, in a pill of its accent; else in LOOK_TAB_OFF. The x past it */
int look_tab(uint32_t* f, int w, int h, int x, int y, const char* name, uint32_t accent, int on);
/* a meter of cells from green through yellow to red, pct of it lit */
void look_meter(uint32_t* f, int w, int h, int x, int y, int cells, int pct);
/* "KEY word  KEY word": each part's first word in LOOK_PICK, the rest in LOOK_WORD, at scale; the parts are split
   at two or more spaces */
void look_hint(uint32_t* f, int w, int h, int x, int y, const char* s, int scale);

/* the way to the other language, always in that language's own words, its right end at x; its left end. at: whether
   x, y is on the one last drawn */
int look_language(uint32_t* f, int w, int h, int x, int y);
int look_language_at(int x, int y);

#endif
