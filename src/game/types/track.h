#ifndef TRACK_H
#define TRACK_H

#include <psyz/types.h>

typedef struct {
    s32 vx;
    s32 vy;
    s32 vz;
} TrackVector;

/* Only stored circuit vertices have a bounded range. Sums, differences
 * and derived gameplay positions retain full signed 32-bit components. */
#if defined(SHIP_PSX) || defined(SHIP_DS_PACKED)
#include "../../psx/include/psx_track_point.h"
typedef PsxTrackPoint TrackPoint;
#else
typedef TrackVector TrackPoint;
#endif

typedef struct {
    s16 vx;
    s16 vy;
    s16 vz;
} Normal;

typedef struct {
    s16 point[4];
    Normal normal;
    u8 texture_index; /* 99%: Selects the track texture; marker setup can replace it. */
    u8 flags;
    u8 tint_bytes[8]; /* 95%: Two four-byte color slots; RGB is the first three bytes of each. */
} TrackFace;

typedef struct Section {
    u32 visibility_stamp; /* 97%: Frame stamp with per-view bits for drawing. */
    struct Section *branch;
    struct Section *prev;
    struct Section *next;
    s32 pos[3];
    s16 *objects;
    u16 *visibility_lists[3]; /* 97%: Start pointers of the three visibility-list ranges. */
    s16 visibility_counts[3]; /* 97%: Counts of the three visibility-list ranges. */
    s16 object_count;
    s16 face;
    s16 face_count;
    s16 route;
    u8 flags;
    u8 overlap_bounds[4]; /* 97%: X/Z offsets and width/depth for the section object test. */
    s8 wave_mark; /* 97%: Deformation mark used while raising and restoring track sections. */
} Section;

typedef struct {
    s32 point_count;
    s32 face_count;
    s32 section_count;
    TrackPoint *points;
    TrackFace *faces;
    Section *sections;
    s32 retail_triangle_groups;
    s32 retail_visibility_words;
    u8 unknown_20[8];
} Circuit;

#endif
