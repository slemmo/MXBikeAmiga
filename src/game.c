/* One race on one track (port of race.rs). */
#include "game.h"
#include <stdio.h>
#include <string.h>

void fmt_time(char *out, float t)
{
    int m, s, cs;
    if (t < 0.0f)
        t = 0.0f;
    m = (int)(t / 60.0f);
    t -= (float)m * 60.0f;
    s = (int)t;
    cs = (int)((t - (float)s) * 100.0f);
    sprintf(out, "%d:%02d.%02d", m, s, cs);
}

void game_init(Game *g, const Track *t, const BikeSetup *setup, float rider_mass, int auto_shift,
               int modern, int test_mode)
{
    memset(g, 0, sizeof(*g));
    g->track = t;
    g->setup = *setup;
    g->rider_mass = rider_mass;
    g->start_auto_shift = auto_shift;
    g->modern = modern;
    g->test_mode = test_mode;
    g->mouse_mode = 1;
    game_restart(g);
}

void game_restart(Game *g)
{
    sim_init(&g->sim, &g->setup, g->track, track_start_x(g->track), g->rider_mass);
    g->sim.auto_shift = g->start_auto_shift;
    g->sim.modern = g->modern;
    g->sim.gear = 0;
    g->sim.hold_neutral = 1;
    pose_from_sim(&g->cur, &g->sim);
    g->prev = g->cur;
    g->view.center = v2_add(g->sim.frame.pos, v2(4.0f, 1.0f));
    g->view.width = 16.0f;
    g->accum = 0.0f;
    g->time = 0.0f;
    g->crash_timer = 0.0f;
    g->kb_throttle = 0.0f;
    g->paused = 0;
    g->phase = PH_COUNTDOWN;
    g->countdown = 3.0f;
    g->laps_done = 0;
    g->flash_t = 0.0f;
    g->just_finished = 0;
}

/* throttle and brake from the keyboard or the pointer (race.rs read_input) */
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

static int step_sim(Game *g, float dt)
{
    int n = 0;
    g->accum += dt;
    while (g->accum >= TICK && n < 24) {
        g->prev = g->cur;
        sim_tick(&g->sim, g->track);
        pose_from_sim(&g->cur, &g->sim);
        g->accum -= TICK;
        n++;
    }
    if (n == 24)
        g->accum = 0.0f;
    return n;
}

static void say(Game *g, const char *s, float t)
{
    strncpy(g->flash, s, sizeof(g->flash) - 1);
    g->flash[sizeof(g->flash) - 1] = 0;
    g->flash_t = t;
}

static void after_ticks(Game *g, float dt)
{
    float x = g->sim.frame.pos.x;
    int lap = track_lap_at(g->track, x);
    while (g->laps_done + 1 < lap) {
        char s[40], tm[16];
        g->laps_done++;
        fmt_time(tm, g->time);
        sprintf(s, "Lap %d  %s", g->laps_done + 1, tm);
        say(g, s, 2.0f);
    }
    if (g->sim.crashed) {
        g->crash_timer += dt;
        if (g->track->allow_remount) {
            if (g->crash_timer > 1.8f) {
                sim_remount(&g->sim, g->track);
                if (!g->sim.auto_shift)
                    g->sim.gear = 0;
                pose_from_sim(&g->cur, &g->sim);
                g->prev = g->cur;
                g->crash_timer = 0.0f;
            }
        } else if (g->crash_timer > 1.5f) {
            g->phase = PH_DNF;
        }
        return;
    }
    if (x >= track_finish_x(g->track)) {
        g->phase = PH_FINISHED;
        g->finish_time = g->time;
        g->just_finished = 1;
    }
}

unsigned game_update(Game *g, const GameInput *in, float dt)
{
    unsigned events;
    Pose pose;
    if (dt > 0.1f)
        dt = 0.1f;
    g->just_finished = 0;
    if (g->flash_t > 0.0f)
        g->flash_t -= dt;
    if (in->toggle_gearbox) {
        g->sim.auto_shift = !g->sim.auto_shift;
        say(g, g->sim.auto_shift ? "Automatic gearbox" : "Manual: E up, Q down", 2.0f);
    }
    read_controls(g, in, dt);
    if (g->robot) {
        autopilot(&g->sim, g->track, 0.8f, &g->throttle, &g->brake);
        g->sim.lean_input = autopilot_lean(&g->sim, g->track);
    }
    if (g->paused)
        return 0;
    if (!g->sim.auto_shift && g->phase == PH_RUNNING) {
        if (in->shift_up)
            sim_shift_up(&g->sim);
        if (in->shift_down)
            sim_shift_down(&g->sim);
    }
    switch (g->phase) {
    case PH_COUNTDOWN:
        g->sim.throttle = g->throttle;
        g->sim.brake = 1.0f;
        step_sim(g, dt);
        g->countdown -= dt;
        if (g->countdown <= 0.0f) {
            g->phase = PH_RUNNING;
            g->sim.hold_neutral = 0;
            g->sim.gear = g->sim.auto_shift ? 1 : 0;
            if (!g->sim.auto_shift)
                say(g, "Neutral: press E for 1st gear", 2.5f);
        }
        break;
    case PH_RUNNING:
        g->sim.throttle = g->throttle;
        g->sim.brake = g->brake;
        g->time += (float)step_sim(g, dt) * TICK;
        after_ticks(g, dt);
        break;
    default:
        /* coast to a stop behind the line */
        g->sim.throttle = 0.0f;
        g->sim.brake = 0.6f;
        step_sim(g, dt);
        break;
    }
    events = g->sim.events;
    g->sim.events = 0;
    pose_lerp(&pose, &g->prev, &g->cur, g->accum / TICK);
    update_camera(g, &pose, dt);
    return events;
}

void game_draw(Game *g, unsigned char *buf, HudInfo *hud)
{
    Pose pose;
    float x = g->sim.frame.pos.x;
    pose_lerp(&pose, &g->prev, &g->cur, g->accum / TICK);
    render_world(buf, g->track, &g->view);
    render_markers(buf, g->track, &g->view);
    render_bike(buf, &g->view, &pose, &g->setup);

    hud->time = g->phase == PH_COUNTDOWN ? 0.0f : g->time;
    hud->laps = track_laps(g->track);
    hud->lap = track_lap_at(g->track, x);
    hud->speed_kmh = sim_speed_kmh(&g->sim);
    hud->gear = g->sim.gear;
    hud->auto_shift = g->sim.auto_shift;
    hud->rpm = g->sim.rpm;
    hud->throttle = g->throttle;
    hud->brake = g->brake;
    hud->crashed = g->sim.crashed && g->phase == PH_RUNNING;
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
