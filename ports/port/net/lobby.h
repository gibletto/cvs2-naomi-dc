/*
 * lobby.h  The online lobby (lobby.c): signing this device in, who is there, joining an open game, and the meeting
 * where two games swap their join codes. For any front end: it only has to call lobby_tick now and then.
 */

#ifndef LOBBY_H
#define LOBBY_H

#define LOBBY_GAMES 200     /* players listed at most */
#define LOBBY_NAME 17       /* a player's name, with its 0 */
#define ROOM_LETTERS "BCDFGHJKLMNPQRSTVWXZ"     /* those of a private lobby's code */
#define ROOM_CODE 6

enum {
    LOBBY_OFF,
    LOBBY_OPENING,          /* connecting, or about to try again */
    LOBBY_CODE,             /* waiting for the player to sign in with lobby_code */
    LOBBY_IN,
    LOBBY_FAILED,           /* lobby_note says why */
    LOBBY_MATCHED           /* a match to play: the meeting is set */
};

enum { LOBBY_OPEN, LOBBY_IDLE, LOBBY_BUSY, LOBBY_PLAYING };
enum { IGNORE_NO, IGNORE_SESSION, IGNORE_ALWAYS };      /* till the program ends; for good, on every device */

typedef struct {
    int doing;              /* LOBBY_OPEN: hosting, LOBBY_IDLE: takes challenges; only these have version, mode and edition */
    char id[12], name[LOBBY_NAME], region[4], version[20], mode[12], edition[12];
    char tags[32];          /* its settings to know before joining: 3on3 or single, and bosses, with commas between */
    int ignored;            /* IGNORE_*: this side's choice, that they can't ask it to play */
    int asks_direct;        /* who asks to join: they'd like to play without the relay */
    int ping, direct;       /* the server's guesses in ms, through the relay and straight to each other; 0 for none */
} LOBBY_GAME;

void lobby_open(void);                      /* connect; signs in first on a device that hasn't */
void lobby_close(void);
void lobby_tick(double now_ms);
int lobby_state(void);                      /* LOBBY_* */
const char* lobby_note(void);               /* the last thing the player should know, or "" */
void lobby_say(const char* text);           /* a note of the front's */
const char* lobby_name(void);               /* the player's, once known */
const char* lobby_code(void);               /* ABCD-EFGH */
const char* lobby_link(int qr);             /* the page that takes it; qr: in capitals, for qr_make */
/* a private lobby: only for those with its code. This side stays in it until it leaves, and comes back to it */
void lobby_room_make(void);
void lobby_room_join(const char* code);     /* ROOM_CODE of ROOM_LETTERS */
void lobby_room_leave(void);                /* back to the public lobby */
const char* lobby_room(void);               /* its code, or "" in the public one */
int lobby_games(void);                      /* the others there: in the order above */
const LOBBY_GAME* lobby_game(int i);
int lobby_same(const LOBBY_GAME* g);        /* its version is this one's */
int lobby_newer(const LOBBY_GAME* g);       /* 1: its version is newer than this one's, -1: older, 0: can't say */
int lobby_direct_better(const LOBBY_GAME* g);   /* the relay is far out of the way: much faster if both chose direct */
void lobby_host(int on);                    /* this side's game listed, or taken off */
int lobby_hosting(void);
void lobby_relist(void);                    /* a setting changed: the others hear of it once it stays put */
void lobby_join(int i, int direct);         /* that player's game, or a challenge to them; direct: without the relay if they
                                               agree, for this match */
const LOBBY_GAME* lobby_asking(void);             /* whose game this side is joining, or NULL */
void lobby_cancel(void);
const LOBBY_GAME* lobby_asked(void);        /* who asks to join this side's game (id, name and region), or NULL */
enum { ANSWER_NO, ANSWER_YES, ANSWER_DIRECT };
void lobby_answer(int answer);              /* direct, for this match, only happens when they asked for it too */
void lobby_ignore(const LOBBY_GAME* g, int how);        /* IGNORE_* */

/* the meeting, from LOBBY_MATCHED till lobby_meet_end */
int lobby_meeting(void);                    /* this session came from the lobby */
int lobby_meet_host(void);
const char* lobby_meet_name(void);
void lobby_meet_end(void);
void lobby_meet_leave(void);                /* it won't start: the other player hears so now, not once the message here is read */
/* how the two connect, known before the session: 0 not yet, 1 directly (both chose it), 2 through the relay at relay with
   ticket, -1 not at all (lobby_note) */
int lobby_meet_way(const char** relay, const char** ticket);
int lobby_meet_fall(void);      /* the TURN service failed: 1 when another way is asked for, which lobby_meet_way tells */
int lobby_meet_moved(void);     /* 1 once when the lobby gave another way, as it failed for the other side */
int lobby_meet_direct(void);                /* they connect directly by choice, so the relay could be used instead */
int lobby_meet_slow(double ms);             /* connecting for ms is long enough to say something */
/* the relay is off, and they can only play directly: 1 when this player has to say (lobby_meet_agree, or lobby_meet_end
   for no), 2 while the other does */
int lobby_meet_asks(void);
void lobby_meet_agree(void);
/* code: this side's, "" until known; port: the host's. 1 once, when the other side's code is in theirs and its port in
   *their_port; -1 when it failed (lobby_note) */
int lobby_meet_tick(double now_ms, const char* code, int port, char theirs[24], int* their_port);

#endif
