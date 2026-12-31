/*
 * psp_audio.c  The PSP's sound out. Each frame's sound is made after the game's frame: on the Media Engine after the
 * frame's list while the lists are made there, otherwise by a thread below the game's; either way it is the PC's
 * sample for sample. It is played through sceAudio at 44.1 kHz by a thread of its own, stretched by up to 0.5% to
 * keep the queue near three frames against the drift between the screen's clock and the sound's.
 *
 * Where the game's frames fall behind the screen, the next frames' sound is made longer (CVS2_SNDPACE=0 not).
 * Where the game stops for longer (a load, textures made), the sound out thread makes frames between the game's to
 * keep its queue at the three frames, so the game comes back to a full queue, not one refilled only by the stretch
 * over seconds; as the AICA's sound CPU runs on while the SH4 is busy: the game's calls land at their frames as
 * before, none is made while one is under way, and the Dreamcast's music is mixed in from what is read already
 * (dc_adx.c). On in play (CVS2_SNDFILL=0 not); off in a test run (CVS2_SNDFILL=1 on) and with CVS2_WAV.
 *
 * CVS2_SNDME=0 keeps it off the ME; CVS2_SNDME_TIME=1 times its job there, watched by a thread above the game's; CVS2_SNDTHREAD=0 makes it on the game's thread instead of one below; CVS2_WAV=name
 * saves it as a WAV, made frame for frame as the PC's; CVS2_SNDLOG=1 logs its times in play too. CVS2_SNDDRY=n and
 * CVS2_SNDJUMP=n log, n times at most, where what was played ran dry and where it jumped, with what made it (a dry
 * with the pieces played up to it). CVS2_SNDME_SLOW=us: a frame's sound kept off the ME when the last frame's job
 * was given to it that long after its list (12 ms unless set; 0 never), as after a frame the GE took long over.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <pspaudio.h>
#include <pspdisplay.h>
#include <pspintrman.h>
#include <pspkernel.h>
#include <pspthreadman.h>

#include "naomi_host.h"
#include "aica.h"
#include "arm7.h"
#include "snd.h"
#include "snd_drv.h"
#include "psp_front.h"
#include "psp_me.h"
#include "snd_lines.h"

#define BLOCK 512                   /* samples in each output */
#define VOLUME (PSP_AUDIO_VOLUME_MAX * 63 / 100)    /* 4 dB down: the PSP's speakers crackle at full volume */
#define RING 8192                   /* samples kept for it: about 11 frames */
#define FRAME 736                   /* samples in a frame, near enough */
#define TARGET (3 * FRAME)          /* samples kept queued */
#define MOST 2048                   /* samples a frame can be stretched to: two frames' and more */
#define REPORT 300                  /* frames between the log's lines */
#define FADE 128                    /* samples to silence and back where the queue runs dry */

enum { GO = 1, DONE = 2 };          /* the maker thread's */
enum { FREE, ARMED, ON_ME, HERE };  /* the frame for the ME: none, to be made there, being made there, taken back */

static int on, threaded, logged, me_use, paced, due, fill;
static SceUID maker = -1, player = -1, flags, lock;
static volatile int quit;
static int channel = -1;
static struct {
    SND_WORK work;
    int a, b;
} pending[32];                      /* the game's calls while a frame is being made, run after it */
static int pending_n;

static volatile int me_frame = FREE;
static struct __attribute__((aligned(64))) {
    const int16_t* s;
    int n;
} me_out;                           /* the ME's, on a line of its own */

static int16_t ring[RING * 2] __attribute__((aligned(64)));
static volatile uint32_t head, tail;    /* samples put and played, from the start */

static int16_t in_last[2];          /* the last frame's last sample */
static uint32_t pos;                /* 16.16, in the frame, from in_last */
static float level = -1;            /* the queue, smoothed, in samples */
static float stretch, s_lo, s_hi;

static FILE* wav;
static uint32_t wav_samples;

/* the times, in us, over each REPORT frames: the threads' own, but for t_wall and the waits */
static uint32_t t_wall, t_arm, t_fiq, t_mix, t_frame, t_most, t_prepare, t_wait, t_call, t_chunk, t_mark, t_fiq_at;
static unsigned frames, made, dry, dropped, refilled, lo = RING, hi, voices, on_me, taken, calls_waited, longer;
static unsigned low;                /* frames made longer as the queue held less than a frame */
static volatile unsigned ran_dry;   /* blocks played as silence, from the start */

/* CVS2_SNDFILL: frames made between the game's by the sound out thread, under fill_sema */
#define FILL_LATE 25000             /* us after the game's last frame before one is made, or sooner when the output
                                       would run dry for want of it */
static SceUID fill_sema = -1;
static int fill_calls;              /* the game's sound calls under way */
static int fill_held = 1;           /* none until the game's next frame (a switch, the start) */
static uint32_t frame_at;           /* when the game's last frame was handed over */
static volatile unsigned extra_made;
static unsigned extra_paid, between;

static uint32_t now(void) {
    return sceKernelGetSystemTimeLow();
}

/* the calling thread's own time, in us: none of the threads' that preempt it */
static int run_clocks;

static uint32_t run_time(void) {
    SceKernelThreadRunStatus st;
    st.size = sizeof st;
    return sceKernelReferThreadRunStatus(0, &st) == 0 ? st.runClocks.low : 0;
}

static uint32_t cpu(void) {
    return run_clocks ? run_time() : now();
}

/* the run time used if it moves while the thread runs (PPSSPP's does not) */
static void clocks_check(void) {
    uint32_t r = run_time(), w = now();
    while (now() - w < 2000) {
    }
    run_clocks = run_time() != r;
    host_log("audio: timed by %s", run_clocks ? "the threads' own run time" : "the clock (the threads' run time stands still)");
}

