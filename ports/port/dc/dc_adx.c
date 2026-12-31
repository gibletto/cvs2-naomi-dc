/*
 * dc_adx.c  CRI's ADX player, the Dreamcast's music from the disc: one player, decoded a frame at a time on the
 * game's thread and mixed after the AICA. The game only waits on it, so what it reads back changes no frame. On the
 * 3DS with CVS2_ADX_THREAD=1, a file read ahead is decoded on the sound thread instead, as each frame is made.
 */

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "frame_log.h"
#include "adx.h"
#include "naomi_host.h"
#include "naomi_state.h"
#include "dc_sdk.h"
#include "snd.h"
#include "aica.h"

#ifdef __3DS__
#include <3ds.h>
#endif

/* a byte's two samples a pass, and a block's run at a time at the output's rate: the same samples, for the slower
   CPUs */
#if defined(__3DS__) || defined(PSP)
#define ADX_RUNS
#endif

/* the next piece read ahead on the disc's reader */
#if defined(__PSP__) || defined(CVS2_MISTER)
#define ADX_READ_AHEAD
#endif

#define ADX_SECTORS 16
#define ADX_BUF (ADX_SECTORS * GDD_SCT_SIZE)
#define ADX_BLOCK 18            /* a channel's 32 samples: a 16-bit scale and 16 bytes of 4-bit deltas */
#define TAIL_MOST 512           /* a stop's release: RR 31 is about 160 samples */
#if defined(__3DS__)
#define TAIL_READY(p) (!(p)->head)                      /* the header read */
#elif defined(__PSP__)
#define TAIL_READY(p) (!(p)->first)
#else
#define TAIL_READY(p) 1
#endif

Sint32 gdFsSeek(GDFS gd, Sint32 offset, Sint32 origin);    /* dc_gd.c */
GDFS dc_gd_open_host(const char* fname);

struct _adx_talk {
    Sint32 vol;                 /* 0.1 dB steps, 0 the file's own level */
    Sint32 stat;
    Sint32 pause;
    GDFS gd;
    uint32_t size;
    int ch;
    uint32_t rate;
    uint32_t total;             /* samples a channel */
    int loop;
    uint32_t loop_start, loop_end;
    uint32_t data;              /* the first block */
    int32_t coef1, coef2;
    float hist[2][2];          /* the last two samples as CRI's decoder keeps them: 65536 to a step, unrounded */
    int16_t dec[2][32];
    uint32_t sample;            /* the next sample to decode */
    int dec_left;
    uint32_t step, frac;        /* the file's rate against the output's, 16.16 */
    int16_t out[2];
    uint8_t buf[ADX_BUF];
    uint32_t buf_off, buf_len;  /* the file's bytes in buf */
    int head;                   /* the header still being read ahead (3DS) */
    char name[32];
#ifdef ADX_READ_AHEAD
    uint8_t next[ADX_BUF];      /* the piece after buf's, read ahead on the reader (psp_reader.c, mister_reader.c) */
    uint32_t next_off;
    int next_on;
#endif
#ifdef __PSP__
    int first;                  /* the first piece still on the reader, waited for before the game's frame's sound */
#endif
    int16_t tail[TAIL_MOST][2]; /* after a stop: the song's next samples as the two channels play them released */
    int tail_n, tail_at;
};

static struct _adx_talk player;

/* what the game asked of the music, in its state (ask), and what the player has done (done): a frame run again after
   a load (board_resim) only asks, and before the next frame that isn't, dc_adx_settle makes the player do what was
   asked where it differs. A start already heard (the same count and file) isn't made again */
typedef struct {
    uint32_t start;         /* the starts so far */
    Sint32 vol;
    Sint32 pause;
    int32_t on;             /* started and not stopped */
    char name[32];
} ADX_ASK;
static ADX_ASK adx_ask, adx_done;

static uint32_t be16(const uint8_t* p) {
    return (uint32_t)p[0] << 8 | p[1];
}

static uint32_t be32(const uint8_t* p) {
    return be16(p) << 16 | be16(p + 2);
}

#ifdef __3DS__
/* CVS2_ADX_FILL=1, with CVS2_ADX_AHEAD: the music mixed into the sound thread's frames between the game's too, from
   the pieces read ahead only. The player is the game thread's ADXT calls' and the sound thread's by turns, under
   fill.lock; a file that ends on the sound thread is closed by the game's. */
static struct {
    int on;                     /* the player shared with the sound thread, under lock */
    LightLock lock;
    int ended;                  /* a file ended, not closed yet */
    int extra;                  /* the sound thread mixing a frame between the game's */
    int between;                /* CVS2_ADX_FILL's frames between the game's made */
    int thread, threaded;       /* CVS2_ADX_THREAD; the file playing decoded on the sound thread */
    int sound;                  /* the sound thread mixing the game's frame */
    uint32_t made, unready, busy, blind;
} fill;

#define FILL_LOCK()                                                                                                    \
    do {                                                                                                               \
        if (fill.on) {                                                                                                 \
            LightLock_Lock(&fill.lock);                                                                                \
        }                                                                                                              \
    } while (0)
#define FILL_UNLOCK()                                                                                                  \
    do {                                                                                                               \
        if (fill.on) {                                                                                                 \
            LightLock_Unlock(&fill.lock);                                                                              \
        }                                                                                                              \
    } while (0)
#elif defined(__PSP__)
/* the player is the sound out thread's too, for frames between the game's (psp_audio.c): none is made while the
   game's ADXT calls change it */
#define FILL_LOCK() host_snd_hold(1)
#define FILL_UNLOCK() host_snd_hold(0)
static int extra_on;            /* a frame between the game's being mixed: nothing read, nothing closed */
#else
#define FILL_LOCK()
#define FILL_UNLOCK()
#endif

#ifdef __3DS__
/* CVS2_ADX_AHEAD=1: the file read ahead by ctr_stream.c, in pieces of ADX_SECTORS sectors that start one sector
   short of the last one's end, so that a block is always whole in one. The first piece is what the header was read
   with; after the piece with the last block played the pieces go on from the loop's start. A block whose piece
   isn't read yet is read here, as without it. */
