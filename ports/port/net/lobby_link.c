/*
 * lobby_link.c  The connection to the lobby's server (lobby_link.h). Windows has WebSockets in WinHTTP. Linux has
 * libcurl's TLS when the system has libcurl (loaded at run time, as the update check does), with the WebSocket's few
 * parts done here, since most systems' libcurl has none. Both check the server's certificate.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lobby_link.h"

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
typedef CRITICAL_SECTION LOCK;
#define lock_make(l) InitializeCriticalSection(l)
#define lock_drop(l) DeleteCriticalSection(l)
#define lock(l) EnterCriticalSection(l)
#define unlock(l) LeaveCriticalSection(l)
#define nap(ms) Sleep(ms)
#else
#include <dlfcn.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifdef CVS2_MISTER
#include "mister_front.h"
#endif
typedef pthread_mutex_t LOCK;
#define lock_make(l) pthread_mutex_init(l, NULL)
#define lock_drop(l) pthread_mutex_destroy(l)
#define lock(l) pthread_mutex_lock(l)
#define unlock(l) pthread_mutex_unlock(l)
#define nap(ms) usleep((ms) * 1000)
#endif

enum { LINES = 64 };

typedef struct {
    char line[LINES][LINK_LINE];
    int first, n;
} QUEUE;

struct LINK {
    LOCK lock;
    QUEUE in, out;
    char host[80], path[160], token[80], why[LINK_LINE];
    int port, tls;
    int state, status, stop, users;     /* users: the game and the threads; the last one frees it */
#ifdef _WIN32
    HINTERNET ws;
    HANDLE wake;
#endif
};

static int put_line(LINK* l, QUEUE* q, const char* s, size_t len) {
    int ok;
    lock(&l->lock);
    if ((ok = q->n < LINES && len < LINK_LINE) != 0) {
        char* to = q->line[(q->first + q->n++) % LINES];
        memcpy(to, s, len);
        to[len] = 0;
    }
    unlock(&l->lock);
    return ok;
}

static int take_line(LINK* l, QUEUE* q, char* line) {
    int n;
    lock(&l->lock);
    if ((n = q->n) > 0) {
        memcpy(line, q->line[q->first], LINK_LINE);
        q->first = (q->first + 1) % LINES, q->n--;
    }
    unlock(&l->lock);
    return n > 0;
}

void link_wipe(void* p, size_t n) {
    volatile unsigned char* at = p;
    while (n-- > 0) {
        *at++ = 0;
    }
}

FILE* link_secret_file(const char* path) {
#ifdef _WIN32
    return fopen(path, "w");
#else
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    FILE* f;
    if (fd < 0) {
        return NULL;
    }
    fchmod(fd, 0600);       /* one made before by a version that didn't */
    f = fdopen(fd, "w");
    if (f == NULL) {
        close(fd);
    }
    return f;
#endif
}

/* a line from the server, once the game has made room for it; 0 to stop */
static int heard(LINK* l, const char* s, size_t len) {
    while (len < LINK_LINE && !l->stop) {
        if (put_line(l, &l->in, s, len)) {
            return 1;
        }
        nap(10);
    }
    return 0;
}

static void let_go(LINK* l) {
    int left;
    lock(&l->lock);
    left = --l->users;
    unlock(&l->lock);
    if (left == 0) {
        lock_drop(&l->lock);
#ifdef _WIN32
        CloseHandle(l->wake);
#endif
        free(l);
    }
}

static void over(LINK* l, int status, const char* why) {
    lock(&l->lock);
    if (l->state != LINK_OVER) {
        size_t n;
        l->status = status;
        snprintf(l->why, sizeof l->why, "%s", why);
        for (n = strlen(l->why); n > 0 && (l->why[n - 1] == '\n' || l->why[n - 1] == '\r'); n--) {
            l->why[n - 1] = 0;
        }
        for (n = 0; l->why[n] != 0; n++) {
            l->why[n] = l->why[n] < ' ' || l->why[n] > '~' ? ' ' : l->why[n];      /* one plain line of the log */
        }
        l->state = LINK_OVER;
    }
    unlock(&l->lock);
}

