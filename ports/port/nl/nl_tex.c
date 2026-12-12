/*
 * nl_tex.c  The NAOMI library's textures and palettes (nlcmntex, nlcmnpal, Kamui's texture loads)
 *
 * Textures are kept untwiddled, their palette bank chosen when drawn.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "host_cache.h"
#include "frame_log.h"
#include "naomi_host.h"
#include "nl_port.h"
#include "prof.h"

#if defined(__PSP__)
#define big_copy psp_copy       /* by DMA */
#else
#define big_copy memcpy
#endif

NL_TEX nl_tex[NL_MAX_TEX];
int nl_tex_offset;
int nl_tex_later;
#define serials host_tex_serials    /* each change of a texture's texels takes the next, through restarts (restart.c) */
static uint32_t drawn;      /* frames given to the renderer */

/* Texels the game has freed, given back once RETIRE_FRAMES more frames have gone to the renderer: a frame in flight
   may still read them. */
#define RETIRE_FRAMES 3

/* Kamui's texture types: the kind in bits 8-15, the texel format in 0-7 */

enum {
    KM_TWIDDLED = 1, KM_TWIDDLED_MM, KM_VQ, KM_VQ_MM, KM_PAL4, KM_PAL4_MM, KM_PAL8, KM_PAL8_MM,
    KM_RECTANGLE, KM_STRIDE = 0x0B, KM_TWIDDLED_RECTANGLE = 0x0D,
};

/* v's bits spread to the even bits */
static uint32_t spread(uint32_t v) {
    uint32_t i = 0, k;
    for (k = 0; v >> k; k++) {
        i |= (v >> k & 1) << (2 * k);
    }
    return i;
}

/* texel (x, y) of a twiddled texture is at col[x] + row[y] */
static uint32_t twiddle_col[1024], twiddle_row[1024];

/* an 8x8 block of a twiddled level is 64 texels in a row: texel (x + i, y + j) is AT(i, j) along */
#define SPREAD3(v) (((v) & 1) | ((v) & 2) << 1 | ((v) & 4) << 2)
#define AT(i, j) (SPREAD3(i) << 1 | SPREAD3(j))
#define ROW8(o, GET, j)                                                                                \
    ((o)[0] = GET(AT(0, j)), (o)[1] = GET(AT(1, j)), (o)[2] = GET(AT(2, j)), (o)[3] = GET(AT(3, j)),  \
     (o)[4] = GET(AT(4, j)), (o)[5] = GET(AT(5, j)), (o)[6] = GET(AT(6, j)), (o)[7] = GET(AT(7, j)))
#define BLOCK8(o, w, GET)                                                                              \
    (ROW8(o, GET, 0), ROW8((o) + (w), GET, 1), ROW8((o) + 2 * (w), GET, 2), ROW8((o) + 3 * (w), GET, 3), \
     ROW8((o) + 4 * (w), GET, 4), ROW8((o) + 5 * (w), GET, 5), ROW8((o) + 6 * (w), GET, 6),             \
     ROW8((o) + 7 * (w), GET, 7))
#define TEXEL(k) s[k]
#define NIBBLE(k) (uint8_t)(s[(k) >> 1] >> ((k) & 1) * 4 & 15)

static int blocks(int w, int h) {
    return w >= 8 && h >= 8 && (w & 7) == 0 && (h & 7) == 0;
}

static void twiddle_axes(uint32_t w, uint32_t h) {
    static uint32_t made_w, made_h;
    uint32_t n = w < h ? w : h, x, y;
    if (w == made_w && h == made_h) {
        return;
    }
    made_w = w;
    made_h = h;
    for (x = 0; x < w; x++) {
        twiddle_col[x] = (w > h ? x / n * n * n : 0) + (spread(x % n) << 1);
    }
    for (y = 0; y < h; y++) {
        twiddle_row[y] = (w > h ? 0 : y / n * n * n) + spread(y % n);
    }
}

/* the smaller levels come first, the 1x1 level after one texel of padding */
static uint32_t mip_offset(uint32_t n) {
    uint32_t t = 1, s;
    for (s = 1; s < n; s <<= 1) {
        t += s * s;
    }
    return t;
}

static int log_once(int type) {
    static int seen[64], n;
    int i;
    for (i = 0; i < n; i++) {
        if (seen[i] == type) {
            return 0;
        }
    }
    if (n < 64) {
        seen[n++] = type;
    }
    return 1;
}

/* 0 when the kind is not drawn yet */
static int unpack_level(int kind, int w, int h, const void* data, void* out) {
    const uint8_t* b = data;
    const uint16_t* p = data;
    const uint32_t* col = twiddle_col;
    int x, y;
    if (kind == KM_VQ || kind == KM_VQ_MM) {
        twiddle_axes((uint32_t)w / 2, (uint32_t)h / 2);
    } else if (kind != KM_RECTANGLE && kind != KM_STRIDE) {
        twiddle_axes((uint32_t)w, (uint32_t)h);
    }
    switch (kind) {
    case KM_PAL4:
    case KM_PAL4_MM:
        if (kind == KM_PAL4_MM) {
            b += (mip_offset((uint32_t)w) + 2) / 2;
        }
        if (blocks(w, h)) {
            for (y = 0; y < h; y += 8) {
                for (x = 0; x < w; x += 8) {
                    const uint8_t* s = b + ((col[x] + twiddle_row[y]) >> 1);
                    uint8_t* o = (uint8_t*)out + y * w + x;
                    BLOCK8(o, w, NIBBLE);
                }
            }
            return 1;
        }
        for (y = 0; y < h; y++) {
            uint32_t row = twiddle_row[y];
            for (x = 0; x < w; x++) {
                uint32_t i = col[x] + row;
                ((uint8_t*)out)[y * w + x] = (uint8_t)(b[i >> 1] >> ((i & 1) * 4) & 15);
            }
        }
        return 1;
    case KM_PAL8:
    case KM_PAL8_MM:
        if (kind == KM_PAL8_MM) {
            b += mip_offset((uint32_t)w) + 2;
        }
        if (blocks(w, h)) {
            for (y = 0; y < h; y += 8) {
                for (x = 0; x < w; x += 8) {
                    const uint8_t* s = b + col[x] + twiddle_row[y];
                    uint8_t* o = (uint8_t*)out + y * w + x;
                    BLOCK8(o, w, TEXEL);
                }
            }
            return 1;
        }
        for (y = 0; y < h; y++) {
            const uint8_t* row = b + twiddle_row[y];
            for (x = 0; x < w; x++) {
                ((uint8_t*)out)[y * w + x] = row[col[x]];
            }
        }
        return 1;
    case KM_TWIDDLED:
    case KM_TWIDDLED_MM:
    case KM_TWIDDLED_RECTANGLE:
        if (kind == KM_TWIDDLED_MM) {
            p += mip_offset((uint32_t)w);
        }
        if (blocks(w, h)) {
            for (y = 0; y < h; y += 8) {
                for (x = 0; x < w; x += 8) {
                    const uint16_t* s = p + col[x] + twiddle_row[y];
                    uint16_t* o = (uint16_t*)out + y * w + x;
                    BLOCK8(o, w, TEXEL);
                }
            }
            return 1;
        }
        for (y = 0; y < h; y++) {
            const uint16_t* row = p + twiddle_row[y];
            for (x = 0; x < w; x++) {
                ((uint16_t*)out)[y * w + x] = row[col[x]];
            }
        }
        return 1;
    case KM_VQ:
    case KM_VQ_MM: {
        /* a codebook of 256 2x2 blocks, then a byte a block, twiddled */
        const uint8_t* index = b + 2048;
        if (kind == KM_VQ_MM && w > 1) {
            uint32_t s;
            index += 1;
            for (s = 2; s < (uint32_t)w; s <<= 1) {
                index += (s / 2) * (s / 2);
            }
        }
        if (w == 1) {
            ((uint16_t*)out)[0] = p[index[0] * 4];
            return 1;
        }
        /* a block's texels in the codebook: (0, 0), (0, 1), (1, 0), (1, 1) */
        for (y = 0; y < h; y += 2) {
            const uint8_t* row = index + twiddle_row[y / 2];
            uint16_t* o = (uint16_t*)out + y * w;
            for (x = 0; x < w; x += 2) {
                const uint16_t* c = p + row[col[x / 2]] * 4;
                o[x] = c[0];
                o[x + 1] = c[2];
                o[x + w] = c[1];
                o[x + w + 1] = c[3];
            }
        }
        return 1;
    }
    case KM_RECTANGLE:
    case KM_STRIDE:
        big_copy(out, p, (size_t)w * h * 2);
        return 1;
    default:
        return 0;
    }
}

