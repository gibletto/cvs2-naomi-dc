/*
 * sdl_audio.c  The PC's sound out: each frame's samples queued to the device, a few frames ahead, stretched by up to
 * 0.5% to hold it there against the drift between the frames' clock and the device's. SDL3's plays on cvs2.cfg's
 * audio_device, an output by its name, or the system's default; on Windows in WASAPI's exclusive mode
 * (wasapi_win32.c) if audio_exclusive = on, shared where that's refused or fails, or while the window isn't in
 * front or the game is paused.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sdl_front.h"
#include "menu_sdl.h"

#include "naomi_host.h"
#include "snd.h"
#include "guest.h"

#if defined(CVS2_SDL3) && defined(_WIN32)
#include "wasapi_win32.h"
#define EXCLUSIVE
#endif

#define CHANNELS 2
#define TARGET 3.0                  /* frames kept queued, shared */
#define TARGET_EXCLUSIVE 1.5        /* exclusive: held through a fight at 3.6 ms periods; 1.0 ran dry as it started */
#define FADE 128                    /* samples to silence where the queue runs dry, and back after */
#define FADE_CUT 512                /* and after a cut (sdl_audio_cut) */

#ifdef CVS2_SDL3
static SDL_AudioStream* dev;        /* converts to the device's own rate */
#else
static SDL_AudioDeviceID dev;
#endif
static int dev_rate;
static double pos;                  /* in the input, between in_last and the next */
static int16_t in_last[2];
static double level = -1;           /* the queue, smoothed, in frames */
static int dropped, dry, waited, played;  /* CVS2_SNDDBG: counted, and shown at the end */
static double lo = 99, hi;          /* the queue's least and most, in frames, before each frame's samples */
static FILE* wav;                   /* CVS2_WAV: every frame's sound, the same in a test run as when played */
static uint32_t wav_samples;
static int16_t out_last[2];         /* the last sample queued */
static int faded;                   /* the queue ran dry, its last sample brought down to silence: the next fades in */
static int over;                    /* the queue grew far too long: nothing more until it is back to its length */
static int cut;                     /* and that was a cut */
static int reopened;                /* on another output: its first fill isn't counted as running dry */
static double target = TARGET;      /* frames kept queued */
#ifdef CVS2_SDL3
static int skipped;                 /* the frames not queued after it, at most half a second's */
static Uint64 skipped_at;           /* when the last of them came */
#endif
#ifdef EXCLUSIVE
static int exclusive;               /* playing in exclusive mode */
static int refused;                 /* exclusive refused or failed on this output: shared instead */
static int held;                    /* HELD_*: shared for now, the output left to other programs */
enum { HELD_PAUSED = 1, HELD_AWAY = 2 };
static int away;                    /* the window's focus elsewhere, by the last event */
static Uint64 away_at;              /* when it came */
static double ahead[1 << 16];       /* CVS2_SNDDBG: each frame's wait from its queueing to its playing, in seconds */
static int aheads;
#endif
static FILE* devwav;                /* CVS2_DEVWAV: the sound as the device was given it, floats at its rate */
static uint32_t devwav_frames;
static int devwav_rate;

#ifdef EXCLUSIVE
static int by_value(const void* a, const void* b) {
    double x = *(const double*)a, y = *(const double*)b;
    return x < y ? -1 : x > y;
}
#endif

static void put32(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static void wav_header(void) {
    uint8_t h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
                      0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a' };
    put32(h + 4, 36 + wav_samples * 4);
    put32(h + 24, SND_RATE);
    put32(h + 28, SND_RATE * 4);
    put32(h + 40, wav_samples * 4);
    fseek(wav, 0, SEEK_SET);
    fwrite(h, 1, 44, wav);
    fseek(wav, 0, SEEK_END);
}

static void wav_write(const int16_t* s, int n) {
    static int tried;
    if (!tried) {
        tried = 1;
        if (getenv("CVS2_WAV") != NULL && (wav = fopen(getenv("CVS2_WAV"), "wb")) != NULL) {
            wav_header();
        }
    }
    if (wav != NULL) {
        fwrite(s, 4, (size_t)n, wav);
        wav_samples += (uint32_t)n;
    }
}

/* CVS2_DEVWAV, for tools/maint/audio_out.py: the device's sound, on its thread, as stereo floats at its rate */
static void devwav_header(void) {
    uint8_t h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 3, 0, 2, 0,
                      0, 0, 0, 0, 0, 0, 0, 0, 8, 0, 32, 0, 'd', 'a', 't', 'a' };
    put32(h + 4, 36 + devwav_frames * 8);
    put32(h + 24, (uint32_t)devwav_rate);
    put32(h + 28, (uint32_t)devwav_rate * 8);
    put32(h + 40, devwav_frames * 8);
    fseek(devwav, 0, SEEK_SET);
    fwrite(h, 1, 44, devwav);
    fseek(devwav, 0, SEEK_END);
}

