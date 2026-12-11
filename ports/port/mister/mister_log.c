/*
 * mister_log.c  The log's lines queued in memory and written to stderr (the run's log) by a thread of their own. The
 * MiSTer mounts its SD card sync, so each write waits for the card: a few lines took the game's thread 90 ms.
 * Others' writes to stderr (the Pinedra driver's lines from its swap, as PND_STATS's: 15 ms each) come through a pipe
 * the same thread empties.
 */

#define _GNU_SOURCE     /* pthread_setname_np */

#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mister_front.h"
#include "naomi_host.h"

#define RING (256 << 10)

static char ring[RING];
static size_t put_at, written;      /* bytes put and bytes written, counted from the start */
static unsigned lost;               /* lines that found the ring full */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t more = PTHREAD_COND_INITIALIZER;
static pthread_mutex_t writing = PTHREAD_MUTEX_INITIALIZER;     /* one writer at a time, in order */
static pthread_once_t once = PTHREAD_ONCE_INIT;
static int running;
static int log_fd = 2;              /* the run's log; fd 2 the pipe's end once the writer runs */
static int pipe_in = -1;            /* what others write to stderr */
static pthread_mutex_t piping = PTHREAD_MUTEX_INITIALIZER;

static void out(const char* p, size_t n) {
    while (n > 0) {
        ssize_t k = write(log_fd, p, n);
        if (k <= 0) {
            return;
        }
        p += k;
        n -= (size_t)k;
    }
}

/* bytes into the ring as they are (lock held) */
static void put(const char* p, size_t n) {
    size_t at, first;
    if (RING - (put_at - written) < n) {
        lost++;
        return;
    }
    at = put_at % RING;
    first = n < RING - at ? n : RING - at;
    memcpy(ring + at, p, first);
    memcpy(ring, p + first, n - first);
    put_at += n;
}

/* what the pipe holds now, into the ring */
static void drain(void) {
    char buf[4096];
    ssize_t k;
    pthread_mutex_lock(&piping);
    while ((k = read(pipe_in, buf, sizeof buf)) > 0) {
        pthread_mutex_lock(&lock);
        put(buf, (size_t)k);
        pthread_mutex_unlock(&lock);
    }
    pthread_mutex_unlock(&piping);
}

/* everything put so far written */
static void write_out(void) {
    pthread_mutex_lock(&writing);
    pthread_mutex_lock(&lock);
    while (written != put_at || lost != 0) {
        size_t at = written % RING, n = put_at - written;
        unsigned l = lost;
        n = n < RING - at ? n : RING - at;
        lost = 0;
        pthread_mutex_unlock(&lock);
        out(ring + at, n);
        if (l != 0) {
            char text[64];
            out(text, (size_t)snprintf(text, sizeof text, "log: %u lines lost, the queue full\n", l));
        }
        pthread_mutex_lock(&lock);
        written += n;
    }
    pthread_mutex_unlock(&lock);
    pthread_mutex_unlock(&writing);
}

static void* writer(void* arg) {
    (void)arg;
    mister_on_cpu1();
    for (;;) {
        pthread_mutex_lock(&lock);
        while (written == put_at && lost == 0) {
            pthread_cond_wait(&more, &lock);
        }
        pthread_mutex_unlock(&lock);
        write_out();
    }
    return NULL;
}

/* at the exit: everything written, and stderr the log again for what comes after */
void mister_log_flush(void) {
    if (pipe_in >= 0) {
        fflush(stderr);
        drain();
    }
    write_out();
    if (pipe_in >= 0) {
        dup2(log_fd, 2);
    }
}

static void* piper(void* arg) {
    struct pollfd p;
    (void)arg;
    mister_on_cpu1();
    p.fd = pipe_in, p.events = POLLIN;
    for (;;) {
        if (poll(&p, 1, -1) > 0) {
            if (!(p.revents & POLLIN)) {
                return NULL;    /* stderr the log again: no writer left */
            }
            drain();
            pthread_mutex_lock(&lock);
            pthread_cond_signal(&more);
            pthread_mutex_unlock(&lock);
        }
    }
    return NULL;
}

/* stderr a pipe the log's threads empty, its lines in order with the log's own */
static void take_stderr(void) {
    int p[2], fd;
    pthread_t t;
    if (getenv("CVS2_STDERR_DIRECT") != NULL || pipe(p) != 0) {
        return;
    }
    fd = dup(2);
    if (fd < 0 || fcntl(p[0], F_SETFL, O_NONBLOCK) != 0) {
        close(p[0]), close(p[1]);
        if (fd >= 0) {
            close(fd);
        }
        return;
    }
    fflush(stderr);
    log_fd = fd, pipe_in = p[0];
    if (pthread_create(&t, NULL, piper, NULL) != 0 || dup2(p[1], 2) < 0) {
        log_fd = 2, pipe_in = -1;
        close(fd), close(p[0]), close(p[1]);
        return;
    }
    close(p[1]);
    pthread_setname_np(t, "logpipe");
    pthread_detach(t);
}

static void start(void) {
    pthread_t t;
    if (pthread_create(&t, NULL, writer, NULL) == 0) {
        pthread_setname_np(t, "log");
        pthread_detach(t);
        running = 1;
        take_stderr();
    }
}

/* a line queued for the writer; 0 when there is no writer (the caller writes it) */
int mister_log_line(const char* fmt, va_list ap) {
    char line[2048];
    int n;
    pthread_once(&once, start);
    if (!running) {
        return 0;
    }
    n = vsnprintf(line, sizeof line - 1, fmt, ap);
    n = n < 0 ? 0 : n < (int)sizeof line - 1 ? n : (int)sizeof line - 2;
    line[n++] = '\n';
    pthread_mutex_lock(&lock);
    put(line, (size_t)n);
    pthread_cond_signal(&more);
    pthread_mutex_unlock(&lock);
    return 1;
}

/* the lines not written yet, straight out without the locks: for a fatal signal's handler; then the pipe's
   bytes, and stderr the log again for what the handler writes */
void mister_log_rescue(void) {
    size_t w = written, p = put_at;
    char buf[4096];
    ssize_t k;
    while (w != p && p - w <= RING) {
        size_t at = w % RING, n = p - w < RING - at ? p - w : RING - at;
        out(ring + at, n);
        w += n;
    }
    if (pipe_in >= 0) {
        while ((k = read(pipe_in, buf, sizeof buf)) > 0) {
            out(buf, (size_t)k);
        }
        dup2(log_fd, 2);
    }
}