#define NO_PIECE 0xFFFFFFFFu

static int ahead_on = -1;
static struct {
    int on, cur;                /* the piece in use, or -1 */
    const uint8_t* at;
    uint32_t off;               /* its bytes, from off */
    uint32_t next;              /* the next piece's first sector, or NO_PIECE */
    uint32_t last, loop;        /* the last block played's offset; the loop's first sector */
    uint32_t taken, here, missed;
} ah;

/* the piece after the one from sector sct */
static uint32_t ahead_after(const struct _adx_talk* p, uint32_t sct) {
    uint32_t step = sct + ADX_SECTORS - 1;
    return ah.last >= step * GDD_SCT_SIZE ? step : p->loop ? ah.loop : NO_PIECE;
}

static void ahead_queue(const struct _adx_talk* p) {
    while (ah.next != NO_PIECE && ctr_stream_queue(ah.next * GDD_SCT_SIZE, ADX_BUF) >= 0) {
        ah.next = ahead_after(p, ah.next);
    }
}

static int ahead_wanted(void) {
    if (ahead_on < 0) {
        ahead_on = getenv("CVS2_ADX_AHEAD") != NULL && atoi(getenv("CVS2_ADX_AHEAD")) != 0;
        if (ahead_on) {
            host_log("adx: the music read ahead on another thread (CVS2_ADX_AHEAD)");
        }
    }
    return ahead_on;
}

/* the pieces from the first block on, the header's sectors (in buf) given as the first when they are one */
static void ahead_begin(ADXT p) {
    uint32_t bytes = ADX_BLOCK * (uint32_t)p->ch;
    ah.on = 1;
    ah.cur = -1;
    ah.last = p->data + ((p->loop ? p->loop_end : p->total) - 1) / 32 * bytes;
    ah.loop = (p->data + p->loop_start / 32 * bytes) / GDD_SCT_SIZE;
    ah.next = p->data / GDD_SCT_SIZE;
    if (p->buf_len == ADX_BUF && p->buf_off == ah.next * GDD_SCT_SIZE &&
        ctr_stream_put(p->buf_off, p->buf_len, p->buf) >= 0) {
        ah.next = ahead_after(p, ah.next);
    }
    ahead_queue(p);
}

static void ahead_start(ADXT p, const char* fname) {
    if (!ahead_wanted() || p->total == 0 || !ctr_stream_open(dc_gd_path(fname), ADX_BUF)) {
        return;
    }
    ahead_begin(p);
}

static void ahead_stop(void) {
    if (ah.on) {
        ctr_stream_close();
        ah.on = 0;
        ah.cur = -1;
    }
}

/* the bytes from a piece read ahead; NULL when its piece isn't read yet, or wasn't asked for (asked for from here) */
static const uint8_t* ahead_at(ADXT p, uint32_t off, uint32_t n) {
    const uint8_t* at;
    uint32_t from;
    int i;
    if (ah.cur >= 0 && off >= ah.off && off + n <= ah.off + ADX_BUF) {
        return ah.at + (off - ah.off);
    }
    if ((i = ctr_stream_find(off, n)) < 0) {
        ah.missed++;
        ctr_stream_drop();
        ah.cur = -1;
        ah.next = off / GDD_SCT_SIZE;
        ahead_queue(p);
        return NULL;
    }
    if ((at = ctr_stream_take(i, &from)) == NULL) {
        return NULL;
    }
    if (ah.cur >= 0) {
        ctr_stream_free(ah.cur);
    }
    ah.at = at;
    ah.off = from;
    ah.cur = i;
    ah.taken++;
    ahead_queue(p);
    return ah.at + (off - ah.off);
}

static void ahead_report(void) {
    static unsigned frame;
    unsigned f = host_frame();
    if (ah.taken != 0 && f / 600 != frame / 600) {
        float mean, most;
        uint32_t dropped, n = ctr_stream_times(&mean, &most, &dropped);
        frame = f;
        host_log("adx ahead: %u pieces taken, %u reads here, %u missed; %u read, %.1f ms each, %.1f at most; %u read "
                 "short (read here)",
                 (unsigned)ah.taken, (unsigned)ah.here, (unsigned)ah.missed, (unsigned)n, (double)mean, (double)most,
                 (unsigned)dropped);
        if (fill.between || fill.thread) {
            host_log("adx fill: %u frames mixed between the game's, %u not read yet, %u while busy, %u blind",
                     (unsigned)fill.made, (unsigned)fill.unready,
                     (unsigned)__atomic_exchange_n(&fill.busy, 0, __ATOMIC_RELAXED), (unsigned)fill.blind);
            fill.made = fill.unready = fill.blind = 0;
        }
        ah.taken = ah.here = ah.missed = 0;
    }
}

/* whether the next n samples' blocks are all in pieces read already: mix_run's steps, without the decoding */
static int ahead_ready(const struct _adx_talk* p, uint32_t n) {
    uint32_t bytes = ADX_BLOCK * (uint32_t)p->ch;
    uint32_t s = p->sample, d = (uint32_t)p->dec_left;
    uint32_t from = ah.cur >= 0 ? ah.off : NO_PIECE;
    while (n > 0) {
        uint32_t k;
        if (p->loop && s >= p->loop_end) {
            s = p->loop_start;
            d = 0;
        }
        if (s >= p->total) {
            return 1;
        }
        if (d == 0) {
            uint32_t off = p->data + s / 32 * bytes;
            if (from == NO_PIECE || off < from || off + bytes > from + ADX_BUF) {
                int i = ctr_stream_find(off, bytes);
                if (i < 0 || ctr_stream_take(i, &from) == NULL) {
                    return 0;
                }
            }
            d = 32;
        }
        k = d < 32 - (s & 31) ? d : 32 - (s & 31);
        k = k < n ? k : n;
        k = k < p->total - s ? k : p->total - s;
        if (p->loop) {
            k = k < p->loop_end - s ? k : p->loop_end - s;
        }
        s += k;
        d -= k;
        n -= k;
    }
    return 1;
}
#endif

