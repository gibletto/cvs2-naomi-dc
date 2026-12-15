/*
 * post_filter.c  The retro filters: the 640 by 480 frame made 1280 by 960 through a scaler (2xSaI, or an xBR of the same
 * kind), then scanlines, a phosphor mask and a bulge. See post_filter.h.
 *
 * 2xSaI is Kreed's algorithm; the xBR here follows Hyllian's edge rule (each corner of a pixel looks at the two
 * diagonals through it and blends toward the nearer neighbour where an edge runs), written for 2x, with near-equal colours
 * taken as equal so that the shaded 3D picture isn't worked over. It isn't Hyllian's code, nor xBRZ.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "post_filter.h"
#include "sdl_front.h"

#define OW (PF_WIDTH * PF_SCALE)
#define OH (PF_HEIGHT * PF_SCALE)
#define PAD 2
#define PW (PF_WIDTH + 2 * PAD)

static uint32_t pad[(PF_HEIGHT + 2 * PAD) * PW];    /* the source with two pixels more on each side, copied from its edge */
static uint32_t mid[OW * OH];                       /* before the bulge */
static uint32_t* warp;                              /* each output pixel's place in mid, or 0xFFFFFFFF for none */
static int warp_for = -1;

int pf_active(const PF_SETTINGS* s) {
    return s->scaler == PF_SCALER_2XSAI || s->scaler == PF_SCALER_XBR || s->scanlines > 0 || s->mask > 0 || s->curve > 0;
}

int pf_sharp_only(const PF_SETTINGS* s) {
    return s->scaler == PF_SCALER_SHARP && !pf_active(s);
}

#define SRC(x, y) pad[((y) + PAD) * PW + (x) + PAD]
#define RGB 0x00FFFFFFu

/* the average of two, and of four, colours, each channel alone */
static uint32_t mix2(uint32_t a, uint32_t b) {
    return ((((a ^ b) & 0xFEFEFEFEu) >> 1) + (a & b)) | 0xFF000000u;
}

static uint32_t mix4(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    uint32_t hi = ((a & 0xFCFCFCu) >> 2) + ((b & 0xFCFCFCu) >> 2) + ((c & 0xFCFCFCu) >> 2) + ((d & 0xFCFCFCu) >> 2);
    uint32_t lo = ((a & 0x030303u) + (b & 0x030303u) + (c & 0x030303u) + (d & 0x030303u)) >> 2 & 0x030303u;
    return (hi + lo) | 0xFF000000u;
}

/* ---- 2xSaI ---- */

static int sai_one(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    int x = 0, y = 0, r = 0;
    if (a == c) x++; else if (b == c) y++;
    if (a == d) x++; else if (b == d) y++;
    if (x <= 1) r++;
    if (y <= 1) r--;
    return r;
}

static int sai_two(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    return -sai_one(a, b, c, d);
}

/* one source pixel to its four: out at the top left and one row below (stride OW) */
static void sai_pixel(int x, int y, uint32_t* out) {
    uint32_t I = SRC(x - 1, y - 1) & RGB, E = SRC(x, y - 1) & RGB, F = SRC(x + 1, y - 1) & RGB, J = SRC(x + 2, y - 1) & RGB;
    uint32_t G = SRC(x - 1, y) & RGB, A = SRC(x, y) & RGB, B = SRC(x + 1, y) & RGB, K = SRC(x + 2, y) & RGB;
    uint32_t H = SRC(x - 1, y + 1) & RGB, C = SRC(x, y + 1) & RGB, D = SRC(x + 1, y + 1) & RGB, L = SRC(x + 2, y + 1) & RGB;
    uint32_t M = SRC(x - 1, y + 2) & RGB, N = SRC(x, y + 2) & RGB, O = SRC(x + 1, y + 2) & RGB;
    uint32_t p0, p1, p2;     /* right of A, below A, below right */
    if (A == D && B != C) {
        p0 = (A == E && B == L) || (A == C && A == F && B != E && B == J) ? A : mix2(A, B);
        p1 = (A == G && C == O) || (A == B && A == H && G != C && C == M) ? A : mix2(A, C);
        p2 = A;
    } else if (B == C && A != D) {
        p0 = (B == F && A == H) || (B == E && B == D && A != F && A == I) ? B : mix2(A, B);
        p1 = (C == H && A == F) || (C == G && C == D && A != H && A == I) ? C : mix2(A, C);
        p2 = B;
    } else if (A == D && B == C) {
        if (A == B) {
            p0 = p1 = p2 = A;
        } else {
            int r = sai_one(A, B, G, E) + sai_two(B, A, K, F) + sai_two(B, A, H, N) + sai_one(A, B, L, O);
            p2 = r > 0 ? A : r < 0 ? B : mix4(A, B, C, D);
            p0 = p1 = mix2(A, B);
        }
    } else {
        p2 = mix4(A, B, C, D);
        p0 = (A == C && A == F && B != E && B == J) ? A : (B == E && B == D && A != F && A == I) ? B : mix2(A, B);
        p1 = (A == B && A == H && G != C && C == M) ? A : (C == G && C == D && A != H && A == I) ? C : mix2(A, C);
    }
    out[0] = SRC(x, y) | 0xFF000000u;
    out[1] = p0 | 0xFF000000u;
    out[OW] = p1 | 0xFF000000u;
    out[OW + 1] = p2 | 0xFF000000u;
}

