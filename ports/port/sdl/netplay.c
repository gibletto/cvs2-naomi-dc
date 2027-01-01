/*
 * netplay.c  The SDL front end's side of the netplay (port/net/net_play.c): its clock, the screens while connecting
 * and when a session ends (netmenu_sdl.c), and the hunt script's writes for the rollback check
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "naomi_host.h"
#include "netplay.h"
#include "net_report.h"
#include "hunt.h"
#include "input_sdl.h"
#include "menu_sdl.h"
#include "netmenu_sdl.h"
#include "lobby.h"
#include "diag.h"
#include "rd.h"

static SDL_Window* win;
static int quit_asked;      /* the window closed while connecting */
static uint32_t page[RD_WIDTH * RD_HEIGHT];
static int redraw;

static double lobby_from;   /* when the lobby's match began to connect */
static int lobby_late;      /* its screen says it is taking long */

static double now(void) {
    return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

static void wait_ms(int ms) {
    SDL_Delay((Uint32)ms);
}

void net_window(SDL_Window* window) {
    win = win != NULL ? window : NULL;
}

/* the screens, not a test run's */
static int screens(void) {
    return win != NULL && getenv("CVS2_FRAMES") == NULL;
}

static char their_code[24];
static int their_port, their_got;   /* 1 when their code has come, -1 when the meeting failed */
static int again;                   /* the lobby gave another way to connect: from the start */
static int starting;                /* in net_start */

/* a lobby's match: this side's code told, and the host's way opened to the joiner's. Their code comes only once, so
   it's kept. Below 0 when the meeting failed */
static int meet(void) {
    int got = lobby_meet_tick(now(), net_code(), net_port(), their_code, &their_port);
    if (got > 0 && lobby_meet_host() && strcmp(their_code, "NONE") != 0) {
        net_open_way(their_code);
    }
    if (got != 0) {
        their_got = got;
    }
    if (lobby_meet_moved()) {
        again = 1;
        their_got = got < 0 ? got : 0;
    }
    if (lobby_from == 0) {
        lobby_from = now();
    }
    redraw |= got != 0;
    return got;
}

int net_waited(void) {
    return lobby_from != 0 && lobby_meet_slow(now() - lobby_from);
}

/* drawn again only when something changed: a frame shown waits for the display, which the ping would count */
static int waiting(void) {
    SDL_Event ev;
    diag_turn();
    lobby_watch_tick();
    if (lobby_meeting()) {
        static int asks;
        redraw |= asks != lobby_meet_asks();
        asks = lobby_meet_asks();
        if (meet() < 0 && lobby_meet_host()) {
            net_said(lobby_note(), 1);
            return 0;
        }
        if (again && starting) {
            return 0;
        }
        redraw |= !lobby_late && net_waited();
        lobby_late = net_waited();
    }
    while (SDL_PollEvent(&ev)) {
        input_event(&ev);   /* the controllers found at the start come as events */
        if (page_window_event(&ev)) {
            redraw = 1;
            continue;
        }
        if (ev.type == SDL_EVENT_QUIT) {
            quit_asked = 1;
            return 0;
        }
        if (!screens() ? ev.type == SDL_EVENT_KEY_DOWN && key_sym(&ev) == SDLK_ESCAPE : !netmenu_lobby_event(&ev)) {
            return 0;
        }
        redraw |= ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ||
                  ev.type >= SDL_EVENT_WINDOW_FIRST;
    }
    if (screens() && redraw) {
        netmenu_lobby_draw(page, RD_WIDTH, RD_HEIGHT);
        page_show(page);
        redraw = 0;
    }
    return 1;
}

static int in_match;        /* the title names the match: a code that comes late doesn't change it */

static void title(const char* text) {
    char with[80];
    if (in_match) {
        return;
    }
    in_match = strstr(text, ": netplay") != NULL;
    if (lobby_meeting() && !in_match) {
        /* connecting: who it is, not the codes and addresses */
        snprintf(with, sizeof with, "Capcom vs. SNK 2: connecting to %s", lobby_meet_name());
        text = with;
    }
    if (win != NULL) {
        SDL_SetWindowTitle(win, text);
    }
    redraw = 1;
}

/* why the session ended or couldn't start, till the player has read it */
void net_said(const char* text, int back) {
    if (!screens()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Capcom vs. SNK 2", text, win);
        return;
    }
    redraw = 1;
    for (;;) {
        SDL_Event ev;
        diag_turn();
        while (SDL_PollEvent(&ev)) {
            input_event(&ev);
            if (page_window_event(&ev)) {
                redraw = 1;
                continue;
            }
            if (ev.type == SDL_EVENT_QUIT) {
                quit_asked = 1;
                return;
            }
            if (netmenu_said_event(&ev)) {
                return;
            }
            redraw |= ev.type >= SDL_EVENT_WINDOW_FIRST;
        }
        if (redraw) {
            netmenu_said_draw(page, RD_WIDTH, RD_HEIGHT, text, back);
            page_show(page);
            redraw = 0;
        }
        SDL_Delay(10);
    }
}

int net_quit_asked(void) {
    return quit_asked;
}

static int back_to_game;

static void front_tell(const char* text) {
    lobby_meet_leave();
    net_said(text, back_to_game);
}

static NET_FRONT front = { now, wait_ms, waiting, title, front_tell, hunt_keep, hunt_again, 1, 0, 0, net_set_rate };

/* one try at the session: 1 it runs, 0 it's given up, -1 the TURN service failed and the lobby gives another way */
static int try_connect(void) {
    int ok;
    their_got = again = 0;
    if (lobby_meeting()) {
        const char *relay, *ticket;
        int way;
        while ((way = lobby_meet_way(&relay, &ticket)) == 0) {
            if (!waiting()) {
                return 0;
            }
            SDL_Delay(5);
        }
        again = 0;
        if (way < 0 || (way == 2 && !net_lane(relay, ticket))) {
            net_said(lobby_note(), 1);
            return 0;
        }
    }
    if (lobby_meeting() && !lobby_meet_host()) {
        /* the joiner has nothing to join till the host's code comes */
        char to[32], *args[4] = { "", "--join", to, NULL };
        int n = 3;
        while (their_got == 0) {
            if (!waiting()) {
                return 0;
            }
            if (again) {
                return -1;
            }
            SDL_Delay(5);
        }
        if (their_got < 0) {
            net_said(lobby_note(), 1);
            return 0;
        }
        /* a host with no code can still be found on this network */
        if (strcmp(their_code, "NONE") == 0) {
            snprintf(to, sizeof to, "lan:%d", their_port);
        } else {
            snprintf(to, sizeof to, "%s/%d", their_code, their_port);
        }
        net_args(&n, args);
    }
    starting = 1;
    ok = net_start(&front);
    starting = 0;
    if (ok) {
        return 1;
    }
    if (again || (net_way_lost() && lobby_meet_fall())) {
        return -1;
    }
    if (net_way_lost()) {
        net_said("Netplay: the relay didn't answer.", back_to_game);
    }
    return 0;
}

int net_connect(SDL_Window* window, int back) {
    int r;
    win = window;
    back_to_game = back;
    redraw = 1;
    front.catches_up = getenv("CVS2_NET_FIXED") == NULL || atoi(getenv("CVS2_NET_FIXED")) != 2;
#ifdef CVS2_SDL3
    {
        const SDL_DisplayMode* m = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
        front.screen_hz = m != NULL ? m->refresh_rate : 0;
    }
#else
    {
        SDL_DisplayMode m;
        front.screen_hz = SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window), &m) == 0 ? m.refresh_rate : 0;
    }
