/*
 * qr.c  A small QR code (ISO/IEC 18004): versions 1 to 5 at the lowest correction level, where the whole code is one
 * block, in the alphanumeric mode, which fits a short address in the fewest modules
 */

#include <string.h>

#include "qr.h"

enum { VERSIONS = 5, MOST_WORDS = 134 };

static const unsigned char data_words[VERSIONS] = { 19, 34, 55, 80, 108 };
static const unsigned char check_words[VERSIONS] = { 7, 10, 15, 20, 26 };

typedef struct {
    unsigned char w[MOST_WORDS];
    int bits;
} BITS;

static void put(BITS* b, unsigned v, int n) {
    while (n-- > 0) {
        if ((v >> n & 1) != 0) {
            b->w[b->bits / 8] |= (unsigned char)(0x80 >> b->bits % 8);
        }
        b->bits++;
    }
}

/* GF(256) by x^8 + x^4 + x^3 + x^2 + 1 */
static unsigned char times(unsigned char a, unsigned char b) {
    int r = 0, i;
    for (i = 7; i >= 0; i--) {
        r = r << 1 ^ (r >> 7) * 0x11D;
        r ^= (b >> i & 1) * a;
    }
    return (unsigned char)r;
}

/* the Reed-Solomon check words after the data */
static void check(unsigned char* w, int data, int n) {
    unsigned char g[32] = { 0 }, rest[32] = { 0 }, root = 1;
    int i, j;
    g[n - 1] = 1;
    for (i = 0; i < n; i++) {
        for (j = 0; j < n; j++) {
            g[j] = times(g[j], root);
            if (j + 1 < n) {
                g[j] ^= g[j + 1];
            }
        }
        root = times(root, 2);
    }
    for (i = 0; i < data; i++) {
        unsigned char k = (unsigned char)(w[i] ^ rest[0]);
        memmove(rest, rest + 1, (size_t)n - 1);
        rest[n - 1] = 0;
        for (j = 0; j < n; j++) {
            rest[j] ^= times(g[j], k);
        }
    }
    memcpy(w + data, rest, (size_t)n);
}