#ifdef ADX_READ_AHEAD
/* CVS2_ADX_AHEAD (on unless 0): the piece from buf's last sector read ahead on the reader, so that the game's thread
   doesn't wait on the card in a fight; the same bytes as read here */
DC_FILE* dc_gd_file(GDFS gd, long* size);   /* dc_gd.c */

static void music_ahead(ADXT p) {
    static int on = -1;
    long size;
    DC_FILE* f;
    uint32_t at = p->buf_off + (ADX_SECTORS - 1) * GDD_SCT_SIZE;
    if (on < 0) {
        on = getenv("CVS2_ADX_AHEAD") == NULL || atoi(getenv("CVS2_ADX_AHEAD")) != 0;
    }
    if (on && p->buf_len == ADX_BUF && (f = dc_gd_file(p->gd, &size)) != NULL && at < (uint32_t)size &&
        host_music_start(f, (long)at, p->next, ADX_BUF)) {
        p->next_off = at;
        p->next_on = 1;
    }
}

static void music_stop(ADXT p) {
    if (p->next_on) {
        host_music_wait();
        p->next_on = 0;
    }
#ifdef __PSP__
    p->first = 0;
#endif
}

#ifdef __PSP__
/* a song's first piece, its header with it, read on the reader from the file's start; the game's thread waits for it
   and reads the header before its frame's sound (dc_adx_before_frame), where the fill isn't held up */
static int music_first(ADXT p) {
    long size;
    DC_FILE* f;
    if (getenv("CVS2_ADX_AHEAD") != NULL && atoi(getenv("CVS2_ADX_AHEAD")) == 0) {
        return 0;
    }
    if ((f = dc_gd_file(p->gd, &size)) == NULL || !host_music_start(f, 0, p->next, ADX_BUF)) {
        return 0;
    }
    p->next_off = 0;
    p->next_on = 1;
    return 1;
}
#endif

/* the piece read ahead taken, if it has the bytes */
static int music_take(ADXT p, uint32_t off, uint32_t n) {
    if (!p->next_on || off < p->next_off || off + n > p->next_off + ADX_BUF) {
        return 0;
    }
    host_music_wait();
    memcpy(p->buf, p->next, ADX_BUF);
    p->buf_off = p->next_off;
    p->buf_len = ADX_BUF;
    p->next_on = 0;
    music_ahead(p);
    return 1;
}
#endif

/* the file's bytes at off (n of them, n at most a sector), read in when they are not in the buffer */
static const uint8_t* bytes_at(ADXT p, uint32_t off, uint32_t n) {
#ifdef __3DS__
    if (ah.on) {
        const uint8_t* b = ahead_at(p, off, n);
        if (b != NULL) {
            return b;
        }
    }
    if (fill.sound) {
        /* on the sound thread the reader's piece is waited for, never read here */
        int i;
        for (i = 0; i < 200 && ah.on; i++) {
            const uint8_t* b;
            svcSleepThread(1000000);
            if ((b = ahead_at(p, off, n)) != NULL) {
                return b;
            }
        }
    }
    if (fill.extra || fill.sound) {
        /* never on the sound thread: ahead_ready said the block was read */
        static const uint8_t silence[ADX_BLOCK * 2] = {0};
        fill.blind++;
        return silence;
    }
#endif
    if (off < p->buf_off || off + n > p->buf_off + p->buf_len) {
        uint32_t sct = off / GDD_SCT_SIZE;
#ifdef __3DS__
        ah.here += (uint32_t)ah.on;
#endif
#ifdef ADX_READ_AHEAD
#ifdef __PSP__
        if (extra_on) {
            /* between the game's frames: the piece read ahead if it is read, as adx_extra found */
            static const uint8_t silence[ADX_BLOCK * 2] = {0};
            return !host_music_busy() && music_take(p, off, n) ? p->buf + (off - p->buf_off) : silence;
        }
#endif
        if (music_take(p, off, n)) {
            return p->buf + (off - p->buf_off);
        }
        music_stop(p);
#endif
        gdFsSeek(p->gd, (Sint32)sct, 0);
        gdFsRead(p->gd, ADX_SECTORS, p->buf);
        p->buf_off = sct * GDD_SCT_SIZE;
        p->buf_len = ADX_BUF;
#ifdef ADX_READ_AHEAD
        music_ahead(p);
#endif
    }
    return p->buf + (off - p->buf_off);
}

static void close_files(ADXT p) {
#ifdef __3DS__
    ahead_stop();
#endif
#ifdef ADX_READ_AHEAD
    music_stop(p);
#endif
    if (p->gd != NULL) {
        gdFsClose(p->gd);
        p->gd = NULL;
    }
}

static void stop(ADXT p) {
    close_files(p);
    p->stat = ADXT_STAT_STOP;
}

/* the game thread's stop: the sound thread off the player before its files are closed */
static void halt(ADXT p) {
#ifdef __3DS__
    FILL_LOCK();
    p->stat = ADXT_STAT_STOP;
    fill.ended = 0;
    FILL_UNLOCK();
    close_files(p);
#else
    FILL_LOCK();
    stop(p);
    FILL_UNLOCK();
#endif
}

/* the file played to its end; with CVS2_ADX_FILL closed on the game's thread after */
static void end_file(ADXT p) {
#ifdef __3DS__
    if (fill.on) {
        fill.ended = 1;
        p->stat = ADXT_STAT_PLAYEND;
        return;
    }
#endif
    stop(p);
    p->stat = ADXT_STAT_PLAYEND;
}

/* one sample as CRI's ADX_DecodeSteFloat makes it: in floats 65536 to a step, the history kept unrounded and
   unclipped, the sample its top 16 bits (ftrc stops past the int's range, so a loud one clips) */
static inline float adx_step(float k1, float k2, float scale, int n, float h1, float h2) {
    float acc = k2 * h2;
    acc = k1 * h1 + acc;
    return scale * (float)(n * 65536) + acc;
}