static void devwav_write(const float* s, int frames, int rate) {
    if (devwav != NULL && (devwav_rate == 0 || devwav_rate == rate)) {
        if (devwav_rate == 0) {
            devwav_rate = rate;
            devwav_header();
        }
        fwrite(s, 8, (size_t)frames, devwav);
        devwav_frames += (uint32_t)frames;
    }
}

#ifdef CVS2_SDL3
/* on the device's thread, under the stream's lock, as the device asks for more than is queued (a frame late): what
   is left plays, then its last sample brought down to silence, not cut off */
static void SDLCALL on_get(void* user, SDL_AudioStream* stream, int additional, int total) {
    int16_t tail[FADE * CHANNELS];
    int i, c;
    (void)user;
    (void)total;
    if (additional <= 0 || faded) {
        return;
    }
    for (i = 0; i < FADE; i++) {
        for (c = 0; c < CHANNELS; c++) {
            tail[i * CHANNELS + c] = (int16_t)(out_last[c] * (FADE - 1 - i) / FADE);
        }
    }
    SDL_PutAudioStreamData(stream, tail, sizeof tail);
    faded = 1;
}
#endif

#ifdef CVS2_SDL3
static SDL_AudioDeviceID out_id;    /* the output opened by its name; 0, the system's default, followed as it changes */
static SDL_AudioDeviceID* outs;     /* the outputs, as the menu last listed them */
static int outs_n;

static int has_nocase(const char* s, const char* part) {
    size_t n = strlen(part);
    for (; *s != 0; s++) {
        if (SDL_strncasecmp(s, part, n) == 0) {
            return 1;
        }
    }
    return 0;
}

static const char* output_name(SDL_AudioDeviceID id) {
    const char* name = SDL_GetAudioDeviceName(id);
    return name != NULL ? name : "?";
}

/* the output named: its exact name, else the only one whose name holds it in any case; 0 for the default, and when
   none or more than one does, with the outputs listed */
static SDL_AudioDeviceID find_output(const char* name) {
    int n = 0, i, found = -1, many = 0;
    SDL_AudioDeviceID *ids, id = 0;
    if (name == NULL || name[0] == 0 || SDL_strcasecmp(name, "default") == 0) {
        return 0;
    }
    ids = SDL_GetAudioPlaybackDevices(&n);
    for (i = 0; i < n && id == 0; i++) {
        if (strcmp(output_name(ids[i]), name) == 0) {
            id = ids[i];
        }
    }
    for (i = 0; i < n && id == 0; i++) {
        if (has_nocase(output_name(ids[i]), name)) {
            many += found >= 0;
            found = i;
        }
    }
    if (id == 0 && found >= 0 && many == 0) {
        id = ids[found];
    }
    if (id == 0) {
        host_log("audio: audio_device = %s %s; the default instead. The outputs:", name,
                found >= 0 ? "names more than one output" : "isn't an output");
        for (i = 0; i < n; i++) {
            host_log("audio:   %s", output_name(ids[i]));
        }
    }
    SDL_free(ids);
    return id;
}

static void SDLCALL on_mixed(void* user, const SDL_AudioSpec* spec, float* buffer, int buflen) {
    (void)user;
    if (spec->channels == CHANNELS) {
        devwav_write(buffer, buflen / (int)(sizeof(float) * CHANNELS), spec->freq);
    }
}

#ifdef EXCLUSIVE
static int dev_freq;                /* the exclusive output's rate, for its tap */

static void on_played(const float* s, int frames) {
    devwav_write(s, frames, dev_freq);
}

/* audio_exclusive: off unless on */
static int exclusive_wanted(void) {
    const char* v = config_get("audio_exclusive");
    return v != NULL && SDL_strcasecmp(v, "on") == 0;
}

