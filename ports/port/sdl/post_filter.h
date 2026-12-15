/*
 * post_filter.h  The retro filters (post_filter.c): the finished 640 by 480 frame made 2 by 2 as large, through a scaler,
 * then scanlines, a phosphor mask and a curved screen. Plain C on pixels, so every renderer's frame (GPU, OpenGL or software)
 * takes the same ones.
 */

#ifndef POST_FILTER_H
#define POST_FILTER_H

#include <stdint.h>

#define PF_WIDTH 640
#define PF_HEIGHT 480
#define PF_SCALE 2      /* what the filtered frame is larger by */

enum { PF_SCALER_OFF, PF_SCALER_SHARP, PF_SCALER_2XSAI, PF_SCALER_XBR, PF_SCALERS };

typedef struct {
    int scaler;         /* PF_SCALER_*: OFF the frame as it is (each pixel doubled when an effect needs the room), SHARP the
                           window's own pixel-art scaling (nothing done here), 2XSAI, XBR */
    int scanlines;      /* 0 to 100: how dark the dark line between two of the game's lines is (0 none) */
    int size;           /* 1 to 3: how many of the game's lines each scanline (and the dark line after it) is */
    int mask;           /* 0 to 100: how strong a phosphor (red, green, blue) stripe mask is (0 none) */
    int curve;          /* 0 to 100: how much the screen bulges (0 flat) */
} PF_SETTINGS;

/* 1 when the frame has to go through pf_apply (any scaler of ours, scanlines, the mask or the curve) */
int pf_active(const PF_SETTINGS* s);
/* 1 when only the window's pixel-art scaling of the unchanged frame is asked for */
int pf_sharp_only(const PF_SETTINGS* s);
/* src: PF_WIDTH by PF_HEIGHT ARGB; dst: PF_WIDTH * PF_SCALE by PF_HEIGHT * PF_SCALE ARGB */
void pf_apply(const PF_SETTINGS* s, const uint32_t* src, uint32_t* dst);
/* the same in parts, so that threads can share a frame: pf_prepare once, then pf_rows for each part (the source's rows y0
   to y1, the ends exclusive: threads' parts may not overlap), then pf_finish once */
void pf_prepare(const PF_SETTINGS* s, const uint32_t* src);
void pf_rows(const PF_SETTINGS* s, const uint32_t* src, uint32_t* dst, int y0, int y1);
void pf_finish(const PF_SETTINGS* s, uint32_t* dst);

#endif
