/* The 3DS host's pieces (src/n3ds). */
#ifndef SHIP_N3DS_H
#define SHIP_N3DS_H

#include <stdbool.h>
#include <stdint.h>

/* Feel and look values from sdmc:/3ds/ship3out/tune.txt (key = value lines). */
typedef struct {
    int stick_dead, stick_range;   /* Circle Pad: dead zone and full-scale reach */
    int skip_movies;
    int soft_gpu;                  /* 1: the original software rasterizer, no citro3d */
    float stereo_plane;            /* GTE depth that sits on the screen (no disparity) */
    float stereo_strength;         /* pixels of disparity at full slider for far geometry */
    float stereo_pop;              /* share of the strength allowed in front of the screen (0: none) */
    int bilinear;                  /* textured draws filtered */
    int aa;                        /* supersampling: 1 none, 2 twice the lines, 4 twice both ways */
    int profile;                   /* per-second timing lines in log.txt */
    int renderer;                  /* 1 (default): races drawn from ship3out's scene stream; 0: the PS1's own drawing */
    int sharp;                     /* 3D off: the top screen at 800x240 (New 3DS) */
    int wide;                      /* scene renderer: 1 the whole 400-pixel screen (16:10), 0 4:3 */
    int render_delay;              /* tests: ms added to each race picture, as the console's slower drawing (0) */
    int motion_trace;              /* tests: log where each picture has the player's ship (0) */
    int audio_dump;                /* tests: the sound played to test/audio.pcm (0) */
    int native_movies;             /* movies from the movies folder when there (1); 0: decode the disc's */
    int mdec_helper;               /* movies: half of each frame decoded on core 0 (1) */
    int draw_thread;               /* pictures drawn on a thread of their own while G runs on (1) */
    int steps;                     /* scene renderer: race steps per 25 Hz update (2: one a field), pictures 30/s between them; 0 off */
    int scene_probe;               /* scoping: G also records its scene stream (sizes and cost logged, data dropped) */
    int hw_compare;                /* test: the software rasterizer draws too, shots add <name>_sw */
} N3dsTune;
extern N3dsTune n3ds_tune;
void n3ds_tune_load(const char *path);

void n3ds_log_init(void);
/* A line for log.txt without waiting for the SD card: queued, written by a thread of its own. */
void n3ds_logf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void n3ds_disc_stats(unsigned *miss, unsigned *seek);
void n3ds_fatal(void) __attribute__((noreturn));

/* The bottom screen (music_panel.c): called while G waits, after its answer was read. */
void n3ds_panel_init(void);
void n3ds_panel_frame(bool movie);
void n3ds_panel_touch(bool held, int x, int y);
void n3ds_panel_shot(const char *path);
bool n3ds_test_touch(int *x, int *y);

void n3ds_video_init(void);
void n3ds_video_exit(void);
/* A Legacy scanout picture: packed RGB, w x h. */
void n3ds_video_present(const uint8_t *rgb, int w, int h, bool rgb24);

void n3ds_audio_init(void);
void n3ds_audio_exit(void);
void n3ds_audio_push(const int16_t *stereo, unsigned frames);
/* Mixes a movie's sound (rate Hz; serial changes with each stream) into the field's 44.1 kHz frames. */
void n3ds_audio_movie(int16_t *stereo, unsigned frames, const int16_t *movie, unsigned count, unsigned rate, unsigned serial);
void n3ds_audio_stats(unsigned *gaps, unsigned *drops); /* since the last call */

/* citro3d (gpu_c3d.c): false keeps the software rasterizer and the scanout. */
bool n3ds_gpu_init(void);
bool n3ds_gpu_active(void);
void *n3ds_gpu_take(void);                 /* while G waits: the recorded frame */
void n3ds_gpu_render(void *frame, float slider);
void n3ds_gpu_counts(unsigned *pics, unsigned *draws, unsigned *binds);
void n3ds_gpu_stats(double *ms, unsigned *frames, unsigned *cmds, unsigned *decoded);
void n3ds_gpu_shot(const char *path_left, const char *path_right, bool right);
void n3ds_gpu_dump_textures(const char *dir);

void n3ds_scene_bytes(uint32_t bytes);
void n3ds_steps_counted(bool stepping, uint32_t race_tick, bool drawn);
const void *n3ds_scene_decode(const uint8_t *section, uint32_t bytes, bool motion); /* the DecodedScene, or NULL; motion: race steps live */
/* Where each thread is (0 main, 1 drawing, 2 G): a watchdog logs them if G's turns stop for 3 s. */
extern volatile int n3ds_at[3];
#define N3DS_AT(thread) (n3ds_at[thread] = __LINE__)
void n3ds_movie_init(int prio);
int n3ds_movie_due(int *x, int *y, int *w, int *h); /* the picture on display (from 1), 0 none */
bool n3ds_movie_native(void); /* the last movie came from the card: without a picture due the display is black */
bool n3ds_movie_picture(int picture, uint8_t *texture); /* into a 512x256 ETC1 texture; false: not loaded yet */
void n3ds_gpu_scene(const void *scene); /* the next render draws this decoded scene (a race) */
/* ... between its last two race steps (0..1); writes: n3ds_gpu_vram_writes when it was sent */
void n3ds_gpu_scene_at(const void *scene, float frac, uint32_t writes);
uint32_t n3ds_gpu_vram_writes(void);
bool n3ds_gpu_can_defer(void); /* G may record another field into the set being recorded */
void n3ds_gpu_motion_sample(const void *scene); /* a new race step was decoded into it */
void n3ds_profile_reset(void);
void n3ds_profile_field(uint64_t g_ticks, uint64_t present_ticks, uint32_t phase, const void *cpu_profile);

/* Scripted input and screenshots for emulator runs (sdmc:/3ds/ship3out/test/script.txt). */
bool n3ds_replay_room(size_t bytes); /* (set as ship_replay_room) */
uint32_t n3ds_test_keys(void);
uint32_t n3ds_test_dev(void);
void n3ds_test_step(uint32_t field);
float n3ds_test_slider(float real);
bool n3ds_test_shot_due(char *name, int size);
void n3ds_test_gpu_shot(float slider, const uint8_t *sw_rgb, int sw_w, int sw_h);

#endif
