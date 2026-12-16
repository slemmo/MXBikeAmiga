/* Bike physics: a port of physics.rs from the Win/Mac versions. The math
 * follows the Rust code step for step so both versions ride the same. */
#include "physics.h"
#include <string.h>

#define CLASSIC_MU 1.15f
#define MODERN_GRIP_SCALE 1.5f
#define LEAN_SHIFT 0.22f
#define LEAN_RATE 5.0f
#define TIRE_K 110000.0f
#define TIRE_C 900.0f
#define BODY_K 60000.0f
#define BODY_C 2500.0f
#define BODY_MU 0.6f
#define ITERATIONS 8
#define BAUMGARTE 0.15f

/* Dirt with a knobby tire (grip.rs) */
#define MU_PEAK 1.2f
#define SLIP_PEAK 0.15f
#define MU_SLIDE 0.65f
#define FALLOFF 0.3f
#define SLIP_SPEED_FLOOR 1.5f

static const V2 RIDER_HIP = {-0.24f, 0.34f};
static const V2 RIDER_SHOULDER = {0.02f, 0.80f};
static const V2 RIDER_HEAD = {0.12f, 1.00f};

void bike_setup_default(BikeSetup *s)
{
    static const float gears[6] = {3.8f, 5.4f, 7.2f, 9.0f, 10.8f, 12.6f};
    memset(s, 0, sizeof(*s));
    strcpy(s->name, "Trailblazer 250");
    s->power_hp = 42.0f;
    s->brake = 520.0f;
    s->frame_mass = 95.0f;
    s->front_wheel_mass = 7.0f;
    s->rear_wheel_mass = 9.0f;
    s->front_radius = 0.34f;
    s->rear_radius = 0.33f;
    s->front_distance = 0.72f;
    s->rear_distance = 0.70f;
    s->front_height = 0.10f;
    s->rear_height = 0.12f;
    s->rake_deg = 24.0f;
    s->front_travel = 0.28f;
    s->rear_travel = 0.30f;
    s->front_spring = 11000.0f;
    s->rear_spring = 13000.0f;
    s->front_compression = 900.0f;
    s->rear_compression = 1100.0f;
    s->front_rebound = 1300.0f;
    s->rear_rebound = 1500.0f;
    s->num_gears = 6;
    memcpy(s->gears, gears, sizeof(gears));
    s->color_hue = 0.07f;
    strcpy(s->engine_sound, "two_stroke_250");
}

static float grip_mu(float slip_ratio)
{
    float s = m_absf(slip_ratio);
    if (s <= SLIP_PEAK)
        return MU_PEAK;
    return MU_SLIDE + (MU_PEAK - MU_SLIDE) * m_expf(-(s - SLIP_PEAK) / FALLOFF);
}

static float grip_slip_ratio(float slip, float ground, float surface)
{
    float base = m_maxf(m_maxf(m_absf(ground), m_absf(surface)), SLIP_SPEED_FLOOR);
    return m_minf(m_absf(slip) / base, 1.0f);
}

void rider_points(float lean, V2 *hip, V2 *shoulder, V2 *head)
{
    /* forward tucks the chest over the bars; back pulls the body over the
     * rear fender */
    float fwd = m_maxf(lean, 0.0f);
    float back = m_maxf(-lean, 0.0f);
    *hip = v2(RIDER_HIP.x + lean * 0.10f, RIDER_HIP.y - 0.03f * fwd - 0.02f * back);
    *shoulder = v2(RIDER_SHOULDER.x + lean * 0.22f, RIDER_SHOULDER.y - 0.10f * fwd - 0.05f * back);
    *head = v2(RIDER_HEAD.x + lean * 0.25f, RIDER_HEAD.y - 0.12f * fwd - 0.06f * back);
}

static float torque_shape(float rpm)
{
    float x = (rpm - 7200.0f) / 6500.0f;
    return m_maxf(1.0f - 0.55f * x * x, 0.3f);
}