/* in exclusive mode: 1, else the reason it wasn't, logged */
static int open_exclusive(const SDL_AudioSpec* want) {
    SDL_AudioSpec spec;
    WX_INFO info;
    char why[200];
    if (wx_open(out_id != 0 ? output_name(out_id) : NULL, &spec, &info, why, sizeof why)) {
        if ((dev = SDL_CreateAudioStream(want, &spec)) != NULL) {
            exclusive = 1;
            refused = 0;
            dev_rate = SND_RATE;
            dev_freq = spec.freq;
            target = TARGET_EXCLUSIVE;
            SDL_SetAudioStreamGetCallback(dev, on_get, NULL);
            wx_start(dev, devwav != NULL ? on_played : NULL);
            host_log("audio: exclusive, %s, %d Hz, %.1f ms (%d-bit%s)", info.name, info.rate, info.period_ms,
                    info.bits, info.is_float ? " float" : "");
            return 1;
        }
        snprintf(why, sizeof why, "%s", SDL_GetError());
        wx_close();
    }
    refused = 1;
    host_log("audio: Warning: exclusive mode failed, audio may have additional latency (%s), shared instead",
            why);
    return 0;
}
#endif

/* the output named (NULL or "default": the default), else the default; EXCL: exclusive mode tried first */
static void open_output(const char* name, int excl) {
    SDL_AudioSpec want, have;
    SDL_AudioDeviceID id;
    int frames = 0;
    memset(&want, 0, sizeof want);
    want.format = SDL_AUDIO_S16;
    want.channels = CHANNELS;
    want.freq = SND_RATE;
    out_id = find_output(name);
    target = TARGET;
#ifdef EXCLUSIVE
    exclusive = 0;
    if (excl && open_exclusive(&want)) {
        return;
    }
#else
    (void)excl;
#endif
    dev = out_id != 0 ? SDL_OpenAudioDeviceStream(out_id, &want, NULL, NULL) : NULL;
    if (out_id != 0 && dev == NULL) {
        host_log("audio: %s didn't open (%s); the default instead", output_name(out_id), SDL_GetError());
        out_id = 0;
    }
    if (dev == NULL) {
        dev = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &want, NULL, NULL);
    }
    if (dev == NULL) {
        return;
    }
    dev_rate = SND_RATE;
#ifdef __wasm__
    w64_audio_fade(dev, out_last, &faded, FADE);
#else
    SDL_SetAudioStreamGetCallback(dev, on_get, NULL);
#endif
    SDL_ResumeAudioStreamDevice(dev);
    id = SDL_GetAudioStreamDevice(dev);
    if (devwav != NULL) {
        SDL_SetAudioPostmixCallback(id, on_mixed, NULL);
    }
    memset(&have, 0, sizeof have);
    SDL_GetAudioDeviceFormat(id, &have, &frames);
    host_log("audio: %s%s, %d Hz, %d frames a period (%s)", out_id != 0 ? "" : "the default, ",
            output_name(out_id != 0 ? out_id : id), have.freq, frames, SDL_GetCurrentAudioDriver());
}

static char now_name[256];          /* the output last asked for */
static int now_named;               /* 0: the default */

static void close_output(void) {
#ifdef EXCLUSIVE
    if (exclusive) {
        wx_close();     /* first: its thread reads the queue */
        exclusive = 0;
    }
#endif
    SDL_DestroyAudioStream(dev);
    dev = NULL;
}

/* from silence: the next frame fills the queue again, faded in */
static void reopen(const char* name, int excl) {
    if (dev == NULL) {
        return;
    }
    if (name != now_name) {
        now_named = name != NULL;
        snprintf(now_name, sizeof now_name, "%s", name != NULL ? name : "");
    }
    close_output();
    pos = 0;
    in_last[0] = in_last[1] = out_last[0] = out_last[1] = 0;
    level = -1;
    faded = 1;
    reopened = 1;
    skipped = 0;
    open_output(now_named ? now_name : NULL, excl);
}

#ifdef EXCLUSIVE
/* exclusive, as it should be now: wanted, not refused, not held */
static int exclusive_due(void) {
    return exclusive_wanted() && !refused && !held;
}

/* a new output or mode, from the menu or the output's going: exclusive tried at once, so the menu says whether it
   was refused, then shared while held */
static void restart(const char* name) {
    refused = 0;
    reopen(name, exclusive_wanted());
    if (exclusive && held) {
        reopen(now_name, 0);
    }
}