/* of a PAL4 level in 8x8 blocks, those whose 32 bytes of source are from `from` to `to` (each a multiple of 32);
   box: the texels they cover (x0, y0, x1, y1, the ends exclusive) */
static void unpack_pal4_blocks(int w, int h, const uint8_t* b, uint8_t* out, size_t from, size_t to, int box[4]) {
    int x, y;
    box[0] = w, box[1] = h, box[2] = box[3] = 0;
    twiddle_axes((uint32_t)w, (uint32_t)h);
    for (y = 0; y < h; y += 8) {
        for (x = 0; x < w; x += 8) {
            size_t at = (twiddle_col[x] + twiddle_row[y]) >> 1;
            if (at >= from && at < to) {
                const uint8_t* s = b + at;
                uint8_t* o = out + y * w + x;
                BLOCK8(o, w, NIBBLE);
                box[0] = x < box[0] ? x : box[0], box[1] = y < box[1] ? y : box[1];
                box[2] = x + 8 > box[2] ? x + 8 : box[2], box[3] = y + 8 > box[3] ? y + 8 : box[3];
            }
        }
    }
}

static int mipmapped(int kind) {
    return kind == KM_TWIDDLED_MM || kind == KM_VQ_MM || kind == KM_PAL4_MM || kind == KM_PAL8_MM;
}

static size_t source_size(int kind, int w, int h);

int nl_tex_sources;
int nl_tex_sync;
int nl_tex_fresh;

/* The 3DS tiles a PAL4 texture straight from its source, kept after the texels. A VQ square keeps only its source,
   unpacked when its GPU texture is made. Elsewhere, with nl_tex_sources, a PAL4 or VQ texture, or a 16-bit twiddled
   square of 512 or less, keeps only its source, unpacked when the renderer wants it (the PSP's converts PAL4 and
   twiddled squares straight from it) */
static size_t source_only(int type, int w, int h) {
#ifdef __3DS__
    int kind = type >> 8 & 0xff;
    if (kind == KM_PAL4 && w >= 8 && h >= 8 && (w & (w - 1)) == 0 && (h & (h - 1)) == 0) {
        return (size_t)w * h / 2;
    }
#ifndef CTR_SOFT
    if ((kind == KM_VQ || kind == KM_VQ_MM) && w == h && w >= 8 && (w & (w - 1)) == 0) {
        return source_size(kind, w, h);
    }
#endif
#else
    int kind = type >> 8 & 0xff;
    if (nl_tex_sources && (kind == KM_PAL4 || kind == KM_PAL4_MM || kind == KM_VQ || kind == KM_VQ_MM ||
                           (kind == KM_TWIDDLED && w == h && w >= 8 && w <= 512 && (w & (w - 1)) == 0))) {
        return source_size(kind, w, h);
    }
#endif
    return 0;
}

/* the most source the reload cache takes */
#define CACHE_SOURCE 512

/* Elsewhere a PAL4 texture whose texels are made, too big for the reload cache, keeps its whole source after them:
   a reload unpacks again only the blocks whose source it changes (the fighters' 128x128 cells, reloaded by
   kmyCopyToTextureRom a piece at a time) */
static int source_compared(int type, int w, int h) {
#ifdef __3DS__
    (void)type, (void)w, (void)h;
    return 0;
#else
    return (type >> 8 & 0xff) == KM_PAL4 && source_only(type, w, h) == 0 && (size_t)w * h / 2 > CACHE_SOURCE;
#endif
}

static size_t source_kept(int type, int w, int h) {
    return source_compared(type, w, h) ? (size_t)w * h / 2 : source_only(type, w, h);
}

/* Without the software renderer nothing reads the texels of one drawn from its kept source, so they aren't
   made. Its source and texels are one to one: the same source is the same texels. */
static int texels_made(int type, int w, int h) {
#if defined(__3DS__) && defined(CTR_SOFT)
    (void)type, (void)w, (void)h;
    return 1;
#else
    return source_only(type, w, h) == 0;
#endif
}

static void set_mips(RD_TEXTURE* t, size_t texel);
static size_t texel_bytes(int type, int w, int h, size_t* texel);

/* a VQ square's texels from its kept source, or with nl_tex_sources a PAL4 or VQ texture's (t is an NL_TEX's) */
static void unpack_kept(const RD_TEXTURE* t, RD_TEXTURE* out) {
    int kind = ((const NL_TEX*)t)->type >> 8 & 0xff, k;
    set_mips(out, t->format == RD_PAL4 ? 1 : 2);
    unpack_level(kind, t->width, t->height, t->texels, out->texels);
    for (k = 1; k <= t->levels; k++) {
        unpack_level(kind, t->width >> k, t->height >> k, t->texels, (void*)out->mip[k]);
    }
    out->unpack = NULL;
}

static int tex_format(int type) {
    int kind = type >> 8 & 0xff;
    return kind >= KM_PAL4 && kind <= KM_PAL8_MM ? (kind <= KM_PAL4_MM ? RD_PAL4 : RD_PAL8) : type & 0xff;
}

static int unpack_texels(RD_TEXTURE* t, int type, const void* data) {
    int kind = type >> 8 & 0xff, k;
    t->format = tex_format(type);
    t->unpack = NULL;
    if (!texels_made(type, t->width, t->height)) {
        if (kind == KM_VQ || kind == KM_VQ_MM || nl_tex_sources) {
            size_t texel;
            t->unpack = unpack_kept;
            t->unpacked = (uint32_t)texel_bytes(type, t->width, t->height, &texel);
        }
        return 1;
    }
    if (!unpack_level(kind, t->width, t->height, data, t->texels)) {
        if (log_once(type)) {
            host_log("texture type %04X is not drawn yet", type);
        }
        return 0;
    }
    for (k = 1; k <= t->levels; k++) {
        unpack_level(kind, t->width >> k, t->height >> k, data, (void*)t->mip[k]);
    }
    return 1;
}

static void set_mips(RD_TEXTURE* t, size_t texel) {
    size_t at = (size_t)t->width * t->height * texel;
    int k;
    for (k = 1; k <= t->levels; k++) {
        t->mip[k] = (uint8_t*)t->texels + at;
        at += (size_t)(t->width >> k) * (t->height >> k) * texel;
    }
}

/* the kept source after the texels, or in their place where they aren't made */
static size_t source_at(int type, int w, int h, size_t bytes) {
    return texels_made(type, w, h) ? bytes : 0;
}

/* of a corner tile, the source of its corner alone, but where it is compared */
static void keep_source(NL_TEX* t, const void* src, size_t bytes) {
    size_t n = source_kept(t->type, t->tex.width, t->tex.height),
           c = source_compared(t->type, t->tex.width, t->tex.height) ? 0 : (size_t)t->tex.corner * t->tex.corner / 2;
    void* at = n != 0 ? big_copy((uint8_t*)t->tex.texels + source_at(t->type, t->tex.width, t->tex.height, bytes), src,
                               c != 0 && c < n ? c : n)
                      : NULL;
    HOST_WRITTEN(HOST_W_KEEP, at != NULL ? (c != 0 && c < n ? c : n) : 0);
    t->kept_from = at != NULL && (c == 0 || c >= n) ? src : NULL;
    t->tex.twiddled = ((t->type >> 8 & 0xff) == KM_PAL4 || (t->type >> 8 & 0xff) == KM_TWIDDLED) &&
                              !source_compared(t->type, t->tex.width, t->tex.height)
                          ? at
                          : NULL;
}