static inline int16_t adx_out(float v) {
    int32_t i = v >= 2147483648.0f ? 0x7FFFFFFF : v < -2147483648.0f ? (int32_t)0x80000000u : (int32_t)v;
    return (int16_t)((uint32_t)i >> 16);
}

/* decodes the 32 samples from sample on (a multiple of 32) */
static void decode_block(ADXT p) {
    uint32_t block = p->sample / 32;
    const uint8_t* b = bytes_at(p, p->data + block * ADX_BLOCK * (uint32_t)p->ch, ADX_BLOCK * (uint32_t)p->ch);
    const float k1 = (float)p->coef1 / 4096.0f, k2 = (float)p->coef2 / 4096.0f;
    int c, i;
    for (c = 0; c < p->ch; c++, b += ADX_BLOCK) {
        float scale = (float)((be16(b) & 0x1FFF) + 1);
        float h1 = p->hist[c][0], h2 = p->hist[c][1];
        int16_t* d = p->dec[c];
        /* a byte's two samples a pass */
        for (i = 0; i < 16; i++) {
            uint32_t v = b[2 + i];
            float s = adx_step(k1, k2, scale, (int32_t)(v << 24) >> 28, h1, h2);
            d[i * 2] = adx_out(s);
            h2 = h1;
            h1 = s;
            s = adx_step(k1, k2, scale, (int32_t)(v << 28) >> 28, h1, h2);
            d[i * 2 + 1] = adx_out(s);
            h2 = h1;
            h1 = s;
        }
        p->hist[c][0] = h1;
        p->hist[c][1] = h2;
    }
    p->dec_left = 32 - (int)(p->sample & 31);
}

/* the next sample of each channel; 0 when the file has ended */
static int next_sample(ADXT p) {
    int i;
    if (p->loop && p->sample >= p->loop_end) {
        p->sample = p->loop_start;
        p->dec_left = 0;
    }
    if (p->sample >= p->total) {
        end_file(p);
        return 0;
    }
    if (p->dec_left == 0) {
        uint32_t want = p->sample;
        p->sample &= ~31u;
        decode_block(p);
        p->sample = want;
    }
    i = (int)(p->sample & 31);
    p->out[0] = p->dec[0][i];
    p->out[1] = p->dec[p->ch - 1][i];
    p->sample++;
    p->dec_left--;
    return 1;
}

/* The two AICA channels CRI's renderer streams the music through, as the game's sound driver keys them for a song
   at OutVol 0 (the registers seen in Flycast): 16-bit PCM looped at 44100 Hz; AR 31, D1R 31, DL 0, D2R 0, no key
   scaling; direct level 15 (mwlNmSetDrctLev's for 0), pans -15 and +15 (left and right); TL 1, the driver's level
   for the stream volume 127 that mwNmSetVol makes of OutVol 0. A quieter OutVol is the song's own gain on top */
static const uint16_t stream_regs[2][5] = {
    /* 0x10    0x14    0x18    0x24    0x28 */
    { 0x07DF, 0x3C1F, 0x0000, 0x0F1F, 0x0120 },
    { 0x07DF, 0x3C1F, 0x0000, 0x0F0F, 0x0120 },
};
static AICA_HELD held[2];

static int16_t clamp16(int32_t s) {
    return (int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s);
}

/* a pair of samples at the song's gain g, as the AICA plays them on the two channels */
static inline void put(int16_t* o, int32_t l, int32_t r, int32_t g) {
    int32_t sl = (l * g >> 15) * held[0].g >> 15, sr = (r * g >> 15) * held[1].g >> 15;
    o[0] = clamp16((sl * held[0].gl >> 15) + (sr * held[1].gl >> 15));
    o[1] = clamp16((sl * held[0].gr >> 15) + (sr * held[1].gr >> 15));
}

/* The song stopped as CRI's player stops it: the two channels keyed off, so they go on playing the stream after the
   last sample mixed while their envelopes release. Made at the stop, while the file is open, and played after it */
/* the next sample's block in memory already: no read for a stop's release */
static int tail_has(ADXT p) {
    uint32_t s = p->sample, off, len = ADX_BLOCK * (uint32_t)p->ch;
    int fresh = p->dec_left == 0;
    if (p->loop && s >= p->loop_end) {
        s = p->loop_start;
        fresh = 1;
    }
    if (s >= p->total) {
        return 0;
    }
    if (!fresh) {
        return 1;
    }
    off = p->data + s / 32 * len;
#ifdef __3DS__
    if (ah.on) {
        return ah.cur >= 0 && off >= ah.off && off + len <= ah.off + ADX_BUF;
    }
#endif
    return off >= p->buf_off && off + len <= p->buf_off + p->buf_len;     /* not the piece read ahead: taking it reads on */
}

static void tail_make(ADXT p, int32_t g) {
    int i;
    p->tail_n = p->tail_at = 0;
    for (i = 0; i < TAIL_MOST; i++) {
        int32_t g0 = aica_held_release(&held[0], i), g1 = aica_held_release(&held[1], i), sl, sr;
        if (g0 == 0 && g1 == 0) {
            break;
        }
        p->frac += p->step;
        while (p->frac >= 0x10000) {
            p->frac -= 0x10000;
            if (!tail_has(p)) {
                return;
            }
            next_sample(p);
        }
        sl = (p->out[0] * g >> 15) * g0 >> 15;
        sr = (p->out[1] * g >> 15) * g1 >> 15;
        p->tail[i][0] = clamp16((sl * held[0].gl >> 15) + (sr * held[1].gl >> 15));
        p->tail[i][1] = clamp16((sl * held[0].gr >> 15) + (sr * held[1].gr >> 15));
        p->tail_n = i + 1;
    }
}

/* what is left of a stop's release, into buf's first samples */
static void tail_mix(ADXT p, int16_t* buf, int n) {
    int k = p->tail_n - p->tail_at;
    k = k < n ? k : n;
    if (k > 0) {
        memcpy(buf, p->tail[p->tail_at], (size_t)k * 4);
        p->tail_at += k;
    }
}

