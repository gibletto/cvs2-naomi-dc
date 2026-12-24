/*
 * menu_look.c  The F1 menu's look, after btop's: boxes with round corners and their names in the top line, a tab
 * bar of pills, a meter, and key hints with the keys picked out
 */

#include <stdio.h>
#include <string.h>

#include "menu_font.h"
#include "menu_look.h"
#include "menu_words.h"

static void dot(uint32_t* f, int w, int h, int x, int y, uint32_t c) {
    if (x >= 0 && y >= 0 && x < w && y < h) {
        f[y * w + x] = c;
    }
}

static uint32_t mix(uint32_t under, uint32_t rgb, int alpha) {
    uint32_t out = 0xFF000000u;
    int k;
    for (k = 0; k < 24; k += 8) {
        int a = (int)(under >> k & 255), b = (int)(rgb >> k & 255);
        out |= (uint32_t)(a + (b - a) * alpha / 255) << k;
    }
    return out;
}

void look_back(uint32_t* f, int w, int h) {
    int i;
    for (i = 0; i < w * h; i++) {
        f[i] = f[i] == 0 ? 0xFF000000u : 0xFF000000u | (((f[i] >> 4) & 0x0F0F0Fu) + (LOOK_CLEAR & 0xFFFFFFu));
    }
}

void look_fill(uint32_t* f, int w, int h, int x0, int y0, int x1, int y1, uint32_t rgb, int alpha) {
    int x, y;
    x0 = x0 < 0 ? 0 : x0, y0 = y0 < 0 ? 0 : y0;
    x1 = x1 >= w ? w - 1 : x1, y1 = y1 >= h ? h - 1 : y1;
    for (y = y0; y <= y1; y++) {
        for (x = x0; x <= x1; x++) {
            f[y * w + x] = alpha >= 255 ? 0xFF000000u | rgb : mix(f[y * w + x], rgb, alpha);
        }
    }
}

/* lines two pixels wide, the corners cut round */
void look_box(uint32_t* f, int w, int h, int x0, int y0, int x1, int y1, uint32_t color, const char* title) {
    int x, y, t0 = 0, t1 = 0;
    title = title != NULL ? tr(title) : NULL;
    if (title != NULL && title[0] != 0) {
        t0 = x0 + 10;
        t1 = t0 + 8 + menu_width(title, 2);
    }
    for (x = x0 + 3; x <= x1 - 3; x++) {
        if (x < t0 || x >= t1) {
            dot(f, w, h, x, y0, color), dot(f, w, h, x, y0 + 1, color);
        }
        dot(f, w, h, x, y1, color), dot(f, w, h, x, y1 - 1, color);
    }
    for (y = y0 + 3; y <= y1 - 3; y++) {
        dot(f, w, h, x0, y, color), dot(f, w, h, x0 + 1, y, color);
        dot(f, w, h, x1, y, color), dot(f, w, h, x1 - 1, y, color);
    }
    for (x = 0; x < 2; x++) {
        for (y = 0; y < 2; y++) {
            dot(f, w, h, x0 + 1 + x, y0 + 1 + y, color), dot(f, w, h, x1 - 1 - x, y0 + 1 + y, color);
            dot(f, w, h, x0 + 1 + x, y1 - 1 - y, color), dot(f, w, h, x1 - 1 - x, y1 - 1 - y, color);
        }
    }
    if (t1 > 0) {
        menu_text(f, w, h, t0 + 4, y0 - 6, title, color, 2);
    }
}

int look_tab(uint32_t* f, int w, int h, int x, int y, const char* name, uint32_t accent, int on) {
    int end = x + menu_width(tr(name), 2) - 2;
    if (on) {
        look_fill(f, w, h, x - 6, y - 2, end + 6, y + 15, accent, 255);
        dot(f, w, h, x - 6, y - 2, 0xFF000000u), dot(f, w, h, end + 6, y - 2, 0xFF000000u);
        dot(f, w, h, x - 6, y + 15, 0xFF000000u), dot(f, w, h, end + 6, y + 15, 0xFF000000u);
    }
    menu_text(f, w, h, x, y, tr(name), on ? LOOK_TINT : LOOK_TAB_OFF, 2);
    return end + 6;
}

/* green to yellow over the first half, yellow to red over the second */
void look_meter(uint32_t* f, int w, int h, int x, int y, int cells, int pct) {
    int i, lit = (pct * cells + 50) / 100;
    for (i = 0; i < cells; i++) {
        int t = cells > 1 ? i * 510 / (cells - 1) : 0;
        uint32_t c = t < 255 ? mix(LOOK_SOUND, 0xFFD75Fu, t) : mix(0xFFFFD75Fu, 0xFF5F5Fu, t - 255);
        look_fill(f, w, h, x + i * 7, y, x + i * 7 + 4, y + 11, i < lit ? c : 0x2A2E38u, 255);
    }
}

void look_hint(uint32_t* f, int w, int h, int x, int y, const char* s, int scale) {
    s = tr(s);
    while (*s != 0) {
        char part[64];
        const char *end = strstr(s, "  "), *t;
        size_t n = end != NULL ? (size_t)(end - s) : strlen(s), k;
        snprintf(part, sizeof part, "%.*s", (int)n, s);
        k = strcspn(part, " ");         /* the key, then what it does */
        t = part + k + (part[k] != 0);
        part[k] = 0;
        menu_text(f, w, h, x, y, tr(part), LOOK_PICK, scale);
        x += menu_width(tr(part), scale) + 6 * scale;
        menu_text(f, w, h, x, y, tr(t), LOOK_WORD, scale);
        x += menu_width(tr(t), scale);
        for (s += n; *s == ' '; s++) {
            x += 6 * scale;
        }
    }
}

#ifdef CVS2_MISTER
#define LANGUAGE_KEY "BUTTON-3"
#else
#define LANGUAGE_KEY "F5/Y"
#endif

static int language_x0, language_x1 = -1, language_y;

int look_language(uint32_t* f, int w, int h, int x, int y) {
    const char* other = words_japanese() ? "ENGLISH" : "日本語";
    int x0 = x - menu_width(other, 2) - 12 - menu_width(tr(LANGUAGE_KEY), 2);
    look_fill(f, w, h, x0 - 6, y - 4, x + 4, y + 17, LOOK_TAB_OFF & 0xFFFFFFu, 90);
    menu_text(f, w, h, x0, y, tr(LANGUAGE_KEY), LOOK_PICK, 2);
    menu_text(f, w, h, x - menu_width(other, 2), y, other, LOOK_VALUE, 2);
    language_x0 = x0 - 6, language_x1 = x + 4, language_y = y;
    return x0 - 6;
}

int look_language_at(int x, int y) {
    return x >= language_x0 && x <= language_x1 && y >= language_y - 4 && y <= language_y + 17;
}