static void retire(void* texels);

uint32_t nl_tex_clashes;

/* a hash's match that the source's bytes say is another source */
static void clash(const NL_TEX* t, size_t n) {
    if (nl_tex_clashes++ < 4) {
        host_log("textures: two sources of %lu bytes had one hash (slot %d); the bytes told them apart", (unsigned long)n,
                 (int)(t - nl_tex));
    }
}

/* 1 unless t keeps its source (keep_source) and it isn't these n bytes: where the bytes are kept, a hash's match is
   checked by them */
static int same_kept(const NL_TEX* t, const void* src, size_t bytes, size_t n) {
    size_t kept = source_kept(t->type, t->tex.width, t->tex.height);
    if (kept == 0 || t->tex.corner != 0 || t->tex.texels == NULL ||
        memcmp((const uint8_t*)t->tex.texels + source_at(t->type, t->tex.width, t->tex.height, bytes), src,
               n < kept ? n : kept) == 0) {
        return 1;
    }
    clash(t, n);
    return 0;
}

/* the old texels kept while a frame in flight may read them */
static void let_go(void* texels) {
    if (nl_tex_fresh) {
        retire(texels);
    } else {
        free(texels);
    }
}

/* of a texture whose source is compared, the 8x8 blocks from the first whose 32 bytes of source changed to the last
   unpacked again, in new memory with nl_tex_fresh; none changed, the serial is kept */
static void unpack_changed(NL_TEX* t, const uint8_t* src, size_t bytes) {
    size_t n = source_kept(t->type, t->tex.width, t->tex.height), first, end;
    uint8_t *p = t->tex.texels, *kept = p + bytes;
    int box[4];
    for (first = 0; first < n && memcmp(kept + first, src + first, 32) == 0; first += 32) {
    }
    if (first == n) {
        return;
    }
    for (end = n; memcmp(kept + end - 32, src + end - 32, 32) == 0; end -= 32) {
    }
    if (nl_tex_fresh) {
        uint8_t* q = host_try_malloc(t->bytes);
        if (q != NULL) {
            memcpy(q, p, t->bytes);
            retire(p);
            t->tex.texels = p = q;
            kept = p + bytes;
        }
    }
    memcpy(kept + first, src + first, end - first);
    HOST_WRITTEN(HOST_W_KEEP, end - first);
    unpack_pal4_blocks(t->tex.width, t->tex.height, kept, p, first, end, box);
    t->kept_from = src;
#ifdef RD_TEX_BOXES
    if (t->tex.box_from != 0 && t->tex.box_to == t->tex.serial && t->tex.box_frame == drawn) {
        uint16_t* b = t->tex.box;
        b[0] = box[0] < b[0] ? (uint16_t)box[0] : b[0], b[1] = box[1] < b[1] ? (uint16_t)box[1] : b[1];
        b[2] = box[2] > b[2] ? (uint16_t)box[2] : b[2], b[3] = box[3] > b[3] ? (uint16_t)box[3] : b[3];
    } else {
        t->tex.box_from = t->tex.serial;
        t->tex.box[0] = (uint16_t)box[0], t->tex.box[1] = (uint16_t)box[1];
        t->tex.box[2] = (uint16_t)box[2], t->tex.box[3] = (uint16_t)box[3];
        t->tex.box_frame = drawn;
    }
    t->tex.box_to = ++serials;
    t->tex.serial = t->tex.box_to;
#else
    t->tex.serial = ++serials;
#endif
}

/* a load that changes no texels keeps the serial */
static int unpack_again(NL_TEX* t, const void* src, size_t bytes, size_t texel) {
    size_t kept = source_kept(t->type, t->tex.width, t->tex.height), room = bytes + kept;
    void *old = t->tex.texels, *made;
    int ok;
    if (!texels_made(t->type, t->tex.width, t->tex.height)) {
        if (memcmp(old, src, kept) != 0) {
            keep_source(t, src, bytes);
            t->tex.serial = ++serials;
        }
        return 1;
    }
    if (source_compared(t->type, t->tex.width, t->tex.height) && t->tex.levels == 0 &&
        blocks(t->tex.width, t->tex.height)) {
        unpack_changed(t, src, bytes);
        return 1;
    }
    made = host_try_malloc(room);
    if (made == NULL) {
        ok = unpack_texels(&t->tex, t->type, src);      /* no room for both */
        keep_source(t, src, bytes);
        t->tex.serial = ++serials;
        return ok;
    }
    t->tex.texels = made;
    set_mips(&t->tex, texel);
    ok = unpack_texels(&t->tex, t->type, src);
    if (ok && memcmp(old, made, bytes) == 0) {
        free(made);
        t->tex.texels = old;
        set_mips(&t->tex, texel);
        if (source_compared(t->type, t->tex.width, t->tex.height)) {
            keep_source(t, src, bytes);
        }
        return 1;
    }
    let_go(old);
    t->bytes = room;
    keep_source(t, src, bytes);
    t->tex.serial = ++serials;
    return ok;
}

/* the bytes unpack_level reads for the whole texture, its mip levels too; 0 for a kind it doesn't draw */
static size_t source_size(int kind, int w, int h) {
    uint32_t s, n = 0;
    switch (kind) {
    case KM_PAL4: return (size_t)w * h / 2;
    case KM_PAL4_MM: return (mip_offset((uint32_t)w) + 2) / 2 + (size_t)w * h / 2;
    case KM_PAL8: return (size_t)w * h;
    case KM_PAL8_MM: return mip_offset((uint32_t)w) + 2 + (size_t)w * h;
    case KM_TWIDDLED:
    case KM_TWIDDLED_RECTANGLE:
    case KM_RECTANGLE:
    case KM_STRIDE: return (size_t)w * h * 2;
    case KM_TWIDDLED_MM: return (mip_offset((uint32_t)w) + (size_t)w * h) * 2;
    case KM_VQ: return 2048 + (size_t)(w / 2) * (h / 2);
    case KM_VQ_MM:
        if (w == 1) {
            return 2048 + 1;
        }
        for (s = 2, n = 1; s < (uint32_t)w; s <<= 1) {
            n += (s / 2) * (s / 2);
        }
        return 2048 + n + (size_t)(w / 2) * (h / 2);
    default: return 0;
    }
}

#define ROR16(v) ((v) >> 16 | (v) << 16)
#define ROL(v, k) ((v) << (k) | (v) >> (32 - (k)))
#define P1 0x9E3779B1u
#define P2 0x85EBCA77u
#define P5 0x165667B1u

/* xxHash32's round: a word multiplied, added, rotated and multiplied again. With one multiply a difference in one
   word could be put back by the next (two tiles a texel's top bit apart in two places had one hash) */
static inline uint32_t round32(uint32_t h, uint32_t w) {
    return ROL(h + w * P2, 13) * P1;
}

#if defined(__PSP__)
#define ROR(v, k) ((v) >> (k) | (v) << (32 - (k)))

