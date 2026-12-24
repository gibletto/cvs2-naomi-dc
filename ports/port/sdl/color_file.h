/*
 * color_file.h  Players' own colours for the fighters: indexed PNGs in a folder, each named for its fighter and the
 * button its colours are picked with (iori-hp.png, or iori.png for every button). Nothing here is one game's: each
 * gives its fighters' and buttons' names, and lays the colours out itself
 */
#ifndef COLOR_FILE_H
#define COLOR_FILE_H

#include <stdint.h>

enum { COLOR_FILE_MOST = 256 };

/* a name a file may use, in small letters and digits alone ("chunli"), and the number it stands for */
typedef struct {
    const char* name;
    int no;
} COLOR_NAME;

/* a PNG's list of colours (0xRRGGBB): how many, or 0 with why set to what is wrong. The picture isn't read */
int color_png(const uint8_t* file, size_t size, uint32_t out[COLOR_FILE_MOST], const char** why);
int color_png_file(const char* path, uint32_t out[COLOR_FILE_MOST], const char** why);

/* the fighter and button (-1 none) a file's name gives: 1, or 0 when it isn't a PNG named for a fighter. Capitals
   don't matter, nor do spaces, dots, - and _ inside a name. names and buttons end with a NULL name */
int color_file_name(const char* file, const COLOR_NAME* names, const COLOR_NAME* buttons, int* who, int* button);

/* the folder's file for a fighter and button, else for the fighter alone: 1 with its name in found */
int color_file_find(const char* folder, const COLOR_NAME* names, const COLOR_NAME* buttons, int who, int button,
                    char* found, size_t size);

#endif
