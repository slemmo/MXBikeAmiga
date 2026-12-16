/* Bike physics: a port of physics.rs from the Win/Mac versions.
 *
 * The bike is a rigid frame (bike + rider) with two wheels. Each wheel is a
 * point mass that slides along its suspension axis (spring with separate
 * compression and rebound damping, hard stops at both ends of travel).
 * Wheels touch the ground through a stiff tire spring and a friction impulse
 * that limits slip. The engine spins the rear wheel and pushes back on the
 * frame, so changing the wheel's speed in the air rotates the bike.
 */
#ifndef PHYSICS_H
#define PHYSICS_H

#include "track.h"

#define RIDER_MASS 70.0f
#define GRAVITY 9.81f
#define TICK (1.0f / 120.0f)
#ifndef SUBSTEPS
#define SUBSTEPS 8
#endif
#define IDLE_RPM 1600.0f
#define LAUNCH_RPM 5200.0f
#define PEAK_POWER_RPM 8800.0f
#define REDLINE_RPM 11500.0f
#define HEAD_RADIUS 0.14f
#define MAX_GEARS 6

/* events since the caller last cleared them */
#define EV_CLANK 1
#define EV_CRASH 2
#define EV_LAND 4
#define EV_SHIFT 8

typedef struct {
    char name[32];
    float power_hp, brake, frame_mass, front_wheel_mass, rear_wheel_mass;
    float front_radius, rear_radius, front_distance, rear_distance;
    float front_height, rear_height, rake_deg;
    float front_travel, rear_travel, front_spring, rear_spring;
    float front_compression, rear_compression, front_rebound, rear_rebound;
    int num_gears;
    float gears[MAX_GEARS];
    float color_hue;
    char engine_sound[24]; /* kept for the Win/Mac versions; the Amiga has one engine sound */
} BikeSetup;

/* The Trailblazer 250, the default bike of the Win/Mac versions. */
void bike_setup_default(BikeSetup *s);

typedef struct {
    V2 pos, vel;
    float angle, omega, mass, inertia;
} Frame;

typedef struct {
    V2 pos, vel;
    float spin; /* CCW positive, rolling forward is negative */
    float angle, mass, inertia, radius;
    V2 anchor, axis;
    float travel, spring, compression_damping, rebound_damping;
    int contact;
    V2 contact_normal;
    float compression; /* 0 = fully extended, 1 = bottomed out */
    float slip, slip_ratio;
} Wheel;

typedef struct {
    V2 pos, vel;
    float angle, omega;
} RiderBody;

typedef struct {
    BikeSetup setup;
    Frame frame;
    Wheel wheels[2]; /* 0 = front, 1 = rear */
    int gear;        /* 0 = neutral */
    int auto_shift, hold_neutral, engine_on;
    float rpm, throttle, brake;
    int crashed;
    int rider_off;
    RiderBody rider;
    int modern;
    float lean_input, lean;
    float rider_mass;
    unsigned events;
    float last_airtime;
    float airtime, shift_timer, since_shift, clank_cooldown, peak_torque, free_rpm;
} BikeSim;

void sim_init(BikeSim *s, const BikeSetup *setup, const Track *t, float x, float rider_mass);
void sim_place(BikeSim *s, const Track *t, float x);
void sim_tick(BikeSim *s, const Track *t);
void sim_crash(BikeSim *s);
void sim_remount(BikeSim *s, const Track *t);
void sim_shift_up(BikeSim *s);
void sim_shift_down(BikeSim *s);
float sim_speed_kmh(const BikeSim *s);
int sim_airborne(const BikeSim *s);
float sim_wheelspin(const BikeSim *s);
void rider_points(float lean, V2 *hip, V2 *shoulder, V2 *head);

/* The riding robot from the Win/Mac versions (used by the tests). */
void autopilot(const BikeSim *s, const Track *t, float aggression, float *throttle, float *brake);
float autopilot_lean(const BikeSim *s, const Track *t);

#endif