/* the PSP's: four lanes, so that their multiplies overlap */
static uint64_t source_hash64(const void* src, size_t n) {
    const uint32_t* p = src;
    const uint8_t* b8 = src;
    uint32_t a = (uint32_t)n ^ 0x2545F491u, b = 0x68E31DA4u, c = 0x1B873593u, d = 0xCC9E2D51u, w;
    size_t i = 0;
    if (((uintptr_t)src & 3) == 0) {
        for (; i + 4 <= n / 4; i += 4) {
            a = round32(a, p[i]);
            b = round32(b, p[i + 1]);
            c = round32(c, p[i + 2]);
            d = round32(d, p[i + 3]);
        }
        i *= 4;
    }
    for (; i + 4 <= n; i += 4) {
        memcpy(&w, b8 + i, 4);
        a = round32(a, w);
    }
    for (; i < n; i++) {
        a = ROL(a + b8[i] * P5, 11) * P1;
    }
    a = (a ^ ROR(c, 16)) * 0x9E3779B1u;
    b = (b ^ ROR(d, 16)) * 0x85EBCA77u;
    a = (a ^ ROR(b, 16)) * 0xC2B2AE3Du;
    b = (b ^ ROR(a, 16)) * 0x27D4EB2Fu;
    return (uint64_t)(a ^ a >> 15) << 32 | (b ^ b >> 13);
}
#else
/* 64 bits of a texture's source, in two lanes of words: the same texels are not unpacked again */
static uint64_t source_hash64(const void* src, size_t n) {
    const uint32_t* p = src;
    const uint8_t* b8 = src;
    uint32_t a = (uint32_t)n ^ 0x2545F491u, b = 0x68E31DA4u, w;
    size_t i = 0;
    if (((uintptr_t)src & 3) == 0) {
        for (; i + 4 <= n / 4; i += 4) {
            a = round32(a, p[i]);
            b = round32(b, p[i + 1]);
            a = round32(a, p[i + 2]);
            b = round32(b, p[i + 3]);
        }
        i *= 4;
    }
    for (; i + 4 <= n; i += 4) {
        memcpy(&w, b8 + i, 4);
        a = round32(a, w);
    }
    for (; i < n; i++) {
        a = ROL(a + b8[i] * P5, 11) * P1;
    }
    a = (a ^ ROR16(b)) * 0xC2B2AE3Du;
    b = (b ^ ROR16(a)) * 0x27D4EB2Fu;
    return (uint64_t)(a ^ a >> 15) << 32 | (b ^ b >> 13);
}
#endif

uint64_t nl_hash64(const void* src, size_t n) {
    return source_hash64(src, n);
}

static uint64_t loaded_hash[NL_MAX_TEX];    /* nl_tex[i]'s source when it was loaded, while hash_ok is 1 */
static uint8_t hash_ok[NL_MAX_TEX];         /* 2: its texels as loaded, from a source not hashed (HASH_FIRST) */
static uint8_t reload_ok[NL_MAX_TEX];       /* reload_source[i] holds nl_tex[i]'s last reload's source (below) */

uint32_t host_fills;

/* CVS2_TEX_SKIP (on by default; 0 turns it off): a slot loaded again in the same frame from the same source, with no
   ROM or disc read since, is taken as the same without reading it again */
static struct {
    const void* src;
    uint32_t frame, fills, serial;
} last_load[NL_MAX_TEX];

static int tex_skip(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("CVS2_TEX_SKIP");
        on = e == NULL || strcmp(e, "0") != 0;
    }
    return on;
}

static size_t texel_bytes(int type, int w, int h, size_t* texel) {
    int kind = type >> 8 & 0xff;
    size_t bytes;
    *texel = kind >= KM_PAL4 && kind <= KM_PAL8_MM ? 1 : 2;
    bytes = (size_t)w * h * *texel;
    return mipmapped(kind) && w == h ? bytes * 4 / 3 + *texel : bytes;
}

#ifdef __3DS__
/* CVS2_TEX_KEEP_FREED=1: a small texture the game frees kept as it was, with its serial, while the kept ones come to
   no more than KEEP_MOST bytes; loaded again from a source of the same hash it is back as it was, unpacked again
   from none (the game frees its sprites' textures at a screen change and loads the same ones after). Any other load
   into the slot lets go of it as the free would have */
#define KEEP_ONE 4096
#define KEEP_MOST (1u << 20)
static int keep_on = -1;
static uint8_t kept_freed[NL_MAX_TEX];
static uint32_t kept_at[NL_MAX_TEX];        /* drawn when the game freed it */
static size_t kept_bytes;
static uint32_t kept_back;

static int keep_freed(void) {
    if (keep_on < 0) {
        const char* e = getenv("CVS2_TEX_KEEP_FREED");
        keep_on = e != NULL && strcmp(e, "0") != 0;
        if (keep_on) {
            host_log("textures: small ones the game frees kept, for the same source loaded again (CVS2_TEX_KEEP_FREED)");
        }
    }
    return keep_on;
}

/* given back at once when no frame in flight can still read it, as one freed RETIRE_FRAMES ago: a texture
   that wants the memory now (kept_let_go_all) gets it */
static void kept_let_go(NL_TEX* t) {
    kept_freed[t - nl_tex] = 0;
    kept_bytes -= t->bytes;
    hash_ok[t - nl_tex] = 0;
    if (drawn - kept_at[t - nl_tex] >= RETIRE_FRAMES) {
        free(t->tex.texels);
    } else {
        retire(t->tex.texels);
    }
    t->tex.texels = NULL;
    t->tex.levels = 0;
    t->bytes = 0;
}

static void kept_let_go_all(void) {
    int i;
    for (i = 0; i < NL_MAX_TEX; i++) {
        if (kept_freed[i]) {
            kept_let_go(&nl_tex[i]);
        }
    }
}
#endif

/* with nl_tex_later: a texture no frame in flight draws, whose texels can wait for its next draw */
static int may_wait(const NL_TEX* t, int type, int w, int h, size_t n) {
#ifdef __3DS__
    (void)t, (void)type, (void)w, (void)h, (void)n;
    return 0;       /* ctr_render reads loaded textures ahead of their draws */
#else
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("CVS2_TEX_LATER");
        on = e != NULL ? atoi(e) != 0 : nl_tex_later;
    }
    return on && n != 0 && texels_made(type, w, h) && drawn - t->used >= RETIRE_FRAMES;
#endif
}

/* the source kept after the texels, for the first draw */
static void wait_source(NL_TEX* t, const void* src, size_t at, size_t n) {
    memcpy((uint8_t*)t->tex.texels + at, src, n);
    t->later = at;
}

static void unpack_waiting(NL_TEX* t) {
    uint64_t c0 = fl_now();
    const uint8_t* src = (const uint8_t*)t->tex.texels + t->later;
    t->later = 0;
    unpack_texels(&t->tex, t->type, src);
    fl.conv_ns += fl_now() - c0;
    fl.tex_conv++;
}

void nl_tex_use(NL_TEX* t) {
    t->used = drawn;
    if (t->later != 0) {
        unpack_waiting(t);
    }
}

/* A source of this many bytes or more isn't hashed when it is loaded into a slot that held another shape: such a
   load, at a screen's start, is seldom made again from the same source, and its hash costs as much as half its
   unpack. A load of the same shape after it is unpacked and hashed, as one from another source would be. Not on
   the 3DS, whose freed textures are kept by their hashes (CVS2_TEX_KEEP_FREED). */
#ifdef __3DS__
#define HASH_FIRST SIZE_MAX
#else
#define HASH_FIRST 16384
#endif

