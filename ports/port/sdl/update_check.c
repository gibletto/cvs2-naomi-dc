/*
 * update_check.c  Whether a newer release is out: at most once a day, at the start, one request in the background
 * for GitHub's latest release of the public repo, of which only its version (tag_name) is read. A newer one is
 * shown in F1, where it can be installed (update_install.c), and by a note at the start unless the player said not to
 * (update_remind). Windows asks through WinHTTP, Linux through libcurl when the system has it (loaded at run time);
 * both check the server's certificate. No check with update_check = off in cvs2.cfg, in a test run (CVS2_FRAMES),
 * with CVS2_UPDATE_CHECK=0, or in a build without a version
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "sdl_front.h"

#include "naomi_host.h"
#include "update_check.h"

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include <dlfcn.h>
#endif

#ifndef CVS2_VERSION_STR
#define CVS2_VERSION_STR "dev"
#endif

#define PAGE "https://github.com/" UPDATE_REPO "/releases"
#define CACHE "update_check.txt"
#define DAY (24 * 60 * 60)
#define MOST (256 * 1024)       /* the most of the answer read */
#define NOTE_MS 60000           /* the note at the start: only if the answer comes in the first minute */
#define VER 16

static char latest[VER];        /* the latest release's version, as checked or as the cache had it */
static long long checked_at;    /* when latest was checked, in seconds since 1970 */
static volatile int ready;      /* latest is known, or the check is over */
static int started, noted;

/* a version's numbers: 0.9.7, v0.9.7, or 0.9.7-nightly as 0.9.7; 0 when it isn't one */
static int numbers(const char* v, int n[3]) {
    int i, parts = 0;
    n[0] = n[1] = n[2] = 0;
    v += *v == 'v';
    for (i = 0; i < 3 && *v >= '0' && *v <= '9'; i++) {
        for (; *v >= '0' && *v <= '9'; v++) {
            n[i] = n[i] < 100000 ? n[i] * 10 + (*v - '0') : n[i];
        }
        parts = i + 1;
        if (*v != '.') {
            break;
        }
        v++;
    }
    return parts >= 2;
}

/* a newer than b; a release is newer than its own release candidates (1.0.0-rc1) */
static int newer_than(const char* a, const char* b) {
    int x[3], y[3], i;
    if (!numbers(a, x) || !numbers(b, y)) {
        return 0;
    }
    for (i = 0; i < 3 && x[i] == y[i]; i++) {
    }
    return i < 3 ? x[i] > y[i] : strstr(b, "-rc") != NULL && strstr(a, "-rc") == NULL;
}

/* a release's tag as this takes it: digits and dots only, as 0.9.8 */
static int tag_ok(const char* t) {
    int n[3];
    size_t i, len = strlen(t);
    for (i = 0; i < len; i++) {
        if (!(t[i] >= '0' && t[i] <= '9') && t[i] != '.') {
            return 0;
        }
    }
    return len > 0 && len < VER && numbers(t, n);
}

/* found once, before the check's thread starts: host_save_path's buffer is the game's too */
static const char* cache_path(void) {
    static char path[1100];
    if (path[0] == 0) {
        snprintf(path, sizeof path, "%s", host_save_path(CACHE));
    }
    return path;
}

/* the cache's lines: the latest version, when it was checked, and the build that checked */
static void cache_read(char* by, size_t size) {
    char line[3][64];
    int i;
    FILE* f = fopen(cache_path(), "r");
    if (f == NULL) {
        return;
    }
    for (i = 0; i < 3 && fgets(line[i], sizeof line[i], f) != NULL; i++) {
        line[i][strcspn(line[i], "\r\n")] = 0;
    }
    fclose(f);
    if (i == 3 && tag_ok(line[0])) {
        snprintf(latest, sizeof latest, "%.15s", line[0]);
        checked_at = atoll(line[1]);
        snprintf(by, size, "%s", line[2]);
    }
}

static void cache_write(void) {
    FILE* f = fopen(cache_path(), "w");
    if (f != NULL) {
        fprintf(f, "%s\n%lld\n%s\n", latest, checked_at, CVS2_VERSION_STR);
        fclose(f);
    }
}

