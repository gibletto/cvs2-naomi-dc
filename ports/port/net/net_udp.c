/*
 * net_udp.c  GekkoNet's packets over one UDP socket, without blocking; addresses are "a.b.c.d:port" (IPv4)
 */

#define _CRT_RAND_S     /* rand_s: the system's random numbers */
#ifdef __linux__
#define _GNU_SOURCE     /* CPU_SET */
#endif
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <iphlpapi.h>
typedef int socklen_t;
#define CLOSE closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#ifdef __3DS__
#include <malloc.h>
#include <3ds.h>
#else
#include <ifaddrs.h>
#include <net/if.h>
#endif
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#ifdef __linux__
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <sys/eventfd.h>
#endif
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#ifdef __3DS__
#define CLOSE closesocket
#else
#define CLOSE close
#endif
#endif

#include "naomi_host.h"
#include "net_udp.h"

#define PACKET_MOST 1400    /* larger ones are dropped: GekkoNet's are far smaller */

static SOCKET s = INVALID_SOCKET;
static GekkoNetResult* got[NET_UDP_READS_MOST];
static int full;            /* the last read stopped at its cap: more are waiting */
static NET_UDP_COUNTS calls;
static const char* why;     /* why the last open failed, for the player */

#ifdef __3DS__
/* soc:U's memory, page-aligned and the service's own from then on: its sockets' buffers, for a UDP socket or two */
#define SOC_SIZE 0x20000
static u32* soc_buf;
static void thread_stop(void);

static void soc_down(void) {
    thread_stop();
    socExit();
}

static int soc_up(void) {
    if (soc_buf != NULL) {
        return 1;
    }
    soc_buf = memalign(0x1000, SOC_SIZE);
    if (soc_buf == NULL || R_FAILED(socInit(soc_buf, SOC_SIZE))) {
        free(soc_buf);
        soc_buf = NULL;
        return 0;
    }
    atexit(soc_down);
    return 1;
}

/* soc:U's sockets fail while the console isn't on a Wi-Fi network: up to 3 s for it to connect */
static int wifi_up(void) {
    u32 status = 0;
    int i;
    if (R_FAILED(acInit())) {
        return 1;
    }
    for (i = 0; i < 30 && (R_FAILED(ACU_GetWifiStatus(&status)) || status == 0); i++) {
        svcSleepThread(100000000LL);
    }
    acExit();
    return status != 0;
}
#endif

#if defined(__linux__) || defined(__3DS__)
#define SOCK_THREAD
/* The socket's sends and reads on a thread of their own, so that their system calls are off the game's: on Linux
   with CVS2_NET_SOCK_THREAD=1 (on CVS2_NET_SOCK_CPU), on a New 3DS by default (on core 2, or CVS2_NET_SOCK_CORE;
   CVS2_NET_SOCK_THREAD=0 keeps them on the game's thread), where each soc:U call waits for the system's socket
   service. A send queues a copy of the datagram, sealed already, and the thread sends the queue in order; it reads
   each datagram as it comes, into a queue a read takes from. A queue full drops, as the system's would. */
#define QUEUE_MOST NET_UDP_READS_MOST

typedef struct {
    struct sockaddr_in a;
    int n;
    char data[PACKET_MOST + 1];
} DGRAM;

typedef struct {
    DGRAM d[QUEUE_MOST];
    int head, n;
} QUEUE;

static QUEUE *inq, *outq;
static int threaded;
static unsigned long dropped;

#ifdef __3DS__
static LightLock qlock;
static LightEvent queued;
static s64 wait_ns = 2000000;       /* CVS2_NET_SOCK_WAIT, in ms */
static Thread sock_thread;
static volatile int stopping;
#define LOCK() LightLock_Lock(&qlock)
#define UNLOCK() LightLock_Unlock(&qlock)
#else
static pthread_mutex_t qlock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t sock_thread;
static int wake_fd = -1;
#define LOCK() pthread_mutex_lock(&qlock)
#define UNLOCK() pthread_mutex_unlock(&qlock)
#endif