/* the texels are copied, so the game may reuse the memory */
static int tex_load(NL_TEX* t, const NLthd* thd) {
    int w = thd->width, h = thd->height, kind = thd->type >> 8 & 0xff, levels = 0, same;
    size_t texel, bytes, room, n;
    uint64_t hash;
    int wait;
    if (w <= 0 || h <= 0 || w > 1024 || h > 1024) {
        return 0;
    }
    reload_ok[t - nl_tex] = 0;
    if (mipmapped(kind) && w == h) {
        while ((w >> levels) > 1) {
            levels++;
        }
    }
    if (t->tex.corner != 0) {
        t->tex.corner = 0;
        t->tex.serial = ++serials;
        hash_ok[t - nl_tex] = 0;
    }
    bytes = texel_bytes(thd->type, w, h, &texel);
    n = source_size(kind, w, h);
    if (t->loaded && t->type == thd->type && t->tex.width == w && t->tex.height == h && t->tex.levels == levels &&
        n != 0 && hash_ok[t - nl_tex] && tex_skip() && last_load[t - nl_tex].src == thd->address &&
        last_load[t - nl_tex].frame == host_frame() && last_load[t - nl_tex].fills == host_fills &&
        last_load[t - nl_tex].serial == t->tex.serial) {
        return 1;
    }
    last_load[t - nl_tex].src = thd->address;
    last_load[t - nl_tex].frame = host_frame();
    last_load[t - nl_tex].fills = host_fills;
    same = t->loaded && t->type == thd->type && t->tex.width == w && t->tex.height == h && t->tex.levels == levels;
    hash = n != 0 && (same || n < HASH_FIRST) ? source_hash64(thd->address, n) : 0;
#ifdef __3DS__
    if (kept_freed[t - nl_tex]) {
        if (t->type == thd->type && t->tex.width == w && t->tex.height == h && t->tex.levels == levels && n != 0 &&
            loaded_hash[t - nl_tex] == hash && same_kept(t, thd->address, bytes, n)) {
            kept_freed[t - nl_tex] = 0;
            kept_bytes -= t->bytes;
            kept_back++;
            t->loaded = 1;
            return 1;                                   /* the same source: the same texels and serial */
        }
        kept_let_go(t);
    }
#endif
    if (same) {
        if (n != 0 && hash_ok[t - nl_tex] == 1 && loaded_hash[t - nl_tex] == hash &&
            same_kept(t, thd->address, bytes, n)) {
            return 1;                                   /* the same source: the same texels and serial */
        }
        room = source_at(thd->type, w, h, bytes) + source_kept(thd->type, w, h);
        if (may_wait(t, thd->type, w, h, n) && t->bytes >= room + n) {
            wait_source(t, thd->address, room, n);
            keep_source(t, thd->address, bytes);
            t->tex.serial = ++serials;
            loaded_hash[t - nl_tex] = hash;
            hash_ok[t - nl_tex] = 1;
            return 1;
        }
        if (t->later != 0) {
            unpack_waiting(t);      /* unpack_again compares with the texels there */
        }
        { uint64_t c0 = fl_now(); t->loaded = unpack_again(t, thd->address, bytes, texel); fl.conv_ns += fl_now() - c0; fl.tex_conv++; }
        loaded_hash[t - nl_tex] = hash;
        hash_ok[t - nl_tex] = n != 0 && t->loaded;
        return t->loaded;
    }
    hash_ok[t - nl_tex] = 0;
    t->later = 0;
    room = source_at(thd->type, w, h, bytes) + source_kept(thd->type, w, h);
    wait = may_wait(t, thd->type, w, h, n);
    if (t->tex.texels == NULL || t->bytes < room + (wait ? n : 0) || nl_tex_fresh) {
        let_go(t->tex.texels);
        t->tex.texels = host_try_malloc(room + (wait ? n : 0));
#ifdef __3DS__
        if (t->tex.texels == NULL && kept_bytes != 0) {
            kept_let_go_all();
            t->tex.texels = host_try_malloc(room + (wait ? n : 0));
        }
        /* the arcade's ROM cache made smaller for it, or once it leaves the heap short */
        if (t->tex.texels == NULL) {
            t->tex.texels = naomi_rom_room(room + (wait ? n : 0));
        } else {
            naomi_rom_trim();
        }
#endif
        t->bytes = room + (wait ? n : 0);
        if (t->tex.texels == NULL) {
            static int told;
            if (told++ < 8) {
                host_log("textures: no memory for a %dx%d texture of type %04X, %lu bytes: not drawn", w, h, thd->type,
                         (unsigned long)room);
            }
            return 0;
        }
    }
    t->tex.width = w;
    t->tex.height = h;
    t->tex.levels = levels;
    set_mips(&t->tex, texel);
    t->type = thd->type;
    if (wait) {
        t->tex.format = tex_format(thd->type);
        t->tex.unpack = NULL;
        wait_source(t, thd->address, room, n);
        t->loaded = 1;
    } else {
        uint64_t c0 = fl_now();
        t->loaded = unpack_texels(&t->tex, thd->type, thd->address);
        fl.conv_ns += fl_now() - c0;
        fl.tex_conv++;
    }
    keep_source(t, thd->address, bytes);
    t->tex.serial = ++serials;
    loaded_hash[t - nl_tex] = hash;
    hash_ok[t - nl_tex] = n == 0 || !t->loaded ? 0 : n < HASH_FIRST ? 1 : 2;
    return t->loaded;
}

int nl_tex_origins;

static int in_game_ram(const void* p, size_t n) {
    uintptr_t a = (uintptr_t)p, base = (uintptr_t)HOST_RAM(SH4_RAM_BASE);
    return a >= base && a - base + n <= host_ram_size;
}

/* the source a texture was just made from, when a save state can find it again: in the game's memory, and (the hash
   being what says it is still the same) only taken when states are in use */
static void note_origin(NL_TEX* t, const void* src, int type, int w, int h, int made) {
    size_t n = made && src != NULL && w > 0 && h > 0 ? source_size(type >> 8 & 0xff, w, h) : 0;
    if (nl_tex_origins && n != 0 && in_game_ram(src, n)) {
        t->origin = src;
        t->origin_n = n;
        t->origin_hash = source_hash64(src, n);
    } else {
        t->origin = NULL;
        t->origin_n = 0;
        t->origin_hash = 0;
    }
}

int nl_tex_load(NL_TEX* t, const NLthd* thd) {
    PROF_START(t0);
    fl.tex_calls++;
    uint64_t f0 = fl_now();
    int r = tex_load(t, thd);
    note_origin(t, thd->address, thd->type, thd->width, thd->height, r);
    fl.tex_ns += fl_now() - f0;
    last_load[t - nl_tex].serial = t->tex.serial;
    PROF_STOP(PZ_NL_TEX, t0);
    return r;
}

/* The sprites' tiles, reloaded every frame, come back to the same cells as they animate: recent ones are kept
   by their source's hash with their serial, and their texels where they are made. Only kinds whose texels and
   source are one to one are kept, so new source is new texels. */
#define CACHE_WAYS 4
#define TEXEL_SETS 64
#ifdef __PSP__
#define CACHE_SETS 1024     /* those kept as their sources, a serial each */
#else
#define CACHE_SETS TEXEL_SETS
#endif
#define CACHE_TEXELS 1024

typedef struct {
    uint64_t hash;
    uint32_t serial, used;
    uint16_t type, width, height, length;
} CACHED;

static CACHED cache[CACHE_SETS][CACHE_WAYS];
static uint8_t (*cache_texels)[CACHE_WAYS][CACHE_TEXELS];
static uint8_t (*cache_source)[CACHE_WAYS][CACHE_SOURCE];     /* where texels are kept: the source they were made from */
static uint32_t cache_clock;

/* each slot's last reload's source, while reload_ok: a hash's match is checked by its bytes */
static uint8_t* reload_source[NL_MAX_TEX];
static uint16_t reload_room[NL_MAX_TEX], reload_length[NL_MAX_TEX];

static void reload_keep(size_t at, const uint8_t* src, size_t n) {
    if (n > reload_room[at]) {
        free(reload_source[at]);
        reload_source[at] = host_try_malloc(n);
        reload_room[at] = reload_source[at] != NULL ? (uint16_t)n : 0;
    }
    reload_ok[at] = reload_source[at] != NULL;
    if (reload_ok[at]) {
        memcpy(reload_source[at], src, n);
        reload_length[at] = (uint16_t)n;
    }
}

static size_t source_bytes(int kind, int w, int h) {
    switch (kind) {
    case KM_PAL4: return (size_t)w * h / 2;
    case KM_PAL8: return (size_t)w * h;
    case KM_TWIDDLED:
    case KM_TWIDDLED_RECTANGLE:
    case KM_RECTANGLE: return (size_t)w * h * 2;
    default: return 0;
    }
}