/* ---- xBR ---- */

/* how far apart two colours look (the "redmean" weighting: the eye's red and blue tell more in a dark colour) */
static int dist(uint32_t a, uint32_t b) {
    int ar = a >> 16 & 255, ag = a >> 8 & 255, ab = a & 255, br = b >> 16 & 255, bg = b >> 8 & 255, bb = b & 255;
    int rm = (ar + br) >> 1, dr = ar - br, dg = ag - bg, db = ab - bb;
    return ((512 + rm) * dr * dr >> 8) + 4 * dg * dg + ((767 - rm) * db * db >> 8);
}

#define NEAR 600    /* two colours this close (about 7 steps in each channel) are the same colour */

static uint32_t blend(uint32_t a, uint32_t b, int q) {   /* a, and b by q of 4 */
    uint32_t r = 0;
    int sh;
    for (sh = 0; sh < 24; sh += 8) {
        uint32_t ca = a >> sh & 255, cb = b >> sh & 255;
        r |= ((ca * (4 - q) + cb * q + 2) >> 2) << sh;
    }
    return r | 0xFF000000u;
}

/* the corner of pixel (x, y) toward (sx, sy), each 1 or -1 */
static uint32_t xbr_corner(int x, int y, int sx, int sy) {
    uint32_t E = SRC(x, y) & RGB;
    uint32_t F = SRC(x + sx, y) & RGB, H = SRC(x, y + sy) & RGB;
    int e_, i_, dF, dH;
    uint32_t C, G, I, B, D, F4, H5, I4, I5;
    if (dist(E, F) < NEAR || dist(E, H) < NEAR) {
        return E | 0xFF000000u;
    }
    C = SRC(x + sx, y - sy) & RGB, G = SRC(x - sx, y + sy) & RGB, I = SRC(x + sx, y + sy) & RGB;
    B = SRC(x, y - sy) & RGB, D = SRC(x - sx, y) & RGB;
    F4 = SRC(x + 2 * sx, y) & RGB, H5 = SRC(x, y + 2 * sy) & RGB;
    I4 = SRC(x + 2 * sx, y + sy) & RGB, I5 = SRC(x + sx, y + 2 * sy) & RGB;
    e_ = dist(E, C) + dist(E, G) + dist(I, F4) + dist(I, H5) + 4 * dist(H, F);
    i_ = dist(H, D) + dist(H, I5) + dist(F, I4) + dist(F, B) + 4 * dist(E, I);
    if (e_ >= i_) {
        return E | 0xFF000000u;
    }
    dF = dist(E, F), dH = dist(E, H);
    return blend(E, dF <= dH ? F : H, e_ * 2 <= i_ ? 3 : 2);
}

static void xbr_pixel(int x, int y, uint32_t* out) {
    out[0] = xbr_corner(x, y, -1, -1);
    out[1] = xbr_corner(x, y, 1, -1);
    out[OW] = xbr_corner(x, y, -1, 1);
    out[OW + 1] = xbr_corner(x, y, 1, 1);
}

/* ---- the frame ---- */

void pf_prepare(const PF_SETTINGS* s, const uint32_t* src) {
    int y;
    for (y = 0; y < PF_HEIGHT; y++) {
        uint32_t* row = pad + (size_t)(y + PAD) * PW;
        memcpy(row + PAD, src + (size_t)y * PF_WIDTH, PF_WIDTH * 4);
        row[0] = row[1] = src[(size_t)y * PF_WIDTH];
        row[PW - 2] = row[PW - 1] = src[(size_t)y * PF_WIDTH + PF_WIDTH - 1];
    }
    memcpy(pad, pad + (size_t)PAD * PW, PW * 4);
    memcpy(pad + PW, pad + (size_t)PAD * PW, PW * 4);
    memcpy(pad + (size_t)(PF_HEIGHT + PAD) * PW, pad + (size_t)(PF_HEIGHT + PAD - 1) * PW, PW * 4);
    memcpy(pad + (size_t)(PF_HEIGHT + PAD + 1) * PW, pad + (size_t)(PF_HEIGHT + PAD - 1) * PW, PW * 4);
    (void)s;
}

/* a colour's channels times f/256 each */
static uint32_t scale3(uint32_t c, int fr, int fg, int fb) {
    return 0xFF000000u | (uint32_t)((c >> 16 & 255) * fr >> 8) << 16 | (uint32_t)((c >> 8 & 255) * fg >> 8) << 8 |
           (uint32_t)((c & 255) * fb >> 8);
}

