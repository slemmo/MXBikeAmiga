/* Track model: a height field sampled at a fixed spacing (port of track.rs).
 * Looped tracks wrap around; open tracks clamp at the ends. */
#ifndef TRACK_H
#define TRACK_H

#include "vec2.h"

#define TRACK_MAX_SAMPLES 8192
#define TRACK_MIN_LENGTH 100.0f
#define TRACK_MAX_LENGTH 3000.0f

typedef struct {
    char name[64];
    char description[164];
    int laps;
    int allow_remount;
    int looped;
    float spacing;
    int n;
    float *heights;
} Track;

typedef struct {
    V2 normal;   /* unit normal out of the ground, toward the circle center */
    float depth; /* how far the circle overlaps the ground */
} Contact;

/* Parse a track from the JSON text the Win/Mac versions save. heights must
 * have room for TRACK_MAX_SAMPLES floats. Returns 0 on success. */
int track_parse_json(Track *t, const char *json, float *heights);

/* JSON text as the Win/Mac versions save it; returns its length, -1 if the
 * buffer is too small */
int track_to_json(const Track *t, char *buf, int size);
void track_flat(Track *t, const char *name, float length, float *heights);
/* blend the last blend_m meters so the end meets the start (looped only) */
void track_close_loop(Track *t, float blend_m);
/* heights must have room for TRACK_MAX_SAMPLES */
void track_set_length(Track *t, float meters);
/* file name for a name, as the Win/Mac versions make it ("My Track" -> my_track) */
void sanitize_name(const char *s, char *out, int size);
/* the key top-ten files are named by: name-<hash of the layout> */
void track_key(const Track *t, char *out, int size);
float track_finish_x(const Track *t);

float track_sample(const Track *t, int i);
V2 track_vertex(const Track *t, int i);
float track_length(const Track *t);
int track_laps(const Track *t);
float track_height(const Track *t, float x);
float track_slope_angle(const Track *t, float x);
/* Unit normal of the ground at x, same as (-sin a, cos a) of the slope angle. */
V2 track_slope_normal(const Track *t, float x);
float track_point_depth(const Track *t, V2 p);
int track_circle_contact(const Track *t, V2 c, float r, Contact *out);
float track_start_x(const Track *t);
int track_lap_at(const Track *t, float x);

#endif