/* the sources' hashes by their keys from nl_lz (CVS2_LZ_KEYS): a tile from a cell seen before not hashed again */
#define KEY_SETS 4096

typedef struct {
    uint64_t key, hash;
} KEYED;

static KEYED* keyed;

static uint64_t keyed_hash(const uint8_t* src, size_t n) {
    uint64_t k;
    KEYED* e;
    if (!nl_lz_key(src, n, &k) || (keyed == NULL && (keyed = host_try_calloc(KEY_SETS, sizeof *keyed)) == NULL)) {
        return source_hash64(src, n);
    }
    e = &keyed[(uint32_t)(k >> 32) & (KEY_SETS - 1)];
    if (e->key != k || e->hash == 0) {
        e->key = k;
        e->hash = source_hash64(src, n);
    }
    return e->hash;
}

/* with nl_tex_fresh, new memory for a reload's texels (levels none); 0 when there is none */
static int fresh_texels(NL_TEX* t) {
    void* p;
    if (!nl_tex_fresh) {
        return 1;
    }
    if ((p = host_try_malloc(t->bytes)) == NULL) {
        return 0;
    }
    retire(t->tex.texels);
    t->tex.texels = p;
    return 1;
}

/* 0 when the reload is not one the cache takes; the source's first `drawn` bytes alone tell one reload from another */
static int reload_cached(NL_TEX* t, const uint8_t* src, size_t bytes, size_t drawn) {
    int kind = t->type >> 8 & 0xff, i, made = texels_made(t->type, t->tex.width, t->tex.height);
    size_t n = source_bytes(kind, t->tex.width, t->tex.height), at = (size_t)(t - nl_tex);
    uint64_t h;
    unsigned sn;
    CACHED *set, *e = NULL;
    if (n == 0 || n > CACHE_SOURCE || (n & 3) != 0 || bytes > CACHE_TEXELS || t->tex.levels != 0) {
        return 0;
    }
    if (made && cache_texels == NULL &&
        ((cache_texels = host_try_calloc(TEXEL_SETS, sizeof *cache_texels)) == NULL ||
         (cache_source = host_try_calloc(TEXEL_SETS, sizeof *cache_source)) == NULL)) {
        free(cache_texels);
        cache_texels = NULL;
        return 0;
    }
    n = drawn < n ? drawn : n;      /* the bytes that tell one reload from another */
    h = keyed_hash(src, n);
    if (hash_ok[at] == 1 && loaded_hash[at] == h && reload_ok[at] && reload_length[at] == n) {
        if (memcmp(reload_source[at], src, n) == 0) {
            return 1;   /* the source it has */
        }
        clash(t, n);
    }
    sn = made ? h % TEXEL_SETS : h % CACHE_SETS;
    set = cache[sn];
    for (i = 0; i < CACHE_WAYS; i++) {
        CACHED* c = &set[i];
        if (c->serial != 0 && c->hash == h && c->type == t->type && c->width == t->tex.width && c->height == t->tex.height &&
            c->length == n && made && memcmp(cache_source[sn][i], src, n) != 0) {
            clash(t, n);
            c->serial = 0;      /* taken by the new source below */
        }
        if (c->serial != 0 && c->hash == h && c->type == t->type && c->width == t->tex.width && c->height == t->tex.height &&
            c->length == n) {
            c->used = ++cache_clock;
            if (t->tex.serial != c->serial) {
                if (made) {
                    if (!fresh_texels(t)) {
                        return 0;
                    }
                    memcpy(t->tex.texels, cache_texels[sn][i], bytes);
                    HOST_WRITTEN(HOST_W_TEX, bytes);
                }
                keep_source(t, src, bytes);
                t->tex.serial = c->serial;
            }
            loaded_hash[at] = h;
            hash_ok[at] = 1;
            reload_keep(at, src, n);
            return 1;
        }
        if (e == NULL || c->serial == 0 || (e->serial != 0 && c->used < e->used)) {
            e = c;
        }
    }
    if (made) {
        uint8_t* out = cache_texels[sn][e - set];
        if (!fresh_texels(t) || !unpack_level(kind, t->tex.width, t->tex.height, src, out)) {
            return 0;
        }
        memcpy(t->tex.texels, out, bytes);
        memcpy(cache_source[sn][e - set], src, n);
        HOST_WRITTEN(HOST_W_TEX, bytes);
    }
    keep_source(t, src, bytes);
    e->length = (uint16_t)n;
    e->type = (uint16_t)t->type;
    e->width = (uint16_t)t->tex.width;
    e->height = (uint16_t)t->tex.height;
    e->hash = h;
    e->serial = t->tex.serial = ++serials;
    e->used = ++cache_clock;
    loaded_hash[at] = h;
    hash_ok[at] = 1;
    reload_keep(at, src, n);
    return 1;
}

/* side: the corner drawn, 0 all of it */
static int reload(NL_TEX* t, const void* texels, int side) {
    size_t texel, bytes, drawn = side != 0 ? (size_t)side * side / 2 : (size_t)-1;
    PROF_START(t0);
    if (!t->loaded) {
        return 0;
    }
    if (t->later != 0) {
        unpack_waiting(t);      /* a reload changes part of them */
    }
    if (t->tex.corner != side) {
        t->tex.corner = side;
        t->tex.serial = ++serials;
        hash_ok[t - nl_tex] = 0;
    }
    bytes = texel_bytes(t->type, t->tex.width, t->tex.height, &texel);
    if (!reload_cached(t, texels, bytes, drawn)) {
        uint64_t c0 = fl_now();
        hash_ok[t - nl_tex] = 0;
        unpack_again(t, texels, bytes, texel);
        fl.conv_ns += fl_now() - c0; fl.tex_conv++;
    }
    note_origin(t, side != 0 ? NULL : texels, t->type, t->tex.width, t->tex.height, 1);     /* a corner's: not one to remake */
    PROF_STOP(PZ_NL_TEX, t0);
    return 1;
}

int nl_tex_reload(NL_TEX* t, const void* texels) {
    return reload(t, texels, 0);
}

/* a reload after bytes off to off + n of the texels changed (kmyCopyToTextureRom's). With the whole kept source a
   copy of those same texels, too big for the cache and drawn whole, only those bytes can differ from it: they alone
   are compared and copied, as reload compares and copies it all */
int nl_tex_reload_part(NL_TEX* t, const void* texels, size_t off, size_t n) {
    int kind = t->type >> 8 & 0xff;
    size_t kept;
    uint8_t* at;
    PROF_START(t0);
    t->origin = NULL;       /* some of its texels change on their own: not one a source can make again */
    if (!t->loaded || t->later != 0 || t->tex.corner != 0 || t->kept_from != texels ||
        texels_made(t->type, t->tex.width, t->tex.height) ||
        source_bytes(kind, t->tex.width, t->tex.height) <= CACHE_SOURCE) {
        return reload(t, texels, 0);
    }
    kept = source_kept(t->type, t->tex.width, t->tex.height);
    if (off >= kept) {
        return 1;
    }
    n = n < kept - off ? n : kept - off;
    {
        uint64_t c0 = fl_now();
        at = (uint8_t*)t->tex.texels;
        hash_ok[t - nl_tex] = 0;
        if (memcmp(at + off, (const uint8_t*)texels + off, n) != 0) {
            memcpy(at + off, (const uint8_t*)texels + off, n);
            HOST_WRITTEN(HOST_W_KEEP, n);
            t->tex.serial = ++serials;
        }
        fl.conv_ns += fl_now() - c0;
        fl.tex_conv++;
    }
    PROF_STOP(PZ_NL_TEX, t0);
    return 1;
}

typedef struct {
    void* texels;
    uint32_t drawn;
} RETIRED;

