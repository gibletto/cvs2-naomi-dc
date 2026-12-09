/*
 * test_settings.h  The arcade test menu's game settings one at a time, outside the menu (the MiSTer's OSD)
 */

#ifndef TEST_SETTINGS_H
#define TEST_SETTINGS_H

/* each as the menu keeps it (JOIN: 1 is off; BATTLE only once the menu's password has opened it), set and saved as
   SAVE & EXIT saves it. The game takes them at its start; free play, the front end's, at once */
enum { TS_DIFFICULTY, TS_DAMAGE, TS_TIMER, TS_SPEED, TS_CONTINUE, TS_JOIN, TS_EVENT, TS_SOUND, TS_DEMO, TS_FREEPLAY,
       TS_BATTLE, TS_COUNT };
int test_setting(int which);                    /* -1: not there (BATTLE without the password) */
int test_setting_max(int which);
int test_setting_set(int which, int value);     /* past either end goes round; 0 before the game has read its EEPROM */
int test_setting_defaults(void);                /* the board's own, saved; the password and its battle type kept */
int test_settings_waiting(void);                /* saved, not yet taken: the game starts again for them */
void test_settings_started(void);               /* the game started again */

#endif