static int opened(LINK* l) {
    int go;
    lock(&l->lock);
    if ((go = !l->stop) != 0) {
        l->state = LINK_OPEN;
    }
    unlock(&l->lock);
    return go;
}

#ifdef _WIN32
/* what the game says, sent as it comes; at the end, the goodbye. The handle is this thread's to close */
static DWORD WINAPI sender(void* arg) {
    LINK* l = arg;
    char line[LINK_LINE];
    while (!l->stop && l->state == LINK_OPEN) {
        while (!l->stop && take_line(l, &l->out, line)) {
            WinHttpWebSocketSend(l->ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, line, (DWORD)strlen(line));
            link_wipe(line, sizeof line);
        }
        WaitForSingleObject(l->wake, 1000);
    }
    WinHttpWebSocketShutdown(l->ws, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, NULL, 0);
    WinHttpCloseHandle(l->ws);      /* ends the other thread's wait too */
    let_go(l);
    return 0;
}

static DWORD WINAPI reader(void* arg) {
    LINK* l = arg;
    HINTERNET s, c = NULL, r = NULL;
    wchar_t host[80], path[160], header[120];
    char buf[LINK_LINE];
    DWORD status = 0, size = sizeof status, got = 0, off = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, ever = 0;
    int have = 0, sent;
    MultiByteToWideChar(CP_UTF8, 0, l->host, -1, host, 80);
    MultiByteToWideChar(CP_UTF8, 0, l->path, -1, path, 160);
    _snwprintf(header, 120, L"Authorization: Bearer %hs", l->token);
    s = WinHttpOpen(L"decomp-lobby-client", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (s != NULL) {
        WinHttpSetTimeouts(s, 10000, 10000, 10000, 15000);
        c = WinHttpConnect(s, host, (INTERNET_PORT)l->port, 0);
    }
    if (c != NULL) {
        r = WinHttpOpenRequest(c, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                               l->tls ? WINHTTP_FLAG_SECURE : 0);
    }
    sent = r != NULL && WinHttpSetOption(r, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0) &&
           WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &off, sizeof off) &&
           WinHttpSendRequest(r, l->token[0] != 0 ? header : WINHTTP_NO_ADDITIONAL_HEADERS, (DWORD)-1L,
                              WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
    link_wipe(header, sizeof header);
    if (sent && WinHttpReceiveResponse(r, NULL) &&
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &size, WINHTTP_NO_HEADER_INDEX)) {
        if (status == 101) {
            l->ws = WinHttpWebSocketCompleteUpgrade(r, 0);
        } else {
            WinHttpReadData(r, buf, sizeof buf - 1, &got);
            buf[got] = 0;
            over(l, (int)status, buf);
        }
    }
    if (l->ws != NULL && opened(l)) {
        HANDLE t;
        WinHttpSetOption(l->ws, WINHTTP_OPTION_RECEIVE_TIMEOUT, &ever, sizeof ever);
        lock(&l->lock);
        l->users++;
        unlock(&l->lock);
        if ((t = CreateThread(NULL, 0, sender, l, 0, NULL)) != NULL) {
            WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
            CloseHandle(t);
            while (!l->stop && WinHttpWebSocketReceive(l->ws, buf + have, (DWORD)(sizeof buf - 1 - have), &got, &type) ==
                                   ERROR_SUCCESS) {
                have += (int)got;
                if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
                    int kept = heard(l, buf, (size_t)have);
                    link_wipe(buf, sizeof buf);
                    if (!kept) {
                        break;
                    }
                    have = 0;
                } else if (type != WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE || have >= (int)sizeof buf - 1) {
                    break;      /* a goodbye, or nothing the lobby says */
                }
            }
        } else {
            WinHttpCloseHandle(l->ws);
            let_go(l);
        }
    } else if (l->ws != NULL) {
        WinHttpCloseHandle(l->ws);
    }
    link_wipe(buf, sizeof buf);
    over(l, 0, "no connection to the lobby");
    SetEvent(l->wake);
    if (r != NULL) {
        WinHttpCloseHandle(r);
    }
    if (c != NULL) {
        WinHttpCloseHandle(c);
    }
    if (s != NULL) {
        WinHttpCloseHandle(s);
    }
    let_go(l);
    return 0;
}