/* the reason HELD_* for shared mode, set or cleared: the mode changed where it now should */
static void hold(int why, int on) {
    held = on ? held | why : held & ~why;
    if (dev != NULL && exclusive != exclusive_due()) {
        reopen(now_name, exclusive_due());
    }
}
#else
static void restart(const char* name) {
    reopen(name, 0);
}
#endif

/* the menu's: the outputs, listed again */
int sdl_audio_outputs(void) {
    SDL_free(outs);
    outs_n = 0;
    outs = dev != NULL ? SDL_GetAudioPlaybackDevices(&outs_n) : NULL;
    return outs != NULL ? outs_n : 0;
}

const char* sdl_audio_output(int i) {
    return i >= 0 && i < outs_n ? output_name(outs[i]) : "default";
}

/* the output named, at once (NULL or "default": the default) */
void sdl_audio_use(const char* name) {
    restart(name);
}

/* audio_exclusive changed: at once */
void sdl_audio_mode_changed(void) {
    restart(now_named ? now_name : NULL);
}

/* the menu's SOUND MODE: AUDIO_SHARED (asked for), AUDIO_EXCLUSIVE, or AUDIO_REFUSED (shared instead); -1 none here */
int sdl_audio_mode(void) {
#ifdef EXCLUSIVE
    return !exclusive_wanted() ? AUDIO_SHARED : refused ? AUDIO_REFUSED : AUDIO_EXCLUSIVE;
#else
    return -1;
#endif
}

/* each turn of the main loop: exclusive mode left while the game is paused (the menu over it), and while the window
   is away from the front, once its focus has stayed there half a second (the window shows and hides as it starts) */
void sdl_audio_turn(int paused) {
#ifdef EXCLUSIVE
    if (paused != ((held & HELD_PAUSED) != 0)) {
        hold(HELD_PAUSED, paused);
    }
    if (away != ((held & HELD_AWAY) != 0) && SDL_GetPerformanceCounter() - away_at > SDL_GetPerformanceFrequency() / 2) {
        hold(HELD_AWAY, away);
    }
#else
    (void)paused;
#endif
}

/* 1 when audio_device names an output and the default plays instead */
int sdl_audio_on_default(void) {
    const char* name = config_get("audio_device");
    return dev != NULL && out_id == 0 && name != NULL && name[0] != 0 && SDL_strcasecmp(name, "default") != 0;
}

/* the output unplugged: the default; the window's focus, for sdl_audio_turn */
void sdl_audio_event(const SDL_Event* e) {
    if (e->type == SDL_EVENT_AUDIO_DEVICE_REMOVED && dev != NULL && out_id != 0 &&
        (e->adevice.which == out_id || e->adevice.which == SDL_GetAudioStreamDevice(dev))) {
        host_log("audio: %s was removed; the default instead", output_name(out_id));
        restart(NULL);
    }
#ifdef EXCLUSIVE
    if (e->type == SDL_EVENT_WINDOW_FOCUS_LOST || e->type == SDL_EVENT_WINDOW_FOCUS_GAINED) {
        away = e->type == SDL_EVENT_WINDOW_FOCUS_LOST;
        away_at = SDL_GetPerformanceCounter();
    }
#endif
}
#else
void sdl_audio_mode_changed(void) {
}

int sdl_audio_mode(void) {
    return -1;
}

void sdl_audio_turn(int paused) {
    (void)paused;
}

int sdl_audio_outputs(void) {
    return 0;
}

const char* sdl_audio_output(int i) {
    (void)i;
    return "default";
}

void sdl_audio_use(const char* name) {
    (void)name;
}

int sdl_audio_on_default(void) {
    return 0;
}

void sdl_audio_event(const SDL_Event* e) {
    (void)e;
}
#endif

void sdl_audio_open(void) {
#ifndef CVS2_SDL3
    SDL_AudioSpec want, have;
#endif
    if (!snd_enabled() || !SDL_SUCCEEDED(SDL_InitSubSystem(SDL_INIT_AUDIO))) {
        return;
    }
#ifdef CVS2_SDL3
    SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
    if (getenv("CVS2_DEVWAV") != NULL) {
        devwav = fopen(getenv("CVS2_DEVWAV"), "wb");
    }
    now_named = config_get("audio_device") != NULL;
    snprintf(now_name, sizeof now_name, "%s", now_named ? config_get("audio_device") : "");
#ifdef EXCLUSIVE
    open_output(now_named ? now_name : NULL, exclusive_wanted());
#else
    open_output(now_named ? now_name : NULL, 0);
#endif
#else
    memset(&want, 0, sizeof want);
    want.freq = SND_RATE;
    want.channels = CHANNELS;
    want.format = AUDIO_S16SYS;
    want.samples = 512;
    dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (dev == 0) {
        return;
    }
    dev_rate = have.freq;
    SDL_PauseAudioDevice(dev, 0);
#endif
}

