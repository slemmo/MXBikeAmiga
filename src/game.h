/* One race on one track: input, fixed-step physics, camera and crash
 * handling (port of the parts of race.rs the tech demo needs). No Amiga
 * calls in here, so it also builds on the PC for tests. */
#ifndef GAME_H
#define GAME_H

#include "render.h"
#include "hud.h"

typedef struct {
    int gas, brake;            /* keys held */
    int lean_fwd, lean_back;   /* keys held */
    int shift_up, shift_down;  /* pressed this frame */
    int toggle_gearbox;        /* pressed this frame */
    int restart;               /* pressed this frame */
    int pause;                 /* pressed this frame */
    int mouse_y;               /* pointer, 0..SCR_H-1 */
} GameInput;

typedef struct {
    Track *track;
    BikeSetup setup;
    BikeSim sim;
    Pose prev, cur;
    View view;
    float accum;
    float time;
    float crash_timer;
    int mouse_mode;
    int last_mouse_y;
    float kb_throttle;
    float throttle, brake; /* what the rider asked for this frame */
    int paused;
    int started;           /* the clock runs once the bike crosses the line */
} Game;

void game_init(Game *g, Track *t);
void game_restart(Game *g);
/* Advance by dt seconds of real time. Returns the sim events that happened. */
unsigned game_update(Game *g, const GameInput *in, float dt);
void game_draw(Game *g, unsigned char *buf, HudInfo *hud);
/* What the engine sound should do: rpm and throttle load (0..1). */
void game_engine(const Game *g, float *rpm, float *load, int *on);

#endif
