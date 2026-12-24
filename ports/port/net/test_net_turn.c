/*
 * test_net_turn.c  net_turn.c against a real TURN server, as both players at once: what the ping between two players
 * here would be through it, and that each sees only the relay's address.
 *
 *   test_net_turn                                  the hashes and a signed message, against their published examples
 *   test_net_turn SERVER:PORT USER PASS [SECONDS]  60 packets a second each way, sent back by the other side
 */

#ifdef _WIN32
#define _CRT_RAND_S
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#define SOCKET int
#define closesocket close
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net_turn.h"
#include "net_udp.h"

int net_udp_random(unsigned char* p, int n) {
#ifdef _WIN32
    int i;
    for (i = 0; i < n; i++) {
        unsigned v;
        if (rand_s(&v) != 0) {
            return 0;
        }
        p[i] = (unsigned char)(v >> 8);
    }
    return 1;
#else
    FILE* f = fopen("/dev/urandom", "rb");
    int ok = f != NULL && fread(p, 1, (size_t)n, f) == (size_t)n;
    if (f != NULL) {
        fclose(f);
    }
    return ok;
#endif
}

static double now_ms(void) {
#ifdef _WIN32
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return (double)t.QuadPart * 1000 / (double)f.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000.0 + t.tv_nsec / 1e6;
#endif
}

/* until a packet comes, or 2 ms */
static void nap(SOCKET a, SOCKET b) {
    struct timeval t = { 0, 2000 };
    fd_set set;
    FD_ZERO(&set);
    FD_SET(a, &set);
    FD_SET(b, &set);
    select((int)(a > b ? a : b) + 1, &set, NULL, NULL, &t);
}

static int same(const char* what, const unsigned char* got, const char* want, int n) {
    char hex[80];
    int i;
    for (i = 0; i < n; i++) {
        snprintf(hex + 2 * i, 3, "%02x", got[i]);
    }
    printf("%s: %s\n", what, strcmp(hex, want) == 0 ? "ok" : hex);
    return strcmp(hex, want) == 0;
}

/* RFC 1321, RFC 2202 and RFC 5769 2.4's request, signed with a long-term name and password */
static int published(void) {
    static const unsigned char signed_part[] = {
        0x00, 0x01, 0x00, 0x60, 0x21, 0x12, 0xa4, 0x42, 0x78, 0xad, 0x34, 0x33, 0xc6, 0xad, 0x72, 0xc0, 0x29, 0xda, 0x41, 0x2e,
        0x00, 0x06, 0x00, 0x12, 0xe3, 0x83, 0x9e, 0xe3, 0x83, 0x88, 0xe3, 0x83, 0xaa, 0xe3, 0x83, 0x83, 0xe3, 0x82, 0xaf, 0xe3,
        0x82, 0xb9, 0x00, 0x00, 0x00, 0x15, 0x00, 0x1c, 0x66, 0x2f, 0x2f, 0x34, 0x39, 0x39, 0x6b, 0x39, 0x35, 0x34, 0x64, 0x36,
        0x4f, 0x4c, 0x33, 0x34, 0x6f, 0x4c, 0x39, 0x46, 0x53, 0x54, 0x76, 0x79, 0x36, 0x34, 0x73, 0x41, 0x00, 0x14, 0x00, 0x0b,
        0x65, 0x78, 0x61, 0x6d, 0x70, 0x6c, 0x65, 0x2e, 0x6f, 0x72, 0x67, 0x00 };
    static const char who[] = "\xe3\x83\x9e\xe3\x83\x88\xe3\x83\xaa\xe3\x83\x83\xe3\x82\xaf\xe3\x82\xb9:example.org:TheMatrIX";
    unsigned char out[20], key[16];
    int ok;
    turn_md5((const unsigned char*)"abc", 3, out);
    ok = same("md5", out, "900150983cd24fb0d6963f7d28e17f72", 16);
    turn_hmac((const unsigned char*)"Jefe", 4, (const unsigned char*)"what do ya want for nothing?", 28, out);
    ok &= same("hmac-sha1", out, "effcdf6ae5eb2fa2d27416d5f184df9c259a7c79", 20);
    turn_md5((const unsigned char*)who, (int)sizeof who - 1, key);
    turn_hmac(key, 16, signed_part, (int)sizeof signed_part, out);
    ok &= same("signed request", out, "f67024656dd64a3e02b8e0712e85c9a28ca89666", 20);
    return ok;
}

static struct sockaddr_in server;

static SOCKET open_socket(void) {
    struct sockaddr_in any;
    SOCKET s = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&any, 0, sizeof any);
    any.sin_family = AF_INET;
    bind(s, (struct sockaddr*)&any, sizeof any);