static Wheel make_wheel(const BikeSetup *s, int front)
{
    Wheel w;
    float rake = s->rake_deg * (M_PIF / 180.0f);
    memset(&w, 0, sizeof(w));
    if (front) {
        w.mass = s->front_wheel_mass;
        w.radius = s->front_radius;
        w.anchor = v2(s->front_distance, -s->front_height);
        w.axis = v2(m_sinf(rake), -m_cosf(rake));
        w.travel = s->front_travel;
        w.spring = s->front_spring;
        w.compression_damping = s->front_compression;
        w.rebound_damping = s->front_rebound;
    } else {
        w.mass = s->rear_wheel_mass;
        w.radius = s->rear_radius;
        w.anchor = v2(-s->rear_distance, -s->rear_height);
        w.axis = v2(0.0f, -1.0f);
        w.travel = s->rear_travel;
        w.spring = s->rear_spring;
        w.compression_damping = s->rear_compression;
        w.rebound_damping = s->rear_rebound;
    }
    w.inertia = 0.75f * w.mass * w.radius * w.radius;
    return w;
}

void sim_init(BikeSim *s, const BikeSetup *setup, const Track *t, float x, float rider_mass)
{
    float mass, wb;
    memset(s, 0, sizeof(*s));
    s->setup = *setup;
    rider_mass = m_clampf(rider_mass, 30.0f, 200.0f);
    mass = setup->frame_mass + rider_mass;
    wb = 0.5f * (setup->front_distance + setup->rear_distance);
    s->frame.mass = mass;
    s->frame.inertia =
        mass * (0.11f + 0.32f * wb * wb + 0.15f * (setup->front_height + setup->rear_height));
    s->wheels[0] = make_wheel(setup, 1);
    s->wheels[1] = make_wheel(setup, 0);
    s->gear = 1;
    s->auto_shift = 1;
    s->engine_on = 1;
    s->rpm = IDLE_RPM;
    s->modern = 1;
    s->rider_mass = rider_mass;
    s->peak_torque = setup->power_hp * 745.7f /
                     (torque_shape(PEAK_POWER_RPM) * PEAK_POWER_RPM * 2.0f * M_PIF / 60.0f);
    s->free_rpm = IDLE_RPM;
    sim_place(s, t, x);
}

void sim_place(BikeSim *s, const Track *t, float x)
{
    float angle = track_slope_angle(t, x);
    float lift = -3.0e38f;
    int i, k;
    s->frame.angle = angle;
    s->frame.vel = v2(0, 0);
    s->frame.omega = 0.0f;
    s->frame.pos = v2(x, 0.0f);
    for (i = 0; i < 2; i++) {
        Wheel *w = &s->wheels[i];
        V2 local = v2_add(w->anchor, v2_scale(w->axis, w->travel));
        V2 p = v2_add(v2_rot(local, angle), v2(x, 0.0f));
        lift = m_maxf(lift, track_height(t, p.x) + w->radius - p.y);
        for (k = -4; k <= 4; k++) {
            float dx = (float)k * w->radius / 4.0f;
            float dy = m_sqrtf(m_maxf(w->radius * w->radius - dx * dx, 0.0f));
            lift = m_maxf(lift, track_height(t, p.x + dx) + dy - p.y);
        }
    }
    s->frame.pos.y = lift + 0.02f;
    for (i = 0; i < 2; i++) {
        Wheel *w = &s->wheels[i];
        w->pos = v2_add(s->frame.pos,
                        v2_rot(v2_add(w->anchor, v2_scale(w->axis, w->travel)), angle));
        w->vel = v2(0, 0);
        w->spin = 0.0f;
        w->contact = 0;
        w->slip = 0.0f;
        w->slip_ratio = 0.0f;
    }
    s->crashed = 0;
    s->rider_off = 0;
    s->lean = 0.0f;
    s->airtime = 0.0f;
    s->gear = s->auto_shift ? 1 : (s->gear < 1 ? s->gear : 1);
}

float sim_speed_kmh(const BikeSim *s) { return v2_len(s->frame.vel) * 3.6f; }

void sim_shift_up(BikeSim *s)
{
    if (s->gear < s->setup.num_gears) {
        s->gear++;
        s->shift_timer = 0.12f;
        s->since_shift = 0.0f;
        s->events |= EV_SHIFT;
    }
}

void sim_shift_down(BikeSim *s)
{
    if (s->gear > 0) {
        s->gear--;
        s->shift_timer = 0.12f;
        s->since_shift = 0.0f;
        s->events |= EV_SHIFT;
    }
}

