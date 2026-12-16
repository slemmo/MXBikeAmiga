/* Software renderer: draws the world into an 8-bit chunky buffer (one byte
 * per pixel, a palette index), which c2p.c then converts to Amiga
 * bitplanes. Port of render.rs, drawn at 320x256. */
#ifndef RENDER_H
#define RENDER_H

#include "physics.h"

#define SCR_W 320
#define SCR_H 256

/* palette indices */
enum {
    C_SKY = 0, /* 32 sky bands: 0..31 */
    C_HILL1 = 32,
    C_HILL2,
    C_HILL3,
    C_SUN,
    C_DIRT_TOP,
    C_DIRT,
    C_DIRT_DEEP,
    C_EDGE,
    C_PEBBLE,
    C_PEBBLE_DEEP,
    C_TIRE,
    C_RIM,
    C_INNER,
    C_METAL,
    C_CHROME,
    C_BODY,
    C_DARK,
    C_ACCENT,
    C_PLATE,
    C_JERSEY,
    C_PANTS,
    C_BOOT,
    C_HELMET,
    C_WHITE,
    C_VISOR,
    C_POST,
    C_TEAL,
    C_PANEL,
    C_PANEL_EDGE,
    C_TEXT,
    C_TEXT_DIM,
    C_GREEN,
    C_GAUGE_BG,
    C_RED,
    C_ORANGE,
    C_BG,
    C_BUTTON,
    C_BUTTON_HOT,
    C_ACCENT_DIM,
    C_GRID,
    C_FIELD,
    C_COUNT
};

/* the screen has 7 bitplanes */
_Static_assert(C_COUNT <= 128, "palette must fit in 7 bitplanes");

/* 0xRRGGBB for every palette index up to C_COUNT, with the bike's and the
 * rider's colours (hues 0..1) */
void render_palette(unsigned long *rgb, float body_hue, float jersey_hue, float helmet_hue);
unsigned long hsl_rgb(float h, float s, float l);

typedef struct {
    V2 center; /* world point at the middle of the screen */
    float width; /* visible width in meters */
} View;

/* What to draw for the bike: the physics state blended between two ticks. */
typedef struct {
    V2 pos;
    float angle;
    V2 wheels[2];
    float wheel_angle[2];
    float radii[2];
    int rider_on;
    int rider_off;
    V2 rider_pos;
    float rider_angle;
    float lean;
} Pose;

void pose_from_sim(Pose *p, const BikeSim *s);
void pose_lerp(Pose *out, const Pose *a, const Pose *b, float t);

/* sky, sun, hills and dirt in one pass */
void render_world(unsigned char *buf, const Track *t, const View *v);
void render_markers(unsigned char *buf, const Track *t, const View *v);
void render_bike(unsigned char *buf, const View *v, const Pose *p, const BikeSetup *setup);

/* simple 2D fills in screen pixels, used by the HUD too */
void fill_rect(unsigned char *buf, int x, int y, int w, int h, int c);
void draw_line(unsigned char *buf, float x0, float y0, float x1, float y1, float w, int c);
V2 view_to_screen(const View *v, V2 w);
V2 view_to_world(const View *v, float sx, float sy);

#endif