static RETIRED* retired;
static int nretired, retired_room;

static void retire(void* texels) {
    if (texels == NULL) {
        return;
    }
    if (nretired == retired_room) {
        int room = retired_room != 0 ? retired_room * 2 : 512;
        RETIRED* r = host_try_malloc(sizeof *r * (size_t)room);
        if (r == NULL) {
            free(texels);       /* nothing points at them: the slot's pointer is cleared */
            return;
        }
        if (nretired != 0) {
            memcpy(r, retired, sizeof *r * (size_t)nretired);
        }
        free(retired);
        retired = r;
        retired_room = room;
    }
    retired[nretired].texels = texels;
    retired[nretired].drawn = drawn;
    nretired++;
}

static void retire_all(void) {
    int i;
    for (i = 0; i < nretired; i++) {
        free(retired[i].texels);
    }
    free(retired);
    retired = NULL;
    nretired = retired_room = 0;
}

void nl_tex_frame(void) {
    int i, n = 0;
    if (!rd_discard || nl_tex_sync) {
        drawn++;
    }
#ifdef __3DS__
    if (keep_on > 0 && host_frame() % 600 == 0) {
        host_log("textures: %lu freed ones loaded again from the same source, %lu KB kept (CVS2_TEX_KEEP_FREED)",
                 (unsigned long)kept_back, (unsigned long)(kept_bytes >> 10));
    }
#endif
    if (nretired == 0) {
        return;
    }
    for (i = 0; i < nretired; i++) {
        if (drawn - retired[i].drawn >= RETIRE_FRAMES) {
            free(retired[i].texels);
        } else {
            retired[n++] = retired[i];
        }
    }
    nretired = n;
    if (n == 0) {
        retire_all();
    }
}

void nl_tex_free(NL_TEX* t) {
#ifdef __3DS__
    if (t->loaded && hash_ok[t - nl_tex] && t->bytes <= KEEP_ONE && kept_bytes + t->bytes <= KEEP_MOST && keep_freed()) {
        kept_freed[t - nl_tex] = 1;
        kept_at[t - nl_tex] = drawn;
        kept_bytes += t->bytes;
        t->loaded = 0;
        return;
    }
    if (kept_freed[t - nl_tex]) {
        kept_let_go(t);
        return;
    }
#endif
    t->loaded = 0;
    t->later = 0;
    t->origin = NULL;
    retire(t->tex.texels);
    t->tex.texels = NULL;
    t->tex.levels = 0;
    t->bytes = 0;
}

size_t nl_tex_held(void) {
    size_t n = 0;
    int i;
    for (i = 0; i < NL_MAX_TEX; i++) {
        n += nl_tex[i].bytes;
    }
    return n;
}

/* ---- a save state's record of the table (savestate.c) ---- */
void* nl_surface_snap(void);
void nl_surface_snap_load(const void* snap);
void nl_surface_snap_free(void* snap);
int nl_surface_snap_write(const void* snap, FILE* f);
void* nl_surface_snap_read(FILE* f);

typedef struct {
    NL_TEX t;                   /* its fields as they were (the pointers are made again) */
    uint8_t mode;               /* 0 not loaded, 1 made again from its origin, 2 kept whole */
    uint8_t* block;             /* mode 2: a copy of its texels, t.bytes of them */
    int mip_in[11], tw_in;
    size_t mip_at[11], tw_at;
    uint64_t loaded_hash;
    uint8_t hash_ok;
} SNAP_TEX;

struct NL_SNAP {
    SNAP_TEX tex[NL_MAX_TEX];
    void* surfaces;
};

static int in_block(const void* p, const void* base, size_t n) {
    return p != NULL && (const uint8_t*)p >= (const uint8_t*)base && (const uint8_t*)p < (const uint8_t*)base + n;
}

NL_SNAP* nl_snap_save(void) {
    NL_SNAP* s = host_try_calloc(1, sizeof *s);
    int i, k;
    if (s == NULL) {
        return NULL;
    }
    for (i = 0; i < NL_MAX_TEX; i++) {
        const NL_TEX* t = &nl_tex[i];
        SNAP_TEX* e = &s->tex[i];
        e->t = *t;
        e->loaded_hash = loaded_hash[i];
        e->hash_ok = hash_ok[i];
        if (!t->loaded || t->tex.texels == NULL || t->bytes == 0) {
            continue;
        }
        /* its source still there as it was, and nothing about the texture changed since it was made from it */
        if (t->origin != NULL && t->later == 0 && t->tex.corner == 0 && in_game_ram(t->origin, t->origin_n) &&
            source_hash64(t->origin, t->origin_n) == t->origin_hash) {
            e->mode = 1;
            continue;
        }
        e->mode = 2;
        e->block = host_try_malloc(t->bytes);
        if (e->block == NULL) {
            nl_snap_free(s);
            return NULL;
        }
        memcpy(e->block, t->tex.texels, t->bytes);
        for (k = 1; k <= t->tex.levels && k < 11; k++) {
            if ((e->mip_in[k] = in_block(t->tex.mip[k], t->tex.texels, t->bytes)) != 0) {
                e->mip_at[k] = (size_t)((const uint8_t*)t->tex.mip[k] - (const uint8_t*)t->tex.texels);
            }
        }
        if ((e->tw_in = in_block(t->tex.twiddled, t->tex.texels, t->bytes)) != 0) {
            e->tw_at = (size_t)((const uint8_t*)t->tex.twiddled - (const uint8_t*)t->tex.texels);
        }
    }
    s->surfaces = nl_surface_snap();
    return s;
}

void nl_snap_counts(const NL_SNAP* s, int* refs, int* copies, size_t* copy_bytes) {
    int i;
    *refs = *copies = 0;
    *copy_bytes = 0;
    for (i = 0; i < NL_MAX_TEX; i++) {
        *refs += s->tex[i].mode == 1;
        if (s->tex[i].mode == 2) {
            (*copies)++;
            *copy_bytes += s->tex[i].t.bytes;
        }
    }
}

void nl_snap_load(const NL_SNAP* s) {
    int i, k;
    int was = nl_tex_origins;
    nl_tex_origins = 1;
    /* what the host holds now goes: the game's state has no pointer to any of it */
    for (i = 0; i < NL_MAX_TEX; i++) {
        let_go(nl_tex[i].tex.texels);
        memset(&nl_tex[i], 0, sizeof nl_tex[i]);
        loaded_hash[i] = 0;
        hash_ok[i] = 0;
        reload_ok[i] = 0;
        memset(&last_load[i], 0, sizeof last_load[i]);
    }
    for (i = 0; i < NL_MAX_TEX; i++) {
        NL_TEX* t = &nl_tex[i];
        const SNAP_TEX* e = &s->tex[i];
        if (e->mode == 1) {
            /* made again from the same source, which the game's state put back where it was */
            NLthd thd;
            thd.width = (int16_t)e->t.tex.width;
            thd.height = (int16_t)e->t.tex.height;
            thd.type = e->t.type;
            thd.address = (void*)(uintptr_t)e->t.origin;
            thd.globl_index = i;
            tex_load(t, &thd);
            note_origin(t, e->t.origin, e->t.type, e->t.tex.width, e->t.tex.height, t->loaded);
        } else if (e->mode == 2) {
            uint8_t* p = host_try_malloc(e->t.bytes);
            *t = e->t;
            t->tex.texels = NULL;
            if (p != NULL) {
                memcpy(p, e->block, e->t.bytes);
                t->tex.texels = p;
                for (k = 1; k <= t->tex.levels && k < 11; k++) {
                    t->tex.mip[k] = e->mip_in[k] ? p + e->mip_at[k] : NULL;
                }
                t->tex.twiddled = e->tw_in ? p + e->tw_at : NULL;
                t->tex.serial = ++serials;
                loaded_hash[i] = e->loaded_hash;
                hash_ok[i] = e->hash_ok;
            } else {
                t->loaded = 0, t->later = 0, t->bytes = 0, t->tex.levels = 0;
            }
        }
        if (e->mode != 0) {
            t->palette = e->t.palette;
            t->used = e->t.used;
        }
#ifdef RD_TEX_BOXES
        t->tex.box_from = t->tex.box_to = t->tex.box_frame = 0;
#endif
    }
    nl_tex_origins = was;
    nl_surface_snap_load(s->surfaces);
    rd_palette_serial++;
}