void sdl_audio_close(void) {
    if (wav != NULL) {
        wav_header();
        fclose(wav);
        wav = NULL;
    }
    if (dev) {
        if (getenv("CVS2_SNDDBG") != NULL) {
            host_log("audio: %d frames played at %d Hz, %d dropped, %d ran dry, %d waited, queue %.2f to %.2f "
                    "frames (%.2f at the end)", played, dev_rate, dropped, dry, waited, lo, hi, level);
#ifdef EXCLUSIVE
            if (aheads > 0) {
                qsort(ahead, (size_t)aheads, sizeof ahead[0], by_value);
                host_log("audio: queued to played, by the output's clock: least %.1f, median %.1f, most %.1f ms "
                        "(%d frames)", ahead[0] * 1e3, ahead[aheads / 2] * 1e3, ahead[aheads - 1] * 1e3, aheads);
            }
#endif
        }
#ifdef CVS2_SDL3
        close_output();
        if (devwav != NULL) {
            devwav_header();
            fclose(devwav);
            devwav = NULL;
        }
        SDL_free(outs);
        outs = NULL;
        outs_n = 0;
#else
        SDL_CloseAudioDevice(dev);
        dev = 0;
#endif
    }
}

static void put(const int16_t* s, int n) {
#ifdef CVS2_SDL3
    SDL_PutAudioStreamData(dev, s, n * CHANNELS * 2);
#else
    SDL_QueueAudio(dev, s, (Uint32)(n * CHANNELS * 2));
#endif
}

static double queued_frames(void) {
#ifdef CVS2_SDL3
    double bytes = SDL_GetAudioStreamQueued(dev);
#else
    double bytes = SDL_GetQueuedAudioSize(dev);
#endif
    return bytes / (CHANNELS * 2.0) / (dev_rate * snd_base_us() / 1e6);
}

/* the frame's samples, at the device's rate times (1 + stretch); after the queue has run dry, brought up from
   silence */
static void queue(const int16_t* in, int n, double stretch, int fade_in) {
    static int16_t out[2 * 4096];
    double step = (double)SND_RATE / (dev_rate * (1.0 + stretch));
    int o = 0, i, c;
    while (o < 4096) {
        double f;
        int16_t a[2], b[2];
        i = (int)pos;
        f = pos - i;
        if (i >= n) {
            break;
        }
        for (c = 0; c < CHANNELS; c++) {
            a[c] = i == 0 ? in_last[c] : in[(i - 1) * CHANNELS + c];
            b[c] = in[i * CHANNELS + c];
            out[o * CHANNELS + c] = (int16_t)lrint(a[c] + (b[c] - a[c]) * f);
        }
        o++;
        pos += step;
    }
    pos -= n;
    in_last[0] = in[(n - 1) * CHANNELS];
    in_last[1] = in[(n - 1) * CHANNELS + 1];
    for (i = 0; i < fade_in && i < o; i++) {
        for (c = 0; c < CHANNELS; c++) {
            out[i * CHANNELS + c] = (int16_t)(out[i * CHANNELS + c] * i / fade_in);
        }
    }
    if (o > 0) {
        out_last[0] = out[(o - 1) * CHANNELS];
        out_last[1] = out[(o - 1) * CHANNELS + 1];
    }
    put(out, o);
}

/* frames run faster than the rate (CVS2_FPS) wait for the device while the queue is 2.5 frames past its mark, but
   only until the frame has taken a frame's time, so a frame never waits twice */
static double backstop(double frames) {
    static Uint64 last;
    Uint64 freq = SDL_GetPerformanceFrequency(), now = SDL_GetPerformanceCounter();
    Uint64 until = last + (Uint64)(freq * snd_base_us() * (1.0 + pace_part()) / 1e6);
    if (last != 0 && now < until && frames > target + 2.5) {
        waited++;
        while (now < until && (frames = queued_frames()) > target + 2.5) {
            SDL_Delay(1);
            now = SDL_GetPerformanceCounter();
        }
    }
    last = now;
    return frames;
}

