/*
 * diag.h  The log's notes for when something goes wrong (diag.c): a crash's place, and frames that stop coming
 */

#ifndef DIAG_H
#define DIAG_H

enum { DIAG_START, DIAG_EVENTS, DIAG_GAME, DIAG_SOUND, DIAG_PRESENT, DIAG_MENU, DIAG_NETPLAY, DIAG_EXIT };

extern volatile int diag_stage;         /* the part of a turn the game's thread is in */
extern volatile unsigned diag_turns;    /* the main loop's turns */

/* the crash handler, and the watchdog's thread; from the game's (main) thread */
void diag_start(void);
void diag_stop(void);
#ifndef _WIN32
void diag_fatal(int sig);               /* a fault's signal, from its handler: its place and stack to the log */
#endif

static inline void diag_at(int stage) {
    diag_stage = stage;
}

static inline void diag_turn(void) {
    diag_turns++;
}

#endif
