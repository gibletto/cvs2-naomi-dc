/*
 * nl_cvs2.c  What CvS2's NAOMI library has beyond the port's shared layers: the system set-up
 * the renderer has no use for, the lights (nllight), which the multi-light model put reads (nl_obj.c), and the
 * modifier volumes' settings
 * From the first Capcom vs. SNK 2 port (port/nl/nl_cvs2.c).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "naomi_host.h"
#include "naomi_state.h"
#include "nl_port.h"

typedef struct {
    float x, y, z;
} NLV3;

typedef struct {
    float a, r, g, b;
} NLCOLOR;

void nlObjPutSetTrnslMode(int src, int dst);

/* the system: the vertex buffers, the latency, the metrics */
int nlCreateVertexBuffer(int op, int opmod, int tr, int trmod) {
    (void)op, (void)opmod, (void)tr, (void)trmod;
    return 0;
}

void nlSysCreatePunchBuffer(int size) {
    (void)size;
}

void nlSysMetricsInit(void) {
}

void nlSysSetAutoSortMode(int32_t on) {
    (void)on;
}

void nlSysSetDirectListTypeLatency2V(int list) {
    (void)list;
}

void nlSysSetTextureSize(int size) {
    (void)size;
}

void nlSysSetTimeOutCount(int vtx, int rnd) {
    (void)vtx, (void)rnd;
}

void nlSysSetVertexBufferBaseAddress(void* base) {
    (void)base;
}

void nlSysUseLatency2V(void) {
}

void nlSetBorderColor(uint32_t color) {
    (void)color;
}

void nlSetFilterMode(int32_t mode) {
    (void)mode;
}

/* the blend of the see-through models and strips drawn after it (the TSP's source and destination instructions) */
void nlSetTrnslMode(int32_t src, int32_t dst) {
    nlObjPutSetTrnslMode(src, dst);
    nl_strip_trnsl_mode(src, dst);
}

/* the lights (nllight), which only the multi-light put reads (nl_obj.c): the plain put has its own direction and
   ambience. Each light's direction is kept unit length, and in the view as nlLightViewTrans made it. */
#define LIGHTS 16
#define LIGHT_DIRECTIONAL 2

void nlCalcVector(const NLV3* s, NLV3* d);
float nlUnitVector(NLV3* v);

static struct {
    int on, type;
    float diffuse[3];
    NLV3 dir, view;
} lights[LIGHTS];
static float global_ambient[3];
static int light_mode;

void nlLightInit(void) {
    int i;
    for (i = 0; i < LIGHTS; i++) {
        lights[i].on = 0;
        lights[i].type = 0;
        lights[i].diffuse[0] = lights[i].diffuse[1] = lights[i].diffuse[2] = 1.0f;
        lights[i].dir.x = lights[i].dir.y = lights[i].view.x = lights[i].view.y = 0.0f;
        lights[i].dir.z = lights[i].view.z = 1.0f;
    }
}

void nlLightMode(int mode) {
    light_mode = mode;
}

void nlLightSwitch(int no, int on) {
    lights[no].on = on != 0;
}

void nlLightType(int no, int type) {
    lights[no].type = type;
}

/* light 0's direction (in mode 0, the game's), or each light's that is on, turned by the current matrix */
void nlLightViewTrans(void) {
    int i;
    for (i = 0; i < LIGHTS; i++) {
        if (light_mode <= 0 ? i == 0 : lights[i].on) {
            nlCalcVector(&lights[i].dir, &lights[i].view);
        }
    }
}

void nlLightDir(int no, float x, float y, float z) {
    lights[no].dir.x = x;
    lights[no].dir.y = y;
    lights[no].dir.z = z;
    nlUnitVector(&lights[no].dir);
}

void nlLightDiffuse(int no, const NLCOLOR* col) {
    lights[no].diffuse[0] = col->r;
    lights[no].diffuse[1] = col->g;
    lights[no].diffuse[2] = col->b;
}

void nlLightGlobalAmbient(const NLCOLOR* col) {
    global_ambient[0] = col->r;
    global_ambient[1] = col->g;
    global_ambient[2] = col->b;
}