/* the body's growing buffer, up to most bytes and one more for a 0 after it */
typedef struct {
    char* buf;
    int n, most;
    long long total;
    volatile int* stop;
    volatile int* percent;
} SINK;

static int sink_take(SINK* s, const char* p, size_t k) {
    if (s->stop != NULL && *s->stop) {
        return 0;
    }
    if (k > (size_t)(s->most - s->n)) {
        return 0;   /* too long: it stops */
    }
    memcpy(s->buf + s->n, p, k);
    s->n += (int)k;
    if (s->percent != NULL && s->total > 0) {
        long long pct = (long long)s->n * 100 / s->total;     /* the length is the server's word: kept in 0..100 */
        *s->percent = pct > 100 ? 100 : (int)pct;
    }
    return 1;
}

#ifdef _WIN32
static void widen(const char* s, wchar_t* w, int size) {
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, w, size) == 0) {
        w[0] = 0;
    }
}

static int fetch(const char* host, const char* path, SINK* sk, char* why, size_t why_size) {
    HINTERNET s, c = NULL, r = NULL;
    DWORD status = 0, len = sizeof status, got = 0, total = 0;
    wchar_t whost[64], wpath[256];
    char chunk[16384];
    int n = -1;
    widen(host, whost, 64);
    widen(path, wpath, 256);
    snprintf(why, why_size, "no connection to GitHub");
    s = WinHttpOpen(L"cvs2-update-check", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                    WINHTTP_NO_PROXY_BYPASS, 0);
    if (s != NULL) {
        WinHttpSetTimeouts(s, 10000, 10000, 10000, 20000);
        c = WinHttpConnect(s, whost, INTERNET_DEFAULT_HTTPS_PORT, 0);
    }
    if (c != NULL) {
        r = WinHttpOpenRequest(c, L"GET", wpath, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                               WINHTTP_FLAG_SECURE);
    }
    if (r != NULL) {
        /* redirects (a download goes on to GitHub's file host), but never from HTTPS down to HTTP */
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
        WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof policy);
    }
    if (r != NULL && WinHttpSendRequest(r, L"Accept: application/vnd.github+json", (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0,
                                        0, 0) &&
        WinHttpReceiveResponse(r, NULL) &&
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                            &status, &len, WINHTTP_NO_HEADER_INDEX)) {
        if (status != 200) {
            snprintf(why, why_size, "GitHub answered %lu", (unsigned long)status);
        } else {
            len = sizeof total;
            if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER,
                                    WINHTTP_HEADER_NAME_BY_INDEX, &total, &len, WINHTTP_NO_HEADER_INDEX)) {
                sk->total = total;
            }
            n = 0;
            while (WinHttpReadData(r, chunk, sizeof chunk, &got) && got > 0) {
                if (!sink_take(sk, chunk, got)) {
                    snprintf(why, why_size, sk->stop != NULL && *sk->stop ? "stopped" : "the answer is too long");
                    n = -1;
                    break;
                }
            }
            n = n < 0 ? -1 : sk->n;
        }
    } else if (r != NULL) {
        snprintf(why, why_size, "no answer from GitHub (error %lu)", (unsigned long)GetLastError());
    }
    if (r != NULL) {
        WinHttpCloseHandle(r);
    }
    if (c != NULL) {
        WinHttpCloseHandle(c);
    }
    if (s != NULL) {
        WinHttpCloseHandle(s);
    }
    return n;
}
#else
/* libcurl's, as its curl.h numbers them */
enum { OPT_WRITEDATA = 10001, OPT_URL = 10002, OPT_USERAGENT = 10018, OPT_WRITEFUNCTION = 20011, OPT_TIMEOUT = 13,
       OPT_CONNECTTIMEOUT = 78, OPT_NOSIGNAL = 99, OPT_FOLLOWLOCATION = 52, OPT_PROTOCOLS = 181,
       OPT_REDIR_PROTOCOLS = 182, OPT_LOW_SPEED_LIMIT = 19, OPT_LOW_SPEED_TIME = 20, PROTO_HTTPS = 2,
       INFO_RESPONSE_CODE = 0x200002, INFO_CONTENT_LENGTH = 0x300000 + 15 };

