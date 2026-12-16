/* Physics tests that run on the PC (any C compiler), with the same robot
 * rider as the Win/Mac test `autopilot_finishes_builtin_tracks`. They check
 * that the C port of the physics rides like the Rust original.
 *
 *   make test
 */
#include "../src/physics.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

static float heights[TRACK_MAX_SAMPLES];
static int failures;

#define CHECK(cond, ...)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            printf("FAIL: ");                                                  \
            printf(__VA_ARGS__);                                               \
            printf("\n");                                                      \
            failures++;                                                        \
        }                                                                      \
    } while (0)

static char *read_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    long n;
    char *buf;
    if (!f)
        return 0;
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = malloc(n + 1);
    if (fread(buf, 1, n, f) != (size_t)n) {
        fclose(f);
        free(buf);
        return 0;
    }
    buf[n] = 0;
    fclose(f);
    return buf;
}

static void test_math(void)
{
    float a, worst = 0;
    for (a = -20.0f; a < 20.0f; a += 0.001f) {
        float s, c;
        m_sincos(a, &s, &c);
        worst = fmaxf(worst, fabsf(s - sinf(a)));
        worst = fmaxf(worst, fabsf(c - cosf(a)));
    }
    CHECK(worst < 2e-6f, "sin/cos error %g", worst);
    worst = 0;
    for (a = -50.0f; a < 50.0f; a += 0.001f)
        worst = fmaxf(worst, fabsf(m_atanf(a) - atanf(a)));
    CHECK(worst < 2e-6f, "atan error %g", worst);
    worst = 0;
    for (a = -10.0f; a < 3.0f; a += 0.001f)
        worst = fmaxf(worst, fabsf(m_expf(a) - expf(a)) / expf(a));
    CHECK(worst < 2e-6f, "exp relative error %g", worst);
    printf("math ok\n");
}

static void flat_track(Track *t, int n)
{
    int i;
    t->spacing = 0.5f;
    t->n = n;
    t->looped = 0;
    t->laps = 1;
    t->allow_remount = 1;
    t->heights = heights;
    for (i = 0; i < n; i++)
        heights[i] = 0.0f;
}

static void test_settles(void)
{
    Track t;
    BikeSetup b;
    BikeSim s;
    int i;
    flat_track(&t, 400);
    bike_setup_default(&b);
    sim_init(&s, &b, &t, 50.0f, RIDER_MASS);
    s.hold_neutral = 1;
    s.gear = 0;
    for (i = 0; i < 240; i++)
        sim_tick(&s, &t);
    CHECK(fabsf(s.frame.vel.x) < 0.05f && fabsf(s.frame.vel.y) < 0.05f,
          "bike not at rest: v=(%f,%f)", s.frame.vel.x, s.frame.vel.y);
    CHECK(fabsf(s.frame.angle) < 0.05f, "bike tilted %f", s.frame.angle);
    CHECK(!s.crashed, "crashed while settling");
    printf("settles ok: y=%.3f sag f=%.2f r=%.2f\n", s.frame.pos.y, s.wheels[0].compression,
           s.wheels[1].compression);
}

static void test_accelerates(void)
{
    Track t;
    BikeSetup b;
    BikeSim s;
    int i;
    flat_track(&t, 2000);
    bike_setup_default(&b);
    sim_init(&s, &b, &t, 10.0f, RIDER_MASS);
    for (i = 0; i < 120 * 6; i++) {
        float th, br;
        autopilot(&s, &t, 1.0f, &th, &br);
        s.throttle = th;
        s.brake = br;
        s.lean_input = autopilot_lean(&s, &t);
        sim_tick(&s, &t);
    }
    printf("accelerate: 6 s -> %.1f km/h, gear %d\n", sim_speed_kmh(&s), s.gear);
    CHECK(sim_speed_kmh(&s) > 60.0f, "too slow: %f", sim_speed_kmh(&s));
    CHECK(s.gear >= 3, "did not shift up: gear %d", s.gear);
}

static void test_robot(const char *path)
{
    Track t;
    BikeSetup b;
    BikeSim s;
    float time = 0.0f, crash_timer = 0.0f, finish;
    int crashes = 0;
    char *json = read_file(path);
    if (!json) {
        printf("FAIL: can't read %s\n", path);
        failures++;
        return;
    }
    CHECK(track_parse_json(&t, json, heights) == 0, "parse %s", path);
    free(json);
    bike_setup_default(&b);
    sim_init(&s, &b, &t, track_start_x(&t), RIDER_MASS);
    finish = t.looped ? track_length(&t) * (float)track_laps(&t) : track_length(&t) - 5.0f;
    while (s.frame.pos.x < finish && time < 400.0f) {
        float th, br;
        autopilot(&s, &t, 0.85f, &th, &br);
        s.lean_input = autopilot_lean(&s, &t);
        s.throttle = th;
        s.brake = br;
        sim_tick(&s, &t);
        time += TICK;
        if (s.crashed) {
            crash_timer += TICK;
            if (crash_timer > 1.0f) {
                crashes++;
                crash_timer = 0.0f;
                sim_remount(&s, &t);
            }
        }
    }
    printf("%s: %.1fs, %d crashes\n", t.name, time, crashes);
    CHECK(time < 400.0f, "%s not finished", t.name);
}

int main(int argc, char **argv)
{
    int i;
    test_math();
    test_settles();
    test_accelerates();
    for (i = 1; i < argc; i++)
        test_robot(argv[i]);
    if (failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all tests passed\n");
    return 0;
}
