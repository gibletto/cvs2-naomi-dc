/*
 * naomi_state.h  The game's state between frames, saved and loaded whole (naomi_state.c), for rollback
 */

#ifndef NAOMI_STATE_H
#define NAOMI_STATE_H

#include <stddef.h>
#include <stdint.h>

#include "naomi_host.h"
#include "naomi_input.h"

/* a piece of the host's data that the game's frames read or write, listed by the layer that holds it */
typedef void (*STATE_ADD)(void* p, size_t n, const char* name);
/* in a list, for a big region seldom written and aligned to a page: kept by the undo log where it runs, not copied at
   each save */
void state_add_kept(void* p, size_t n, const char* name);
void board_state(STATE_ADD add);        /* naomi_board.c */
void nla_state(STATE_ADD add);          /* nl_am.c */
void nl_state(STATE_ADD add);           /* nl_xmtr.c: the library's own work */
extern uint32_t nl_tex_changes;          /* textures loaded or let go so far: none of it is in a state */
void nl_state_min(STATE_ADD add);       /* the part the game reads back, for replays without drawing */
void nl_matrices(const void** p, size_t* n);    /* the game's matrix stack, given to nlInitMatrix */
void dc_state(STATE_ADD add);           /* port/dc: Shinobi's and the disc's */
void dc_pads_state(STATE_ADD add);
void dc_vmu_state(STATE_ADD add);
void dc_adx_state(STATE_ADD add);       /* dc_adx.c: the file reader's handles */
void snd_state(STATE_ADD add);          /* snd_nl.c: the packs' places, which the game reads back */
void s3l_state(STATE_ADD add);          /* s3l.c: what the game asked of its streams */
extern void (*state_program)(STATE_ADD add);    /* the running program's own (dc_init sets dc_state) */
void dc_state_loaded(void);
extern void (*state_loaded)(void);              /* after a load: the host's side made to follow it */
void dc_adx_settle(void);
extern void (*state_settle)(void);              /* before each frame that isn't run again: the program's players made
                                                   to follow its state (dc_init sets dc_adx_settle) */
/* set in a frame that read the ROM or opened, closed or read a disc file (STATE_READ: a load back past it needs all
   of main RAM kept), or started a read another thread finishes (STATE_READ_ASYNC: no load goes back past it) */
#define STATE_READ 1
#define STATE_READ_ASYNC 2
extern int state_barrier;
int state_stops(void);                  /* the frame just run is one no load may go back past */

/* the game's stack where it waits for the vertical blank (naomi_board.c) */
void board_state_on(void);              /* before the game starts: it then waits where a load can put it back */
void board_clear(void);                 /* main RAM and the board's backup cleared, as a new program finds them */
int board_waited(void);                 /* the game has waited where a load can put it back */
size_t board_stack_used(void);
size_t board_stack_save(void* to);
void board_stack_load(const void* from, size_t n);
const HOST_PROGRAM* board_program(void);
void state_dump(unsigned frame);         /* CVS2_STATE_DUMP's, for that frame */
extern int snd_skipping;                /* those frames are a jump's: their sounds are never made */
extern int board_resim;                 /* frames run again after a load: none drawn */
extern unsigned board_runs;             /* frames run, again or not (not in the state) */
extern int board_flush;                 /* denormals flushed to zero: -1 as CVS2_FLUSH says (on unless 0) */

/* one of the game's names in its program's data or bss (port/tools/state_syms.py), for a checksum that every host
   makes the same: its id from its module and name, its place in the span and its room */
typedef struct {
    uint32_t id, bss, off, size;
    uint32_t text_at, text_n;   /* the part of it that goes by the game's language (port/data/text_names_dc.txt) */
} STATE_SYM;
const STATE_SYM* state_syms(const HOST_PROGRAM* p, unsigned* n);   /* state_syms.c, the executable's programs' */

/* ---- incremental saves (state_undo.c, CVS2_STATE_UNDO=1: main RAM; 2: the program's data and bss too): memory kept
   once, live, with an undo log, so that a save costs the pages a frame writes, not the whole state ----
   The platform's watch makes the log's pages read-only and reports each fault of a first write with
   state_undo_written before letting the write go on (mprotect and SIGSEGV on Linux, VirtualProtect and a vectored
   handler on Windows: port/sys/state_watch.c; a 3DS or PSP watch can use its own MMU calls). A page written at a few
   marks in a row is made hot: left writable and copied at each mark, which costs less than its faults; it goes back
   to the watch once it stops changing. A watch with no protect finds the pages by comparing with a copy at each mark
   (for hosts without faults; it costs a compare of the whole). The rest of the state is copied as before. Measured
   in a fight: 23 (arcade) and 30 (Dreamcast) of the state's 4 KB pages written a frame, 2 of them main RAM's.
   What a watch has to keep in mind:
   - a write by the kernel (read() or fread() into main RAM) is no fault the watch sees: it fails with EFAULT on a
     page still read-only. Host code that has the kernel write into the log's memory calls state_undo_touch first,
     which logs those pages and makes them writable until the next mark.
   - a write by another thread (a disc read finished on the reader's) faults on that thread: the report takes a lock
     the game's thread holds only while it works on the log. Better, such reads go through a buffer of the host's
     and are copied on the game's thread. No load goes back past a frame whose read another thread finishes
     (STATE_READ_ASYNC) either way.
   - the report can't allocate: the log keeps pieces ready at each mark (spare), and a frame that writes more is one
     no load can go back past. */