/* engine-to-wheel ratio for a gear (1-based) */
static float ratio(const BikeSim *s, int gear)
{
    float kmh = s->setup.gears[gear - 1];
    return (2.0f * M_PIF / 60.0f) * 1000.0f * 3.6f * s->wheels[1].radius / kmh;
}

float sim_wheelspin(const BikeSim *s)
{
    const Wheel *w = &s->wheels[1];
    return (s->modern && w->contact) ? m_maxf(w->slip, 0.0f) : 0.0f;
}

int sim_airborne(const BikeSim *s) { return !s->wheels[0].contact && !s->wheels[1].contact; }

static float rear_rel_spin(const BikeSim *s) { return -(s->wheels[1].spin - s->frame.omega); }

static void update_engine_rpm(BikeSim *s)
{
    float target_free = IDLE_RPM + s->throttle * (REDLINE_RPM - IDLE_RPM);
    float rpm;
    s->free_rpm += (target_free - s->free_rpm) * m_minf(TICK * 6.0f, 1.0f);
    if (!s->engine_on) {
        rpm = 0.0f;
    } else if (s->gear == 0 || s->crashed) {
        rpm = s->free_rpm;
    } else {
        float wheel_rpm = m_maxf(rear_rel_spin(s), 0.0f) * ratio(s, s->gear) * 60.0f / (2.0f * M_PIF);
        float clutch = IDLE_RPM + (LAUNCH_RPM - IDLE_RPM) * s->throttle;
        rpm = m_maxf(wheel_rpm, clutch);
    }
    rpm = m_minf(rpm, REDLINE_RPM * 1.04f);
    s->rpm += (rpm - s->rpm) * m_minf(TICK * 20.0f, 1.0f);
}

static float ground_rpm(const BikeSim *s, int gear)
{
    float sn, cs, v;
    m_sincos(s->frame.angle, &sn, &cs);
    v = m_maxf(s->frame.vel.x * cs + s->frame.vel.y * sn, 0.0f);
    return v / s->wheels[1].radius * ratio(s, gear) * 60.0f / (2.0f * M_PIF);
}

static void auto_shift_logic(BikeSim *s)
{
    int on_ground;
    if (s->gear == 0) {
        if (!s->hold_neutral)
            s->gear = 1;
        return;
    }
    if (s->shift_timer > 0.0f || s->since_shift < 0.5f)
        return;
    on_ground = s->wheels[1].contact;
    if (on_ground && s->gear < s->setup.num_gears &&
        ground_rpm(s, s->gear) > REDLINE_RPM * 0.92f)
        sim_shift_up(s);
    else if (s->gear > 1 && ground_rpm(s, s->gear - 1) < REDLINE_RPM * 0.68f)
        sim_shift_down(s);
}

