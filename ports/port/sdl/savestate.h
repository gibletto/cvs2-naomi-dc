/*
 * savestate.h  The player's save states: ten slots, each the game's whole state (naomi_state.c, the whole of it and
 * copied, not the rollback's minimal list) and a picture of the frame it was saved at. A request (from the menu's
 * STATES tab, a key or a test script) waits for the front end's next gap between two frames, where the game is waiting
 * for its vertical blank and a state can be saved or put back.
 */

#ifndef SAVESTATE_H
#define SAVESTATE_H

#include <stdint.h>

#define SS_SLOTS 10
#define SS_THUMB_W 112      /* the grid's pictures, made from the frame as it was saved */
#define SS_THUMB_H 84
#define SS_PIC_W 640        /* the game's own picture, kept whole */
#define SS_PIC_H 480

void ss_prepare(void);              /* before the game starts: it then waits where a state can be put back */
int ss_available(void);             /* 0: no states in this run (netplay) */
int ss_used(int slot);
unsigned ss_frame(int slot);        /* the frame it was saved at (the front end's count) */
const uint32_t* ss_thumb(int slot); /* SS_THUMB_W by SS_THUMB_H ARGB, or NULL when the slot is empty */
const uint32_t* ss_picture(int slot);   /* the whole picture, SS_PIC_W by SS_PIC_H */
void ss_request_save(int slot);
void ss_request_load(int slot);
void ss_request_clear(int slot);
/* between two frames: does the waiting request. grab gives the last game frame, SS_PIC_W by SS_PIC_H, and frame the
   front end's count of them. Returns 1 when a state was put back (the front end then drops what it kept of its own) */
int ss_service(const uint32_t* (*grab)(void), unsigned frame);
const char* ss_message(void);       /* what the last request came to, for the menu */
unsigned ss_serial(void);           /* changes with each message, so that a front end can show each once */
int ss_current(void);               /* the slot the keys and the menu act on */
void ss_select(int slot);
void ss_step(int way);              /* the next slot (1) or the one before (-1), and its number as a message */
void ss_script(unsigned frame);     /* a test run's requests for this frame (CVS2_SS) */
void ss_reset(void);                /* the game changed: every slot let go */

#endif
