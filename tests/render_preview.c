/* Renders a few frames on the PC to a PPM image so the renderer can be
 * checked without an emulator: rides the robot for a while, then draws. */
#include "../src/render.h"
#include "../src/hud.h"
#include <stdio.h>
#include <stdlib.h>

static float heights[TRACK_MAX_SAMPLES];
static unsigned char buf[SCR_W * SCR_H];

int main(int argc, char **argv)
{
    Track t;
    BikeSetup b;
    BikeSim s;
    View v;
    Pose p;
    HudInfo hud;
    unsigned long pal[256];
    float secs = argc > 3 ? (float)atof(argv[3]) : 5.0f;
    int i, n;
    FILE *f;
    char *json;
    long len;

    if (argc < 3) {
        fprintf(stderr, "usage: render_preview track.json out.ppm [seconds]\n");
        return 1;
    }
    f = fopen(argv[1], "rb");
    if (!f)
        return 1;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    json = malloc(len + 1);
    len = (long)fread(json, 1, len, f);
    json[len] = 0;
    fclose(f);
    if (track_parse_json(&t, json, heights))
        return 1;
    bike_setup_default(&b);
    sim_init(&s, &b, &t, track_start_x(&t), RIDER_MASS);
    n = (int)(secs * 120.0f);
    for (i = 0; i < n; i++) {
        float th, br;
        autopilot(&s, &t, 0.85f, &th, &br);
        s.throttle = th;
        s.brake = br;
        s.lean_input = autopilot_lean(&s, &t);
        sim_tick(&s, &t);
    }
    v.center = v2_add(s.frame.pos, v2(s.frame.vel.x * 0.28f, 0.8f));
    v.width = m_clampf(16.0f + v2_len(s.frame.vel) * 0.4f, 16.0f, 34.0f);
    pose_from_sim(&p, &s);
    render_backdrop(buf, &v);
    render_terrain(buf, &t, &v);
    render_markers(buf, &t, &v);
    render_bike(buf, &v, &p, &b);
    hud.time = secs;
    hud.lap = 1;
    hud.laps = track_laps(&t);
    hud.speed_kmh = sim_speed_kmh(&s);
    hud.gear = s.gear;
    hud.auto_shift = s.auto_shift;
    hud.rpm = s.rpm;
    hud.throttle = s.throttle;
    hud.brake = s.brake;
    hud.pointer = 0.3f;
    hud.fps = 25;
    hud_draw_chunky(buf, &hud);
    render_palette(pal);
    f = fopen(argv[2], "wb");
    fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    for (i = 0; i < SCR_W * SCR_H; i++) {
        unsigned long c = pal[buf[i]];
        fputc((int)(c >> 16) & 255, f);
        fputc((int)(c >> 8) & 255, f);
        fputc((int)c & 255, f);
    }
    fclose(f);
    printf("x=%.1f speed=%.0f km/h gear %d\n", s.frame.pos.x, sim_speed_kmh(&s), s.gear);
    return 0;
}