static void substep(BikeSim *s, const Track *t, float h)
{
    const V2 g = {0.0f, -GRAVITY};
    V2 fpos = s->frame.pos;
    float fs, fc;
    V2 f_force = v2_scale(g, s->frame.mass);
    float f_torque = 0.0f;
    float normal_force[2] = {0, 0};
    V2 tangent[2] = {{0, 0}, {0, 0}};
    float mu[2] = {0, 0};
    V2 body_points[6];
    int nbody, i, it;
    V2 hip, rider_shoulder, rider_head;
    float rear_brake_limit, front_brake_limit;
    float acc_fric[2] = {0, 0}, acc_brake[2] = {0, 0}, acc_lim[2] = {0, 0};
    float brake_lim[2];
    V2 geo_a[2], geo_d[2];
    float geo_s[2];
    V2 v;

    m_sincos(s->frame.angle, &fs, &fc);

    /* --- suspension springs/dampers and tire normal forces */
    for (i = 0; i < 2; i++) {
        V2 fv = s->frame.vel;
        float fw = s->frame.omega;
        Wheel *w = &s->wheels[i];
        V2 a_w = v2_add(fpos, v2_rot_sc(w->anchor, fs, fc));
        V2 d_w = v2_rot_sc(w->axis, fs, fc);
        V2 r_a = v2_sub(a_w, fpos);
        float sp = v2_dot(v2_sub(w->pos, a_w), d_w);
        V2 v_a = v2_add(fv, v2_wxr(fw, r_a));
        float vs = v2_dot(v2_sub(w->vel, v_a), d_w);
        float c = vs < 0.0f ? w->compression_damping : w->rebound_damping;
        float force = w->spring * (w->travel - sp) - c * vs;
        V2 fvec = v2_scale(d_w, force);
        V2 w_force = v2_add(v2_scale(g, w->mass), fvec);
        Contact ct;
        f_force = v2_sub(f_force, fvec);
        f_torque += v2_cross(r_a, v2_neg(fvec));
        w->compression = m_clampf(1.0f - sp / w->travel, 0.0f, 1.0f);

        w->contact = 0;
        if (track_circle_contact(t, w->pos, w->radius, &ct)) {
            float vn = v2_dot(w->vel, ct.normal);
            float n = m_maxf(TIRE_K * ct.depth - TIRE_C * vn, 0.0f);
            if (n > 0.0f) {
                V2 tg = v2(ct.normal.y, -ct.normal.x);
                float ground, surface;
                w_force = v2_add(w_force, v2_scale(ct.normal, n));
                normal_force[i] = n;
                tangent[i] = tg;
                w->contact = 1;
                w->contact_normal = ct.normal;
                ground = v2_dot(w->vel, tg);
                surface = -w->spin * w->radius;
                w->slip = surface - ground;
                w->slip_ratio = grip_slip_ratio(w->slip, ground, surface);
                mu[i] = s->modern ? grip_mu(w->slip_ratio) * MODERN_GRIP_SCALE : CLASSIC_MU;
            }
        }
        if (!w->contact) {
            w->slip = 0.0f;
            w->slip_ratio = 0.0f;
        }
        w->spin -= w->spin * 0.02f * h;
        w->vel = v2_add(w->vel, v2_scale(w_force, h / w->mass));
    }

    /* --- frame body points touching the ground (skid plate, fenders, rider) */
    body_points[0] = v2(0.05f, -0.26f);
    body_points[1] = v2(-s->setup.rear_distance - 0.12f, 0.18f);
    body_points[2] = v2(s->setup.front_distance * 0.85f, 0.45f);
    body_points[3] = v2(-0.6f * s->setup.rear_distance, 0.28f);
    nbody = 4;
    if (s->crashed) {
        body_points[4] = v2_scale(RIDER_SHOULDER, 0.6f);
        body_points[5] = RIDER_HIP;
        nbody = 6;
    }
    rider_points(s->lean, &hip, &rider_shoulder, &rider_head);
    for (i = 0; i < nbody; i++) {
        V2 r = v2_rot_sc(body_points[i], fs, fc);
        V2 p = v2_add(fpos, r);
        float depth = track_point_depth(t, p);
        if (depth > 0.0f) {
            V2 n = track_slope_normal(t, p.x);
            V2 tg = v2(n.y, -n.x);
            V2 vv = v2_add(s->frame.vel, v2_wxr(s->frame.omega, r));
            float vn = v2_dot(vv, n);
            float fn_ = m_maxf(BODY_K * depth - BODY_C * vn, 0.0f);
            float vt = v2_dot(vv, tg);
            float ft = m_clampf(-vt * 4000.0f, -BODY_MU * fn_, BODY_MU * fn_);
            V2 force = v2_add(v2_scale(n, fn_), v2_scale(tg, ft));
            f_force = v2_add(f_force, force);
            f_torque += v2_cross(r, force);
        }
    }

    /* --- crash check: rider's head or shoulders hit the ground */
    if (!s->crashed) {
        V2 head = v2_add(fpos, v2_rot_sc(rider_head, fs, fc));
        V2 shoulder = v2_add(fpos, v2_rot_sc(rider_shoulder, fs, fc));
        if (track_point_depth(t, head) > -HEAD_RADIUS || track_point_depth(t, shoulder) > 0.0f)
            sim_crash(s);
    }

    /* --- rider lean shifts weight between the wheels / tips the bike */
    if (s->lean != 0.0f && !s->crashed) {
        V2 shift = v2_rot_sc(v2(s->lean * LEAN_SHIFT, 0.0f), fs, fc);
        f_torque += v2_cross(shift, v2_scale(g, s->rider_mass));
    }

    /* --- aerodynamic drag */
    v = s->frame.vel;
    f_force = v2_sub(f_force, v2_scale(v, v2_len(v) * 0.38f));

    /* --- engine drive torque on the rear wheel, reaction on the frame */
    rear_brake_limit = s->brake * s->setup.brake * 0.45f;
    front_brake_limit = s->brake * s->setup.brake * 0.55f;
    if (s->engine_on && s->gear > 0 && !s->crashed && s->shift_timer <= 0.0f) {
        float n = ratio(s, s->gear);
        float rel = rear_rel_spin(s);
        float wheel_rpm = m_maxf(rel, 0.0f) * n * 60.0f / (2.0f * M_PIF);
        float clutch = IDLE_RPM + (LAUNCH_RPM - IDLE_RPM) * s->throttle;
        float eff = m_maxf(wheel_rpm, clutch);
        if (wheel_rpm < REDLINE_RPM && s->throttle > 0.0f) {
            float tau = s->throttle * torque_shape(eff) * s->peak_torque * n * 0.92f;
            s->wheels[1].spin -= tau / s->wheels[1].inertia * h;
            f_torque += tau;
        }
        if (s->throttle < 0.2f && wheel_rpm > IDLE_RPM * 1.2f) {
            float eb = 0.22f * s->peak_torque * n * (wheel_rpm / REDLINE_RPM) *
                       (1.0f - s->throttle / 0.2f);
            rear_brake_limit += eb;
        }
    }

    s->frame.vel = v2_add(s->frame.vel, v2_scale(f_force, h / s->frame.mass));
    s->frame.omega += f_torque / s->frame.inertia * h;

    /* --- impulse solver: friction, brakes, suspension constraints */
    brake_lim[0] = front_brake_limit * h;
    brake_lim[1] = rear_brake_limit * h;
    for (i = 0; i < 2; i++) {
        Wheel *w = &s->wheels[i];
        geo_a[i] = v2_add(fpos, v2_rot_sc(w->anchor, fs, fc));
        geo_d[i] = v2_rot_sc(w->axis, fs, fc);
        geo_s[i] = v2_dot(v2_sub(w->pos, geo_a[i]), geo_d[i]);
    }
    for (it = 0; it < ITERATIONS; it++) {
        for (i = 0; i < 2; i++) {
            V2 a_w = geo_a[i], d_w = geo_d[i];
            float sp = geo_s[i];
            float fm = s->frame.mass;
            float fi = s->frame.inertia;
            Wheel *w = &s->wheels[i];
            V2 n, r, vrel_v;
            float c, rn, k, vrel, lam, rd, nw;
            /* brake: resist wheel spin relative to frame */
            {
                float rel = w->spin - s->frame.omega;
                k = 1.0f / (1.0f / w->inertia + 1.0f / fi);
                lam = -rel * k;
                nw = m_clampf(acc_brake[i] + lam, -brake_lim[i], brake_lim[i]);
                lam = nw - acc_brake[i];
                acc_brake[i] = nw;
                w->spin += lam / w->inertia;
                s->frame.omega -= lam / fi;
            }
            /* tire friction */
            if (normal_force[i] > 0.0f) {
                V2 tg = tangent[i];
                float vs = v2_dot(w->vel, tg) + w->spin * w->radius;
                float lim = mu[i] * normal_force[i] * h;
                k = 1.0f / (1.0f / w->mass + w->radius * w->radius / w->inertia);
                lam = -vs * k;
                nw = m_clampf(acc_fric[i] + lam, -lim, lim);
                lam = nw - acc_fric[i];
                acc_fric[i] = nw;
                w->vel = v2_add(w->vel, v2_scale(tg, lam / w->mass));
                w->spin += lam * w->radius / w->inertia;
            }
            /* keep wheel on its suspension axis */
            n = v2(-d_w.y, d_w.x);
            r = v2_sub(w->pos, fpos);
            c = v2_dot(v2_sub(w->pos, a_w), n);
            rn = v2_cross(r, n);
            k = 1.0f / w->mass + 1.0f / fm + rn * rn / fi;
            vrel_v = v2_sub(w->vel, v2_add(s->frame.vel, v2_wxr(s->frame.omega, r)));
            vrel = v2_dot(vrel_v, n);
            lam = -(vrel + BAUMGARTE * c / h) / k;
            w->vel = v2_add(w->vel, v2_scale(n, lam / w->mass));
            s->frame.vel = v2_sub(s->frame.vel, v2_scale(n, lam / fm));
            s->frame.omega -= rn * lam / fi;
            /* travel limits */
            rd = v2_cross(r, d_w);
            k = 1.0f / w->mass + 1.0f / fm + rd * rd / fi;
            vrel_v = v2_sub(w->vel, v2_add(s->frame.vel, v2_wxr(s->frame.omega, r)));
            vrel = v2_dot(vrel_v, d_w);
            if (sp < 0.0f) {
                /* bottomed out: wheel may only move away (+d) */
                if (vrel < -1.2f && s->clank_cooldown <= 0.0f) {
                    s->events |= EV_CLANK;
                    s->clank_cooldown = 0.35f;
                }
                lam = -(vrel + BAUMGARTE * sp / h) / k;
                nw = m_maxf(acc_lim[i] + lam, 0.0f);
                lam = nw - acc_lim[i];
                acc_lim[i] = nw;
                w->vel = v2_add(w->vel, v2_scale(d_w, lam / w->mass));
                s->frame.vel = v2_sub(s->frame.vel, v2_scale(d_w, lam / fm));
                s->frame.omega -= rd * lam / fi;
            } else if (sp > w->travel) {
                lam = -(vrel + BAUMGARTE * (sp - w->travel) / h) / k;
                nw = m_minf(acc_lim[i] + lam, 0.0f);
                lam = nw - acc_lim[i];
                acc_lim[i] = nw;
                w->vel = v2_add(w->vel, v2_scale(d_w, lam / w->mass));
                s->frame.vel = v2_sub(s->frame.vel, v2_scale(d_w, lam / fm));
                s->frame.omega -= rd * lam / fi;
            }
        }
    }

    /* --- integrate positions */
    s->frame.pos = v2_add(s->frame.pos, v2_scale(s->frame.vel, h));
    s->frame.angle += s->frame.omega * h;
    for (i = 0; i < 2; i++) {
        Wheel *w = &s->wheels[i];
        float ground;
        w->pos = v2_add(w->pos, v2_scale(w->vel, h));
        w->angle += w->spin * h;
        /* hard safety: never let a wheel sink more than half into the ground */
        ground = track_height(t, w->pos.x);
        if (w->pos.y < ground) {
            w->pos.y = ground;
            if (w->vel.y < 0.0f)
                w->vel.y = 0.0f;
        }
    }
}

