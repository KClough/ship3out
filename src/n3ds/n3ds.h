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
    int hw_compare;                /* test: the software rasterizer draws too, shots add <name>_sw */
} N3dsTune;
extern N3dsTune n3ds_tune;
void n3ds_tune_load(const char *path);

void n3ds_log_init(void);
/* A line for log.txt without waiting for the SD card: queued, written by a thread of its own. */
void n3ds_logf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void n3ds_disc_stats(unsigned *miss, unsigned *seek);
void n3ds_fatal(void) __attribute__((noreturn));

void n3ds_video_init(void);
void n3ds_video_exit(void);
/* A Legacy scanout picture: packed RGB, w x h. */
void n3ds_video_present(const uint8_t *rgb, int w, int h, bool rgb24);

void n3ds_audio_init(void);
void n3ds_audio_exit(void);
void n3ds_audio_push(const int16_t *stereo, unsigned frames);

/* citro3d (gpu_c3d.c): false keeps the software rasterizer and the scanout. */
bool n3ds_gpu_init(void);
bool n3ds_gpu_active(void);
void *n3ds_gpu_take(void);                 /* while G waits: the recorded frame */
void n3ds_gpu_render(void *frame, float slider);
void n3ds_gpu_stats(double *ms, unsigned *frames, unsigned *cmds, unsigned *decoded);
void n3ds_gpu_shot(const char *path_left, const char *path_right, bool right);
void n3ds_gpu_dump_textures(const char *dir);

void n3ds_profile_reset(void);
void n3ds_profile_field(uint64_t g_ticks, uint64_t present_ticks, uint32_t phase, const void *cpu_profile);

/* Scripted input and screenshots for emulator runs (sdmc:/3ds/ship3out/test/script.txt). */
uint32_t n3ds_test_keys(void);
void n3ds_test_step(uint32_t field);
float n3ds_test_slider(float real);
bool n3ds_test_shot_due(char *name, int size);
void n3ds_test_gpu_shot(float slider, const uint8_t *sw_rgb, int sw_w, int sw_h);

#endif