static int threads(LINK* l) {
    HANDLE t;
    l->wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    t = CreateThread(NULL, 0, reader, l, 0, NULL);
    if (t != NULL) {
        CloseHandle(t);
    }
    return t != NULL;
}
#else
/* libcurl's, as its curl.h numbers them */
enum { OPT_URL = 10002, OPT_CAINFO = 10065, OPT_CONNECT_ONLY = 141, OPT_CONNECTTIMEOUT = 78, OPT_NOSIGNAL = 99,
       OPT_ALPN = 226, OPT_HTTP_VERSION = 84, HTTP_1_1 = 2, INFO_ACTIVESOCKET = 0x500000 + 44,
       CURL_AGAIN = 81, PING_MS = 45000 };

#ifdef CVS2_MISTER
#define MISTER_CERTS "/etc/ssl/certs/cacert.pem"
#endif

typedef struct {
    void* curl;
    int sock;
    int (*send)(void*, const void*, size_t, size_t*);
    int (*recv)(void*, void*, size_t, size_t*);
} WIRE;

static long long ms_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void ready(WIRE* w, short what, int ms) {
    struct pollfd p = { w->sock, what, 0 };
    poll(&p, 1, ms);
}

static int send_all(LINK* l, WIRE* w, const void* p, size_t n) {
    const char* at = p;
    long long from = ms_now();
    while (n > 0) {
        size_t sent = 0;
        int e = w->send(w->curl, at, n, &sent);
        if (e != 0 && e != CURL_AGAIN) {
            return 0;
        }
        at += sent, n -= sent;
        if (n > 0) {
            if (l->stop || ms_now() - from > 10000) {
                return 0;
            }
            ready(w, POLLOUT, 100);
        }
    }
    return 1;
}

/* the size of the frame at buf, which starts at *head: past 125 letters it's in two bytes of its own. -1: not all of
   that is here yet */
static int frame_size(const char* buf, int n, int* head) {
    const unsigned char* b = (const unsigned char*)buf;
    int size = n >= 2 ? b[1] & 127 : -1;
    *head = size > 125 ? 4 : 2;
    if (size == 126) {
        return n >= 4 ? b[2] << 8 | b[3] : -1;
    }
    return size == 127 ? LINK_LINE : size;      /* longer than anything the lobby says */
}

/* a client's frames are masked, with a new key each */
static int frame(LINK* l, WIRE* w, int op, const char* s, size_t n) {
    unsigned char f[8 + LINK_LINE], *key = f + 2;
    size_t i;
    FILE* r = fopen("/dev/urandom", "rb");
    f[0] = (unsigned char)(0x80 | op), f[1] = (unsigned char)(0x80 | n);
    if (n > 125) {      /* the length in two bytes of its own */
        f[1] = 0x80 | 126, f[2] = (unsigned char)(n >> 8), f[3] = (unsigned char)n;
        key = f + 4;
    }
    if (r == NULL || fread(key, 1, 4, r) != 4) {
        memset(key, 0x5A, 4);
    }
    if (r != NULL) {
        fclose(r);
    }
    for (i = 0; i < n; i++) {
        key[4 + i] = (unsigned char)(s[i] ^ key[i % 4]);
    }
    return send_all(l, w, f, (size_t)(key - f) + 4 + n);
}

/* the server's answer to the upgrade in buf, its n bytes; the length of its headers, or 0 when it ends first */
static int answer(LINK* l, WIRE* w, char* buf, int most, int* n) {
    long long from = ms_now();
    while (!l->stop && ms_now() - from < 15000 && *n < most) {
        size_t got = 0;
        int e = w->recv(w->curl, buf + *n, (size_t)(most - *n), &got);
        char* end;
        if (e == CURL_AGAIN) {
            ready(w, POLLIN, 100);
            continue;
        }
        if (e != 0 || got == 0) {
            return 0;
        }
        *n += (int)got;
        buf[*n] = 0;
        if ((end = strstr(buf, "\r\n\r\n")) != NULL) {
            return (int)(end - buf) + 4;
        }
    }
    return 0;
}

