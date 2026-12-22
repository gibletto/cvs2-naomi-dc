/*
 * net_report.h  The games finished in a netplay match, as whole numbers for the lobby's stats (net_report.c)
 */

#ifndef NET_REPORT_H
#define NET_REPORT_H

#include "naomi_host.h"

enum { REPORT_TEXT = 400 };

void net_report_begin(void);                            /* a new match */
void net_report_frame(unsigned frame, const HOST_FIGHT* f);     /* after each frame, those run again too */
int net_report_take(char text[REPORT_TEXT]);            /* the next finished game's numbers: 1, or 0 for none */

#endif