/* aica_render's steps: the sound CPU from a chunk's start (its timer's interrupts among it), then the channels' mix */
static void perf(int at) {
    uint32_t t = cpu();
    switch (at) {
    case AICA_PERF_CHUNK:
        t_chunk = t;
        break;
    case AICA_PERF_ARM_END:
        t_arm += t - t_chunk;
        t_mark = t;
        break;
    case AICA_PERF_MIX_END:
        t_mix += t - t_mark;
        break;
    case AICA_PERF_FIQ:
        t_fiq_at = t;
        break;
    case AICA_PERF_FIQ_END:
        t_fiq += t - t_fiq_at;
        break;
    }
}

/* ---- the WAV ---- */

static void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void wav_header(void) {
    uint8_t h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
                      0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a' };
    put32(h + 4, 36 + wav_samples * 4);
    put32(h + 24, SND_RATE);
    put32(h + 28, SND_RATE * 4);
    put32(h + 40, wav_samples * 4);
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 1, 44, wav);
    fseek(wav, 0, SEEK_END);
}

static void wav_open(void) {
    if (getenv("CVS2_WAV") != NULL && (wav = fopen(getenv("CVS2_WAV"), "wb")) != NULL) {
        setvbuf(wav, NULL, _IOFBF, 64 << 10);
        wav_header();
        host_log("audio: the sound saved in %s", getenv("CVS2_WAV"));
    }
}

/* ---- the output ---- */

static void ring_put(const int16_t* s, uint32_t n) {
    uint32_t at = head % RING, first = RING - at < n ? RING - at : n;
    memcpy(ring + at * 2, s, first * 4);
    memcpy(ring, s + first * 2, (n - first) * 4);
    head += n;
}

/* CVS2_SNDJUMP=n (n lines at most, 40 by default; 0 none): a sample more than JUMP from the one before in what goes
   to sceAudio, all counted; where two pieces meet (or with CVS2_SNDJUMP_IN=1 anywhere), kept by the sound out thread
   with what made it and logged by the game's at its next frame */
enum { BY_SOUND, BY_GAME, BY_ME, BY_TAKEN, BY_FILL, BY_QUIET, BY_DRY, BY_GONE };
#define JUMP 12000
#define SPANS 64
typedef struct {
    uint32_t at;                    /* its first sample, from the start */
    uint32_t t;                     /* when it was queued, in us */
    unsigned frame;                 /* the game's frame when it was queued */
    uint16_t q;                     /* the samples queued before it */
    int16_t stretch;                /* in thousandths of a percent */
    uint8_t by, out, fade;          /* what made it, whether the sound out thread did, whether it was faded in */
} SPAN;
static SPAN spans[SPANS];           /* the ring's, from what was put last */
static volatile unsigned span_n;

static void span_add(int by, int fade) {
    SPAN* s = &spans[span_n % SPANS];
    s->at = head;
    s->t = now();
    s->q = (uint16_t)(head - tail);
    s->frame = host_frame();
    s->stretch = (int16_t)(stretch * 100000.0f);
    s->by = (uint8_t)by;
    s->out = sceKernelGetThreadId() == player;
    s->fade = (uint8_t)fade;
    span_n++;
}

static void span_of(uint32_t p, SPAN* s) {
    unsigned n = span_n, k;
    for (k = 1; k <= SPANS && k <= n; k++) {
        if ((int32_t)(p - spans[(n - k) % SPANS].at) >= 0) {
            *s = spans[(n - k) % SPANS];
            return;
        }
    }
    memset(s, 0, sizeof *s);
    s->by = BY_GONE;
}

#define JUMPS_SEEN 16
static struct {
    unsigned frame, more, into;
    int d, ch;
    SPAN now, before;
} jump_seen[JUMPS_SEEN];
static volatile unsigned jump_put, jumps, edges;
static unsigned jump_got, jump_left = 40, jumps_was, edges_was;
static int jump_in;                 /* CVS2_SNDJUMP_IN=1: the lines for jumps inside a frame too, not only where two meet */

/* whether sample q is where a piece begins, or the one after (the stretch's first sample is the frame before's) */
static int span_edge(uint32_t q) {
    unsigned n = span_n, k;
    for (k = 1; k <= SPANS && k <= n; k++) {
        uint32_t d = q - spans[(n - k) % SPANS].at;
        if (d <= 1) {
            return 1;
        }
        if ((int32_t)d > 1) {
            return 0;
        }
    }
    return 0;
}

/* a block played: its first `ring_n` samples the ring's from `p` on, the rest the dry fade */
static void jump_check(const int16_t* b, uint32_t p, int ring_n) {
    static int16_t last[2];
    static int last_ring;
    static uint32_t last_p;
    int i, c, first = -1, ch = 0, d_first = 0;
    unsigned more = 0;
    for (i = 0; i < BLOCK; i++) {
        for (c = 0; c < 2; c++) {
            int d = b[i * 2 + c] - last[c];
            last[c] = b[i * 2 + c];
            if (d > JUMP || d < -JUMP) {
                int edge = i >= ring_n || (i == 0 && !last_ring) || span_edge(p + (uint32_t)i);
                jumps++;
                edges += edge;
                if (first < 0 && (edge || jump_in)) {
                    first = i;
                    ch = c;
                    d_first = d;
                } else {
                    more++;
                }
            }
        }
    }
    if (first >= 0 && jump_left > 0) {
        unsigned k = jump_put % JUMPS_SEEN;
        jump_seen[k].frame = host_frame();
        jump_seen[k].more = more;
        jump_seen[k].d = d_first;
        jump_seen[k].ch = ch;
        if (first < ring_n) {
            span_of(p + (uint32_t)first, &jump_seen[k].now);
            jump_seen[k].into = p + (uint32_t)first - jump_seen[k].now.at;
        } else {
            memset(&jump_seen[k].now, 0, sizeof jump_seen[k].now);
            jump_seen[k].now.by = BY_DRY;
            jump_seen[k].into = (unsigned)(first - ring_n);
        }
        if (first > 0 ? first - 1 < ring_n : last_ring) {
            span_of(first > 0 ? p + (uint32_t)first - 1 : last_p, &jump_seen[k].before);
        } else {
            memset(&jump_seen[k].before, 0, sizeof jump_seen[k].before);
            jump_seen[k].before.by = BY_DRY;
        }
        jump_put++;
    }
    last_ring = ring_n == BLOCK;
    last_p = p + BLOCK - 1;
}

