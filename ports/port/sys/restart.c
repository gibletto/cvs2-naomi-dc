/*
 * restart.c  Starting a program again, or the other one: each layer's .data (between span_begin.c and
 * span_end.c) is copied before it first runs and put back, and its .bss cleared (a program's also before it first
 * runs: on the 3DS the programs' .bss share their memory, port/ctr/programs_bss.ld)
 */

#include <stdlib.h>
#include <string.h>

#include "naomi_host.h"

extern char host_span_data_begin[], host_span_data_end[], host_span_bss_begin[], host_span_bss_end[];

HOST_ARCADE host_arcade;
/* the front end's settings, here so that the switch to the test program and back keeps them */
int host_freeplay;
int host_unlock;    /* the Dreamcast's bosses and hidden stages open for each game (o_sub1.c), never saved */
int host_match_type = -1;   /* the arcade's match: 0 ratio, 1 3 on 3, 2 single; -1 the test menu's */
int host_boss_rush;         /* one player's games against the bosses */
uint32_t host_tex_serials;
/* the log's file and the crumb hook, set before the host is kept: here, a restart doesn't clear them */
FILE* host_log_file;    /* a copy of the log, written as it goes (the PC's cvs2.log) */
void (*host_crumb)(const char* what);

static const HOST_SPAN host_span = { host_span_data_begin, host_span_data_end, host_span_bss_begin, host_span_bss_end };

static struct {
    const HOST_SPAN* span;
    char* data;
} kept[5];          /* the host, the arcade's two games and test program, and the Dreamcast's */
static int nkept;

/* 0 if s was kept already */
static int keep(const HOST_SPAN* s) {
    size_t n = (size_t)(s->data_end - s->data);
    char* p;
    int i;
    for (i = 0; i < nkept; i++) {
        if (kept[i].span == s) {
            return 0;
        }
    }
    p = host_try_malloc(n);
    if (p == NULL || nkept == sizeof kept / sizeof kept[0]) {
        host_log("could not keep a program's data: it cannot be restarted");
        free(p);
        return 1;
    }
    memcpy(p, s->data, n);
    kept[nkept].span = s;
    kept[nkept].data = p;
    nkept++;
    return 1;
}

void host_keep_start(void) {
    (void)keep(&host_span);
}

void host_keep_program(const HOST_PROGRAM* program) {
    const HOST_SPAN* s = &program->span;
    if (keep(s)) {
        memset(s->bss, 0, (size_t)(s->bss_end - s->bss));
    }
}

/* a block that outlives the restarts, so that the same program's next start finds its memory whole: the one held if
   it is that size, else a new one */
void* host_keep_block(size_t size) {
    static void* block;
    static size_t held;
    if (block == NULL || held != size) {
        free(block);
        block = malloc(size);
        held = block != NULL ? size : 0;
    }
    return block;
}

void (*host_restart_hook)(int after);
void (*host_stop_hook)(void);

/* the switch between the game and its test program keeps what the board's backup memory holds: the
   credits and the coin book-keeping */
void host_restart(void) {
    static char board[4096];
    size_t size;
    void* backup = host_board_backup(&size);
    int i;
    if (size > sizeof board) {
        host_log("the board's backup memory is larger than restart.c keeps");
        size = 0;
    }
    memcpy(board, backup, size);
    if (host_stop_hook != NULL) {
        host_stop_hook();
    }
    board_stop();
    if (host_restart_hook != NULL) {
        host_restart_hook(0);
    }
    for (i = 0; i < nkept; i++) {
        const HOST_SPAN* s = kept[i].span;
        memcpy(s->data, kept[i].data, (size_t)(s->data_end - s->data));
        memset(s->bss, 0, (size_t)(s->bss_end - s->bss));
    }
    memcpy(host_board_backup(&size), board, size);
    if (host_restart_hook != NULL) {
        host_restart_hook(1);
    }
}