#ifdef ADX_RUNS

/* one run of samples from a block, at most left of them, into buf: next_sample's; 0 when the file has ended */
static uint32_t mix_run(ADXT p, int16_t* buf, uint32_t left, int32_t g) {
    const int16_t *l, *r;
    uint32_t k, i;
    int j;
    if (p->loop && p->sample >= p->loop_end) {
        p->sample = p->loop_start;
        p->dec_left = 0;
    }
    if (p->sample >= p->total) {
        end_file(p);
        return 0;
    }
    if (p->dec_left == 0) {
        uint32_t want = p->sample;
        p->sample &= ~31u;
        decode_block(p);
        p->sample = want;
    }
    j = (int)(p->sample & 31);
    k = (uint32_t)p->dec_left;
    k = k < 32u - (uint32_t)j ? k : 32u - (uint32_t)j;
    k = k < left ? k : left;
    k = k < p->total - p->sample ? k : p->total - p->sample;
    if (p->loop) {
        k = k < p->loop_end - p->sample ? k : p->loop_end - p->sample;
    }
    l = &p->dec[0][j];
    r = &p->dec[p->ch - 1][j];
    p->out[0] = l[k - 1];
    p->out[1] = r[k - 1];
    p->sample += k;
    p->dec_left -= (int)k;
    for (i = 0; i < k; i++) {
        put(buf + i * 2, l[i], r[i], g);
    }
    return k;
}

/* adx_mix's samples when the file's rate is the output's: next_sample's, a block's run at a time */
static void mix_same_rate(ADXT p, int16_t* buf, int n, int32_t g) {
    uint32_t i = 0, k;
    while (i < (uint32_t)n && (k = mix_run(p, buf + i * 2, (uint32_t)n - i, g)) != 0) {
        i += k;
    }
}
#endif

#ifdef __3DS__
static int head_ready(ADXT p);
#endif

static void adx_mix(int16_t* buf, int n) {
    static Sint32 g_vol = 0;
    static int32_t g = 32768;
    ADXT p = &player;
    int i;
    if (p->stat != ADXT_STAT_PLAYING || p->pause) {
        tail_mix(p, buf, n);
        return;
    }
#ifdef __3DS__
    if (p->head && !head_ready(p)) {
        return;
    }
#endif
    if (p->vol != g_vol) {
        g_vol = p->vol;
        g = (int32_t)(32768.0 * pow(10.0, g_vol / 200.0));
    }
#ifdef ADX_RUNS
    if (p->step == 0x10000 && p->frac == 0) {
        mix_same_rate(p, buf, n, g);
        return;
    }
#endif
    for (i = 0; i < n; i++) {
        p->frac += p->step;
        while (p->frac >= 0x10000) {
            p->frac -= 0x10000;
            if (!next_sample(p)) {
                return;
            }
        }
        put(buf + i * 2, p->out[0], p->out[1], g);
    }
}

#ifdef __3DS__
/* the game thread's: a file that ended closed */
static void settle(ADXT p) {
    int ended;
    FILL_LOCK();
    ended = fill.ended;
    fill.ended = 0;
    FILL_UNLOCK();
    if (ended) {
        close_files(p);
    }
}

static void adx_mix_locked(int16_t* buf, int n) {
    ahead_report();
    settle(&player);
    FILL_LOCK();
    if (!fill.threaded) {
        adx_mix(buf, n);
    }
    FILL_UNLOCK();
    settle(&player);
}

/* the sound thread's: the music for the game's frame, with CVS2_ADX_THREAD, in place of what the game's thread
   mixed; a file not read ahead is still mixed there */
static void adx_mix_late(int16_t* buf, int n) {
    FILL_LOCK();
    if (fill.threaded) {
        memset(buf, 0, (size_t)n * 4);
        fill.sound = 1;
        adx_mix(buf, n);
        fill.sound = 0;
    }
    FILL_UNLOCK();
}

/* the sound thread's: the music for a frame between the game's; 0 when it can't be had from what is read already */
static int adx_extra(int16_t* buf, int n) {
    static Sint32 x_vol = 0;
    static int32_t x_g = 32768;
    ADXT p = &player;
    int ok = 1;
    if (LightLock_TryLock(&fill.lock) != 0) {
        __atomic_fetch_add(&fill.busy, 1, __ATOMIC_RELAXED);
        return 0;
    }
    if (p->stat != ADXT_STAT_PLAYING) {
        tail_mix(p, buf, n);
    } else if (!p->pause) {
        if (p->head || !ah.on || p->step != 0x10000 || p->frac != 0 || !ahead_ready(p, (uint32_t)n)) {
            fill.unready++;
            ok = 0;
        } else {
            if (p->vol != x_vol) {
                x_vol = p->vol;
                x_g = (int32_t)(32768.0 * pow(10.0, x_vol / 200.0));
            }
            fill.extra = 1;
            mix_same_rate(p, buf, n, x_g);
            fill.extra = 0;
        }
    }
    fill.made += (uint32_t)ok;
    LightLock_Unlock(&fill.lock);
    return ok;
}
#endif

#ifdef __PSP__
/* 1 when the blocks of the n samples from the next are all read: in buf, or after it in the piece read ahead once
   that is read, and the file doesn't end among them */
static int music_ready(const struct _adx_talk* p, uint32_t n) {
    uint32_t s = p->sample, end = n, b, last = 0xFFFFFFFFu;
    int took = 0;
    if (p->first) {
        return 0;       /* the header still on the reader */
    }
    while (end > 0) {
        uint32_t off, len = ADX_BLOCK * (uint32_t)p->ch;
        if (p->loop && s >= p->loop_end) {
            s = p->loop_start;
        }
        if (s >= p->total) {
            return 0;
        }
        b = s / 32;
        if (b != last) {
            last = b;
            off = p->data + b * len;
            if (!took && off >= p->buf_off && off + len <= p->buf_off + p->buf_len) {
            } else if (p->next_on && !host_music_busy() && off >= p->next_off && off + len <= p->next_off + ADX_BUF) {
                took = 1;
            } else {
                return 0;
            }
        }
        s++;
        end--;
    }
    return 1;
}

