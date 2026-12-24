/*
 * net_turn.h  A TURN client (RFC 8656) over UDP: this side gets an address on the relay, and its packets come and go
 * through that, so the other player sees only the relay's (net_turn.c). It opens no socket: the caller sends what it's
 * given and hands in what it hears from the server.
 */

#ifndef NET_TURN_H
#define NET_TURN_H

#include <stdint.h>

#define TURN_MOST 1200          /* the largest packet of the game's */
#define TURN_ROOM 1500          /* what turn_next and turn_data may write */

typedef struct {
    char user[256], pass[128], realm[128], nonce[256];
    unsigned char key[16], id[12];
    uint32_t my_ip, peer_ip;                /* this side's address on the relay, and the other side's */
    uint16_t my_port, peer_port;
    int asked, tries, state, error;         /* asked: the request that has no answer yet */
    int bound;
    double sent, renew, rebind;
} TURN;

enum { TURN_FAILED = -1, TURN_ASKING, TURN_READY };     /* READY: this side has its address */

/* user and pass: the server's, for this match. */
int turn_open(TURN* t, const char* user, const char* pass);
void turn_peer(TURN* t, uint32_t ip, uint16_t port);    /* the other side's address on its relay */
int turn_next(TURN* t, double now_ms, unsigned char* out);      /* often: bytes to send to the server, or 0 */
int turn_data(const TURN* t, const void* data, int n, unsigned char* out);     /* one of the game's, or 0 */
/* a packet from the server: 0, or the size of the other side's packet, which is at *data in it */
int turn_heard(TURN* t, double now_ms, const unsigned char* p, int n, const unsigned char** data);
int turn_close(TURN* t, unsigned char* out);            /* gives the address back: bytes to send */

void turn_hmac(const unsigned char* key, int key_n, const unsigned char* p, int n, unsigned char out[20]);
void turn_md5(const unsigned char* p, int n, unsigned char out[16]);

#endif
