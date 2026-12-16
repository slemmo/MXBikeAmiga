/* One race on one track: countdown, input, fixed-step physics, laps,
 * crashes, finish and camera (port of race.rs). No Amiga calls in here, so
 * it also builds on the PC for tests. Saving times is up to the caller. */
#ifndef GAME_H
#define GAME_H

#include "render.h"
#include "hud.h"

typedef struct {
    int lean_fwd, lean_back;   /* keys held */
    int zoom_in, zoom_out;     /* keys held */
    int shift_up, shift_down;  /* pressed this frame */
    int toggle_gearbox;        /* pressed this frame */
    int mouse_y;               /* pointer, 0..SCR_H-1 */
} GameInput;

enum { PH_COUNTDOWN, PH_RUNNING, PH_FINISHED, PH_DNF };

typedef struct {
    const Track *track;
    BikeSetup setup;
    BikeSim sim;
    Pose prev, cur;
    View view;
    float accum;
    float time;
    float crash_timer;
    int mouse_mode;
    int last_mouse_y;
    float zoom;  /* camera zoom, 1 = normal, bigger = closer; kept on restart */
    float throttle, brake; /* what the rider asked for this frame */
    int paused;
    int phase;
    float countdown;
    float rider_mass;
    int modern, start_auto_shift;
    int test_mode;
    int laps_done;
    char flash[40];
    float flash_t;
    int just_finished; /* set on the frame the bike crosses the finish line */
    float finish_time;
    int robot; /* the riding robot rides (tests) */
} Game;

void game_init(Game *g, const Track *t, const BikeSetup *setup, float rider_mass, int auto_shift,
               int modern, int test_mode);
void game_restart(Game *g);
/* Advance by dt seconds of real time. Returns the sim events that happened. */
unsigned game_update(Game *g, const GameInput *in, float dt);
void game_draw(Game *g, unsigned char *buf, HudInfo *hud);
/* What the engine sound should do: rpm and throttle load (0..1). */
void game_engine(const Game *g, float *rpm, float *load, int *on);
void fmt_time(char *out, float t);

#endif