static int put(QUEUE* q, const struct sockaddr_in* a, const char* data, int n) {
    DGRAM* d;
    if (q->n == QUEUE_MOST) {
        dropped++;
        return 0;
    }
    d = &q->d[(q->head + q->n++) % QUEUE_MOST];
    d->a = *a;
    d->n = n;
    memcpy(d->data, data, (size_t)n);
    return 1;
}

static int take(QUEUE* q, DGRAM* out) {
    DGRAM* d;
    if (q->n == 0) {
        return 0;
    }
    d = &q->d[q->head];
    out->a = d->a;
    out->n = d->n;
    memcpy(out->data, d->data, (size_t)d->n);
    q->head = (q->head + 1) % QUEUE_MOST;
    q->n--;
    return 1;
}

static double clock_ms(void) {
#ifdef __3DS__
    return (double)svcGetSystemTick() * 1000.0 / SYSCLOCK_ARM11;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
#endif
}

/* the thread's queued datagrams sent, and its counts kept */
static void send_queued(void) {
    static DGRAM d;
    unsigned long n = 0;
    double t = clock_ms();
    for (;;) {
        int got;
        LOCK();
        got = take(outq, &d);
        UNLOCK();
        if (!got) {
            break;
        }
        sendto(s, d.data, (size_t)d.n, 0, (struct sockaddr*)&d.a, sizeof d.a);
        n++;
    }
    if (n > 0) {
        t = clock_ms() - t;
        LOCK();
        calls.sends += n, calls.ms += t;
        UNLOCK();
    }
}

/* a datagram read on the thread: 0 when none was there */
static int read_one(void) {
    static DGRAM d;
    socklen_t al = sizeof d.a;
    double t = clock_ms();
    int n = (int)recvfrom(s, d.data, sizeof d.data, 0, (struct sockaddr*)&d.a, &al);
    t = clock_ms() - t;
    LOCK();
    calls.reads++, calls.ms += t;
    if (n > 0 && n <= PACKET_MOST && d.a.sin_family == AF_INET) {
        put(inq, &d.a, d.data, n);
    }
    UNLOCK();
    return n >= 0;
}

#ifdef __3DS__
/* the thread waits 2 ms at most for a send, sends the queue, then reads until none is left. Not in a poll() with
   a timeout: a send queued meanwhile would wait for its end, and soc:U's ends late */
static void sock_main(void* arg) {
    (void)arg;
    while (!stopping) {
        LightEvent_WaitTimeout(&queued, wait_ns);
        send_queued();
        while (read_one()) {
        }
    }
}

static void thread_start(void) {
    const char* e = getenv("CVS2_NET_SOCK_THREAD");
    const char* c = getenv("CVS2_NET_SOCK_CORE");
    const char* w = getenv("CVS2_NET_SOCK_WAIT");
    bool n3ds = false;
    s32 prio = 0x30;
    int core;
    APT_CheckNew3DS(&n3ds);
    core = c != NULL ? atoi(c) : n3ds ? 2 : -1;
    if ((e != NULL && atoi(e) == 0) || core < 0 || core > (n3ds ? 3 : 1)) {
        return;
    }
    if (w != NULL && atoi(w) >= 1 && atoi(w) <= 16) {
        wait_ns = (s64)atoi(w) * 1000000;
    }
    inq = calloc(1, sizeof *inq);
    outq = calloc(1, sizeof *outq);
    LightLock_Init(&qlock);
    LightEvent_Init(&queued, RESET_ONESHOT);
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    stopping = 0;
    if (inq == NULL || outq == NULL ||
        (sock_thread = threadCreate(sock_main, NULL, 16 << 10, prio > 0x18 ? prio - 1 : 0x18, core, false)) == NULL) {
        free(inq);
        free(outq);
        inq = outq = NULL;
        return;
    }
    threaded = 1;
}

/* the thread ended (at most a poll's wait), before the socket or soc:U is */
static void thread_stop(void) {
    if (threaded) {
        stopping = 1;
        threadJoin(sock_thread, U64_MAX);
        threadFree(sock_thread);
        free(inq);
        free(outq);
        inq = outq = NULL;
        threaded = 0;
    }
}