int nl_ml_light(float view_dir[3], float diffuse[3], float ambient[3]) {
    memcpy(ambient, global_ambient, sizeof global_ambient);
    memcpy(diffuse, lights[0].diffuse, sizeof lights[0].diffuse);
    view_dir[0] = lights[0].view.x;
    view_dir[1] = lights[0].view.y;
    view_dir[2] = lights[0].view.z;
    return lights[0].on && lights[0].type == LIGHT_DIRECTIONAL;
}

void nlObjPutMvInit(int intensity) {
    (void)intensity;
}

void nlObjPutMvSetIntensity(int intensity) {
    (void)intensity;
}

void nlObjPutMvSetMode(int mode) {
    (void)mode;
}

/* The common textures' places and surfaces (nlcmntex's), which char_tex.c reads to write a fighter's cells
   straight into a strip texture's surface. A strip texture's surface is a copy of its source, as the texture
   memory holds it; a write there loads it again. */
typedef struct {
    int32_t loaded;
    int32_t slot;
} NLTEXLOAD;

typedef struct {
    uint32_t type;
    uint32_t unk_04[5];
    uint32_t flags;         /* 0x80000000 clear: it may be written */
    uint32_t* surface;
    int32_t unk_20[2];
    int32_t status;         /* 0 when its surface is made */
    uint32_t unk_2c[4];
} NLTEXPARAM;

int nl_trace;

/* aligned to pages: kept by the undo log, not copied at each save */
static NLTEXLOAD loadflag[NL_MAX_TEX] __attribute__((aligned(4096)));
static NLTEXPARAM param[NL_MAX_TEX] __attribute__((aligned(4096)));
/* the copies themselves, the host's: a load of the game's state may put back an older param[].surface */
static uint32_t* surfaces[NL_MAX_TEX];
static size_t surface_bytes[NL_MAX_TEX];
NLTEXLOAD* nl_texture_loadflag = loadflag;
NLTEXPARAM* nl_texture_param = param;

static size_t source_size(int type, int w, int h) {
    switch (type >> 8 & 0xff) {
    case 5: return (size_t)w * h / 2;       /* 4-bit palette */
    case 7: return (size_t)w * h;           /* 8-bit palette */
    case 1:
    case 0xd:
    case 9: return (size_t)w * h * 2;
    default: return 0;
    }
}

/* nlDispStripLoadTexture's texture, loaded (nl_strip.c) */
void nl_surface_made(int index, const NLthd* thd) {
    size_t n = source_size(thd->type, thd->width, thd->height);
    NLTEXPARAM* p = &param[index];
    if (n == 0 || index < 0 || index >= NL_MAX_TEX) {
        return;
    }
    if (surface_bytes[index] != n) {
        free(surfaces[index]);
        surfaces[index] = malloc(n);
        surface_bytes[index] = surfaces[index] != NULL ? n : 0;
    }
    p->surface = surfaces[index];
    if (p->surface == NULL) {
        loadflag[index].loaded = 0;
        return;
    }
    memcpy(p->surface, thd->address, n);
    p->type = (uint32_t)thd->type;
    p->flags = 0;
    p->status = 0;
    loadflag[index].loaded = 1;
    loadflag[index].slot = index;
}

void nl_surface_freed(int index) {
    if (index >= 0 && index < NL_MAX_TEX) {
        loadflag[index].loaded = 0;
    }
}

/* a save state's copies of the surfaces (nl_snap_save, nl_tex.c) and their return after the game's state is back, whose
   param[].surface the state has as they were then */
typedef struct {
    uint8_t* copy[NL_MAX_TEX];
    size_t bytes[NL_MAX_TEX];
} SURF_SNAP;

void* nl_surface_snap(void) {
    SURF_SNAP* s = calloc(1, sizeof *s);
    int i;
    if (s == NULL) {
        return NULL;
    }
    for (i = 0; i < NL_MAX_TEX; i++) {
        if (surfaces[i] != NULL && surface_bytes[i] != 0 && (s->copy[i] = malloc(surface_bytes[i])) != NULL) {
            memcpy(s->copy[i], surfaces[i], surface_bytes[i]);
            s->bytes[i] = surface_bytes[i];
        }
    }
    return s;
}

