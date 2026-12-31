/*
 * mister_audio.c  The sound to /dev/MrAudio, MiSTer's ring in DDR3 that Pinedra's FPGA reads and plays at 48 kHz:
 * each frame's 44.1 kHz samples resampled, stretched by up to 0.5% to keep two and a half frames queued by the
 * FPGA's own count (a read of the device says how many bytes it has left).
 *
 * The queue is kept under 16 KB. From 16 KB the FPGA reads 0.13% faster and makes every sample between two of ours,
 * and it plays them as written again only once the queue is under 1 KB; the device's read says which (comp: 0, 1, 2
 * or 4). A frame's sound is made no longer than fits under it, and what still doesn't fit is held for the next write:
 * nothing is cut.
 *
 * Each frame's sound is made on a thread of its own (the second core) while the game makes the next frame
 * (CVS2_SNDTHREAD=0: on the game's thread): a sound call from the game first waits for it, and the calls the game
 * makes at a frame's start are kept and run after it, in their order, as on the PSP.
 *
 * Where a frame is so late that the ring would run dry (a load), a guard thread plays its last sample down to silence
 * first, and the frame after is brought back up from it, so that neither end clicks; CVS2_SNDDRY=n logs where, n
 * times at most (40).
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#include "mister_front.h"
#include "naomi_host.h"
#include "snd.h"

#define OUT_RATE 48000
#define TARGET 2.5                  /* frames kept queued */
#define FRAME_BYTES (OUT_RATE * 4 * snd_base_us() / 1e6)    /* a frame's, at the game's rate */
#define CEILING (16384 - 256)       /* bytes queued at most, a write included: under the FPGA's 16 KB */
#define MARGIN 800                  /* bytes a frame's length leaves under it, for the write's timing */
#define HOLD 4096                   /* samples held at most */
#define FADE 128                    /* samples to silence where the ring runs dry, and back after */
#define GUARD_BYTES (OUT_RATE / 250 * 4)    /* 4 ms: less left than this with no frame come, the guard fades out */

static int dev = -1;
static int64_t pos;                 /* in 2^-32 of an input sample */
static int16_t in_last[2];
static double level = -1;
static double goal = TARGET;         /* frames kept queued: TARGET, fewer where the ceiling needs it */
static int dry, played, cut, most, held_frames, held_most;
static int16_t held[2 * HOLD];      /* samples made and not yet written: the ceiling's */
static int held_n;
static double after = -1;           /* bytes queued after the last write, read at after_us */
static uint64_t after_us;
static int64_t paid_us;             /* silence written for a queue run dry, paid from what frame_length owes */
static int comp = -1, comp_frames, comp_most;  /* the FPGA's speed-up code (-1 not read), the frames it was on */
static FILE* wav;                   /* CVS2_WAV: the frames' sound before the stretch */
static uint32_t wav_samples;
uint32_t mister_audio_queued, mister_audio_dry, mister_audio_dropped;
uint32_t mister_audio_make_us, mister_audio_wait_us;

static int threaded;
static pthread_t maker;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int go, busy, quit;
static struct {
    SND_WORK work;
    int a, b;
} pending[32];                      /* the game's calls while a frame is being made, run after it */
static int pending_n;

/* the device's writes, the frames' and the guard's */
static pthread_mutex_t out_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t out_changed = PTHREAD_COND_INITIALIZER;
static pthread_t guard;
static int guarded, guard_quit;
static int16_t out_last[2];         /* the last sample written */
static uint64_t put_at;             /* when the last frame was written */
int mister_audio_unheard;
static int faded;                   /* the guard brought out_last down to silence: the next frame fades in */
static unsigned dry_left = 40;

static void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24);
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

static unsigned read_at;    /* the core's read pointer */

/* the bytes the core has still to play, read from a new open as Pinedra's SDL does; its speed-up code to comp */
static int queued(void) {
    char text[128];
    unsigned rptr, wptr, len, code;
    ssize_t n;
    int fd = open("/dev/MrAudio", O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return -1;
    }
    n = read(fd, text, sizeof text - 1);
    close(fd);
    if (n <= 0) {
        return -1;
    }
    text[n] = 0;
    n = sscanf(text, "rptr: %u, wptr: %u, len: %u, comp: %u", &rptr, &wptr, &len, &code);
    if (n < 3) {
        return -1;
    }
    read_at = rptr;
    comp = n == 4 ? (int)code : -1;
    return (int)len;
}

static void put(const int16_t* s, int n) {
    const char* p = (const char*)s;
    size_t left = (size_t)n * 4;
    while (left > 0) {
        ssize_t w = write(dev, p, left);
        if (w <= 0) {
            return;
        }
        p += w, left -= (size_t)w;
    }
}