/* what is queued brought down to silence at its end */
static void fade_end(void) {
    int16_t tail[FADE_CUT * CHANNELS];
    int i, c;
    for (i = 0; i < FADE_CUT; i++) {
        for (c = 0; c < CHANNELS; c++) {
            tail[i * CHANNELS + c] = (int16_t)(out_last[c] * (FADE_CUT - 1 - i) / FADE_CUT);
        }
    }
    put(tail, FADE_CUT);
}

/* what is queued brought down to silence, and the next frame up from it: its sound has nothing to do with the last's */
void sdl_audio_cut(void) {
    if (!dev) {
        return;
    }
#ifdef CVS2_SDL3
    SDL_LockAudioStream(dev);
#endif
    if (!faded && !over) {
        fade_end();
    }
    faded = cut = 1;
#ifdef CVS2_SDL3
    SDL_UnlockAudioStream(dev);
#endif
}

/* a frame's sound made, and not played */
void sdl_audio_unheard(void) {
    const int16_t* s;
    snd_frame(&s);
}

void sdl_audio_frame(void) {
    static const int16_t quiet[2 * 4096];
    const int16_t* s;
    int n = snd_frame(&s), fade = 0;
    double frames, stretch;
    if (n > 0 && snd_enabled()) {
        wav_write(s, n);
    }
    if (!dev || n <= 0) {
        return;
    }
#ifdef EXCLUSIVE
    {
        char why[200];
        if (exclusive && wx_failed(why, sizeof why)) {
            host_log("audio: Warning: exclusive mode failed, audio may have additional latency (%s), shared "
                    "instead", why);
            refused = 1;
            reopen(now_name, 0);
            if (!dev) {
                return;
            }
        }
    }
#endif
#ifdef CVS2_SDL3
    if (reopened && skipped < 30) {
        /* the output opened again (in tens of milliseconds, the game held up): the frames that catch up after it
           would only wait in the queue, so it fills from the first that comes at the rate's pace */
        Uint64 now = SDL_GetPerformanceCounter();
        Uint64 half = (Uint64)(SDL_GetPerformanceFrequency() * snd_base_us() / 2e6);
        if (skipped == 0 || now - skipped_at < half) {
            skipped++;
            skipped_at = now;
            return;
        }
    }
#endif
    frames = backstop(queued_frames());
#ifdef CVS2_SDL3
    SDL_LockAudioStream(dev);       /* against on_get */
#endif
    if (frames < 0.25 || faded) {
        /* ran dry: silence ahead to fill the queue again, then this frame, brought up from it */
        int q = (int)((target - 1) * dev_rate * snd_base_us() / 1e6);
        put(quiet, q < 4096 ? q : 4096);
        frames = level = queued_frames();
        fade = cut ? FADE_CUT : FADE;
        faded = cut = over = 0;
        if (reopened) {
            reopened = 0;
        } else if (dry++ > 0 && getenv("CVS2_SNDDBG") != NULL) {
            host_log("audio: ran dry after %d frames", played);
        }
    } else if (frames > 4 * target || (over && frames > target)) {
        /* far too far ahead, as with an output slow in its first seconds: one gap, faded into and out of, and not a
           frame gone here and there */
        if (!over) {
            fade_end();
            over = 1;
        }
        dropped++;
#ifdef CVS2_SDL3
        SDL_UnlockAudioStream(dev);
#endif
        return;
    } else if (over) {
        over = 0;
        level = frames;
        fade = FADE_CUT;
    }
    if (played >= 120) {    /* past the start */
        lo = frames < lo ? frames : lo;
        hi = frames > hi ? frames : hi;
#ifdef EXCLUSIVE
        if (exclusive && aheads < (int)(sizeof ahead / sizeof ahead[0]) && wx_ahead() >= 0) {
            ahead[aheads++] = frames * snd_base_us() / 1e6 + wx_ahead();
        }
#endif
    }
    level = level < 0 ? frames : level + (frames - level) * 0.05;
    stretch = (target - level) * 0.0025;
    stretch = stretch > 0.005 ? 0.005 : stretch < -0.005 ? -0.005 : stretch;
    /* netplay's frames, longer or shorter to keep in step with the other side: their sound with them. At its own
       length the queue would fill, and backstop hold the shorter frames to the device's rate */
    stretch += pace_part();
    queue(s, n, stretch, fade);
#ifdef CVS2_SDL3
    SDL_UnlockAudioStream(dev);
#endif
    played++;
}