static void step_rider(RiderBody *r, const Track *t, float dt)
{
    const int steps = 4;
    const float h = dt / (float)steps;
    const float rad = 0.32f;
    int i;
    for (i = 0; i < steps; i++) {
        Contact c;
        r->vel.y -= GRAVITY * h;
        if (track_circle_contact(t, r->pos, rad, &c)) {
            float vn = v2_dot(r->vel, c.normal);
            V2 tg = v2(c.normal.y, -c.normal.x);
            float vt;
            if (vn < 0.0f)
                r->vel = v2_sub(r->vel, v2_scale(c.normal, vn * 1.35f));
            r->pos = v2_add(r->pos, v2_scale(c.normal, c.depth));
            vt = v2_dot(r->vel, tg);
            r->vel = v2_sub(r->vel, v2_scale(tg, vt * m_minf(6.0f * h, 1.0f)));
            r->omega += (-vt / rad - r->omega) * m_minf(8.0f * h, 1.0f);
        }
        r->omega *= 1.0f - 0.3f * h;
        r->pos = v2_add(r->pos, v2_scale(r->vel, h));
        r->angle += r->omega * h;
    }
}

void sim_tick(BikeSim *s, const Track *t)
{
    float lean_target, h;
    int was_air, air, i;
    if (s->crashed) {
        s->throttle = 0.0f;
        s->brake = 0.4f;
    }
    s->throttle = m_clampf(s->throttle, 0.0f, 1.0f);
    s->brake = m_clampf(s->brake, 0.0f, 1.0f);
    lean_target = (s->modern && !s->crashed) ? m_clampf(s->lean_input, -1.0f, 1.0f) : 0.0f;
    s->lean += m_clampf(lean_target - s->lean, -LEAN_RATE * TICK, LEAN_RATE * TICK);
    was_air = sim_airborne(s);
    h = TICK / (float)SUBSTEPS;
    for (i = 0; i < SUBSTEPS; i++)
        substep(s, t, h);
    s->shift_timer = m_maxf(s->shift_timer - TICK, 0.0f);
    s->since_shift += TICK;
    s->clank_cooldown = m_maxf(s->clank_cooldown - TICK, 0.0f);
    air = sim_airborne(s);
    if (air) {
        s->airtime += TICK;
    } else {
        if (was_air && s->airtime > 0.25f) {
            s->events |= EV_LAND;
            s->last_airtime = s->airtime;
        }
        s->airtime = 0.0f;
    }
    if (s->frame.angle > M_PIF)
        s->frame.angle -= 2.0f * M_PIF;
    else if (s->frame.angle < -M_PIF)
        s->frame.angle += 2.0f * M_PIF;
    update_engine_rpm(s);
    if (s->auto_shift && !s->crashed && s->engine_on)
        auto_shift_logic(s);
    if (s->rider_off)
        step_rider(&s->rider, t, TICK);
}