#ifdef _WIN32
    {
        u_long on = 1;
        ioctlsocket(s, FIONBIO, &on);
    }
#else
    fcntl(s, F_SETFL, O_NONBLOCK);
#endif
    return s;
}

static void to_server(SOCKET s, const unsigned char* p, int n) {
    if (n > 0) {
        sendto(s, (const char*)p, n, 0, (struct sockaddr*)&server, sizeof server);
    }
}

static int by_size(const void* a, const void* b) {
    double d = *(const double*)a - *(const double*)b;
    return d < 0 ? -1 : d > 0;
}

int main(int argc, char** argv) {
    static double trips[80000];
    TURN side[2];
    SOCKET s[2];
    unsigned char p[2048], out[TURN_ROOM];
    const unsigned char* data;
    char host[128];
    double began, next, end, heard_at = 0, seconds = argc > 4 ? atof(argv[4]) : 10;
    int i, n, sent = 0, back = 0, stray = 0, linked = 0, port = 3478;
    struct addrinfo hints, *found = NULL;
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    if (argc < 4) {
        return !published();
    }
    if (sscanf(argv[1], "%127[^:]:%d", host, &port) < 1 || seconds < 1 || seconds > 1200) {
        return 2;
    }
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET, hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, NULL, &hints, &found) != 0) {
        printf("can't find %s\n", host);
        return 1;
    }
    server = *(struct sockaddr_in*)found->ai_addr;
    server.sin_port = htons((uint16_t)port);
    freeaddrinfo(found);
    for (i = 0; i < 2; i++) {
        s[i] = open_socket();
        if (!turn_open(&side[i], argv[2], argv[3])) {
            return 2;
        }
    }
    began = now_ms();
    next = end = 0;
    while (end == 0 || now_ms() < end + 1000) {
        double t = now_ms();
        for (i = 0; i < 2; i++) {
            struct sockaddr_in from;
#ifdef _WIN32
            int size = sizeof from;
#else
            socklen_t size = sizeof from;
#endif
            to_server(s[i], out, turn_next(&side[i], t, out));
            while ((n = (int)recvfrom(s[i], (char*)p, sizeof p, 0, (struct sockaddr*)&from, &size)) > 0) {
                if (from.sin_addr.s_addr != server.sin_addr.s_addr || from.sin_port != server.sin_port) {
                    stray++;
                    continue;
                }
                n = turn_heard(&side[i], now_ms(), p, n, &data);
                if (n != 64) {
                    continue;
                }
                if (i == 1) {               /* the other player sends it back at once */
                    unsigned char copy[64];
                    memcpy(copy, data, 64);
                    to_server(s[1], out, turn_data(&side[1], copy, 64, out));
                } else if (back < (int)(sizeof trips / sizeof trips[0])) {
                    double at;
                    memcpy(&at, data, sizeof at);
                    trips[back++] = now_ms() - at;
                    heard_at = now_ms();
                }
            }
            if (side[i].state == TURN_FAILED) {
                printf("side %d: the server said no, or nothing (error %d) after %.0f s\n", i + 1, side[i].error, (t - began) / 1000);
                return 1;
            }
        }
        if (!linked && side[0].state == TURN_READY && side[1].state == TURN_READY) {
            turn_peer(&side[0], side[1].my_ip, side[1].my_port);
            turn_peer(&side[1], side[0].my_ip, side[0].my_port);
            linked = 1;
            printf("both have an address on the relay after %.0f ms\n", now_ms() - began);
        }
        if (side[0].bound && side[1].bound && end == 0) {
            next = heard_at = now_ms(), end = next + seconds * 1000;
        }
        if (end != 0 && t < end && t - heard_at > 5000) {
            printf("nothing has come back since %.0f s\n", (heard_at - (end - seconds * 1000)) / 1000);
            break;
        }
        if (end != 0 && t < end && t >= next) {
            unsigned char b[64] = { 0 };
            double at = now_ms();
            memcpy(b, &at, sizeof at);
            to_server(s[0], out, turn_data(&side[0], b, 64, out));
            sent++;
            next += 1000 / 60.0;
        }
        nap(s[0], s[1]);
    }
    for (i = 0; i < 2; i++) {
        to_server(s[i], out, turn_close(&side[i], out));
        closesocket(s[i]);
    }
    qsort(trips, (size_t)back, sizeof trips[0], by_size);
    printf("%d sent, %d came back, %d from anywhere else\n", sent, back, stray);
    if (back > 0) {
        printf("ping between two players here: %.1f ms (middle), %.1f best, %.1f at the 95th of 100\n", trips[back / 2], trips[0],
               trips[back * 95 / 100]);
    }
    return back == 0 || stray != 0;
}
