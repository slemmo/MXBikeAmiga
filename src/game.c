/* One race on one track (port of the parts of race.rs the demo needs). */
#include "game.h"
#include <string.h>

void game_init(Game *g, Track *t)
{
    memset(g, 0, sizeof(*g));
    g->track = t;
    bike_setup_default(&g->setup);
    g->mouse_mode = 1;
    game_restart(g);
}

void game_restart(Game *g)
{
    int auto_shift = g->sim.auto_shift || !g->started;
    sim_init(&g->sim, &g->setup, g->track, track_start_x(g->track), RIDER_MASS);
    if (!auto_shift)
        g->sim.auto_shift = 0;
    pose_from_sim(&g->cur, &g->sim);
    g->prev = g->cur;
    g->view.center = v2_add(g->sim.frame.pos, v2(4.0f, 1.0f));
    g->view.width = 16.0f;
    g->accum = 0.0f;
    g->time = 0.0f;
    g->crash_timer = 0.0f;
    g->kb_throttle = 0.0f;
    g->paused = 0;
    g->started = 0;
}

/* throttle and brake from the keyboard or the pointer (race.rs inputs()) */
static void read_controls(Game *g, const GameInput *in, float dt)
{
    int up = in->gas, down = in->brake;
    int dy = in->mouse_y - g->last_mouse_y;
    if (dy > 2 || dy < -2)
        g->mouse_mode = 1;
    g->last_mouse_y = in->mouse_y;
    g->sim.lean_input = (float)in->lean_fwd - (float)in->lean_back;
    if (up || down)
        g->mouse_mode = 0;
    if (g->mouse_mode) {
        /* top = full throttle, bottom = full brake */
        float fy = m_clampf((float)in->mouse_y / (float)SCR_H, 0.0f, 1.0f);
        g->throttle = m_clampf((0.58f - fy) / 0.48f, 0.0f, 1.0f);
        g->brake = m_clampf((fy - 0.68f) / 0.27f, 0.0f, 1.0f);
    } else {
        float target = up ? 1.0f : 0.0f;
        float rate = target > g->kb_throttle ? 3.0f : 8.0f;
        g->kb_throttle += m_clampf(target - g->kb_throttle, -rate * dt, rate * dt);
        g->throttle = g->kb_throttle;
        g->brake = down ? 1.0f : 0.0f;
    }
}

static void update_camera(Game *g, const Pose *pose, float dt)
{
    const BikeSim *s = &g->sim;
    V2 focus = pose->rider_off ? v2_scale(v2_add(pose->rider_pos, pose->pos), 0.5f) : pose->pos;
    float speed = v2_len(s->frame.vel);
    V2 target = v2_add(focus, v2(m_clampf(s->frame.vel.x, -10.0f, 40.0f) * 0.28f,
                                 0.8f + m_clampf(s->frame.vel.y, -10.0f, 10.0f) * 0.1f));
    float k = m_minf(dt * 4.0f, 1.0f);
    float w = m_clampf(16.0f + speed * 0.4f, 16.0f, 34.0f);
    g->view.center = v2_add(g->view.center, v2_scale(v2_sub(target, g->view.center), k));
    g->view.width += (w - g->view.width) * m_minf(dt * 1.5f, 1.0f);
}

unsigned game_update(Game *g, const GameInput *in, float dt)
{
    unsigned events = 0;
    int n = 0;
    Pose pose;
    if (dt > 0.1f)
        dt = 0.1f;
    if (in->restart) {
        game_restart(g);
        return 0;
    }
    if (in->pause)
        g->paused = !g->paused;
    if (in->toggle_gearbox)
        g->sim.auto_shift = !g->sim.auto_shift;
    if (!g->sim.auto_shift) {
        if (in->shift_up)
            sim_shift_up(&g->sim);
        if (in->shift_down)
            sim_shift_down(&g->sim);
    }
    read_controls(g, in, dt);
    if (g->paused)
        return 0;

    g->sim.throttle = g->throttle;
    g->sim.brake = g->brake;
    g->accum += dt;
    while (g->accum >= TICK && n < 24) {
        g->prev = g->cur;
        g->sim.throttle = g->throttle;
        g->sim.brake = g->brake;
        sim_tick(&g->sim, g->track);
        pose_from_sim(&g->cur, &g->sim);
        g->accum -= TICK;
        n++;
    }
    if (n == 24)
        g->accum = 0.0f;
    events = g->sim.events;
    g->sim.events = 0;

    if (!g->started && g->sim.frame.pos.x >= 0.0f)
        g->started = 1;
    if (g->started)
        g->time += (float)n * TICK;

    if (g->sim.crashed) {
        g->crash_timer += dt;
        if (g->track->allow_remount && g->crash_timer > 1.8f) {
            sim_remount(&g->sim, g->track);
            pose_from_sim(&g->cur, &g->sim);
            g->prev = g->cur;
            g->crash_timer = 0.0f;
        }
    }
    pose_lerp(&pose, &g->prev, &g->cur, g->accum / TICK);
    update_camera(g, &pose, dt);
    return events;
}

void game_draw(Game *g, unsigned char *buf, HudInfo *hud)
{
    Pose pose;
    float x = g->sim.frame.pos.x;
    pose_lerp(&pose, &g->prev, &g->cur, g->accum / TICK);
    render_backdrop(buf, &g->view);
    render_terrain(buf, g->track, &g->view);
    render_markers(buf, g->track, &g->view);
    render_bike(buf, &g->view, &pose, &g->setup);

    hud->time = g->time;
    hud->laps = track_laps(g->track);
    hud->lap = track_lap_at(g->track, x);
    if (hud->lap > hud->laps)
        hud->lap = hud->laps;
    hud->speed_kmh = sim_speed_kmh(&g->sim);
    hud->gear = g->sim.gear;
    hud->auto_shift = g->sim.auto_shift;
    hud->rpm = g->sim.rpm;
    hud->throttle = g->throttle;
    hud->brake = g->brake;
    hud->crashed = g->sim.crashed;
    hud->track_name = g->track->name;
    hud->bike_name = g->setup.name;
    hud_draw_chunky(buf, hud);
}

void game_engine(const Game *g, float *rpm, float *load, int *on)
{
    *rpm = g->sim.crashed ? 1500.0f : g->sim.rpm;
    *load = g->sim.crashed ? 0.0f : g->sim.throttle;
    *on = !g->paused && g->sim.engine_on;
}