static const char* span_name(const SPAN* s, char* buf, size_t size) {
    static const char* const by[] = { "the sound thread's frame", "the game thread's frame", "the ME's frame",
                                      "a frame taken back from the ME", "a frame between the game's",
                                      "the silence put ahead", "the dry fade", "something no longer listed" };
    if (s->by >= BY_DRY) {
        return by[s->by & 7];
    }
    snprintf(buf, size, "%s at frame %u (stretch %+.3f%%%s%s)", by[s->by], s->frame, s->stretch / 1000.0,
             s->out ? ", by the sound out thread" : "", s->fade ? ", faded in" : "");
    return buf;
}

static void jump_log(void) {
    unsigned put = jump_put;
    char a[160], b[160];
    if (put - jump_got > JUMPS_SEEN) {
        jump_got = put - JUMPS_SEEN;
    }
    while (jump_got != put && jump_left > 0) {
        unsigned i = jump_got++ % JUMPS_SEEN;
        const SPAN *now = &jump_seen[i].now, *before = &jump_seen[i].before;
        jump_left--;
        if (now->by == before->by && now->at == before->at) {
            host_log("audio: a jump of %+d on the %s at frame %u, %u samples into %s; %u more in the block",
                     jump_seen[i].d, jump_seen[i].ch ? "right" : "left", jump_seen[i].frame, jump_seen[i].into,
                     span_name(now, a, sizeof a), jump_seen[i].more);
        } else {
            host_log("audio: a jump of %+d on the %s at frame %u, from %s into %s; %u more in the block",
                     jump_seen[i].d, jump_seen[i].ch ? "right" : "left", jump_seen[i].frame,
                     span_name(before, b, sizeof b), span_name(now, a, sizeof a), jump_seen[i].more);
        }
    }
    jump_got = put;
}

/* the frame's samples at (1 + stretch) times their number, between each pair in a straight line */
static uint32_t resample(const int16_t* in, uint32_t n, int16_t* out, uint32_t step) {
    uint32_t o = 0;
    int c;
    while (o < MOST && pos >> 16 < n) {
        uint32_t i = pos >> 16;
        int32_t f = (int32_t)(pos & 0xFFFF) >> 1;
        for (c = 0; c < 2; c++) {
            int32_t a = i == 0 ? in_last[c] : in[(i - 1) * 2 + c], b = in[i * 2 + c];
            out[o * 2 + c] = (int16_t)(a + ((b - a) * f >> 15));
        }
        o++;
        pos += step;
    }
    pos = pos >> 16 < n ? 0 : pos - (n << 16);
    in_last[0] = in[(n - 1) * 2];
    in_last[1] = in[(n - 1) * 2 + 1];
    return o;
}

/* into the ring at a rate that holds the queue near TARGET: after it has run dry, silence is put ahead to fill it
   again; far too full, the frame is dropped */
static void queue(const int16_t* s, uint32_t n, int by) {
    static const int16_t quiet[(TARGET - FRAME) * 2];
    static int16_t out[MOST * 2] __attribute__((aligned(64)));
    static unsigned dry_seen;
    int rest = sceAudioGetChannelRestLen(channel), fade = 0;
    uint32_t used = head - tail, queued = used + (rest > 0 ? (uint32_t)rest : 0), o, i;
    if (ran_dry != dry_seen) {
        dry_seen = ran_dry;
        if (queued < TARGET - FRAME) {
            span_add(BY_QUIET, 0);
            if (used > 0) {
                /* a frame put since it ran dry is still to play: the silence starts from its last sample, brought
                   down, not with a step (one of the PSP's at a load's long frame was 17009) */
                const int16_t* e = &ring[(head - 1) % RING * 2];
                uint32_t k = TARGET - FRAME - queued < FADE ? TARGET - FRAME - queued : FADE;
                for (i = 0; i < k; i++) {
                    out[i * 2] = (int16_t)(e[0] * (int32_t)(k - 1 - i) / (int32_t)k);
                    out[i * 2 + 1] = (int16_t)(e[1] * (int32_t)(k - 1 - i) / (int32_t)k);
                }
                ring_put(out, k);
                queued += k;
            }
            ring_put(quiet, TARGET - FRAME - queued);
            refilled++;
            queued = TARGET - FRAME;
            fade = 1;
        }
        level = queued;
    } else if (used + MOST > RING) {
        level = TARGET;
        dropped++;
        return;
    }
    level = level < 0 ? queued : level + (queued - level) * 0.05f;
    stretch = (TARGET - level) * (0.0025f / FRAME);
    stretch = stretch > 0.005f ? 0.005f : stretch < -0.005f ? -0.005f : stretch;
    s_lo = stretch < s_lo ? stretch : s_lo;
    s_hi = stretch > s_hi ? stretch : s_hi;
    o = resample(s, n, out, (uint32_t)(65536.0f / (1.0f + stretch) + 0.5f));
    for (i = 0; fade && i < FADE && i < o; i++) {
        out[i * 2] = (int16_t)(out[i * 2] * (int32_t)i / FADE);     /* from the silence put ahead, brought up */
        out[i * 2 + 1] = (int16_t)(out[i * 2 + 1] * (int32_t)i / FADE);
    }
    span_add(by, fade);
    ring_put(out, o);
}

static void publish(const int16_t* s, int n, int by);
static int is_done(void);
static int me_claim(void);
static void me_publish(void);

/* a frame between the game's, when the game has been away long enough (or the output has less than a block left)
   and is in no sound call, and no frame of its is being made. The game's last frame, if the ME has made it, is taken first (its end is seen only at the next
   list's post) */
