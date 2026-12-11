/*
 * netplay.c  The SDL front end's side of the netplay (port/net/net_play.c): its clock, the screens while connecting
 * and when a session ends (netmenu_sdl.c), and the hunt script's writes for the rollback check
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <unistd.h>
#endif

#include "naomi_host.h"
#include "netplay.h"
#include "hunt.h"
#include "input_sdl.h"
#include "menu_sdl.h"
#include "netmenu_sdl.h"
#include "diag.h"
#include "rd.h"

static SDL_Window* win;
static int quit_asked;      /* the window closed while connecting */
static uint32_t page[RD_WIDTH * RD_HEIGHT];
static int redraw;

static double now(void) {
    return (double)SDL_GetPerformanceCounter() * 1000.0 / (double)SDL_GetPerformanceFrequency();
}

static void wait_ms(int ms) {
    SDL_Delay((Uint32)ms);
}

/* the screens, not a test run's */
static int screens(void) {
    return win != NULL && getenv("CVS2_FRAMES") == NULL;
}

/* drawn again only when something changed: a frame shown waits for the display, which the ping would count */
static int waiting(void) {
    SDL_Event ev;
    diag_turn();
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

static void title(const char* text) {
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
    net_said(text, back_to_game);
}

static NET_FRONT front = { now, wait_ms, waiting, title, front_tell, hunt_keep, hunt_again, 1, 0, 0, net_set_rate };

int net_connect(SDL_Window* window, int back) {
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
    return net_start(&front);
}

/* ---- the netplay page's choice: the game started again from its boot ---- */

static int relaunch_asked;
static char relaunch_flag[8], relaunch_value[64];

void net_relaunch(const char* flag, const char* value) {
    SDL_Event quit = { SDL_EVENT_QUIT };
    relaunch_asked = 1;
    snprintf(relaunch_flag, sizeof relaunch_flag, "%s", flag != NULL ? flag : "");
    snprintf(relaunch_value, sizeof relaunch_value, "%s", value != NULL ? value : "");
    SDL_PushEvent(&quit);
}

int net_relaunching(void) {
    return relaunch_asked;
}

#ifdef _WIN32
/* one argument for CommandLineToArgvW to read back as it was */
static size_t quoted(wchar_t* out, size_t at, size_t most, const wchar_t* arg) {
    size_t slashes = 0;
    if (at + 2 >= most) {
        return at;
    }
    out[at++] = L' ', out[at++] = L'"';
    for (; *arg != 0 && at + 2 * slashes + 4 < most; arg++) {
        if (*arg == L'\\') {
            slashes++;
        } else {
            for (; slashes > 0; slashes--) {
                out[at++] = L'\\';
                if (*arg == L'"') {
                    out[at++] = L'\\';
                }
            }
            if (*arg == L'"') {
                out[at++] = L'\\';
            }
            out[at++] = *arg;
        }
    }
    for (; slashes > 0; slashes--) {
        out[at++] = L'\\', out[at++] = L'\\';
    }
    out[at++] = L'"';
    out[at] = 0;
    return at;
}
#endif

/* after the window is gone: this program again, with its arguments but its netplay ones, then the page's; none
   (back to the game) adds --net off where cvs2.cfg would host or join */
void net_relaunch_go(char** argv) {
    const char* flag = relaunch_flag;
    const char* value = relaunch_value;
    if (!relaunch_asked) {
        return;
    }
    if (flag[0] == 0 && (config_get("net_host") != NULL || config_get("net_join") != NULL)) {
        flag = "--net", value = "off";
    }
#ifdef _WIN32
    {
        static wchar_t exe[1024], line[8192], wide[2][128];
        static unsigned char attributes[256];
        STARTUPINFOEXW si;
        PROCESS_INFORMATION pi;
        BOOL started;
        int n = 0, i;
        size_t at;
        wchar_t** a = CommandLineToArgvW(GetCommandLineW(), &n);
        (void)argv;
        if (a == NULL || GetModuleFileNameW(NULL, exe, 1024) == 0) {
            return;
        }
        at = quoted(line, 0, 8192, exe);
        for (i = 1; i < n; i++) {
            /* the netplay arguments net_args took: --host [PORT], --join VALUE, --net off, cvs2://join/CODE */
            if (wcscmp(a[i], L"--host") == 0) {
                i += i + 1 < n && a[i + 1][0] >= L'0' && a[i + 1][0] <= L'9';
                continue;
            }
            if ((wcscmp(a[i], L"--join") == 0 || wcscmp(a[i], L"--net") == 0) && i + 1 < n) {
                i++;
                continue;
            }
            if (wcsncmp(a[i], L"cvs2:", 5) == 0) {
                continue;
            }
            at = quoted(line, at, 8192, a[i]);
        }
        if (flag[0] != 0) {
            MultiByteToWideChar(CP_UTF8, 0, flag, -1, wide[0], 128);
            MultiByteToWideChar(CP_UTF8, 0, value, -1, wide[1], 128);
            at = quoted(line, at, 8192, wide[0]);
            quoted(line, at, 8192, wide[1]);
        }
        LocalFree(a);
        /* the output, where it was sent to a file or a pipe, kept: those handles alone go to the new one */
        memset(&si, 0, sizeof si);
        si.StartupInfo.cb = sizeof si;
        {
            HANDLE kept[2];
            DWORD which[2] = { STD_OUTPUT_HANDLE, STD_ERROR_HANDLE };
            SIZE_T size = 0;
            int k = 0;
            for (i = 0; i < 2; i++) {
                HANDLE h = GetStdHandle(which[i]);
                DWORD type = h != NULL && h != INVALID_HANDLE_VALUE ? GetFileType(h) : FILE_TYPE_UNKNOWN;
                if ((type == FILE_TYPE_DISK || type == FILE_TYPE_PIPE) && (k == 0 || kept[0] != h) &&
                    SetHandleInformation(h, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT)) {
                    kept[k++] = h;
                }
            }
            InitializeProcThreadAttributeList(NULL, 1, 0, &size);
            si.lpAttributeList = k > 0 && size <= sizeof attributes ? (LPPROC_THREAD_ATTRIBUTE_LIST)attributes : NULL;
            if (si.lpAttributeList != NULL && InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size) &&
                UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, kept,
                                          (SIZE_T)k * sizeof kept[0], NULL, NULL)) {
                si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
                si.StartupInfo.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
                si.StartupInfo.hStdError = GetStdHandle(STD_ERROR_HANDLE);
            } else {
                si.lpAttributeList = NULL;
            }
        }
        started = CreateProcessW(exe, line + 1, NULL, NULL, si.lpAttributeList != NULL,
                                 si.lpAttributeList != NULL ? EXTENDED_STARTUPINFO_PRESENT : 0, NULL, NULL,
                                 &si.StartupInfo, &pi);
        if (si.lpAttributeList != NULL) {
            DeleteProcThreadAttributeList(si.lpAttributeList);
            if (!started) {
                STARTUPINFOW plain;
                host_log("netplay: starting again with the output kept failed (%lu)", GetLastError());
                memset(&plain, 0, sizeof plain);
                plain.cb = sizeof plain;
                started = CreateProcessW(exe, line + 1, NULL, NULL, FALSE, 0, NULL, NULL, &plain, &pi);
            }
        }
        if (started) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }
#else
    {
        char* args[64];
        int n = 0, i;
        for (i = 0; argv[i] != NULL && n < 60; i++) {
            args[n++] = argv[i];
        }
        if (flag[0] != 0) {
            args[n++] = (char*)flag;
            args[n++] = (char*)value;
        }
        args[n] = NULL;
        execv("/proc/self/exe", args);
    }
#endif
}