/* the frame's samples at the output's rate, stretched, after those held; after the ring has run dry, brought up
   from silence. Up to room bytes of them put and the rest held; the bytes put */
static int queue(const int16_t* in, int n, double stretch, int fade_in, int room) {
    static int16_t out[2 * 2048];
    int64_t step = (int64_t)(4294967296.0 * SND_RATE / (OUT_RATE * (1.0 + stretch)));
    int o = 0, k;
    while (o < 2048) {
        int i = (int)(pos >> 32), c;
        int32_t f = (int32_t)((uint32_t)pos >> 17);
        if (i >= n) {
            break;
        }
        for (c = 0; c < 2; c++) {
            int32_t a = i == 0 ? in_last[c] : in[(i - 1) * 2 + c], b = in[i * 2 + c];
            out[o * 2 + c] = (int16_t)(a + (((b - a) * f + 16384) >> 15));
        }
        o++;
        pos += step;
    }
    pos -= (int64_t)n << 32;
    in_last[0] = in[(n - 1) * 2];
    in_last[1] = in[(n - 1) * 2 + 1];
    if (held_n + o > HOLD) {
        cut++;
        mister_audio_dropped++;
        o = HOLD - held_n;
    }
    memcpy(&held[held_n * 2], out, (size_t)o * 4);
    held_n += o;
    for (k = 0; fade_in && k < FADE && k < held_n; k++) {
        held[k * 2] = (int16_t)(held[k * 2] * k / FADE);
        held[k * 2 + 1] = (int16_t)(held[k * 2 + 1] * k / FADE);
    }
    o = room / 4 < held_n ? room / 4 : held_n;
    o = o < 0 ? 0 : o;
    if (o > 0) {
        out_last[0] = held[(o - 1) * 2];
        out_last[1] = held[(o - 1) * 2 + 1];
    }
    put(held, o);
    held_n -= o;
    memmove(held, &held[o * 2], (size_t)held_n * 4);
    if (held_n > 0) {
        held_frames++;
        held_most = held_n > held_most ? held_n : held_most;
    }
    return o * 4;
}

/* the speed-up code: at the start, and when it changes, a line a second at most */
static void watch_comp(int q) {
    static int told = -2, missed;
    static uint64_t told_at;
    uint64_t now;
    if (comp > 0) {
        comp_frames++;
        comp_most = comp > comp_most ? comp : comp_most;
    }
    if (comp == told) {
        return;
    }
    now = mister_us();
    if (told != -2 && now - told_at < 1000000) {
        missed++;
        return;
    }
    if (told == -2 && comp < 0) {
        host_log("audio: the device doesn't report the FPGA's speed-up code");
    } else if (told == -2) {
        host_log("audio: the FPGA's speed-up code %d at the start (%d bytes queued)", comp, q);
    } else {
        host_log("audio: the FPGA's speed-up code %d at frame %d (%d bytes queued; %d changes not shown)", comp,
                 played, q, missed);
    }
    told = comp;
    told_at = now;
    missed = 0;
}

/* the last sample written brought down to silence after it; out_lock held */
static void fade_out(void) {
    int16_t tail[FADE * 2];
    int i;
    for (i = 0; i < FADE; i++) {
        tail[i * 2] = (int16_t)(out_last[0] * (FADE - 1 - i) / FADE);
        tail[i * 2 + 1] = (int16_t)(out_last[1] * (FADE - 1 - i) / FADE);
    }
    put(tail, FADE);
    faded = 1;
}

/* the guard's thread: while a frame is overdue, the ring watched every 2 ms; with less than GUARD_BYTES left, the last
   sample written is played down to silence after it */
static void* guard_thread(void* arg) {
    (void)arg;
    pthread_mutex_lock(&out_lock);
    while (!guard_quit) {
        uint64_t now = mister_us();
        struct timespec t;
        int q;
        if (!faded && put_at != 0 && now - put_at > snd_base_us() && (q = queued()) >= 0 && q < GUARD_BYTES) {
            fade_out();
        }
        /* until the next frame is due, or 2 ms while it is late */
        now = faded || put_at == 0 ? now + 20000 : now - put_at < snd_base_us() ? put_at + snd_base_us() : now + 2000;
        t.tv_sec = (time_t)(now / 1000000u);     /* mister_us's clock, the condition's (mister_audio_open) */
        t.tv_nsec = (long)(now % 1000000u) * 1000;
        pthread_cond_timedwait(&out_changed, &out_lock, &t);
    }
    pthread_mutex_unlock(&out_lock);
    return NULL;
}

