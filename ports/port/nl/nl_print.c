/*
 * nl_print.c  The NAOMI library's debug text (nlPrintf and the rest): the frame's text is kept and drawn over
 * the picture as it is shown, in cells of the font size, with 5 by 7 glyphs
 * From the first Capcom vs. SNK 2 port (port/nl/nl_print.c).
 */

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "naomi_host.h"
#include "nl_port.h"

/* rows from the top, bit 4 the left column */
static const struct {
    char c;
    unsigned char row[7];
} font[] = {
    { '0', { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } }, { '1', { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },
    { '2', { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F } }, { '3', { 0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E } },
    { '4', { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } }, { '5', { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },
    { '6', { 0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E } }, { '7', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
    { '8', { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } }, { '9', { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C } },
    { 'A', { 0x0E, 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11 } }, { 'B', { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },
    { 'C', { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } }, { 'D', { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C } },
    { 'E', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } }, { 'F', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
    { 'G', { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } }, { 'H', { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
    { 'I', { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } }, { 'J', { 0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C } },
    { 'K', { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } }, { 'L', { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },
    { 'M', { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } }, { 'N', { 0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11 } },
    { 'O', { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } }, { 'P', { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
    { 'Q', { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D } }, { 'R', { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },
    { 'S', { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } }, { 'T', { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
    { 'U', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } }, { 'V', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 } },
    { 'W', { 0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A } }, { 'X', { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } },
    { 'Y', { 0x11, 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04 } }, { 'Z', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F } },
    { '-', { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 } }, { '+', { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 } },
    { ':', { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00 } }, { '.', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C } },
    { ',', { 0x00, 0x00, 0x00, 0x00, 0x0C, 0x04, 0x08 } }, { '/', { 0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x00 } },
    { '(', { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 } }, { ')', { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 } },
    { '<', { 0x02, 0x04, 0x08, 0x10, 0x08, 0x04, 0x02 } }, { '>', { 0x08, 0x04, 0x02, 0x01, 0x02, 0x04, 0x08 } },
    { '?', { 0x0E, 0x11, 0x01, 0x02, 0x04, 0x00, 0x04 } }, { '!', { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 } },
    { '=', { 0x00, 0x00, 0x1F, 0x00, 0x1F, 0x00, 0x00 } }, { '_', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F } },
    { '[', { 0x0E, 0x08, 0x08, 0x08, 0x08, 0x08, 0x0E } }, { ']', { 0x0E, 0x02, 0x02, 0x02, 0x02, 0x02, 0x0E } },
    { '\'', { 0x0C, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00 } }, { ';', { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x04, 0x08 } },
    { '*', { 0x00, 0x04, 0x15, 0x0E, 0x15, 0x04, 0x00 } }, { '#', { 0x0A, 0x0A, 0x1F, 0x0A, 0x1F, 0x0A, 0x0A } },
    { '\\', { 0x00, 0x10, 0x08, 0x04, 0x02, 0x01, 0x00 } }, { '"', { 0x0A, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00 } },
    { '&', { 0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D } },
};

typedef struct {
    int16_t x, y;       /* pixels */
    uint8_t w, h;
    char c;
    uint32_t color;
} PRINT_CHAR;

#define MAX_CHARS 4096

static PRINT_CHAR chars[MAX_CHARS];
static int nchars;
static int col, row, left;      /* the cursor, in cells, and the column a new line starts at */
static int indent;
static int nicons;                  /* the frame's pictures, below */
static int font_w = 8, font_h = 8;
static uint32_t color = 0xFFFFFFFFu;

void nlInitPrint(void) {
    nchars = 0;
    col = row = left = 0;
}

void nlPrnIndentOn(void) {
    indent = 1;
}

void nlSetFontSize(int32_t w, int32_t h) {
    font_w = w > 0 && w < 64 ? w : 8;
    font_h = h > 0 && h < 64 ? h : 8;
}

void nlLocate(int32_t x, int32_t y) {
    col = x;
    row = y;
    left = indent ? x : 0;
}

void nlPrintColor(uint32_t c) {
    color = c;
}

void nlPuts(const char* s) {
    for (; *s != 0; s++) {
        if (*s == '\n') {
            col = left;
            row++;
            continue;
        }
        if (*s != ' ' && nchars < MAX_CHARS) {
            PRINT_CHAR* p = &chars[nchars++];
            p->x = (int16_t)(col * font_w);
            p->y = (int16_t)(row * font_h);
            p->w = (uint8_t)font_w;
            p->h = (uint8_t)font_h;
            p->c = *s;
            p->color = color | 0xFF000000u;
        }
        col++;
    }
}

int nlPrintf(const char* fmt, ...) {
    char buf[512];
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    nlPuts(buf);
    return n;
}

/* the 5 by 7 glyph in the cell's top left 5/8 by 7/8 */
static void draw_char(uint32_t* frame, int pitch, const PRINT_CHAR* p) {
    size_t i;
    int x, y;
    char c = p->c >= 'a' && p->c <= 'z' ? (char)(p->c - ('a' - 'A')) : p->c;
    for (i = 0; i < sizeof font / sizeof font[0] && font[i].c != c; i++) {
    }
    if (i == sizeof font / sizeof font[0]) {
        return;
    }
    for (y = 0; y < p->h; y++) {
        int r = y * 8 / p->h, py = p->y + y;
        if (r >= 7 || py < 0 || py >= RD_HEIGHT) {
            continue;
        }
        for (x = 0; x < p->w; x++) {
            int b = x * 8 / p->w, px = p->x + x;
            if (b < 5 && px >= 0 && px < RD_WIDTH && (font[i].row[r] & (0x10 >> b))) {
                frame[py * pitch + px] = p->color;
            }
        }
    }
}

/* the frame's text so far */
int nl_print_chars(void) {
    return nchars + nicons;
}

/* the frame's text a character at a time, for a front end that draws it with its own font; then gone */
void nl_print_each(void (*fn)(int x, int y, int w, int h, char c, uint32_t color)) {
    int i;
    for (i = 0; i < nchars; i++) {
        fn(chars[i].x, chars[i].y, chars[i].w, chars[i].h, chars[i].c, chars[i].color);
    }
    nchars = 0;
    nicons = 0;
}

/* ---- pictures over the frame (the input display's glyphs): the front end hands over each already at its size; the game
   asks for one centred at a point, and is told when there is none to draw itself ---- */
#define MAX_ICON_IMAGES 32
#define MAX_ICONS 256
static struct {
    uint32_t* px;
    int w, h;
} icon_img[MAX_ICON_IMAGES];
static struct {
    int16_t x, y;
    uint8_t id;
} icon_at[MAX_ICONS];

void nl_print_icon_set(int id, const uint32_t* argb, int w, int h) {
    if (id < 0 || id >= MAX_ICON_IMAGES || w <= 0 || h <= 0) {
        return;
    }
    free(icon_img[id].px);
    icon_img[id].px = malloc((size_t)w * h * sizeof(uint32_t));
    if (icon_img[id].px != NULL) {
        memcpy(icon_img[id].px, argb, (size_t)w * h * sizeof(uint32_t));
        icon_img[id].w = w, icon_img[id].h = h;
    }
}

int host_icon_has(int id) {
    return id >= 0 && id < MAX_ICON_IMAGES && icon_img[id].px != NULL;
}

void host_icon_draw(int id, int cx, int cy) {
    if (host_icon_has(id) && nicons < MAX_ICONS) {
        icon_at[nicons].x = (int16_t)cx, icon_at[nicons].y = (int16_t)cy, icon_at[nicons].id = (uint8_t)id;
        nicons++;
    }
}

static void draw_icon(uint32_t* frame, int pitch, int id, int cx, int cy) {
    int x, y, w = icon_img[id].w, h = icon_img[id].h;
    for (y = 0; y < h; y++) {
        int py = cy - h / 2 + y;
        if (py < 0 || py >= RD_HEIGHT) {
            continue;
        }
        for (x = 0; x < w; x++) {
            int px = cx - w / 2 + x;
            uint32_t s = icon_img[id].px[y * w + x], a = s >> 24, *d;
            if (px < 0 || px >= RD_WIDTH || a == 0) {
                continue;
            }
            d = &frame[py * pitch + px];
            if (a == 255 || *d >> 24 == 0) {
                *d = s;
            } else {
                uint32_t r = ((s >> 16 & 255) * a + (*d >> 16 & 255) * (255 - a)) / 255;
                uint32_t g = ((s >> 8 & 255) * a + (*d >> 8 & 255) * (255 - a)) / 255;
                uint32_t b = ((s & 255) * a + (*d & 255) * (255 - a)) / 255;
                *d = 0xFF000000u | r << 16 | g << 8 | b;
            }
        }
    }
}

/* the frame's text over its picture, then gone */
void nl_print_draw(uint32_t* frame, int pitch) {
    int i;
    for (i = 0; i < nchars; i++) {
        draw_char(frame, pitch, &chars[i]);
    }
    for (i = 0; i < nicons; i++) {
        draw_icon(frame, pitch, icon_at[i].id, icon_at[i].x, icon_at[i].y);
    }
    nchars = 0;
    nicons = 0;
}