static int masked(int mask, int x, int y) {
    switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

/* the fixed cells: 2 light, 3 dark, till the end */
static void square(unsigned char c[QR_MOST][QR_MOST], int size, int cx, int cy, int r) {
    int x, y;
    for (y = -r; y <= r; y++) {
        for (x = -r; x <= r; x++) {
            int far = (x < 0 ? -x : x) > (y < 0 ? -y : y) ? (x < 0 ? -x : x) : (y < 0 ? -y : y);
            if (cx + x >= 0 && cx + x < size && cy + y >= 0 && cy + y < size) {
                c[cy + y][cx + x] = far == 4 || far == (r == 2 ? 1 : 2) ? 2 : 3;
            }
        }
    }
}

/* the level (lowest, 01) and the mask, with their own check bits, twice */
static void format(unsigned char c[QR_MOST][QR_MOST], int size, int mask) {
    int data = 1 << 3 | mask, rest = data, bits, i;
    for (i = 0; i < 10; i++) {
        rest = rest << 1 ^ (rest >> 9) * 0x537;
    }
    bits = (data << 10 | rest) ^ 0x5412;
    for (i = 0; i < 15; i++) {
        unsigned char v = (unsigned char)(2 + (bits >> i & 1));
        if (i < 8) {
            c[i < 6 ? i : i + 1][8] = v;
            c[8][size - 1 - i] = v;
        } else {
            c[8][i == 8 ? 7 : 14 - i] = v;
            c[size - 15 + i][8] = v;
        }
    }
    c[size - 8][8] = 3;
}

/* how hard it is to read: long runs of one colour, and blocks of it */
static int penalty(unsigned char c[QR_MOST][QR_MOST], int size) {
    int x, y, bad = 0;
    for (y = 0; y < size; y++) {
        int across = 0, down = 0;
        for (x = 0; x < size; x++) {
            across = x > 0 && (c[y][x] & 1) == (c[y][x - 1] & 1) ? across + 1 : 1;
            down = x > 0 && (c[x][y] & 1) == (c[x - 1][y] & 1) ? down + 1 : 1;
            bad += (across == 5 ? 3 : across > 5) + (down == 5 ? 3 : down > 5);
            if (x > 0 && y > 0 && (c[y][x] & 1) == (c[y][x - 1] & 1) && (c[y][x] & 1) == (c[y - 1][x] & 1) &&
                (c[y][x] & 1) == (c[y - 1][x - 1] & 1)) {
                bad += 3;
            }
        }
    }
    return bad;
}

int qr_make(const char* text, unsigned char cells[QR_MOST][QR_MOST]) {
    static const char set[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:";
    static unsigned char bare[QR_MOST][QR_MOST];
    BITS b;
    int n = (int)strlen(text), v, size, i, x, y, up, best = -1, least = 0, pad;
    for (i = 0; i < n; i++) {
        if (strchr(set, text[i]) == NULL) {
            return 0;
        }
    }
    for (v = 0; v < VERSIONS && 4 + 9 + n / 2 * 11 + n % 2 * 6 > data_words[v] * 8; v++) {
    }
    if (v == VERSIONS || n == 0) {
        return 0;
    }
    memset(&b, 0, sizeof b);
    put(&b, 2, 4);
    put(&b, (unsigned)n, 9);
    for (i = 0; i + 1 < n; i += 2) {
        put(&b, (unsigned)((strchr(set, text[i]) - set) * 45 + (strchr(set, text[i + 1]) - set)), 11);
    }
    if (i < n) {
        put(&b, (unsigned)(strchr(set, text[i]) - set), 6);
    }
    b.bits += data_words[v] * 8 - b.bits < 4 ? data_words[v] * 8 - b.bits : 4;
    b.bits = (b.bits + 7) / 8 * 8;
    for (pad = 0xEC; b.bits < data_words[v] * 8; pad ^= 0xEC ^ 0x11) {
        put(&b, (unsigned)pad, 8);
    }
    check(b.w, data_words[v], check_words[v]);

    size = 21 + 4 * v;
    memset(bare, 0, sizeof bare);
    for (i = 0; i < size; i++) {
        bare[6][i] = bare[i][6] = (unsigned char)(3 - i % 2);
    }
    square(bare, size, 3, 3, 4);
    square(bare, size, size - 4, 3, 4);
    square(bare, size, 3, size - 4, 4);
    if (v > 0) {
        square(bare, size, size - 7, size - 7, 2);
    }
    format(bare, size, 0);      /* its places kept */
    i = 0;
    for (x = size - 1, up = 1; x > 0; x -= 2, up = !up) {
        x -= x == 6;
        for (y = up ? size - 1 : 0; y >= 0 && y < size; y += up ? -1 : 1) {
            int k;
            for (k = 0; k < 2; k++) {
                if (bare[y][x - k] < 2) {
                    int in = i < (data_words[v] + check_words[v]) * 8;
                    bare[y][x - k] = (unsigned char)(in ? b.w[i / 8] >> (7 - i % 8) & 1 : 0);
                    i++;
                }
            }
        }
    }
    for (i = 0; i < 9; i++) {       /* each mask tried, then the best one again */
        int m = i < 8 ? i : best;
        for (y = 0; y < size; y++) {
            for (x = 0; x < size; x++) {
                cells[y][x] = (unsigned char)(bare[y][x] < 2 ? bare[y][x] ^ masked(m, x, y) : bare[y][x]);
            }
        }
        format(cells, size, m);
        if (i < 8 && (best < 0 || penalty(cells, size) < least)) {
            best = m, least = penalty(cells, size);
        }
    }
    for (y = 0; y < size; y++) {
        for (x = 0; x < size; x++) {
            cells[y][x] &= 1;
        }
    }
    return size;
}
