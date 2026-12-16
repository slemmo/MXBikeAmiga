/* Track model: a height field sampled at a fixed spacing (port of track.rs).
 * Looped tracks wrap around; open tracks clamp at the ends. */
#ifndef TRACK_H
#define TRACK_H

#include "vec2.h"

#define TRACK_MAX_SAMPLES 8192

typedef struct {
    char name[64];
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
