/*
 * update_check.h  A newer release on GitHub: whether one is out (update_check.c), and putting it in
 * (update_install.c), for the PC and Linux
 */

#ifndef UPDATE_CHECK_H
#define UPDATE_CHECK_H

#include <stddef.h>

#define UPDATE_REPO "gibletto/cvs2-naomi-dc"

void update_start(void);            /* at the start: update_ask, unless update_check = off */
void update_ask(void);              /* a check, in the background; nothing while one is going */
int update_can_ask(void);           /* 0 in a build without a version */
enum { UPDATE_NOT_ASKED, UPDATE_ASKING, UPDATE_CHECKED, UPDATE_UNKNOWN };
int update_asked(void);             /* how the last check went; UPDATE_UNKNOWN: it failed. The game's thread only */
const char* update_newer(void);     /* a newer release's version once it's known, else NULL */
const char* update_this(void);      /* this build's version, or "DEV" */
void update_open(void);             /* the releases page in the browser */
int update_remind(void);            /* cvs2.cfg's update_remind: the note at the start, on unless it says off */
void update_remind_set(int on);
int update_note_due(void);          /* 1 once, in the first minute, when a newer one is out and the note is on */
/* an HTTPS GET into a new *buf (free it, even on a failure) of up to most bytes, with a 0 after them: their count,
   or -1 with why. *stop stops it; *percent follows it when the length is known */
int update_get(const char* host, const char* path, char** buf, int* n, int most, volatile int* stop,
               volatile int* percent, char* why, size_t why_size);

void update_tidy(void);             /* at the start: the files the last update swapped out */
int update_can_install(void);       /* this build can put a newer one in, here; if not, update_install opens the page */
const char* update_cannot(void);    /* why it can't, or NULL */
void update_install(void);          /* the newer one downloaded, checked and installed, in the background */
enum { UPDATE_IDLE, UPDATE_GETTING, UPDATE_READY, UPDATE_FAILED };
int update_status(int* percent, const char** why);  /* UPDATE_*; UPDATE_READY: in place, waiting for the restart */
void update_stop(void);             /* the download stopped, or a failure put away */
void update_relaunch(char** argv);  /* at the very end: the new one started, when it's ready */

#endif