static unsigned fill_refused;      /* frames between the game's that snd_frame_extra refused (the music not read) */
static unsigned armed_here;         /* the game's frames for the ME made by the sound out thread, the game late */
static int me_take(int from);
static void make_here(void);
static volatile int in_frame;       /* the game's thread making its frame's start (the ADX's decoding, its music waits) */
static unsigned fill_locked;        /* the fill's tries since the game's last frame that found its lock taken */
static volatile uint32_t me_at;     /* when the ME's frame was given to it */

static void fill_try(uint32_t used) {
    const int16_t* s;
    int n;
    if (sceKernelPollSema(fill_sema, 1) < 0) {
        fill_locked++;
        return;
    }
    if (!fill_held && fill_calls == 0 && (used < BLOCK || now() - frame_at > FILL_LATE)) {
        if (me_frame == ON_ME && psp_render_me_after_ended() && me_claim()) {
            me_publish();
        } else if (me_frame == ARMED && me_take(ARMED)) {
            make_here();    /* the game's frame, its list not yet given to the ME (a load's long frame) */
            armed_here++;
        } else if (me_frame == FREE && (!threaded || is_done())) {
            if ((n = snd_frame_extra(&s)) > 0) {
                publish(s, n, BY_FILL);
                extra_made++;
                between++;
            } else {
                fill_refused++;
            }
        }
    }
    sceKernelSignalSema(fill_sema, 1);
}

/* CVS2_SNDDRY=n (n lines at most, 40 by default; 0 none): each time the output runs dry, why no frame was there,
   kept by the sound out thread and logged by the game's at its next frame */
#define DRY_SEEN 16
#define DRY_SPANS 6                 /* the pieces played up to it, logged with it */
static struct {
    unsigned frame, late_us, calls, held, me, refused, in_frame, locked, me_done;
    uint32_t me_given;
    uint32_t t, tail, head;
    SPAN last[DRY_SPANS];
} dry_seen[DRY_SEEN];
static volatile unsigned dry_put;
static unsigned dry_got, dry_left = 40;

static void dry_note(void) {
    unsigned i = dry_put % DRY_SEEN, n = span_n, k;
    for (k = 0; k < DRY_SPANS; k++) {
        if (k < n && k < SPANS) {
            dry_seen[i].last[k] = spans[(n - 1 - k) % SPANS];
        } else {
            memset(&dry_seen[i].last[k], 0, sizeof dry_seen[i].last[k]);
            dry_seen[i].last[k].by = BY_GONE;
        }
    }
    dry_seen[i].t = now();
    dry_seen[i].tail = tail;
    dry_seen[i].head = head;
    dry_seen[i].frame = host_frame();
    dry_seen[i].late_us = now() - frame_at;
    dry_seen[i].calls = fill_calls;
    dry_seen[i].held = fill_held;
    dry_seen[i].me = me_frame;
    dry_seen[i].me_given = now() - me_at;
    dry_seen[i].me_done = psp_render_me_after_ended();
    dry_seen[i].locked = fill_locked;
    dry_seen[i].refused = fill_refused;
    dry_seen[i].in_frame = in_frame;
    dry_put++;
}

/* the pieces played up to a dry, the oldest first: the game's frame each was queued at, what made it, its samples,
   how long before the dry it was queued and the samples queued before it */
static void dry_pieces(unsigned i) {
    static const char* const by[] = { "sound", "game", "ME", "taken", "between", "silence", "fade", "?" };
    char line[600] = "nothing queued yet";
    int k, at = 0;
    uint32_t end = dry_seen[i].head;
    uint32_t len[DRY_SPANS];
    for (k = 0; k < DRY_SPANS; k++) {
        len[k] = dry_seen[i].last[k].by == BY_GONE ? 0 : end - dry_seen[i].last[k].at;
        end = dry_seen[i].last[k].at;
    }
    for (k = DRY_SPANS - 1; k >= 0 && at < (int)sizeof line - 80; k--) {
        const SPAN* s = &dry_seen[i].last[k];
        if (s->by == BY_GONE) {
            continue;
        }
        at += snprintf(line + at, sizeof line - (size_t)at, "%s%u %s %lu (%.1f ms before, %u queued)",
                       at > 0 ? "; " : "", s->frame, by[s->by & 7], (unsigned long)len[k],
                       (dry_seen[i].t - s->t) / 1000.0, s->q);
    }
    host_log("audio: up to it (%lu samples left): %s", (unsigned long)(dry_seen[i].head - dry_seen[i].tail), line);
}

static void dry_log(void) {
    static const char* const me_names[] = { "none", "to be made on the ME", "on the ME", "taken back" };
    static unsigned refused_was;
    unsigned put = dry_put;
    if (put - dry_got > DRY_SEEN) {
        dry_got = put - DRY_SEEN;
    }
    while (dry_got != put && dry_left > 0) {
        unsigned i = dry_got++ % DRY_SEEN;
        dry_left--;
        char given[64] = "";
        if ((dry_seen[i].me & 3) == ON_ME) {
            snprintf(given, sizeof given, " (given %.1f ms before, its job %s)", dry_seen[i].me_given / 1000.0,
                     dry_seen[i].me_done ? "ended" : "not ended");
        }
        host_log("audio: ran dry at frame %u, the game's frame %u us late; %s%s; ME frame %s%s; the fill's lock taken "
                 "%u times; %u refused as the music wasn't read", dry_seen[i].frame, dry_seen[i].late_us,
                 dry_seen[i].in_frame ? "the game making its frame (ADX)"
                 : dry_seen[i].calls ? "the game in a sound call" : "no sound call",
                 dry_seen[i].held ? ", the frames held" : "", me_names[dry_seen[i].me & 3], given, dry_seen[i].locked,
                 dry_seen[i].refused - refused_was);
        refused_was = dry_seen[i].refused;
        dry_pieces(i);
    }
    dry_got = put;
}

static void fill_lock(void) {
    if (fill) {
        sceKernelWaitSema(fill_sema, 1, NULL);
    }
}

static void fill_unlock(void) {
    if (fill) {
        sceKernelSignalSema(fill_sema, 1);
    }
}

