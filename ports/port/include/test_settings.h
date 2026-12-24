/*
 * test_settings.h  The arcade test menu's game settings one at a time, outside the menu (the MiSTer's OSD)
 */

#ifndef TEST_SETTINGS_H
#define TEST_SETTINGS_H

/* each as the menu keeps it (JOIN: 1 is off; BATTLE is cvs2.cfg's match_type), set and saved as
   SAVE & EXIT saves it. The game takes them at its start; free play, the front end's, at once */
enum { TS_DIFFICULTY, TS_DAMAGE, TS_TIMER, TS_SPEED, TS_CONTINUE, TS_JOIN, TS_EVENT, TS_SOUND, TS_DEMO, TS_FREEPLAY,
       TS_BATTLE, TS_COUNT };
int test_setting(int which);                    /* as it is saved */
int test_setting_max(int which);
int test_setting_set(int which, int value);     /* past either end goes round; 0 before the game has read its EEPROM */
int test_setting_defaults(void);                /* the board's own, saved; the test menu's password kept */
int test_match_waiting(void);                   /* the match type alone: saved, not yet taken */
int test_settings_waiting(void);                /* saved, not yet taken: the game starts again for them */
void test_settings_started(void);               /* the game started again */

#endif