/* the sound out thread's: the music for a frame between the game's, from what is read already; 0 when it can't be
   (psp_audio.c holds the game's calls off meanwhile) */
static int adx_extra(int16_t* buf, int n) {
    static Sint32 x_vol = 0;
    static int32_t x_g = 32768;
    ADXT p = &player;
    if (p->stat != ADXT_STAT_PLAYING || p->pause || p->first) {
        tail_mix(p, buf, n);
        return 1;       /* no music in it; a song whose first piece is still on the reader starts at the game's frame */
    }
    if (p->step != 0x10000 || p->frac != 0 || !music_ready(p, (uint32_t)n)) {
        static unsigned told, at = ~0u;
        if (host_frame() != at && told < 40) {
            /* the first of a stop's frames between not made: the sound out thread's queue may run dry */
            at = host_frame();
            told++;
            host_log("adx: no frame between the game's at frame %u: the music %s", at,
                     p->step != 0x10000 || p->frac != 0 ? "not at the output's rate" : "not read yet");
        }
        return 0;
    }
    if (p->vol != x_vol) {
        x_vol = p->vol;
        x_g = (int32_t)(32768.0 * pow(10.0, x_vol / 200.0));
    }
    extra_on = 1;
    mix_same_rate(p, buf, n, x_g);
    extra_on = 0;
    return 1;
}
#endif

/* the header: the format, the predictor's coefficients from the cutoff, the loop */
static int parse_header(ADXT p, const uint8_t* h) {
    double z, a, b, c;
    if (be16(h) != 0x8000 || h[4] != 3 || h[5] != ADX_BLOCK || h[6] != 4 || h[7] < 1 || h[7] > 2) {
        return 0;
    }
    p->data = be16(h + 2) + 4;
    p->ch = h[7];
    p->rate = be32(h + 8);
    p->total = be32(h + 12);
    z = cos(2.0 * M_PI * be16(h + 16) / p->rate);
    a = M_SQRT2 - z;
    b = M_SQRT2 - 1.0;
    c = (a - sqrt((a + b) * (a - b))) / b;
    /* both cut toward zero, as CRI's ADX_GetCoefficient does (ftrc) */
    p->coef1 = (int32_t)(c * 8192.0);
    p->coef2 = -(int32_t)(c * c * 4096.0);
    p->loop = h[0x12] == 3 && be32(h + 0x18) != 0;
    p->loop_start = be32(h + 0x1C);
    p->loop_end = be32(h + 0x24);
    if (p->loop && (p->loop_end > p->total || p->loop_start >= p->loop_end)) {
        p->loop = 0;
    }
    p->step = (uint32_t)(((uint64_t)p->rate << 16) / SND_RATE);
    return 1;
}

static int open_header(ADXT p) {
    return parse_header(p, bytes_at(p, 0, GDD_SCT_SIZE));
}

static void start_log(ADXT p);

#ifdef __PSP__
/* the game's thread's, before its frame's sound takes the fill's lock: a song's first piece waited for and its header
   read, as ADXT_StartFname's own read would have */
void dc_adx_before_frame(void) {
    ADXT p = &player;
    uint64_t t;
    int ok;
    if (!p->first) {
        return;
    }
    t = fl_now();
    host_music_wait();
    FILL_LOCK();
    memcpy(p->buf, p->next, ADX_BUF);
    p->buf_off = 0;
    p->buf_len = ADX_BUF;
    p->next_on = 0;
    p->first = 0;
    if ((ok = parse_header(p, p->buf)) != 0) {
        music_ahead(p);
    }
    FILL_UNLOCK();
    if (ok) {
        start_log(p);
    } else {
        host_log("adx: %s is not a 4-bit ADX file", p->name);
        halt(p);
    }
    fl.adx_ns += fl_now() - t;
}
#endif

static void start_log(ADXT p) {
    if (getenv("CVS2_SNDLOG")) {
        host_log("adx: %s, %u Hz, %d channels, %u samples, loop %d %u-%u (frame %u)", p->name, p->rate, p->ch,
                 p->total, p->loop, p->loop_start, p->loop_end, host_frame());
    }
}

#ifdef __3DS__
/* the sound thread's, under fill.lock: the header once its sectors are read, then the pieces after it asked for;
   0 while they are still being read. A file that isn't ADX stops, closed by the game's thread */
static int head_ready(ADXT p) {
    uint32_t from;
    const uint8_t* at;
    int i = ctr_stream_find(0, GDD_SCT_SIZE);
    if (i < 0 || (at = ctr_stream_take(i, &from)) == NULL) {
        return 0;
    }
    memcpy(p->buf, at, ADX_BUF);
    ctr_stream_free(i);
    p->buf_off = 0;
    p->buf_len = ADX_BUF;
    p->head = 0;
    if (!parse_header(p, p->buf)) {
        host_log("adx: %s is not a 4-bit ADX file", p->name);
        p->stat = ADXT_STAT_STOP;
        fill.ended = 1;
        return 0;
    }
    start_log(p);
    if (p->total == 0) {
        return 1;
    }
    ahead_begin(p);
    return 1;
}
#endif

void ADXT_Init(void) {
    int c;
    memset(&adx_ask, 0, sizeof adx_ask);
    adx_done = adx_ask;
    for (c = 0; c < 2; c++) {
        aica_held(stream_regs[c][0], stream_regs[c][1], stream_regs[c][2], stream_regs[c][3], stream_regs[c][4],
                  &held[c]);
    }
#ifdef __3DS__
    static int once;
    if (!once) {
        once = 1;
        fill.between = getenv("CVS2_ADX_FILL") != NULL && atoi(getenv("CVS2_ADX_FILL")) != 0;
        fill.thread = getenv("CVS2_ADX_THREAD") != NULL && atoi(getenv("CVS2_ADX_THREAD")) != 0;
        if (fill.between || fill.thread) {
            LightLock_Init(&fill.lock);
            fill.on = 1;
        }
        if (fill.between) {
            host_log("adx: the music mixed between the game's frames too, from what is read ahead (CVS2_ADX_FILL)");
        }
        if (fill.thread) {
            host_log("adx: the music read ahead decoded on the sound thread (CVS2_ADX_THREAD)");
        }
    }
    snd_set_mixer(adx_mix_locked);
    snd_set_late_mixer(fill.thread ? adx_mix_late : NULL);
    if (fill.between) {
        snd_set_extra_mixer(adx_extra);
    }
#else
    snd_set_mixer(adx_mix);
#ifdef __PSP__
    snd_set_extra_mixer(adx_extra);
#endif
#endif
}