/* the game's sound calls (snd_nl.c's, and the ADX player's: host_snd_hold), counted, on its own thread only */
static void call_begin(void) {
    if (fill && sceKernelGetThreadId() != maker && sceKernelGetThreadId() != player) {
        fill_lock();
        fill_calls++;
        fill_unlock();
    }
}

static void call_end(void) {
    if (fill && sceKernelGetThreadId() != maker && sceKernelGetThreadId() != player) {
        fill_lock();
        fill_calls--;
        fill_unlock();
    }
}

void host_snd_hold(int hold) {
    if (hold) {
        call_begin();
    } else {
        call_end();
    }
}

/* two blocks in turn: sceAudio gives the thread back as a block starts to play, and reads it until its end */
static int play_thread(SceSize args, void* argp) {
    static int16_t blocks[2][BLOCK * 2] __attribute__((aligned(64)));
    int i, c, n, turn = 0, was_dry = 0;
    uint32_t fcr, p;
    (void)args;
    (void)argp;
    /* the game thread's rounding, for the frames made here (main_psp.c's fpu_setup) */
    __asm__ volatile("cfc1 %0, $31" : "=r"(fcr));
    fcr = (fcr & ~0x00000F83u) | 0x01000000u;
    __asm__ volatile("ctc1 %0, $31" : : "r"(fcr));
    while (!quit) {
        int16_t *block = blocks[turn], *before = blocks[!turn];
        uint32_t used = head - tail;
        coro_psp_fpu_keep("the sound out thread's block");
        if (fill && used < TARGET) {
            fill_try(used);
            used = head - tail;
        }
        lo = used < lo ? used : lo;
        hi = used > hi ? used : hi;
        p = tail;
        n = used >= BLOCK ? BLOCK : (int)used;
        for (i = 0; i < n; i++) {
            uint32_t at = (p + (uint32_t)i) % RING;
            block[i * 2] = ring[at * 2];
            block[i * 2 + 1] = ring[at * 2 + 1];
        }
        tail += (uint32_t)n;
        if (n == BLOCK) {
            was_dry = 0;
        } else {
            /* run dry: what is left played, then its last sample brought down to silence, not cut */
            for (c = 0; c < 2; c++) {
                int32_t v = n > 0 ? block[(n - 1) * 2 + c] : before[(BLOCK - 1) * 2 + c];   /* or the block before's */
                for (i = n; i < BLOCK; i++) {
                    block[i * 2 + c] = i - n >= FADE ? 0 : (int16_t)(v * (FADE - (i - n)) / FADE);
                }
            }
            if (!was_dry) {
                dry_note();
            }
            was_dry = 1;
            dry++;
            ran_dry++;
        }
        jump_check(block, p, n);
        sceAudioOutputPannedBlocking(channel, VOLUME, VOLUME, block);
        turn = !turn;
    }
    return 0;
}

/* ---- making the frames ---- */

/* a frame's samples saved and queued */
static void publish(const int16_t* s, int n, int by) {
    AICA_STATS st;
    aica_stats(&st);
    voices += st.active_channels;
    made++;
    if (n <= 0) {
        return;
    }
    if (wav != NULL) {
        fwrite(s, 4, (size_t)n, wav);
        wav_samples += (uint32_t)n;
    }
    if (channel >= 0) {
        queue(s, (uint32_t)n, by);
    }
}

static void make(int by) {
    const int16_t* s;
    uint32_t t0 = cpu(), w0 = now();
    int n = snd_frame(&s);
    uint32_t t = cpu() - t0;
    t_wall += now() - w0;
    t_frame += t;
    t_most = t > t_most ? t : t_most;
    publish(s, n, by);
}

/* the calls kept while the frame was made, in their order; any sound call they make runs at once */
static void run_pending(void) {
    int i;
    sceKernelWaitSema(lock, 1, NULL);
    for (i = 0; i < pending_n; i++) {
        sceKernelSignalSema(lock, 1);
        pending[i].work(pending[i].a, pending[i].b);
        sceKernelWaitSema(lock, 1, NULL);
    }
    pending_n = 0;
    sceKernelSignalSema(lock, 1);
}

static int is_done(void) {
    u32 bits;
    return sceKernelPollEventFlag(flags, DONE, PSP_EVENT_WAITOR, &bits) == 0;
}

static int make_thread(SceSize args, void* argp) {
    uint32_t fcr;
    (void)args;
    (void)argp;
    /* the game thread's rounding (main_psp.c's fpu_setup) */
    __asm__ volatile("cfc1 %0, $31" : "=r"(fcr));
    fcr = (fcr & ~0x00000F83u) | 0x01000000u;
    __asm__ volatile("ctc1 %0, $31" : : "r"(fcr));
    for (;;) {
        sceKernelWaitEventFlag(flags, GO, PSP_EVENT_WAITOR | PSP_EVENT_WAITCLEAR, NULL, NULL);
        if (quit) {
            break;
        }
        coro_psp_fpu_keep("the sound thread's frame");
        make(BY_SOUND);
        run_pending();
        sceKernelSetEventFlag(flags, DONE);
    }
    return 0;
}

/* the ME's job, after the frame's list: nothing logged, timed or called into the kernel */
static void me_job(void* arg) {
    (void)arg;
    me_out.n = snd_frame(&me_out.s);
}

static void frame(int me);

/* The ME's job is given to it by the kicker once it has the list, which it comes to only after the GE has drawn the
   frame before: a frame the GE takes long over (a wipe's bars over the stage) makes the next frame's sound late on
   the ME however quick its list. CVS2_SNDME_SLOW=us (12000 unless set; 0 never): where the last frame's job was
   given that long after its list was, this frame's sound is made by the sound thread on the main CPU instead, raised
   above the game's for it. The time is taken every frame, the job given or not */