static void* curl;      /* the handle, for the length while it's read */
static int (*getinfo)(void*, int, ...);

static size_t sink(char* p, size_t one, size_t count, void* to) {
    SINK* s = to;
    if (s->total == 0) {
        double len = -1;
        getinfo(curl, INFO_CONTENT_LENGTH, &len);
        s->total = len > 0 ? (long long)len : -1;
    }
    return sink_take(s, p, one * count) ? one * count : 0;
}

static int fetch(const char* host, const char* path, SINK* sk, char* why, size_t why_size) {
    static SDL_Mutex* one;      /* one request at a time: the handle above */
    void* (*init)(void);
    int (*setopt)(void*, int, ...);
    int (*perform)(void*);
    void (*cleanup)(void*);
    char url[300];
    long status = 0;
    void* lib = dlopen("libcurl.so.4", RTLD_NOW | RTLD_LOCAL);
    int err;
    if (lib == NULL) {
        snprintf(why, why_size, "no libcurl.so.4 on this system");
        return -1;
    }
    *(void**)&init = dlsym(lib, "curl_easy_init");
    *(void**)&setopt = dlsym(lib, "curl_easy_setopt");
    *(void**)&perform = dlsym(lib, "curl_easy_perform");
    *(void**)&getinfo = dlsym(lib, "curl_easy_getinfo");
    *(void**)&cleanup = dlsym(lib, "curl_easy_cleanup");
    if (one == NULL) {
        one = SDL_CreateMutex();
    }
    if (init == NULL || setopt == NULL || perform == NULL || getinfo == NULL || cleanup == NULL || one == NULL) {
        snprintf(why, why_size, "libcurl.so.4 didn't start");
        return -1;
    }
    SDL_LockMutex(one);
    if ((curl = init()) == NULL) {
        SDL_UnlockMutex(one);
        snprintf(why, why_size, "libcurl.so.4 didn't start");
        return -1;
    }
    snprintf(url, sizeof url, "https://%s%s", host, path);
    setopt(curl, OPT_URL, url);
    setopt(curl, OPT_USERAGENT, "cvs2-update-check");
    setopt(curl, OPT_WRITEFUNCTION, sink);
    setopt(curl, OPT_WRITEDATA, sk);
    setopt(curl, OPT_FOLLOWLOCATION, 1L);       /* a download goes on to GitHub's file host */
    setopt(curl, OPT_PROTOCOLS, (long)PROTO_HTTPS);
    setopt(curl, OPT_REDIR_PROTOCOLS, (long)PROTO_HTTPS);
    setopt(curl, OPT_CONNECTTIMEOUT, 10L);
    setopt(curl, OPT_LOW_SPEED_LIMIT, 1L);      /* gives up after 20 seconds without a byte */
    setopt(curl, OPT_LOW_SPEED_TIME, 20L);
    setopt(curl, OPT_NOSIGNAL, 1L);
    err = perform(curl);
    getinfo(curl, INFO_RESPONSE_CODE, &status);
    cleanup(curl);      /* libcurl stays loaded: unloading it can upset its TLS library */
    SDL_UnlockMutex(one);
    if (err != 0) {
        snprintf(why, why_size, sk->stop != NULL && *sk->stop ? "stopped" : "no answer from GitHub (curl error %d)", err);
        return -1;
    }
    if (status != 200) {
        snprintf(why, why_size, "GitHub answered %ld", status);
        return -1;
    }
    return sk->n;
}
#endif

int update_get(const char* host, const char* path, char** buf, int* n, int most, volatile int* stop,
               volatile int* percent, char* why, size_t why_size) {
    SINK s;
    s.buf = malloc((size_t)most + 1), s.n = 0, s.most = most, s.total = 0, s.stop = stop, s.percent = percent;
    *buf = s.buf, *n = 0;
    if (s.buf == NULL) {
        snprintf(why, why_size, "no memory");
        return -1;
    }
    if (fetch(host, path, &s, why, why_size) < 0) {
        return -1;
    }
    s.buf[s.n] = 0;
    *n = s.n;
    return s.n;
}