static void wake(void) {
    LightEvent_Signal(&queued);
}
#else
static void* sock_main(void* arg) {
    struct pollfd p[2];
    const char* e = getenv("CVS2_NET_SOCK_CPU");
    (void)arg;
    if (e != NULL && atoi(e) >= 0 && atoi(e) < CPU_SETSIZE) {
        cpu_set_t set;
        CPU_ZERO(&set);
        CPU_SET(atoi(e), &set);
        sched_setaffinity(0, sizeof set, &set);
    }
    p[0].fd = s, p[0].events = POLLIN;
    p[1].fd = wake_fd, p[1].events = POLLIN;
    for (;;) {
        uint64_t v;
        send_queued();
        while (read_one()) {
        }
        if (poll(p, 2, -1) > 0 && (p[1].revents & POLLIN)) {
            if (read(wake_fd, &v, sizeof v) < 0) {
                v = 0;
            }
        }
        LOCK();
        calls.polls++;
        UNLOCK();
    }
    return NULL;
}

static void thread_start(void) {
    const char* e = getenv("CVS2_NET_SOCK_THREAD");
    if (e == NULL || atoi(e) == 0) {
        return;
    }
    inq = calloc(1, sizeof *inq);
    outq = calloc(1, sizeof *outq);
    wake_fd = eventfd(0, EFD_NONBLOCK);
    if (inq == NULL || outq == NULL || wake_fd < 0 || pthread_create(&sock_thread, NULL, sock_main, NULL) != 0) {
        free(inq);
        free(outq);
        if (wake_fd >= 0) {
            close(wake_fd);
        }
        inq = outq = NULL, wake_fd = -1;
        return;
    }
    threaded = 1;
}

static void wake(void) {
    uint64_t one = 1;
    if (write(wake_fd, &one, sizeof one) < 0) {
        one = 0;
    }
}
#endif

/* a datagram queued for the thread to send */
static void queue_send(const struct sockaddr_in* a, const char* data, int n) {
    LOCK();
    put(outq, a, data, n);
    UNLOCK();
    wake();
}
#endif

static int parse(const char* text, unsigned size, struct sockaddr_in* a) {
    char host[32], digits[8];
    const char* colon;
    unsigned port;
    size_t n;
    if (size == 0 || size >= sizeof host + 6) {
        return 0;
    }
    colon = memchr(text, ':', size);
    if (colon == NULL || colon == text || (size_t)(colon - text) >= sizeof host) {
        return 0;
    }
    memcpy(host, text, (size_t)(colon - text));
    host[colon - text] = 0;
    /* the address isn't ended with a zero: the port's digits are copied out */
    n = size - (size_t)(colon + 1 - text);
    if (n == 0 || n >= sizeof digits) {
        return 0;
    }
    memcpy(digits, colon + 1, n);
    digits[n] = 0;
    if (sscanf(digits, "%5u", &port) != 1 || port == 0 || port > 65535) {
        return 0;
    }
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET;
    a->sin_port = htons((unsigned short)port);
    return inet_pton(AF_INET, host, &a->sin_addr) == 1;
}

static void udp_send(GekkoNetAddress* to, const char* data, int n) {
    struct sockaddr_in a;
    if (s == INVALID_SOCKET || n <= 0 || n > PACKET_MOST || !parse(to->data, to->size, &a)) {
        return;
    }
#ifdef SOCK_THREAD
    if (threaded) {
        queue_send(&a, data, n);
        return;
    }
#endif
    sendto(s, data, n, 0, (struct sockaddr*)&a, sizeof a);
    calls.sends++;
}

