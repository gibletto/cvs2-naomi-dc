/*
 * lobby_report.h  Sends the server a match's finished games (lobby_report.c). It knows nothing of the game: the numbers
 * come from outside, so another game can use it as it is.
 */

#ifndef LOBBY_REPORT_H
#define LOBBY_REPORT_H

/* once, before the rest: the file for games not sent yet, the server, and where to log */
void report_start(const char* file, const char* server, void (*log)(const char* fmt, ...));
void report_match(const char* id, const char* key);     /* the match whose games come next, with its key; "" for none */
void report_game(const char* numbers);                  /* that match's next finished game */
void report_tick(double now_ms, const char* game, const char* token);

#endif