void nl_surface_snap_load(const void* snap) {
    const SURF_SNAP* s = snap;
    int i;
    for (i = 0; i < NL_MAX_TEX; i++) {
        free(surfaces[i]);
        surfaces[i] = NULL;
        surface_bytes[i] = 0;
        if (s != NULL && s->copy[i] != NULL && (surfaces[i] = malloc(s->bytes[i])) != NULL) {
            memcpy(surfaces[i], s->copy[i], s->bytes[i]);
            surface_bytes[i] = s->bytes[i];
        }
        if (param[i].surface != NULL || surfaces[i] != NULL) {
            param[i].surface = surfaces[i];
        }
    }
}

void nl_surface_snap_free(void* snap);

/* a file's: each surface's size, then its bytes */
int nl_surface_snap_write(const void* snap, FILE* f) {
    const SURF_SNAP* s = snap;
    int i;
    for (i = 0; i < NL_MAX_TEX; i++) {
        uint32_t n = s != NULL && s->copy[i] != NULL ? (uint32_t)s->bytes[i] : 0;
        if (fwrite(&n, 4, 1, f) != 1 || (n != 0 && fwrite(s->copy[i], 1, n, f) != n)) {
            return 0;
        }
    }
    return 1;
}

void* nl_surface_snap_read(FILE* f) {
    SURF_SNAP* s = calloc(1, sizeof *s);
    int i;
    for (i = 0; s != NULL && i < NL_MAX_TEX; i++) {
        uint32_t n;
        if (fread(&n, 4, 1, f) != 1 || n > (64u << 20)) {
            break;
        }
        if (n != 0) {
            if ((s->copy[i] = malloc(n)) == NULL || fread(s->copy[i], 1, n, f) != n) {
                break;
            }
            s->bytes[i] = n;
        }
    }
    if (s != NULL && i < NL_MAX_TEX) {
        nl_surface_snap_free(s);
        return NULL;
    }
    return s;
}

void nl_surface_snap_free(void* snap) {
    SURF_SNAP* s = snap;
    int i;
    for (i = 0; s != NULL && i < NL_MAX_TEX; i++) {
        free(s->copy[i]);
    }
    free(s);
}

/* at a restart: the copies given back */
void nl_surface_free_all(void) {
    int i;
    for (i = 0; i < NL_MAX_TEX; i++) {
        free(surfaces[i]);
        surfaces[i] = param[i].surface = NULL;
        surface_bytes[i] = 0;
        loadflag[i].loaded = 0;
    }
}

int32_t kmyCopyToTextureRom(uint32_t* dst, const void* src, int32_t size, int32_t mode) {
    uint8_t* d = (uint8_t*)dst;
    int i;
    (void)mode;
    for (i = 0; i < NL_MAX_TEX; i++) {
        uint8_t* s = (uint8_t*)param[i].surface;
        if (loadflag[i].loaded && s != NULL && d >= s && d + size <= s + surface_bytes[i]) {
            uint8_t* copy = (uint8_t*)surfaces[i];
            memcpy(copy + (d - s), src, (size_t)size);
            nl_tex_reload_part(&nl_tex[i], copy, (size_t)(d - s), (size_t)size);
            return 0;
        }
    }
    host_log("kmyCopyToTextureRom: %p is no strip texture's", (void*)dst);
    return -1;
}

/* the lights and the textures' load flags and parameters, which the game reads back (the parameters' surfaces are
   the host's memory: the peers' checksum leaves them out) */
void nl_cvs2_state(void (*add)(void* p, size_t n, const char* name)) {
    add(lights, sizeof lights, "lights");
    add(global_ambient, sizeof global_ambient, "global_ambient");
    add(&light_mode, sizeof light_mode, "light_mode");
    state_add_kept(loadflag, sizeof loadflag, "tex loadflag");
    state_add_kept(param, sizeof param, "tex param");
}