void ADXT_Finish(void) {
    halt(&player);
}

ADXT ADXT_Create(Sint32 maxnch, void* work, Sint32 worksize) {
    (void)maxnch;
    (void)work;
    (void)worksize;
    return &player;
}

void ADXT_SetAutoRcvr(ADXT adxt, Sint32 rmode) {
    (void)adxt;
    (void)rmode;
}

void ADXT_ExecServer(void) {
}

Sint32 ADXT_GetStat(ADXT adxt) {
#ifdef __3DS__
    /* without the lock: the game's waits ask it a few million times */
    return adxt != NULL ? __atomic_load_n(&adxt->stat, __ATOMIC_ACQUIRE) : ADXT_STAT_STOP;
#else
    return adxt != NULL ? adxt->stat : ADXT_STAT_STOP;
#endif
}

Sint32 ADXT_IsIbufSafety(ADXT adxt) {
    (void)adxt;
    return 1;
}

static void adx_pause(ADXT adxt, Sint32 sw) {
    FILL_LOCK();
    adxt->pause = sw;
    FILL_UNLOCK();
}

static void adx_vol(ADXT adxt, Sint32 vol) {
    FILL_LOCK();
    adxt->vol = vol;
    FILL_UNLOCK();
}

void ADXT_Pause(ADXT adxt, Sint32 sw) {
    if (adxt != NULL) {
        adx_ask.pause = sw;
        if (!board_resim) {
            adx_pause(adxt, sw);
            adx_done = adx_ask;
        }
    }
}

/* the file opened and its header read with the player stopped, so with the sound thread off it */
static void ADXT_StartFname_body(ADXT adxt, char* fname);
void ADXT_StartFname(ADXT adxt, char* fname) {
    uint64_t t = fl_now();
    if (adxt != NULL) {
        adx_ask.start++;
        snd_song_started(SND_SONG_DC);
        adx_ask.on = 1;
        adx_ask.pause = 0;
        snprintf(adx_ask.name, sizeof adx_ask.name, "%s", fname);
    }
    if (board_resim) {
        return;
    }
    ADXT_StartFname_body(adxt, fname);
    adx_done = adx_ask;
    fl.adx_ns += fl_now() - t;
}

static void ADXT_StartFname_body(ADXT adxt, char* fname) {
    if (adxt == NULL) {
        return;
    }
    halt(adxt);
    if (!snd_enabled()) {
        return;
    }
    snprintf(adxt->name, sizeof adxt->name, "%s", fname);
    adxt->buf_off = adxt->buf_len = 0;
#ifdef __3DS__
    /* with the music decoded on the sound thread, the header read there too: nothing waited for here */
    if (fill.thread && ahead_wanted() && ctr_stream_open(dc_gd_path(fname), ADX_BUF) &&
        ctr_stream_queue(0, ADX_BUF) >= 0) {
        memset(adxt->hist, 0, sizeof adxt->hist);
        adxt->sample = adxt->total = adxt->step = 0;
        adxt->dec_left = 0;
        adxt->frac = 0;
        adxt->out[0] = adxt->out[1] = 0;
        adxt->pause = 0;
        adxt->head = 1;
        ah.on = 1;
        ah.cur = -1;
        ah.next = NO_PIECE;
        FILL_LOCK();
        adxt->stat = ADXT_STAT_PLAYING;
        adxt->tail_n = adxt->tail_at = 0;      /* a stop's release left over, never played after */
        fill.threaded = 1;
        FILL_UNLOCK();
        dc_gd_read_elsewhere(fname);
        return;
    }
    ctr_stream_close();
    adxt->head = 0;
#endif
    if ((adxt->gd = dc_gd_open_host(fname)) == NULL) {
        return;
    }
#ifdef __PSP__
    adxt->first = music_first(adxt);
    if (!adxt->first)
#endif
    if (!open_header(adxt)) {
        host_log("adx: %s is not a 4-bit ADX file", fname);
        halt(adxt);
        return;
    }
    memset(adxt->hist, 0, sizeof adxt->hist);
    adxt->sample = 0;
    adxt->dec_left = 0;
    adxt->frac = 0;
    adxt->out[0] = adxt->out[1] = 0;
    adxt->pause = 0;
#ifdef __3DS__
    ahead_start(adxt, fname);
#endif
    FILL_LOCK();
    adxt->stat = ADXT_STAT_PLAYING;
    adxt->tail_n = adxt->tail_at = 0;      /* a stop's release left over, never played after */
#ifdef __3DS__
    fill.threaded = fill.thread && ah.on;
#endif
    FILL_UNLOCK();
#ifdef __PSP__
    if (adxt->first) {
        return;     /* the header not read yet: logged once it is */
    }
#endif
    start_log(adxt);
}

static void adx_stop(ADXT adxt);
void ADXT_Stop(ADXT adxt) {
    uint64_t t = fl_now();
    if (adxt != NULL) {
        adx_ask.on = 0;
        if (!board_resim) {
            adx_stop(adxt);
            adx_done = adx_ask;
        }
    }
    fl.adx_ns += fl_now() - t;
}