/* a frame's samples saved and played */
static void publish(const int16_t* s, int n) {
    static const int16_t quiet[2 * 2048];
    static unsigned last = ~0u;
    double frames, stretch;
    int q, stuck, room, fade = 0;
    uint64_t read_us = mister_us();
    if (n > 0 && wav != NULL) {
        fwrite(s, 4, (size_t)n, wav);
        wav_samples += (uint32_t)n;
    }
    if (dev < 0 || n <= 0) {
        return;
    }
    pthread_mutex_lock(&out_lock);
    if ((q = queued()) < 0) {
        pthread_mutex_unlock(&out_lock);
        return;
    }
    mister_audio_queued = (uint32_t)q;
    watch_comp(q);
    /* a queue the core doesn't read isn't dropped: a core just loaded starts at the next write it sees */
    stuck = read_at == last;
    last = read_at;
    frames = (q + held_n * 4) / FRAME_BYTES;
    /* two and a half frames, fewer where they and a frame and a half more would reach the ceiling (under 60 fps) */
    goal = (CEILING - 1.5 * FRAME_BYTES) / FRAME_BYTES;
    goal = goal < TARGET ? goal : TARGET;
    room = stuck ? 2048 * 4 : CEILING - q;
    if (frames < 0.25 || faded) {
        /* ran dry: silence ahead to fill the ring again, then this frame, brought up from it */
        int fill = (int)((goal - 1) * OUT_RATE * snd_base_us() / 1e6);
        if (dry_left > 0 && put_at != 0) {
            dry_left--;
            host_log("audio: ran dry at frame %u, %u us after the last frame's sound%s", host_frame(),
                     (unsigned)(mister_us() - put_at), faded ? ", faded out" : "");
        }
        fill = fill < 2048 ? fill : 2048;
        put(quiet, fill);
        q += fill * 4;
        room -= fill * 4;
        level = goal - 1;
        paid_us += (int64_t)(fill * 1e6 / OUT_RATE);
        fade = 1;
        faded = 0;
        dry++;
        mister_audio_dry++;
    }
    level = level < 0 ? frames : level + (frames - level) * 0.05;
    stretch = (goal - level) * 0.0025;
    stretch = stretch > 0.005 ? 0.005 : stretch < -0.005 ? -0.005 : stretch;
    q += queue(s, n, stretch, fade, room);
    most = !stuck && q > most ? q : most;
    after = q, after_us = read_us;
    put_at = mister_us();
    pthread_cond_broadcast(&out_changed);
    pthread_mutex_unlock(&out_lock);
    played++;
}

/* the thread's own CPU time, so a core shared with another process doesn't count */
static uint64_t cpu_us(void) {
    struct timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return (uint64_t)t.tv_sec * 1000000u + (uint64_t)t.tv_nsec / 1000u;
}

static void make(void) {
    const int16_t* s;
    uint64_t t0 = mister_timed ? cpu_us() : 0;
    int n = snd_frame(&s);
    if (mister_timed) {
        mister_audio_make_us = (uint32_t)(cpu_us() - t0);
    }
    if (mister_audio_unheard) {
        mister_audio_unheard = 0;
    } else {
        publish(s, n);
    }
}

static void run_pending(void) {
    int i;
    pthread_mutex_lock(&lock);
    for (i = 0; i < pending_n; i++) {
        pthread_mutex_unlock(&lock);
        pending[i].work(pending[i].a, pending[i].b);
        pthread_mutex_lock(&lock);
    }
    pending_n = 0;
    pthread_mutex_unlock(&lock);
}

#ifndef SCHED_RESET_ON_FORK
#define SCHED_RESET_ON_FORK 0x40000000
#endif