void sim_crash(BikeSim *s)
{
    V2 r;
    if (s->crashed)
        return;
    s->crashed = 1;
    s->events |= EV_CRASH;
    r = v2_rot(v2(-0.05f, 0.6f), s->frame.angle);
    s->rider_off = 1;
    s->rider.pos = v2_add(s->frame.pos, r);
    s->rider.vel = v2_add(s->frame.vel, v2_scale(v2_wxr(s->frame.omega, r), 0.6f));
    s->rider.angle = s->frame.angle;
    s->rider.omega = s->frame.omega * 0.7f - s->frame.vel.x * 0.8f;
}

void sim_remount(BikeSim *s, const Track *t)
{
    float x = s->frame.pos.x;
    int gear = s->gear;
    sim_place(s, t, x);
    s->gear = s->auto_shift ? 1 : (gear < 1 ? gear : 1);
}

/* ------------------------------------------------------------ robot */

static float wrap_pi(float a)
{
    /* (a + PI).rem_euclid(2 PI) - PI */
    float x = a + M_PIF;
    x -= m_floorf(x / M_TAUF) * M_TAUF;
    return x - M_PIF;
}

static float traction_feather(const BikeSim *s)
{
    const Wheel *w = &s->wheels[1];
    if (s->modern && w->contact && w->slip > 0.0f && w->slip_ratio > 0.25f)
        return m_clampf(1.0f - (w->slip_ratio - 0.25f) * 3.0f, 0.2f, 1.0f);
    return 1.0f;
}