static uint32_t slow_us = 12000;
static unsigned kept_off;           /* frames so made, over each REPORT */
static volatile uint32_t list_at;   /* when the frame's list was given to the ME */
static volatile uint32_t given_us;  /* the last frame's list to its job's giving, as the kicker came to it */
static uint32_t given_sum, given_most, given_n, given_over;
static int maker_prio, maker_up;    /* the sound thread's priority below the game's, and whether it is above it now */

/* once the frame's list is given to the ME (psp_render.c), the last frame's sound made there ended */
static void before_list(int on_me) {
    list_at = now();
    if (due) {
        int slow = on_me && slow_us != 0 && given_us > slow_us;
        kept_off += (unsigned)slow;
        if (slow != maker_up) {
            /* a frame kept off the ME is made at once, above the game's thread, which would otherwise run its own
               frame first: the frame is the GE's to wait for, not the main CPU's */
            sceKernelChangeThreadPriority(maker, slow ? maker_prio - 2 : maker_prio);
            maker_up = slow;
        }
        frame(on_me && !slow);
    }
}

/* CVS2_SNDME_TIME=1: the ME's job from its post to its end, as a thread above the game's sees it */
static volatile uint32_t me_ended;
static uint32_t me_sum, me_most, me_n;

static int me_watch(SceSize args, void* argp) {
    (void)args;
    (void)argp;
    while (!quit) {
        if (me_frame == ON_ME && !me_ended && psp_me_wait(0)) {
            uint32_t d = now() - me_at;
            me_ended = 1;
            me_sum += d;
            me_most = d > me_most ? d : me_most;
            me_n++;
        }
        sceKernelDelayThread(200);
    }
    return 0;
}

/* on the main CPU just before the job is given to the ME (the kicker's thread, above the game's) */
static int me_ready(void* arg) {
    unsigned s;
    int ready;
    (void)arg;
    given_us = now() - list_at;
    given_sum += given_us;
    given_most = given_us > given_most ? given_us : given_most;
    given_n++;
    given_over += slow_us != 0 && given_us > slow_us;
    s = sceKernelCpuSuspendIntr();      /* against the sound out thread's take (fill_try), which can preempt this */
    ready = me_frame == ARMED;
    if (ready) {
        me_frame = ON_ME;
    }
    sceKernelCpuResumeIntr(s);
    if (ready) {
        me_at = now();
        me_ended = 0;
    }
    return ready;
}

/* the ME's frame in state from taken by this thread to finish (HERE): 1 if it was in that state */
static int me_take(int from) {
    unsigned s = sceKernelCpuSuspendIntr();
    int took = me_frame == from;
    if (took) {
        me_frame = HERE;
    }
    sceKernelCpuResumeIntr(s);
    return took;
}

/* the frame meant for the ME, taken, made on this thread */
static void make_here(void) {
    make(BY_TAKEN);
    taken++;
    me_frame = FREE;
    run_pending();
}

/* the ME's frame taken by one thread only: the game's (me_done) or the sound out thread's (fill_try) */
static int me_claim(void) {
    return me_take(ON_ME);
}

/* what the ME wrote read from RAM */
static void me_publish(void) {
    sceKernelDcacheWritebackInvalidateAll();
    publish(me_out.s, me_out.n, BY_ME);
    on_me++;
    me_frame = FREE;
    run_pending();
}

/* the job ended, on the game's thread */
static void me_done(void* arg) {
    (void)arg;
    if (me_claim()) {
        me_publish();
    }
}

/* the frame being made finished, and the calls kept meanwhile run: before the game's next call that reads or changes
   the sound, and before the next frame. A frame not yet given to the ME is made here */
static void settle(void) {
    uint32_t t0;
    if (sceKernelGetThreadId() == maker) {
        return;     /* the maker's own calls (pending work) wait for nothing */
    }
    if (threaded && !is_done()) {
        t0 = now();
        sceKernelWaitEventFlag(flags, DONE, PSP_EVENT_WAITOR, NULL, NULL);
        t_wait += now() - t0;
        return;
    }
    if (me_frame == FREE) {
        return;
    }
    t0 = now();
    if (me_take(ARMED)) {
        make_here();        /* not given to the ME after all: the kicker can't give it now */
    } else if (me_frame == ON_ME) {
        psp_render_me_after_wait();     /* its end taken by me_done here, or by the sound out thread */
        if (me_take(ON_ME)) {
            make_here();    /* the ME didn't make it after all */
        }
    }
    while (me_frame != FREE) {
        sceKernelDelayThread(100);      /* the sound out thread finishing it */
    }
    t_wait += now() - t0;
}

/* a sound call from the game */
static void call_sync(void) {
    uint32_t t0 = now();
    int busy = (threaded && !is_done()) || me_frame != FREE;
    settle();
    if (busy && sceKernelGetThreadId() != maker) {
        calls_waited++;
        t_call += now() - t0;
    }
}

/* the game's calls at a frame's start, kept to run after the frame being made */
static int defer(SND_WORK work, int a, int b) {
    int taken_here = 0;
    sceKernelWaitSema(lock, 1, NULL);
    if (((threaded && !is_done()) || me_frame != FREE) && pending_n < 32) {
        pending[pending_n].work = work;
        pending[pending_n].a = a;
        pending[pending_n].b = b;
        pending_n++;
        taken_here = 1;
    }
    sceKernelSignalSema(lock, 1);
    return taken_here;
}

static double ms(uint32_t us) {
    return us / 1000.0 / REPORT;
}