/* the next datagram: from the thread's queue, else the socket; its size, -1 when none is waiting (0: skip it) */
static int next_datagram(char* buf, int size, struct sockaddr_in* a) {
    socklen_t al = sizeof *a;
#ifdef SOCK_THREAD
    if (threaded) {
        static DGRAM d;
        int got;
        LOCK();
        got = take(inq, &d);
        UNLOCK();
        if (!got) {
            return -1;
        }
        *a = d.a;
        memcpy(buf, d.data, (size_t)d.n);
        return d.n;
    }
#endif
    calls.reads++;
    return (int)recvfrom(s, buf, size, 0, (struct sockaddr*)a, &al);
}

static GekkoNetResult** udp_receive(int* length) {
    char buf[PACKET_MOST + 1];
    int k = 0;
    int reads = 0;
    full = 0;
    /* each datagram counts, those dropped too: a flood of them can't hold the game in here */
    while (s != INVALID_SOCKET && reads++ < NET_UDP_READS_MOST) {
        struct sockaddr_in a;
        char text[24], ip[16];
        GekkoNetResult* r;
        int n = next_datagram(buf, (int)sizeof buf, &a);
        if (n < 0) {
#ifdef _WIN32
            int e = WSAGetLastError();
            if (e == WSAEMSGSIZE || e == WSAECONNRESET) {
                continue;
            }
#endif
            break;
        }
        if (n == 0 || n > PACKET_MOST || a.sin_family != AF_INET ||
            inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip) == NULL) {
            continue;
        }
        snprintf(text, sizeof text, "%s:%u", ip, ntohs(a.sin_port));
        r = malloc(sizeof *r);
        if (r == NULL) {
            break;
        }
        r->addr.size = (unsigned)strlen(text);
        r->addr.data = malloc(r->addr.size + 1);
        r->data = malloc((size_t)n);
        if (r->addr.data == NULL || r->data == NULL) {
            free(r->addr.data);
            free(r->data);
            free(r);
            break;
        }
        memcpy(r->addr.data, text, r->addr.size + 1);
        memcpy(r->data, buf, (size_t)n);
        r->data_len = (unsigned)n;
        got[k++] = r;
    }
    full = reads > NET_UDP_READS_MOST;
    *length = k;
    return got;
}

static void udp_free(void* p) {
    free(p);
}

static GekkoNetAdapter adapter = { udp_send, udp_receive, udp_free };

static int bind_port(unsigned short port) {
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    return bind(s, (struct sockaddr*)&a, sizeof a) == 0;
}

GekkoNetAdapter* net_udp_open(unsigned short port) {
    int bound;
#ifdef __3DS__
    int wifi;
#endif
#ifdef _WIN32
    WSADATA wsa;
    u_long on = 1;
    BOOL off = FALSE;
    DWORD got_bytes;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return NULL;
    }
#elif defined(__3DS__)
    if (!soc_up()) {
        why = "the system's network service didn't start.";
        return NULL;
    }
    wifi = wifi_up();     /* an emulator may say not, and its sockets work all the same */
#endif
    why = NULL;
    s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        int e = errno < 0 ? -errno : errno;     /* libctru's are negated */
        host_log("netplay: no socket (errno %d, %s)", e, strerror(e));
#ifdef __3DS__
        if (!wifi) {
            host_log("netplay: the system says it isn't on Wi-Fi");
            why = "this 3DS isn't connected to Wi-Fi.";
        }
#endif
        return NULL;
    }
#ifdef _WIN32
    /* no other program may bind this port too and send as the game */
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&on, sizeof on);
#endif
#ifdef __3DS__
    /* soc:U gives no port for port 0: a side that takes any port picks one of the dynamic ports, a few times */
    if (port == 0) {
        unsigned short r = 0;
        int i;
        for (i = 0, bound = 0; i < 8 && !bound; i++) {
            net_udp_random((unsigned char*)&r, sizeof r);
            bound = bind_port((unsigned short)(49152 + r % 16384));
        }
    } else
#endif
        bound = bind_port(port);
    if (!bound) {
        host_log("netplay: port %u not bound (%s)", port, strerror(errno));
        net_udp_close();
        return NULL;
    }