static void talk(LINK* l, WIRE* w) {
    static const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char buf[4097], key[25];
    unsigned char k[16] = { 1 };
    int n = 0, i, head, status = 0;
    long long pinged = ms_now();
    FILE* r = fopen("/dev/urandom", "rb");
    if (r != NULL) {
        if (fread(k, 1, sizeof k, r) != sizeof k) {
            k[0] = 2;
        }
        fclose(r);
    }
    for (i = 0; i < 22; i++) {
        int bit = i * 6, two = k[bit / 8] << 8 | (bit / 8 + 1 < 16 ? k[bit / 8 + 1] : 0);
        key[i] = b64[two >> (10 - bit % 8) & 63];
    }
    strcpy(key + 22, "==");
    i = snprintf(buf, sizeof buf, "GET %s HTTP/1.1\r\nHost: %s:%d\r\nUser-Agent: decomp-lobby-client\r\nUpgrade: websocket\r\n"
                 "Connection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n%s%s%s\r\n",
                 l->path, l->host, l->port, key, l->token[0] != 0 ? "Authorization: Bearer " : "", l->token,
                 l->token[0] != 0 ? "\r\n" : "");
    if (!send_all(l, w, buf, (size_t)i) || (head = answer(l, w, buf, 4096, &n)) == 0 ||
        sscanf(buf, "HTTP/1.%*d %d", &status) != 1) {
        return;
    }
    if (status != 101) {
        if (n == head) {        /* its words come after */
            size_t got = 0;
            ready(w, POLLIN, 2000);
            if (w->recv(w->curl, buf + n, (size_t)(4096 - n), &got) == 0) {
                n += (int)got;
            }
        }
        buf[n] = 0;
        over(l, status, buf + head);
        return;
    }
    memmove(buf, buf + head, (size_t)(n -= head));
    if (!opened(l)) {
        return;
    }
    while (!l->stop) {
        char line[LINK_LINE];
        size_t got = 0;
        int e, len;
        while ((len = frame_size(buf, n, &head)) >= 0) {
            int op = buf[0] & 15;
            if (len >= LINK_LINE || (buf[0] & 0x80) == 0 || (buf[1] & 0x80) != 0 || op == 8 || (op != 1 && op != 9 && op != 10) ||
                (op != 1 && len > 125)) {
                frame(l, w, 8, "", 0);      /* a goodbye, or nothing the lobby says */
                return;
            }
            if (n < head + len) {
                break;
            }
            if (op == 9 ? !frame(l, w, 10, buf + head, (size_t)len) : op == 1 && !heard(l, buf + head, (size_t)len)) {
                return;
            }
            memmove(buf, buf + head + len, (size_t)(n -= head + len));
        }
        while (take_line(l, &l->out, line)) {
            if (!frame(l, w, 1, line, strlen(line))) {
                return;
            }
        }
        if (ms_now() - pinged > PING_MS) {
            pinged = ms_now();
            if (!frame(l, w, 9, "", 0)) {
                return;
            }
        }
        e = w->recv(w->curl, buf + n, (size_t)(4096 - n), &got);
        if (e == CURL_AGAIN) {
            ready(w, POLLIN, 100);
        } else if (e != 0 || got == 0) {
            return;
        }
        n += (int)got;
    }
    frame(l, w, 8, "", 0);
}