typedef struct {
    size_t page;                                        /* bytes, a power of two */
    int (*protect)(void* p, size_t n, int read_only);   /* 1 when done; NULL: pages found by comparing */
    size_t spare;                                       /* the log's bytes kept ready (0: 12 MB) */
    int parts;                                          /* the marks a load can go back to (0: 64) */
    int (*faults_in)(const void* p, size_t n);          /* 0: a zone it never protects, compared instead (NULL: all) */
    int cold_after;                                     /* marks a hot page goes unchanged before it is watched again
                                                           (0: 8) */
} STATE_WATCH;
typedef struct {
    unsigned long marks, faults, hot_copies, protects, mark_protects, protect_pages, promoted, demoted, loads, load_pages;
    unsigned long compares, compare_pages;              /* marks that compared, and the pages they found changed */
    size_t compare_bytes;                               /* the compared zones' bytes */
    uint64_t compare_ticks;
    unsigned hot, hot_most;                             /* hot pages now, and the most */
    size_t pages_most;                                  /* the most pages one mark's part held */
    unsigned long lost;                                 /* parts that ran out of room (no load goes back past) */
} STATE_UNDO_STATS;
const STATE_WATCH* state_watch_host(void);  /* the host's, or NULL (port/sys/state_watch.c) */
int state_undo_start(const STATE_WATCH* w, void* const* p, const size_t* n, int zones);   /* page-aligned zones */
void state_undo_stop(void);             /* the log over: another can start */
int state_undo_written(void* at);           /* the watch's report: 0 when the address isn't the log's */
void state_undo_touch(void* p, size_t n);   /* before the kernel writes there */
uint32_t state_undo_mark(void);             /* a save's token */
void state_undo_ready(void);                /* a frame's start with no mark: the log's spare made up, as a mark does */
long state_undo_quiet(uint32_t mark);       /* a test: pages changed since mark, the last (-1 if it isn't) */
/* a frame's undo-log mark made ahead of its save, at the end of the frame's own work (the swap's wait): its save then
   copies the rest alone. With check, the save first makes sure nothing in the log's memory changed since */
void state_mark_ahead(void);
void state_ahead_check(int check);
int state_undo_back(uint32_t mark);         /* 0 when the log no longer goes back to that mark */
int state_undo_changes(void (*each)(const void* page));    /* the pages changed since asked; 0: take all */
int state_undo_then_open(uint32_t mark);    /* the zones as at that mark read by state_undo_then; 0: gone */
const unsigned char* state_undo_then(const void* at, size_t n, unsigned char* room);  /* n bytes at at, as then */
void state_undo_then_close(void);
void state_undo_stats(STATE_UNDO_STATS* s);
void state_undo_report(void);               /* its counts, in the log (naomi_state.c) */
uint64_t state_ticks(void);                 /* a clock for the counts (naomi_state.c) */
double state_ticks_ms(uint64_t t);

typedef struct STATE STATE;

int state_init(void);                   /* once the game runs: 0 if its state can't be kept */
void state_close(void);                 /* a session over: all of it let go, the undo log too, so that the next state_init
                                           starts again (on either program) */
STATE* state_new(void);
void state_save(STATE* s);
int state_load(const STATE* s);         /* 0, nothing changed, when it holds no sane state or the undo log no
                                           longer goes back so far */
void state_unsaved(STATE* s);           /* marks one as holding no state, which state_kept then says */
int state_kept(const STATE* s);
void state_tag(STATE* s, int tag);      /* the caller's own number for it (netplay's frame); -1 when made */
int state_tag_of(const STATE* s);
/* a copy of everything, what the undo log keeps too: made now, for going back however far. NULL: no room for it */
STATE* state_whole(void);
void state_whole_load(const STATE* s);
/* the graphics library's settings, which no state has as the game never reads them: for a frame to be drawn right after
   going far back. Their size; to or from NULL: not that way */
size_t state_drawing(unsigned char* to, const unsigned char* from);
size_t state_size(const STATE* s);
size_t state_most(void);                /* the bytes a STATE may take */
uint32_t state_checksum(const STATE* s);        /* right after its save */
/* netplay with every frame saved: at a checked frame's save (the session's frame number), the sum of the checked
   frame before (frame before, made by now; 0 if none) for the session to compare, and this frame's started, made in
   shares at each save (state_checksum_step, with the session's frame) up to the save of frame by */
uint32_t state_checksum_later(const STATE* s, unsigned frame, unsigned before, unsigned by);
uint32_t state_mode_id(void);           /* hash of the state list and no-draw setting (0: whole state) */
int state_resim_nodraw(void);           /* 1: replayed frames aren't drawn */
extern const char state_min_text[];     /* the built-in state list (state_min.c) */
void state_checksum_step(unsigned frame);
void state_checksum_later_report(void);
extern int state_sums_only;             /* set before state_init: no saves, only state_sum_rolling (delay-based play) */
extern int state_text_apart;            /* set before state_init: the sides' languages differ, so no checksum has the
                                           names' text parts, nor main RAM, where the files are loaded */
uint32_t state_sum_rolling(unsigned frame, unsigned parts);     /* after each frame: a part of the state hashed */
void state_image(uint32_t* lo, uint32_t* hi);       /* this host's executable's place, for the peer */
void state_peer_image(uint32_t lo, uint32_t hi);    /* the peer's: a number in it may be a pointer there */
uint32_t state_hash(const STATE* s);

/* the checks (CVS2_STATE_TEST, CVS2_STATE_LOG, CVS2_STATE_MAP): before a frame with its input (poked: the front end
   wrote the game's memory since the last frame), and after it */
int state_test_on(void);
void state_test_before(HOST_INPUT* in, int poked);
void state_test_after(HOST_INPUT* in);
void state_test_report(void);

#endif