#ifdef _WIN32
    ioctlsocket(s, FIONBIO, &on);
    /* an unreachable peer's ICMP reply would otherwise fail the next read */
    WSAIoctl(s, SIO_UDP_CONNRESET, &off, sizeof off, NULL, 0, &got_bytes, NULL, NULL);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
#ifdef SOCK_THREAD
    thread_start();
#endif
    return &adapter;
}

const char* net_udp_why(void) {
    return why;
}

void net_udp_close(void) {
#ifdef __3DS__
    thread_stop();
#elif defined(__linux__)
    if (threaded) {
        return;     /* the socket's thread has it until the program ends */
    }
#endif
    if (s != INVALID_SOCKET) {
        CLOSE(s);
        s = INVALID_SOCKET;
    }
}

int net_udp_broadcast(void) {
#ifdef __3DS__
    return s != INVALID_SOCKET;     /* soc:U's sockets broadcast without being asked (it has no SO_BROADCAST) */
#else
#ifdef _WIN32
    BOOL on = TRUE;
#else
    int on = 1;
#endif
    return s != INVALID_SOCKET && setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char*)&on, sizeof on) == 0;
#endif
}

static void send_raw(uint32_t ip, unsigned short port, const void* p, int n) {
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(ip);
#ifdef SOCK_THREAD
    if (threaded) {
        queue_send(&a, (const char*)p, n);
        return;
    }
#endif
    sendto(s, (const char*)p, n, 0, (struct sockaddr*)&a, sizeof a);
    calls.sends++;
}

/* 255.255.255.255 leaves by one network alone (a PC's first, which may be a virtual machine's or a VPN's): each
   network's own broadcast address too */
/* each network this host is on (up, not loopback), as its address and mask; with all, those of one or two
   addresses too (a VPN's /32), which have no broadcast address */
static int networks(uint32_t* ips, uint32_t* masks, int most, int all) {
    int n = 0;
#ifdef _WIN32
    ULONG size = 16384;
    IP_ADAPTER_ADDRESSES* list = malloc(size);
    IP_ADAPTER_ADDRESSES* ad;
    if (list != NULL && GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                                             GAA_FLAG_SKIP_DNS_SERVER, NULL, list, &size) == NO_ERROR) {
        for (ad = list; ad != NULL; ad = ad->Next) {
            IP_ADAPTER_UNICAST_ADDRESS* u;
            if (ad->OperStatus != IfOperStatusUp || ad->IfType == IF_TYPE_SOFTWARE_LOOPBACK) {
                continue;
            }
            for (u = ad->FirstUnicastAddress; u != NULL && n < most; u = u->Next) {
                unsigned bits = u->OnLinkPrefixLength;
                if (u->Address.lpSockaddr->sa_family == AF_INET && bits > 0 && bits <= 32 && (all || bits < 31)) {
                    ips[n] = ntohl(((struct sockaddr_in*)u->Address.lpSockaddr)->sin_addr.s_addr);
                    masks[n++] = bits == 32 ? 0xFFFFFFFFu : ~(0xFFFFFFFFu >> bits);
                }
            }
        }
    }
    free(list);
#elif defined(__3DS__)
    /* the 3DS's one network */
    struct in_addr ip, mask, broadcast;
    if (most > 0 && SOCU_GetIPInfo(&ip, &mask, &broadcast) == 0 && ip.s_addr != 0 && mask.s_addr != 0 &&
        (all || mask.s_addr != 0xFFFFFFFFu)) {
        ips[n] = ntohl(ip.s_addr);
        masks[n++] = ntohl(mask.s_addr);
    }
#else
    struct ifaddrs *list, *i;
    if (getifaddrs(&list) == 0) {
        for (i = list; i != NULL && n < most; i = i->ifa_next) {
            if (i->ifa_addr != NULL && i->ifa_addr->sa_family == AF_INET && i->ifa_netmask != NULL &&
                (i->ifa_flags & IFF_UP) && !(i->ifa_flags & IFF_LOOPBACK)) {
                uint32_t mask = ntohl(((struct sockaddr_in*)i->ifa_netmask)->sin_addr.s_addr);
                if (mask != 0 && (all || mask != 0xFFFFFFFFu)) {
                    ips[n] = ntohl(((struct sockaddr_in*)i->ifa_addr)->sin_addr.s_addr);
                    masks[n++] = mask;
                }
            }
        }
        freeifaddrs(list);
    }