void autopilot(const BikeSim *s, const Track *t, float aggression, float *throttle, float *brake)
{
    float x = s->frame.pos.x;
    float slope = track_slope_angle(t, x);
    float pitch = wrap_pi(s->frame.angle - slope);
    float speed = s->frame.vel.x;
    float th;
    if (sim_airborne(s)) {
        float target = track_slope_angle(t, x + m_maxf(speed, 0.0f) * 0.4f) + 0.08f;
        float err = s->frame.angle - target;
        float u = -(err * 2.5f + s->frame.omega * 0.6f);
        if (u >= 0.0f) {
            *throttle = m_minf(u, 1.0f);
            *brake = 0.0f;
        } else {
            *throttle = 0.0f;
            *brake = m_minf(-u, 1.0f);
        }
        return;
    }
    th = aggression;
    if (pitch > 0.30f)
        th = 0.0f;
    else if (pitch > 0.18f)
        th *= 0.35f;
    if (s->frame.omega > 1.2f)
        th *= 0.3f;
    *throttle = th * traction_feather(s);
    *brake = 0.0f;
}

float autopilot_lean(const BikeSim *s, const Track *t)
{
    float x = s->frame.pos.x;
    float pitch;
    if (sim_airborne(s)) {
        float target = track_slope_angle(t, x + m_maxf(s->frame.vel.x, 0.0f) * 0.4f) + 0.08f;
        float err = s->frame.angle - target;
        return m_clampf(err * 2.0f + s->frame.omega * 0.5f, -1.0f, 1.0f);
    }
    pitch = wrap_pi(s->frame.angle - track_slope_angle(t, x));
    if (pitch > 0.08f)
        return m_minf((pitch - 0.08f) * 6.0f + m_maxf(s->frame.omega, 0.0f) * 0.5f, 1.0f);
    if (pitch < -0.15f)
        return m_maxf((pitch + 0.15f) * 4.0f, -1.0f);
    return 0.0f;
}