void pf_rows(const PF_SETTINGS* s, const uint32_t* src, uint32_t* dst, int y0, int y1) {
    uint32_t* target = s->curve > 0 ? mid : dst;
    int dark = 256 - 256 * s->scanlines / 100;                 /* the dark line's brightness, of 256 */
    int off = 256 - 256 * 65 * s->mask / 10000;                /* a stripe's other two colours' */
    int x, y;
    (void)src;
    for (y = y0; y < y1; y++) {
        uint32_t* o = target + (size_t)y * PF_SCALE * OW;
        for (x = 0; x < PF_WIDTH; x++) {
            uint32_t* p = o + x * PF_SCALE;
            if (s->scaler == PF_SCALER_2XSAI) {
                sai_pixel(x, y, p);
            } else if (s->scaler == PF_SCALER_XBR) {
                xbr_pixel(x, y, p);
            } else {
                p[0] = p[1] = p[OW] = p[OW + 1] = SRC(x, y) | 0xFF000000u;
            }
        }
        if (s->scanlines > 0) {
            int r, size = s->size < 1 ? 1 : s->size;
            for (r = 0; r < PF_SCALE; r++) {
                if ((y * PF_SCALE + r) / size % 2 == 1) {      /* the lines in turn: size bright, size dark */
                    for (x = 0; x < OW; x++) {
                        o[r * OW + x] = scale3(o[r * OW + x], dark, dark, dark);
                    }
                }
            }
        }
        if (s->mask > 0) {
            int r;
            for (r = 0; r < PF_SCALE; r++) {
                for (x = 0; x < OW; x++) {
                    int k = x % 3;
                    o[r * OW + x] = scale3(o[r * OW + x], k == 0 ? 256 : off, k == 1 ? 256 : off, k == 2 ? 256 : off);
                }
            }
        }
    }
}

/* where each output pixel of a screen bulged by curve (1 to 100) takes its colour from: a barrel: further out, a place
   further out still, so that the edges and the corners run off the frame (those pixels are black) */
static void warp_make(int curve) {
    float k = 0.28f * curve / 100.0f;
    int x, y;
    if (warp == NULL) {
        warp = malloc((size_t)OW * OH * sizeof *warp);
    }
    if (warp == NULL) {
        return;
    }
    for (y = 0; y < OH; y++) {
        float v = (y + 0.5f) / OH * 2.0f - 1.0f;
        for (x = 0; x < OW; x++) {
            float u = (x + 0.5f) / OW * 2.0f - 1.0f;
            float su = u * (1.0f + k * v * v), sv = v * (1.0f + k * u * u);
            int ix = (int)floorf((su * 0.5f + 0.5f) * OW), iy = (int)floorf((sv * 0.5f + 0.5f) * OH);
            warp[(size_t)y * OW + x] = ix < 0 || ix >= OW || iy < 0 || iy >= OH ? 0xFFFFFFFFu : (uint32_t)(iy * OW + ix);
        }
    }
    warp_for = curve;
}

void pf_finish(const PF_SETTINGS* s, uint32_t* dst) {
    size_t i;
    if (s->curve <= 0) {
        return;
    }
    if (warp == NULL || warp_for != s->curve) {
        warp_make(s->curve);
    }
    if (warp == NULL) {
        memcpy(dst, mid, sizeof mid);
        return;
    }
    for (i = 0; i < (size_t)OW * OH; i++) {
        dst[i] = warp[i] == 0xFFFFFFFFu ? 0xFF000000u : mid[warp[i]];
    }
}

/* the rows split among threads: each band's output rows are its own, and the padded source is only read */
#define MAX_BANDS 8
typedef struct {
    const PF_SETTINGS* s;
    const uint32_t* src;
    uint32_t* dst;
    int y0, y1;
} BAND;

static int band_run(void* arg) {
    BAND* b = arg;
    pf_rows(b->s, b->src, b->dst, b->y0, b->y1);
    return 0;
}

static int bands_count(void) {
    static int n;
    if (n == 0) {
#ifdef CVS2_SDL3
        n = SDL_GetNumLogicalCPUCores();
#else
        n = SDL_GetCPUCount();
#endif
        n = n < 1 ? 1 : n > MAX_BANDS ? MAX_BANDS : n;
    }
    return n;
}

void pf_apply(const PF_SETTINGS* s, const uint32_t* src, uint32_t* dst) {
    BAND band[MAX_BANDS];
    SDL_Thread* thread[MAX_BANDS] = { NULL };
    int n = s->scaler == PF_SCALER_2XSAI || s->scaler == PF_SCALER_XBR ? bands_count() : 1;
    int i;
    pf_prepare(s, src);
    for (i = 0; i < n; i++) {
        band[i] = (BAND){ s, src, dst, PF_HEIGHT * i / n, PF_HEIGHT * (i + 1) / n };
    }
    for (i = 1; i < n; i++) {
        thread[i] = SDL_CreateThread(band_run, "filter", &band[i]);
        if (thread[i] == NULL) {
            band_run(&band[i]);     /* no thread to be had: this one's rows here */
        }
    }
    band_run(&band[0]);
    for (i = 1; i < n; i++) {
        if (thread[i] != NULL) {
            SDL_WaitThread(thread[i], NULL);
        }
    }
    pf_finish(s, dst);
}