#endif
    return n;
}

void net_udp_broadcast_all(const void* p, int n, unsigned short port) {
    uint32_t ips[16], masks[16];
    int i, k;
    if (s == INVALID_SOCKET || n <= 0 || n > PACKET_MOST) {
        return;
    }
    send_raw(0xFFFFFFFFu, port, p, n);
    k = networks(ips, masks, 16, 0);
    for (i = 0; i < k; i++) {
        send_raw(ips[i] | ~masks[i], port, p, n);
    }
}

/* whether ip is on one of this host's networks: the list read again every few seconds, not for each packet. A VPN
   that gives this host an address of 100.64/10 (Tailscale's, often a /32) counts as all of 100.64/10. */
int net_udp_on_link(uint32_t ip) {
    static uint32_t ips[16], masks[16];
    static int k;
    static time_t read_at;
    int i;
    if (time(NULL) - read_at >= 5) {
        k = networks(ips, masks, 16, 1);
        for (i = 0; i < k; i++) {
            if ((ips[i] & 0xFFC00000u) == 0x64400000u) {
                masks[i] = 0xFFC00000u;
            }
        }
        read_at = time(NULL);
    }
    for (i = 0; i < k; i++) {
        if (((ip ^ ips[i]) & masks[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

/* a name or address and a port, as "a.b.c.d:port"; 0 when it is neither */
int net_udp_resolve(const char* in, char* out, size_t out_size) {
    char host[256];
    const char* colon = strrchr(in, ':');
    struct addrinfo hints, *res = NULL;
    unsigned port;
    if (colon == NULL || colon == in || (size_t)(colon - in) >= sizeof host ||
        sscanf(colon + 1, "%5u", &port) != 1 || port == 0 || port > 65535) {
        return 0;
    }
    memcpy(host, in, (size_t)(colon - in));
    host[colon - in] = 0;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, NULL, &hints, &res) != 0 || res == NULL) {
        return 0;
    }
    inet_ntop(AF_INET, &((struct sockaddr_in*)res->ai_addr)->sin_addr, host, sizeof host);
    freeaddrinfo(res);
    snprintf(out, out_size, "%s:%u", host, port);
    return 1;
}

/* n bytes from the system's random numbers: 1, or 0 when it has none */
int net_udp_random(unsigned char* p, int n) {
#ifdef _WIN32
    int i;
    for (i = 0; i < n; i += 4) {
        unsigned v, k;
        if (rand_s(&v) != 0) {
            return 0;
        }
        for (k = 0; k < 4 && i + (int)k < n; k++) {
            p[i + k] = (unsigned char)(v >> 8 * k);
        }
    }
    return 1;
#elif defined(__3DS__)
    /* ssl:C's, from the system's own generator */
    int ok = R_SUCCEEDED(sslcInit(0));
    if (ok) {
        ok = R_SUCCEEDED(sslcGenerateRandomData(p, (u32)n));
        sslcExit();
    }
    return ok;
#else
    FILE* f = fopen("/dev/urandom", "rb");
    int ok = f != NULL && fread(p, 1, (size_t)n, f) == (size_t)n;
    if (f != NULL) {
        fclose(f);
    }
    return ok;
#endif
}

int net_udp_read_full(void) {
    return full;
}

long net_udp_threaded(void) {
#ifdef SOCK_THREAD
    if (threaded) {
        unsigned long n;
        LOCK();
        n = dropped;
        UNLOCK();
        return (long)n;
    }
#endif
    return -1;
}

void net_udp_counts(NET_UDP_COUNTS* c) {
#ifdef SOCK_THREAD
    if (threaded) {
        LOCK();
        *c = calls;
        UNLOCK();
        return;
    }
#endif
    *c = calls;
}
