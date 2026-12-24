/*
 * color_file.c  Players' own colours for the fighters, from indexed PNGs (color_file.h)
 */

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "color_file.h"

enum { FILE_MOST = 8 << 20, SIDE_MOST = 16384, NAME_MOST = 200 };

static uint32_t word(const uint8_t* p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* PNG's checksum of a chunk's name and data */
static uint32_t crc(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    int k;
    while (n-- > 0) {
        c ^= *p++;
        for (k = 0; k < 8; k++) {
            c = c & 1 ? 0xEDB88320u ^ c >> 1 : c >> 1;
        }
    }
    return ~c;
}

int color_png(const uint8_t* file, size_t size, uint32_t out[COLOR_FILE_MOST], const char** why) {
    static const uint8_t mark[8] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
    size_t at = 8;
    int first = 1;
    *why = "it isn't a PNG";
    if (size < 8 || memcmp(file, mark, 8) != 0) {
        return 0;
    }
    *why = "it is damaged";
    while (size - at >= 12) {
        const uint8_t* p = file + at;
        uint32_t n = word(p);
        int i;
        if (n > size - at - 12) {
            return 0;
        }
        if (first) {
            if (n != 13 || memcmp(p + 4, "IHDR", 4) != 0 || crc(p + 4, n + 4) != word(p + 8 + n) || word(p + 8) == 0 ||
                word(p + 8) > SIDE_MOST || word(p + 12) == 0 || word(p + 12) > SIDE_MOST) {
                return 0;
            }
            if (p[17] != 3) {
                *why = "it has no colour list (it isn't an indexed PNG): try the original picture";
                return 0;
            }
            first = 0;
        } else if (memcmp(p + 4, "PLTE", 4) == 0) {
            if (n == 0 || n % 3 != 0 || n > COLOR_FILE_MOST * 3 || crc(p + 4, n + 4) != word(p + 8 + n)) {
                return 0;
            }
            for (i = 0; i < (int)n / 3; i++) {
                out[i] = (uint32_t)p[8 + i * 3] << 16 | (uint32_t)p[9 + i * 3] << 8 | p[10 + i * 3];
            }
            return (int)n / 3;
        } else if (memcmp(p + 4, "IDAT", 4) == 0) {
            return 0;       /* the list comes before the picture */
        }
        at += 12 + (size_t)n;
    }
    return 0;
}

int color_png_file(const char* path, uint32_t out[COLOR_FILE_MOST], const char** why) {
    struct stat is;
    FILE* f;
    uint8_t* data;
    long size;
    int n = 0;
    *why = "it can't be read";
    /* a plain file alone: opening a pipe or a device by that name could wait for ever */
    if (stat(path, &is) != 0 || !S_ISREG(is.st_mode) || (f = fopen(path, "rb")) == NULL) {
        return 0;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0) {
        if (size > FILE_MOST) {
            *why = "it is too big";
        } else if ((data = malloc((size_t)size)) != NULL) {
            if (fread(data, 1, (size_t)size, f) == (size_t)size) {
                n = color_png(data, (size_t)size, out, why);
            }
            free(data);
        }
    }
    fclose(f);
    return n;
}

/* a small letter or a digit, or 0 */
static char plain(char c) {
    return c >= 'A' && c <= 'Z' ? (char)(c + 'a' - 'A') : (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : 0;
}

/* where name ends in the text, at the end of one of its words; 0 when it doesn't start with it */
static size_t starts(const char* text, size_t n, const char* name) {
    size_t i;
    for (i = 0; i < n && *name != 0; i++) {
        char c = plain(text[i]);
        if (c != 0 && c != *name++) {
            return 0;
        }
    }
    return *name == 0 && (i == n || plain(text[i]) == 0) ? i : 0;
}

int color_file_name(const char* file, const COLOR_NAME* names, const COLOR_NAME* buttons, int* who, int* button) {
    size_t n = strlen(file), best = 0, end, at;
    int i;
    if (n < 5 || n > NAME_MOST || file[n - 4] != '.' || plain(file[n - 3]) != 'p' || plain(file[n - 2]) != 'n' ||
        plain(file[n - 1]) != 'g') {
        return 0;
    }
    for (at = 0; at < n; at++) {
        if ((unsigned char)file[at] < ' ' || file[at] == 0x7F) {
            return 0;       /* the log shows the name */
        }
    }
    n -= 4;
    for (i = 0; names[i].name != NULL; i++) {
        if ((end = starts(file, n, names[i].name)) > best) {    /* the longest: "evil ryu" before "evil" */
            best = end;
            *who = names[i].no;
        }
    }
    *button = -1;
    /* the first word after it that is a button's */
    for (at = best; best > 0 && at < n && *button < 0; at++) {
        if (plain(file[at]) == 0 && at + 1 < n && plain(file[at + 1]) != 0) {
            for (i = 0; buttons[i].name != NULL; i++) {
                if (starts(file + at + 1, n - at - 1, buttons[i].name)) {
                    *button = buttons[i].no;
                    break;
                }
            }
        }
    }
    return best > 0;
}

int color_file_find(const char* folder, const COLOR_NAME* names, const COLOR_NAME* buttons, int who, int button,
                    char* found, size_t size) {
    DIR* d = opendir(folder);
    struct dirent* e;
    int rank = 0;       /* 1 the fighter's, 2 the button's too */
    if (d == NULL) {
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        int w, b, r;
        if (!color_file_name(e->d_name, names, buttons, &w, &b) || w != who || (b >= 0 && b != button) ||
            strlen(e->d_name) >= size) {
            continue;
        }
        r = b >= 0 ? 2 : 1;
        /* two files alike: the first by name, whatever order the folder gives */
        if (r > rank || (r == rank && strcmp(e->d_name, found) < 0)) {
            rank = r;
            strcpy(found, e->d_name);
        }
    }
    closedir(d);
    return rank > 0;
}