static void* make_thread(void* arg) {
    /* CVS2_SNDCPU=N's CPU, CVS2_PIN's, else any: not the game thread's alone, which Pinedra's driver pins to one */
    const char* on = getenv("CVS2_SNDCPU");
    const char* nice = getenv("CVS2_SNDNICE");
    const char* fifo = getenv("CVS2_SNDFIFO");
    cpu_set_t set;
    long c, n = sysconf(_SC_NPROCESSORS_ONLN);
    (void)arg;
    pthread_setname_np(pthread_self(), "SDLAudio");    /* the name Pinedra's PND_AUDIO_CORE places */
    /* ahead of MiSTer's main program on CPU1 (CVS2_SNDNICE) */
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), nice != NULL ? atoi(nice) : -10);
    /* real-time, ahead of Pinedra's driver thread, so the game never waits behind it for its sound
       (CVS2_SNDFIFO=P sets the priority, 0 leaves the nice level alone) */
    if (fifo == NULL || atoi(fifo) > 0) {
        struct sched_param sp;
        sp.sched_priority = fifo != NULL ? atoi(fifo) : 5;
        if (sched_setscheduler(0, SCHED_FIFO | SCHED_RESET_ON_FORK, &sp) == 0) {
            host_log("audio: its thread SCHED_FIFO %d", sp.sched_priority);
        } else {
            host_log("audio: its thread SCHED_FIFO %d: %s", sp.sched_priority, strerror(errno));
        }
    }
    CPU_ZERO(&set);
    if (on != NULL) {
        CPU_SET(atoi(on), &set);
        pthread_setaffinity_np(pthread_self(), sizeof set, &set);
    } else if (!mister_pin(1)) {
        for (c = 0; c < n && c < CPU_SETSIZE; c++) {
            CPU_SET(c, &set);
        }
        pthread_setaffinity_np(pthread_self(), sizeof set, &set);
    }
    for (;;) {
        pthread_mutex_lock(&lock);
        while (!go && !quit) {
            pthread_cond_wait(&changed, &lock);
        }
        go = 0;
        pthread_mutex_unlock(&lock);
        if (quit) {
            break;
        }
        make();
        run_pending();
        pthread_mutex_lock(&lock);
        busy = 0;
        pthread_cond_broadcast(&changed);
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

/* the frame being made finished, and the calls kept meanwhile run (not from the maker's own calls) */
static void settle(void) {
    uint64_t t0;
    if (!threaded || pthread_equal(pthread_self(), maker)) {
        return;
    }
    pthread_mutex_lock(&lock);
    if (busy) {
        t0 = mister_us();
        while (busy) {
            pthread_cond_wait(&changed, &lock);
        }
        mister_audio_wait_us += (uint32_t)(mister_us() - t0);
    }
    pthread_mutex_unlock(&lock);
}

static int defer(SND_WORK work, int a, int b) {
    int taken = 0;
    pthread_mutex_lock(&lock);
    if (busy && pending_n < 32 && !pthread_equal(pthread_self(), maker)) {
        pending[pending_n].work = work;
        pending[pending_n].a = a;
        pending[pending_n].b = b;
        pending_n++;
        taken = 1;
    }
    pthread_mutex_unlock(&lock);
    return taken;
}

void mister_audio_open(void) {
    const char* w = getenv("CVS2_WAV");
    const char* t = getenv("CVS2_SNDTHREAD");
    if (w != NULL && (wav = fopen(w, "wb")) != NULL) {
        wav_header();
    }
    /* CVS2_MRAUDIO=0: the sound made but not played */
    if (snd_enabled() && (getenv("CVS2_MRAUDIO") == NULL || atoi(getenv("CVS2_MRAUDIO")) != 0)) {
        dev = open("/dev/MrAudio", O_WRONLY | O_CLOEXEC);
        if (dev < 0) {
            host_log("audio: /dev/MrAudio can't be opened");
        } else {
            static const int16_t quiet[2 * 512];
            pthread_condattr_t a;
            put(quiet, 512);    /* a period of silence first: what a core just loaded starts from */
            if (getenv("CVS2_SNDDRY") != NULL) {
                dry_left = (unsigned)atoi(getenv("CVS2_SNDDRY"));
            }
            pthread_condattr_init(&a);
            pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
            pthread_cond_init(&out_changed, &a);
            pthread_condattr_destroy(&a);
            guarded = pthread_create(&guard, NULL, guard_thread, NULL) == 0;
        }
    }
    /* with the driver ordering the translucent list, CPU 1 is its thread's and the game's has room for the sound */
    if (snd_enabled() && (t != NULL ? atoi(t) != 0 : !mister_gl_ordered()) &&
        pthread_create(&maker, NULL, make_thread, NULL) == 0) {
        threaded = 1;
    }
    host_log("audio: %s, made %s", dev >= 0 ? "to /dev/MrAudio" : "not played",
             threaded ? "on a thread of its own" : "on the game's thread");
}

static int by_size(const void* a, const void* b) {
    uint32_t x = *(const uint32_t*)a, y = *(const uint32_t*)b;
    return x < y ? -1 : x > y;
}

/* the game's frames a second: paced by the vblank, the refresh the driver's vsync follows (HDMI's, unless MiSTer.ini's
   vsync_adjust makes it the analog output's, cvs2.cfg's rate), measured as the middle half of 64 frames' lengths;
   else the rate. A test run's is the board's, as the PC's (the frames' lengths time the opening, naomi_board.c) */
static double frame_rate(uint64_t gap) {
    static uint32_t gaps[64], shown_us;
    static int n;
    if (mister_test_run() && getenv("CVS2_FPS") == NULL) {
        return 0;
    }
    if (!mister_gl_vsynced() || wav != NULL) {
        return mister_rate();
    }
    if (gap > 0 && gap < 100000) {
        gaps[n++] = (uint32_t)gap;
    }
    if (n == 64) {
        uint32_t sum = 0, mid;
        int i;
        qsort(gaps, 64, sizeof *gaps, by_size);
        for (i = 16; i < 48; i++) {
            sum += gaps[i];
        }
        mid = sum / 32;
        shown_us = mid > 1000000 / 70 && mid < 1000000 / 50 ? mid : shown_us;
        n = 0;
    }
    return shown_us != 0 ? 1e6 / shown_us : mister_rate();
}

/* a frame's sound as long as the frame took, up to two, while the game runs under its rate: the music keeps its time
   and the queue doesn't run dry (as on the 3DS and the PSP) */
static void frame_length(void) {
    static uint64_t last;
    static int64_t owed;
    static uint32_t more;
    uint64_t now = mister_us();
    int64_t base, room;
    snd_set_rate(frame_rate(last != 0 ? now - last : 0));   /* each frame: a restart puts the sound's statics back */
    base = snd_base_us();
    room = base;
    if (wav != NULL) {
        return;     /* a saved run's sound is the same every run (as on the PSP) */
    }
    if (last != 0) {
        /* no more than the sound's thread makes in 70% of the frame's time: more would hold the game up */
        double cost = (double)mister_audio_make_us / (base + more);
        if (cost > 0) {
            room = (int64_t)(0.7 * (double)(now - last) / cost) - base;
        }
        owed += (int64_t)(now - last) - (base + more) - paid_us;
        owed = owed < -(int64_t)base ? -(int64_t)base : owed > 4 * base ? 4 * base : owed;
        if (level > goal + 1.5 && owed > 0) {
            owed = 0;
        }
    }
    last = now;
    paid_us = 0;
    /* nor more than fits under the ceiling: what the last write left queued less what has played since, and the
       samples held */
    if (dev >= 0 && after >= 0) {
        double left = after - (double)(now - after_us) * OUT_RATE * 4 / 1e6;
        double fits = CEILING - MARGIN - (left > 0 ? left : 0) - held_n * 4;
        int64_t under = (int64_t)(fits * 1e6 / (OUT_RATE * 4)) - base;
        room = under < room ? under : room;
    }
    room = room < 0 ? 0 : room < base ? room : base;
    more = owed <= 0 ? 0 : owed < room ? (uint32_t)owed : (uint32_t)room;
    snd_set_frame_us(base + more);
}

void mister_audio_cut(void) {
    settle();
    pthread_mutex_lock(&out_lock);
    if (dev >= 0 && !faded && put_at != 0) {
        fade_out();
    }
    pthread_mutex_unlock(&out_lock);
}

void mister_audio_frame(void) {
    settle();
    frame_length();
    snd_prepare();
    snd_set_sync(settle);
    snd_set_defer(defer);
    if (!threaded) {
        make();
        return;
    }
    pthread_mutex_lock(&lock);
    busy = go = 1;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

void mister_audio_idle(void) {
    settle();
}

void mister_audio_close(void) {
    settle();
    snd_set_sync(NULL);
    snd_set_defer(NULL);
    if (threaded) {
        pthread_mutex_lock(&lock);
        quit = 1;
        pthread_cond_broadcast(&changed);
        pthread_mutex_unlock(&lock);
        pthread_join(maker, NULL);
        threaded = 0;
    }
    if (wav != NULL) {
        wav_header();
        fclose(wav);
        wav = NULL;
    }
    if (guarded) {
        pthread_mutex_lock(&out_lock);
        guard_quit = 1;
        pthread_cond_broadcast(&out_changed);
        pthread_mutex_unlock(&out_lock);
        pthread_join(guard, NULL);
        guarded = 0;
    }
    if (dev >= 0) {
        host_log("audio: %d frames played, %d ran dry, %d holding samples back for the ceiling (at most %d), %d cut; "
                 "%d bytes queued at most; the FPGA's speed-up code on in %d frames (at most %d)%s",
                 played, dry, held_frames, held_most, cut, most, comp_frames, comp_most,
                 comp < 0 ? ", not reported" : "");
        close(dev);
        dev = -1;
    }
}