static void* reader(void* arg) {
    LINK* l = arg;
    WIRE w;
    char url[120];
    char why[60] = "no connection to the lobby";
    int e;
    void* lib = dlopen("libcurl.so.4", RTLD_NOW | RTLD_LOCAL);
    void* (*init)(void) = NULL;
    int (*setopt)(void*, int, ...) = NULL;
    int (*perform)(void*) = NULL;
    int (*getinfo)(void*, int, ...) = NULL;
    void (*cleanup)(void*) = NULL;
#ifdef CVS2_MISTER
    mister_on_cpu1();       /* and the threads libcurl makes: the game has CPU0 */
#endif
    memset(&w, 0, sizeof w);
    if (lib != NULL) {
        *(void**)&init = dlsym(lib, "curl_easy_init");
        *(void**)&setopt = dlsym(lib, "curl_easy_setopt");
        *(void**)&perform = dlsym(lib, "curl_easy_perform");
        *(void**)&getinfo = dlsym(lib, "curl_easy_getinfo");
        *(void**)&cleanup = dlsym(lib, "curl_easy_cleanup");
        *(void**)&w.send = dlsym(lib, "curl_easy_send");
        *(void**)&w.recv = dlsym(lib, "curl_easy_recv");
    }
    if (init == NULL || setopt == NULL || perform == NULL || getinfo == NULL || cleanup == NULL || w.send == NULL ||
        w.recv == NULL || (w.curl = init()) == NULL) {
        snprintf(why, sizeof why, "the lobby needs libcurl.so.4 on this system");
    } else {
        snprintf(url, sizeof url, "%s://%s:%d/", l->tls ? "https" : "http", l->host, l->port);
        setopt(w.curl, OPT_URL, url);
        setopt(w.curl, OPT_CONNECT_ONLY, 1L);
        setopt(w.curl, OPT_CONNECTTIMEOUT, 10L);
        setopt(w.curl, OPT_NOSIGNAL, 1L);
        setopt(w.curl, OPT_ALPN, 0L);
        setopt(w.curl, OPT_HTTP_VERSION, (long)HTTP_1_1);
#ifdef CVS2_MISTER
        /* its libcurl looks for certificates one to a file, and the MiSTer has them all in this one */
        if (access(MISTER_CERTS, R_OK) == 0) {
            setopt(w.curl, OPT_CAINFO, MISTER_CERTS);
        }
#endif
        e = perform(w.curl);
        if (e != 0) {
            snprintf(why, sizeof why, "no connection to the lobby (error %d)", e);
        } else if (getinfo(w.curl, INFO_ACTIVESOCKET, &w.sock) == 0) {
            talk(l, &w);
        }
        cleanup(w.curl);        /* libcurl stays loaded: unloading it can upset its TLS library */
    }
    over(l, 0, why);
    let_go(l);
    return NULL;
}

static int threads(LINK* l) {
    pthread_t t;
    pthread_attr_t a;
    int ok;
    pthread_attr_init(&a);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    ok = pthread_create(&t, &a, reader, l) == 0;
    pthread_attr_destroy(&a);
    return ok;
}
#endif

/* https, or http for this machine alone: a token never goes out unprotected */
static int read_server(LINK* l, const char* s) {
    char end;
    if (strncmp(s, "https://", 8) == 0) {
        l->tls = 1, l->port = 443, s += 8;
    } else if (strncmp(s, "http://", 7) == 0) {
        l->port = 80, s += 7;
    } else {
        return 0;
    }
    if (sscanf(s, "%79[A-Za-z0-9.-]%c", l->host, &end) == 2 &&
        (end != ':' || sscanf(s + strlen(l->host), ":%d%c", &l->port, &end) != 1)) {
        return 0;
    }
    return l->host[0] != 0 && l->port > 0 && l->port < 65536 &&
           (l->tls || strcmp(l->host, "localhost") == 0 || strcmp(l->host, "127.0.0.1") == 0);
}

LINK* link_open(const char* server, const char* path, const char* token) {
    LINK* l = calloc(1, sizeof *l);
    if (l == NULL || !read_server(l, server)) {
        free(l);
        return NULL;
    }
    snprintf(l->path, sizeof l->path, "%s", path);
    snprintf(l->token, sizeof l->token, "%s", token != NULL ? token : "");
    lock_make(&l->lock);
    l->users = 2;
    if (!threads(l)) {
        over(l, 0, "no thread for the lobby");
        l->users = 1;
    }
    return l;
}

int link_state(LINK* l) {
    int s;
    lock(&l->lock);
    s = l->state == LINK_OVER && l->in.n > 0 ? LINK_OPEN : l->state;
    unlock(&l->lock);
    return s;
}

int link_status(LINK* l) {
    return l->status;
}

const char* link_why(LINK* l) {
    return l->why;
}

int link_read(LINK* l, char line[LINK_LINE]) {
    return take_line(l, &l->in, line);
}

void link_say(LINK* l, const char* line) {
    put_line(l, &l->out, line, strlen(line));
#ifdef _WIN32
    SetEvent(l->wake);
#endif
}

void link_close(LINK* l) {
    if (l != NULL) {
        l->stop = 1;
#ifdef _WIN32
        SetEvent(l->wake);
#endif
        let_go(l);
    }
}
