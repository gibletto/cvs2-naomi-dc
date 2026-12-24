/* custom_color.h  Players' own colours for the fighters, from the palettes folder beside cvs2.cfg (custom_color.c) */
#ifndef CUSTOM_COLOR_H
#define CUSTOM_COLOR_H

void custom_color_start(void);
int custom_color_shown(void);           /* 0 all, 1 mine, 2 off */
const char* custom_color_word(void);    /* cvs2.cfg's custom_colors: all, mine or off */
void custom_color_turn(int way);        /* the next one, kept */
#ifdef CVS2_NETPLAY
void custom_color_net(void);            /* each turn of the main loop: the two players' colours sent to each other */
#endif

#endif