#endif
    front.fought = lobby_meeting() || getenv("CVS2_NET_REPORT") != NULL ? net_report_frame : NULL;   /* tests: in the log */
    net_report_begin();
    if (net_watch_code()[0] != 0) {
        lobby_watch_open(net_watch_code());
    }
    while ((r = try_connect()) < 0) {
        char* host[] = { "", "--host", NULL };
        int two = 2;
        net_close();
        if (lobby_meet_host()) {
            net_args(&two, host);       /* the joiner's place is set in try_connect */
        }
    }
    if (r && !lobby_meeting()) {
        lobby_close();
    }
    return r;
}

/* ---- a session begun and ended while the program runs: main_sdl.c stops the game before each and starts it after ---- */

/* a match watched, on its way undrawn to where it starts: how far, a few times a second */
void net_watch_page(void) {
    static double last;
    int far = net_watch_skipping();
    if (far >= 0 && screens() && now() - last > 250) {
        last = now();
        netmenu_catch_up_draw(page, RD_WIDTH, RD_HEIGHT, far);
        page_show(page);
    }
}

static int asked;
static char ask_flag[8], ask_value[64];

void net_ask(const char* flag, const char* value) {
    asked = 1;
    snprintf(ask_flag, sizeof ask_flag, "%s", flag != NULL ? flag : "");
    snprintf(ask_value, sizeof ask_value, "%s", value != NULL ? value : "");
}

int net_asked(void) {
    int was = asked;
    asked = 0;
    return was;
}

int net_begin(SDL_Window* window) {
    char *args[] = { "", ask_flag, ask_value, NULL }, *host[] = { "", "--host", NULL, NULL };
    char* lan[] = { "", "--join", "lan", NULL };
    int n = 3, two = 2;
    if (ask_flag[0] != 0) {
        lobby_close();
        net_args(&n, args);
    } else if (lobby_meet_host()) {
        net_args(&two, host);
    } else {
        net_args(&n, lan);      /* the joiner's place is set in net_connect */
    }
    return net_connect(window, 1);
}

int net_left_lobby(void) {
    return lobby_meeting() && net_over() && strncmp(net_over_text(), NET_LEFT, strlen(NET_LEFT)) == 0;
}

int net_end(void) {
    int lobby = lobby_meeting() || net_watch_code()[0] != 0;
    net_close();
    lobby_watch_close();
    game_put_back();
    lobby_meet_end();
    if (!lobby) {
        lobby_close();      /* after its own match, the lobby opens again where it was */
    }
    lobby_from = 0, lobby_late = 0;
    in_match = 0;
    return lobby;
}
