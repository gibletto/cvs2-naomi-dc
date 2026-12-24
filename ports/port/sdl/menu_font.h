/*
 * menu_font.h  The front ends' 5 by 7 font (menu_font.c)
 */

#ifndef MENU_FONT_H
#define MENU_FONT_H

#include <stdint.h>

#define MENU_UP "\001"       /* arrows */
#define MENU_DOWN "\002"
#define MENU_LEFT "\003"
#define MENU_RIGHT "\004"

void menu_text(uint32_t* buf, int w, int h, int x, int y, const char* s, uint32_t color, int scale);
int menu_width(const char* s, int scale);       /* from its first letter to the next one's place */
const char* menu_next(const char* s);           /* past one letter of UTF-8 */
int menu_clip(const char* s, int most, int scale);      /* the bytes of it that fit in most pixels, in whole letters */
int menu_fit(const char* s, int most, int scale);       /* the same for a line of a longer text, ending between words */
void menu_paused(uint32_t* buf, int w, int h);  /* PAUSED across the middle */

#endif
