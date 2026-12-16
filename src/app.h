/* The game's screens: main menu, track/bike/rider choice, top tens,
 * options, races, bike builder and track editor. Portable C: the platform
 * code calls app_frame() once per frame. */
#ifndef APP_H
#define APP_H

#include "ui.h"
#include "game.h"
#include "storage.h"

typedef struct {
    /* in */
    int fps;
    int sound_ok;
    const char *debug; /* F1 timing line, or 0 */
    /* out */
    float rpm, load;
    int engine_on;
} AppIO;

/* Returns 0 if the game files can't be read. */
int app_init(void);
/* Draws one frame into buf; returns 0 when the player quits. */
int app_frame(unsigned char *buf, const UiInput *in, float dt, AppIO *io);

/* --- shared by the screens (app.c, builder.c, editor.c) */

enum { S_MENU, S_TRACKS, S_BIKES, S_RIDERS, S_TOPTEN, S_OPTIONS, S_RACE, S_BUILDER, S_EDITOR };

extern int cur_screen;
extern int app_robot; /* races are ridden by the robot (tests) */
extern int cur_track, cur_bike, cur_rider;

/* the bike and rider colours on screen */
void set_colours(float body_hue, float jersey_hue, float helmet_hue);
void race_start(const Track *t, const BikeSetup *b, int test_mode, int back);

/* A bike settling on flat ground, drawn in a box (bike builder, bike
 * choice, riders). */
typedef struct {
    BikeSim sim;
    Pose prev, cur;
    float accum;
} Preview;
void preview_reset(Preview *p, const BikeSetup *b, float drop, float rider_mass);
void preview_rebuild(Preview *p, const BikeSetup *b, float rider_mass);
void preview_update(Preview *p, float dt);
void preview_draw(Preview *p, const BikeSetup *b, int x, int y, int w, int h, int show_cog);

void builder_open(const BikeSetup *b);
void builder_frame(float dt);
void editor_open(const Track *t);
void editor_frame(float dt);

#endif