static void adx_stop(ADXT adxt) {
    {
        FILL_LOCK();
        if (adxt->stat == ADXT_STAT_PLAYING && getenv("CVS2_SNDLOG")) {
            host_log("adx: stopped at sample %u (frame %u), the volume %d, its last samples %d %d", adxt->sample,
                     host_frame(), (int)adxt->vol, adxt->out[0], adxt->out[1]);
        }
        if (adxt->stat == ADXT_STAT_PLAYING && !adxt->pause && TAIL_READY(adxt)) {
            tail_make(adxt, (int32_t)(32768.0 * pow(10.0, adxt->vol / 200.0)));
            adxt->stat = ADXT_STAT_STOP;    /* in the same hold: no thread mixes the samples the release has */
        }
        FILL_UNLOCK();
        halt(adxt);
    }
}

void ADXT_SetOutVol(ADXT adxt, Sint32 vol) {
    if (adxt != NULL) {
        adx_ask.vol = vol;
        if (!board_resim) {
            adx_vol(adxt, vol);
            adx_done = adx_ask;
        }
    }
}

/* after a jump: the file just opened played from where it would be by now, or ended. One whose header isn't read yet
   (3DS, PSP) plays from its start */
static void resume(ADXT p) {
    uint64_t gone = snd_song_gone(SND_SONG_DC, p->rate);
    if (gone < 32 || p->stat != ADXT_STAT_PLAYING || !TAIL_READY(p)) {
        return;
    }
    if (p->loop && gone >= p->loop_end) {
        gone = p->loop_start + (gone - p->loop_end) % (p->loop_end - p->loop_start);
    }
    if (gone >= p->total) {
        end_file(p);
        return;
    }
    p->sample = (uint32_t)gone & ~31u;
    host_log("adx: %s: on from sample %u of %u", p->name, p->sample, p->total);
}

/* the player made to do what the game asked, where it hasn't: started again or stopped, then paused and its volume */
void dc_adx_settle(void) {
    ADXT p = &player;
    if (memcmp(&adx_ask, &adx_done, sizeof adx_ask) == 0) {
        return;
    }
    if (adx_ask.on && (!adx_done.on || adx_ask.start != adx_done.start || strcmp(adx_ask.name, adx_done.name) != 0)) {
        ADXT_StartFname_body(p, adx_ask.name);
        resume(p);
        adx_done.pause = 0;
    } else if (!adx_ask.on && adx_done.on) {
        adx_stop(p);
    }
    if (adx_ask.pause != adx_done.pause) {
        adx_pause(p, adx_ask.pause);
    }
    if (adx_ask.vol != adx_done.vol) {
        adx_vol(p, adx_ask.vol);
    }
    adx_done = adx_ask;
}

Sint32 ADXT_GetOutVol(ADXT adxt) {
    return adxt != NULL ? adxt->vol : 0;
}

/* no error to report: the player recovers from a bad read itself */
Sint32 ADXT_GetErrCode(ADXT adxt) {
    (void)adxt;
    return 0;
}

/* ---- the file reader (ADXF): the game loads its files through it, whole, from the disc's files (dc_gd.c). A read
   is done by the time it is asked for, but with CVS2_GD_LOADS, where dc_gd_load reads the game's queued loads on
   another thread: one is complete when dc_gd.c says, and waited for when the game asks about it twice in a frame,
   as system.c's file_read does, which waits on it without a frame in between ---- */

#define ADXF_STAT_STOP 1
#define ADXF_STAT_READING 2
#define ADXF_MAX 4

struct _adx_fs {
    GDFS gd;
    Sint32 stat;
    unsigned asked;     /* the frame it was last asked about, while READING, plus 1 */
};

static struct _adx_fs adxfs[ADXF_MAX];

ADXF ADXF_Open(char* fname, void* atr) {
    int i;
    (void)atr;
    for (i = 0; i < ADXF_MAX; i++) {
        if (adxfs[i].gd == NULL) {
            if ((adxfs[i].gd = gdFsOpen(fname, NULL)) == NULL) {
                return NULL;
            }
            adxfs[i].stat = ADXF_STAT_STOP;
            return &adxfs[i];
        }
    }
    host_log("ADXF_Open: more than %d files open", ADXF_MAX);
    return NULL;
}

void ADXF_Close(ADXF adxf) {
    if (adxf != NULL && adxf->gd != NULL) {
        gdFsClose(adxf->gd);
        adxf->gd = NULL;
    }
}

Sint32 ADXF_GetFsizeSct(ADXF adxf) {
    Sint32 size = 0;
    gdFsGetFileSize(adxf->gd, &size);
    return (size + GDD_SCT_SIZE - 1) / GDD_SCT_SIZE;
}

Sint32 ADXF_ReadNw32(ADXF adxf, Sint32 nsct, void* buf) {
    if (dc_gd_load(adxf->gd, nsct, buf)) {
        adxf->stat = ADXF_STAT_READING;
        adxf->asked = 0;
        return nsct;
    }
    adxf->stat = gdFsRead(adxf->gd, nsct, buf) == GDD_ERR_OK ? ADXF_STAT_READEND : ADXF_STAT_ERROR;
    return nsct;
}

void ADXF_Stop(ADXF adxf) {
    if (adxf->stat == ADXF_STAT_READING) {
        dc_gd_load_wait(adxf->gd);
        adxf->stat = ADXF_STAT_STOP;
    }
}

Sint32 ADXF_GetStat(ADXF adxf) {
    if (adxf->stat == ADXF_STAT_READING) {
        unsigned now = host_frame() + 1;
        if (adxf->asked == now) {
            dc_gd_load_wait(adxf->gd);      /* waited on in a frame */
        }
        adxf->asked = now;
        if (gdFsGetStat(adxf->gd) == GDD_STAT_COMPLETE) {
            adxf->stat = ADXF_STAT_READEND;
        }
    }
    return adxf->stat;
}

void ADXF_Finish(void) {
    int i;
    for (i = 0; i < ADXF_MAX; i++) {
        ADXF_Close(&adxfs[i]);
    }
}

/* the file reader's part of the game's state: its handles, which the game's loads go through */
void dc_adx_state(STATE_ADD add) {
    add(adxfs, sizeof adxfs, "adxf");
    add(&adx_ask, sizeof adx_ask, "sound music");
}