static void report(void) {
    if (++frames % REPORT != 0 || !logged) {
        return;
    }
    host_log("audio: a frame %.2f ms, %.2f from start to end (sound CPU %.2f of which interrupts %.2f, channels %.2f with %.1f sounding; the "
             "most %.2f), ADX %.2f; %u of %u frames made on the ME, %u kept off it (its job given late), %u taken back; the game waited %.2f ms a frame, %.2f of it in %u calls; "
             "%u made longer (%u the queue low), %u between; queue %u to %u samples, stretch %+.2f%% to %+.2f%%, %u blocks dry, %u refilled, %u frames dropped; %u of the game's made by the sound out thread; %u jumps over %d played, %u of them where two pieces met",
             ms(t_frame), ms(t_wall), ms(t_arm), ms(t_fiq), ms(t_mix), made ? (double)voices / made : 0.0, t_most / 1000.0,
             ms(t_prepare), on_me, made, kept_off, taken, ms(t_wait), ms(t_call), calls_waited, longer, low, between, lo, hi, s_lo * 100.0, s_hi * 100.0, dry,
             refilled, dropped, armed_here, jumps - jumps_was, JUMP, edges - edges_was);
    jumps_was = jumps;
    edges_was = edges;
    if (given_n != 0) {
        host_log("audio: the ME's job given %.2f ms after the frame's list, the most %.2f, %u of %u over %.1f",
                 given_sum / 1000.0 / given_n, given_most / 1000.0, given_over, given_n, slow_us / 1000.0);
        given_sum = given_most = given_n = given_over = 0;
    }
    if (me_n != 0) {
        host_log("audio: the ME's job %.2f ms from its post to its end, the most %.2f, %u seen", me_sum / 1000.0 / me_n,
                 me_most / 1000.0, me_n);
        me_sum = me_most = me_n = 0;
    }
    t_wall = t_arm = t_fiq = t_mix = t_frame = t_most = t_prepare = t_wait = t_call = 0;
    made = on_me = kept_off = taken = calls_waited = longer = low = between = dry = dropped = refilled = hi = voices = 0;
    lo = RING;
    s_lo = s_hi = stretch;
}

/* the ME may make the sound: its data is on lines of its own, and nothing set logs or calls the kernel there */
static int me_allowed(void) {
    static const char* const off[] = { "CVS2_SNDDBG", "CVS2_SNDTRACE", "CVS2_DSPDUMP" };
    uintptr_t b = (uintptr_t)snd_lines_bss_begin, e = (uintptr_t)snd_lines_bss_end, a = (uintptr_t)&aica_ram;
    const char* native = getenv("CVS2_SNDNATIVE");
    int i;
    if (getenv("CVS2_SNDME") != NULL && atoi(getenv("CVS2_SNDME")) == 0) {
        return 0;
    }
    for (i = 0; i < (int)(sizeof off / sizeof *off); i++) {
        if (getenv(off[i]) != NULL) {
            host_log("audio: not on the ME with %s", off[i]);
            return 0;
        }
    }
    if ((native != NULL && (atoi(native) == 2 || atoi(native) == 4)) ||
        (getenv("CVS2_ARMJIT") != NULL && atoi(getenv("CVS2_ARMJIT")) != 0) ||
        (getenv("CVS2_ARMJIT2") != NULL && atoi(getenv("CVS2_ARMJIT2")) != 0)) {
        host_log("audio: not on the ME with the sound driver checked or translated");
        return 0;
    }
    if (a < b + 64 || a >= e || ((uintptr_t)snd_lines_data_begin & 63) || ((uintptr_t)snd_lines_data_end & 63) ||
        (b & 63) || (e & 63)) {
        host_log("audio: not on the ME: the sound's data isn't on lines of its own (%08X %08X %08X)", (unsigned)b,
                 (unsigned)a, (unsigned)e);
        return 0;
    }
    return 1;
}

/* ---- the front end's ---- */

void psp_audio_init(void) {
    int prio = sceKernelGetThreadCurrentPriority();
    static const char* const defaults[][2] = {
        { "CVS2_ARMFAST", "1" },        /* the same sound, at half the sound CPU's cost */
        { "CVS2_SNDNATIVE", "3" },      /* the sound driver as C, as on the 3DS: its sounds a little sooner, a third
                                           the cost */
        { "CVS2_SNDCHUNK", "64" },      /* the channels mixed 64 samples at a time: near the same, 40% less */
    };
    int i;
    if (on || !snd_enabled()) {
        return;
    }
    for (i = 0; i < (int)(sizeof defaults / sizeof *defaults); i++) {
        if (getenv(defaults[i][0]) == NULL) {
            setenv(defaults[i][0], defaults[i][1], 0);
            host_log("default: %s=%s", defaults[i][0], defaults[i][1]);
        }
    }
    wav_open();
    paced = wav == NULL && (getenv("CVS2_SNDPACE") == NULL || atoi(getenv("CVS2_SNDPACE")) != 0);
    /* the times in the log: in a test run, or with CVS2_SNDLOG=1 */
    logged = getenv("CVS2_SNDLOG") != NULL ? atoi(getenv("CVS2_SNDLOG")) != 0
                                           : getenv("CVS2_FRAMES") != NULL || getenv("CVS2_SHOT") != NULL;
    channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, BLOCK, PSP_AUDIO_FORMAT_STEREO);
    if (channel < 0) {
        host_log("audio: no channel (%08X): the sound made, not played", (unsigned)channel);
    } else {
        player = sceKernelCreateThread("sound out", play_thread, 0x10, 0x4000, PSP_THREAD_ATTR_USER, NULL);
        if (player >= 0) {
            sceKernelStartThread(player, 0, NULL);
        }
    }
    if (getenv("CVS2_SNDME_SLOW") != NULL) {
        slow_us = (uint32_t)atoi(getenv("CVS2_SNDME_SLOW"));
    }
    if (getenv("CVS2_SNDDRY") != NULL) {
        dry_left = (unsigned)atoi(getenv("CVS2_SNDDRY"));
    }
    if (getenv("CVS2_SNDJUMP") != NULL) {
        jump_left = (unsigned)atoi(getenv("CVS2_SNDJUMP"));
    }
    if (getenv("CVS2_SNDJUMP_IN") != NULL) {
        jump_in = atoi(getenv("CVS2_SNDJUMP_IN")) != 0;
    }
    fill = getenv("CVS2_SNDFILL") != NULL ? atoi(getenv("CVS2_SNDFILL")) != 0
                                          : getenv("CVS2_FRAMES") == NULL && getenv("CVS2_SHOT") == NULL;
    fill = fill && wav == NULL && channel >= 0 && (fill_sema = sceKernelCreateSema("sound fill", 0, 1, 1, NULL)) >= 0;
    flags = sceKernelCreateEventFlag("sound", PSP_EVENT_WAITMULTIPLE, DONE, NULL);
    lock = sceKernelCreateSema("sound", 0, 1, 1, NULL);
    threaded = getenv("CVS2_SNDTHREAD") == NULL || atoi(getenv("CVS2_SNDTHREAD")) != 0;
    if (threaded && flags >= 0 && lock >= 0) {
        maker_prio = prio + 1;
        maker = sceKernelCreateThread("sound", make_thread, maker_prio, 0x10000, PSP_THREAD_ATTR_USER, NULL);
        threaded = maker >= 0 && sceKernelStartThread(maker, 0, NULL) >= 0;
    } else {
        threaded = 0;
    }
    me_use = threaded && me_allowed();
    if (me_use) {
        snd_drv_quiet(1);
        psp_render_me_after(me_job, me_ready, me_done, NULL);
        psp_render_me_before(before_list);
        if (getenv("CVS2_SNDME_TIME") != NULL && atoi(getenv("CVS2_SNDME_TIME")) != 0) {
            SceUID w = sceKernelCreateThread("sound ME watch", me_watch, prio - 2, 0x2000, PSP_THREAD_ATTR_USER, NULL);
            if (w >= 0) {
                sceKernelStartThread(w, 0, NULL);
            }
        }
    }
    if (logged) {
        clocks_check();
        if (!me_use) {
            aica_perf = perf;   /* the ME can't time it */
        }
    }
    host_log("audio: sceAudio channel %d, the sound made on %s", channel,
             me_use ? "the Media Engine after each list there, else a thread below the game's"
                    : threaded ? "a thread below the game's" : "the game's thread");
    if (fill) {
        host_log("audio: frames made between the game's while it stops, by the sound out thread (CVS2_SNDFILL)");
    }
    on = 1;
}