/* a file's: the textures that aren't none (each with its index, its record, and its texels if kept whole), then the
   surfaces. The pointers in the records are the run's own and made again on load */
int nl_snap_write(const NL_SNAP* s, FILE* f) {
    uint32_t count = 0, i;
    for (i = 0; i < NL_MAX_TEX; i++) {
        count += s->tex[i].mode != 0;
    }
    if (fwrite(&count, 4, 1, f) != 1) {
        return 0;
    }
    for (i = 0; i < NL_MAX_TEX; i++) {
        SNAP_TEX e = s->tex[i];
        if (e.mode == 0) {
            continue;
        }
        e.block = NULL;
        if (fwrite(&i, 4, 1, f) != 1 || fwrite(&e, sizeof e, 1, f) != 1 ||
            (e.mode == 2 && fwrite(s->tex[i].block, 1, e.t.bytes, f) != e.t.bytes)) {
            return 0;
        }
    }
    return nl_surface_snap_write(s->surfaces, f);
}

NL_SNAP* nl_snap_read(FILE* f) {
    NL_SNAP* s = host_try_calloc(1, sizeof *s);
    uint32_t count, k;
    if (s == NULL || fread(&count, 4, 1, f) != 1 || count > NL_MAX_TEX) {
        goto bad;
    }
    for (k = 0; k < count; k++) {
        uint32_t i;
        SNAP_TEX* e;
        if (fread(&i, 4, 1, f) != 1 || i >= NL_MAX_TEX) {
            goto bad;
        }
        e = &s->tex[i];
        if (fread(e, sizeof *e, 1, f) != 1) {
            goto bad;
        }
        e->block = NULL;
        if (e->mode == 2) {
            if (e->t.bytes == 0 || e->t.bytes > (64u << 20) || (e->block = host_try_malloc(e->t.bytes)) == NULL ||
                fread(e->block, 1, e->t.bytes, f) != e->t.bytes) {
                goto bad;
            }
        } else if (e->mode != 1) {
            goto bad;
        }
    }
    if ((s->surfaces = nl_surface_snap_read(f)) == NULL) {
        goto bad;
    }
    return s;
bad:
    nl_snap_free(s);
    return NULL;
}

void nl_snap_free(NL_SNAP* s) {
    int i;
    if (s == NULL) {
        return;
    }
    for (i = 0; i < NL_MAX_TEX; i++) {
        free(s->tex[i].block);
    }
    nl_surface_snap_free(s->surfaces);
    free(s);
}

/* when the board stops */
void nl_tex_free_all(void) {
    int i;
#ifdef __3DS__
    if (kept_back != 0) {
        host_log("textures: %lu freed ones loaded again from the same source (CVS2_TEX_KEEP_FREED)",
                 (unsigned long)kept_back);
    }
    memset(kept_freed, 0, sizeof kept_freed);
    kept_bytes = 0;
    kept_back = 0;
#endif
    retire_all();
    for (i = 0; i < NL_MAX_TEX; i++) {
        free(nl_tex[i].tex.texels);     /* the mip levels too */
        nl_tex[i].tex.texels = NULL;
        nl_tex[i].tex.levels = 0;
        nl_tex[i].bytes = 0;
        nl_tex[i].loaded = 0;
    }
}

void nlInitCommonTexture(int* work, int nbLoadTex, int nbMaxTex) {
    (void)work;
    (void)nbLoadTex;
    (void)nbMaxTex;
    nl_tex_offset = 0;
}

void nlSetCommonTextureOffset(int ofs) {
    nl_tex_offset = ofs;
}

void nlFreeCommonTextureAll(void) {
    int i;
    for (i = 0; i < NL_MAX_TEX; i++) {
        nl_tex_free(&nl_tex[i]);
    }
}

int nlCommonTextureReloadA(int index, const void* texels) {
    if (index < 0 || index >= NL_MAX_TEX) {
        return 0;
    }
    return nl_tex_reload(&nl_tex[index], texels);
}

/* a PAL4 square whose sprite draws, point sampled, only the corner its first `drawn` bytes of source hold: the rest,
   never seen, doesn't make it a new texture */
int nlCommonTextureReloadDrawn(int index, const void* texels, int drawn) {
    NL_TEX* t;
    int side;
    if (index < 0 || index >= NL_MAX_TEX) {
        return 0;
    }
    t = &nl_tex[index];
    for (side = 8; side < t->tex.width && side * side / 2 != drawn; side *= 2) {
    }
    if ((t->type >> 8 & 0xff) != KM_PAL4 || t->tex.width != t->tex.height || side >= t->tex.width) {
        return nl_tex_reload(t, texels);
    }
    return reload(t, texels, side);
}

/* palettes: the game's (in the state, nl_palette_state) and the drawn one made from it, made again whenever they
   differ, a load of the state included */

static uint16_t pal_work[1024];
static int pal_mode = 2;    /* NL_PALETTE_4444 */
static uint16_t pal_made[1024];
static int pal_made_mode = -1;
int nl_palette_direct;

void nl_palette_state(void (*add)(void* p, size_t n, const char* name)) {
    add(pal_work, sizeof pal_work, "palette");
    add(&pal_mode, sizeof pal_mode, "palette mode");
}

void nlInitPalette(void* work, int n) {
    (void)work;
    (void)n;
    memset(pal_work, 0, sizeof pal_work);
}

void nlPaletteDirectMode(int on) {
    nl_palette_direct = on;
}

void nlSetPaletteMode(int mode) {
    pal_mode = mode;
}

void nlSetPaletteData(int no, const uint16_t* colours, int n) {
    if (no < 0 || no >= 1024) {
        return;
    }
    if (n > 1024 - no) {
        n = 1024 - no;
    }
    memcpy(&pal_work[no], colours, (size_t)n * 2);
}

/* sprite.c's name for it */
void func_0C1ED250(uint32_t no, const uint16_t* colours, int n) {
    nlSetPaletteData((int)no, colours, n);
}

static uint32_t argb(uint16_t c) {
    switch (pal_mode) {
    case 0:     /* 1555 */
        return (c & 0x8000 ? 0xFF000000u : 0) | (uint32_t)((c >> 10 & 31) * 255 / 31) << 16 |
               (uint32_t)((c >> 5 & 31) * 255 / 31) << 8 | (uint32_t)((c & 31) * 255 / 31);
    case 1:     /* 565 */
        return 0xFF000000u | (uint32_t)((c >> 11) * 255 / 31) << 16 | (uint32_t)((c >> 5 & 63) * 255 / 63) << 8 |
               (uint32_t)((c & 31) * 255 / 31);
    default:    /* 4444 */
        return (uint32_t)(c >> 12) * 0x11000000u | (uint32_t)(c >> 8 & 15) * 0x110000u | (uint32_t)(c >> 4 & 15) * 0x1100u |
               (uint32_t)(c & 15) * 0x11u;
    }
}

void nlLoadCorePaletteData(void) {
    int i;
    if (pal_made_mode == pal_mode && memcmp(pal_made, pal_work, sizeof pal_work) == 0) {
        return;
    }
    for (i = 0; i < 1024; i++) {
        rd_palette[i] = argb(pal_work[i]);
    }
    memcpy(pal_made, pal_work, sizeof pal_work);
    pal_made_mode = pal_mode;
    rd_palette_serial++;
}

void nlFreePaletteAll(void) {
}