/* "tag_name": "0.9.8" in the answer */
static int tag_from(const char* json, char* tag) {
    const char* p = strstr(json, "\"tag_name\"");
    size_t n;
    if (p == NULL) {
        return 0;
    }
    for (p += 10; *p == ' ' || *p == ':' || *p == '\t'; p++) {
    }
    if (*p++ != '"') {
        return 0;
    }
    n = strcspn(p, "\"");
    if (n == 0 || n >= VER || p[n] != '"') {
        return 0;
    }
    memcpy(tag, p, n);
    tag[n] = 0;
    return tag_ok(tag);
}

static int check(void* unused) {
    char why[80], tag[VER], *buf;
    int n;
    (void)unused;
    if (update_get("api.github.com", "/repos/" UPDATE_REPO "/releases/latest", &buf, &n, MOST, NULL, NULL, why,
                   sizeof why) >= 0) {
        if (tag_from(buf, tag)) {
            snprintf(latest, sizeof latest, "%s", tag);
            checked_at = (long long)time(NULL);
            cache_write();
            if (newer_than(latest, CVS2_VERSION_STR)) {
                host_log("update: %s is out (this is %s): %s", latest, CVS2_VERSION_STR, PAGE);
            } else {
                host_log("update: this is the latest release (%s)", latest);
            }
        } else {
            host_log("update: GitHub's answer had no release version");
        }
    } else {
        host_log("update: not checked: %s", why);
    }
    free(buf);
    SDL_MemoryBarrierRelease();
    ready = 1;
    return 0;
}

static int check_on(void) {
    const char* v = config_get("update_check");
    return v == NULL || strcmp(v, "off") != 0;
}

void update_start(void) {
    const char* env = getenv("CVS2_UPDATE_CHECK");
    char by[64] = "";
    int n[3];
    long long now = (long long)time(NULL);
    SDL_Thread* t;
    if (started || getenv("CVS2_FRAMES") != NULL) {
        return;
    }
    if (!check_on() || (env != NULL && atoi(env) == 0)) {
        host_log("update: no check (%s)", check_on() ? "CVS2_UPDATE_CHECK=0" : "update_check = off");
        return;
    }
    if (!numbers(CVS2_VERSION_STR, n)) {
        host_log("update: no check (a build without a version)");
        return;
    }
    started = 1;
    cache_read(by, sizeof by);
    if (latest[0] != 0 && strcmp(by, CVS2_VERSION_STR) == 0 && now >= checked_at && now - checked_at < DAY) {
        host_log("update: checked in the last day: the latest release is %s%s", latest,
                 newer_than(latest, CVS2_VERSION_STR) ? ", newer than this" : "");
        ready = 1;
        return;
    }
    latest[0] = 0;
    if ((t = SDL_CreateThread(check, "update-check", NULL)) != NULL) {
        SDL_DetachThread(t);
    } else {
        host_log("update: no check (no thread: %s)", SDL_GetError());
    }
}

const char* update_newer(void) {
    if (!ready) {
        return NULL;
    }
    SDL_MemoryBarrierAcquire();
    return latest[0] != 0 && newer_than(latest, CVS2_VERSION_STR) ? latest : NULL;
}

const char* update_this(void) {
    static char shown[VER + 8];
    int n[3], i;
    snprintf(shown, sizeof shown, "%s", numbers(CVS2_VERSION_STR, n) ? CVS2_VERSION_STR : "DEV");
    for (i = 0; shown[i] != 0; i++) {
        shown[i] = shown[i] >= 'a' && shown[i] <= 'z' ? shown[i] - 'a' + 'A' : shown[i];
    }
    return shown;
}

void update_open(void) {
    host_log("update: the releases page opened: %s", PAGE);
    SDL_OpenURL(PAGE);
}

int update_remind(void) {
    const char* v = config_get("update_remind");
    return v == NULL || strcmp(v, "off") != 0;
}

void update_remind_set(int on) {
    config_set("update_remind", on ? "on" : "off");
}

int update_note_due(void) {
    if (noted || update_newer() == NULL) {
        return 0;
    }
    noted = 1;
    return update_remind() && SDL_GetTicks() < NOTE_MS;
}
