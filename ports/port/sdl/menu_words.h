/*
 * menu_words.h  The menus' words in the player's language (menu_words.c)
 */

#ifndef MENU_WORDS_H
#define MENU_WORDS_H

const char* tr(const char* english);    /* itself where there's no translation */
const char* tr_in(const char* where, const char* english);      /* a word that means something else there */
const char* tr_said(const char* english);       /* a message that may have a name or a number in it */
void words_system(int japanese);        /* the computer's language, for a player who hasn't chosen */
int words_japanese(void);
void words_turn(void);                  /* to the other language, kept in cvs2.cfg */

#endif