/* CVS2_SNDPACE (on in play, unless 0; never with CVS2_WAV): the sound kept to the screen's time, as the sound CPU
   keeps its own: where the game's frames fall behind the vblanks, the next frames' sound made longer, up to twice.
   A frame made with less than a frame queued is made twice as long whatever is owed: after a load the frames between
   pay for more than the vblanks it missed, and a run of slow frames after it would empty the queue before the time
   owed came back */
static void pace(void) {
    static unsigned last_v;
    static int32_t owed;
    unsigned v = sceDisplayGetVcount();
    int32_t more = 0;
    if (last_v != 0) {
        owed += ((int32_t)(v - last_v) - 1) * SND_FRAME_US;
        owed = owed < -SND_FRAME_US ? -SND_FRAME_US : owed > 4 * SND_FRAME_US ? 4 * SND_FRAME_US : owed;
        {
            unsigned x = extra_made;
            owed -= (int32_t)(x - extra_paid) * SND_FRAME_US;   /* the time the frames between made up */
            extra_paid = x;
        }
        if (head - tail < FRAME) {
            more = SND_FRAME_US;
            owed -= more;
            longer++;
            low++;
        } else if (level > TARGET + FRAME) {
            owed = owed < 0 ? owed : 0;
        } else if (owed > SND_FRAME_US / 4) {
            more = owed < SND_FRAME_US ? owed : SND_FRAME_US;
            owed -= more;
            longer++;
        }
    }
    last_v = v;
    snd_set_frame_us(SND_FRAME_US + (uint32_t)more);
}

/* the game's frame's end: the frame before's sound finished, this one's begun, on the ME after the frame's list when
   me says so */
static void frame(int me) {
    uint32_t t0;
    due = 0;
    dc_adx_before_frame();      /* a song's first piece waited for before the lock, so the fill can go on */
    fill_lock();
    in_frame = 1;
    settle();
    if (paced) {
        pace();
    }
    t0 = cpu();
    snd_prepare();
    t_prepare += cpu() - t0;
    report();
    dry_log();
    jump_log();
    snd_set_sync(call_sync);    /* again after a switch, which puts the sound's state back */
    snd_set_defer(defer);
    if (fill) {
        snd_set_calls(call_begin, call_end);
    }
    if (!threaded) {
        make(BY_GAME);
    } else if (me) {
        me_frame = ARMED;
    } else {
        sceKernelClearEventFlag(flags, ~(u32)DONE);
        sceKernelSetEventFlag(flags, GO);
    }
    frame_at = now();
    fill_locked = 0;
    fill_held = 0;
    in_frame = 0;
    fill_unlock();
}

void psp_audio_due(void) {
    due = on;
}

void psp_audio_frame(void) {
    if (due) {
        frame(0);
    }
}

/* the sound left alone until the game's next frame: none made between (a switch puts its state back) */
void psp_audio_idle(void) {
    if (on) {
        fill_lock();
        fill_held = 1;
        fill_unlock();
        settle();
    }
}

void psp_audio_exit(void) {
    if (!on) {
        return;
    }
    fill_lock();
    fill_held = 1;
    fill_unlock();
    settle();
    if (me_use) {
        psp_render_me_after(NULL, NULL, NULL, NULL);
        psp_render_me_before(NULL);
        me_use = 0;
    }
    if (threaded) {
        quit = 1;
        sceKernelSetEventFlag(flags, GO);
        sceKernelWaitThreadEnd(maker, NULL);
        sceKernelDeleteThread(maker);
        threaded = 0;
    }
    snd_set_sync(NULL);
    snd_set_defer(NULL);
    snd_set_calls(NULL, NULL);
    quit = 1;
    if (player >= 0 && channel >= 0) {
        sceKernelWaitThreadEnd(player, NULL);
        sceKernelDeleteThread(player);
        sceAudioChRelease(channel);
    }
    aica_perf = NULL;
    snd_close();
    if (wav != NULL) {
        wav_header();
        fclose(wav);
        wav = NULL;
    }
    on = 0;
}
