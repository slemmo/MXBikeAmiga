/* Bike files, presets and the builder's settings (port of bike.rs). */
#include "bike.h"
#include "json.h"
#include <stddef.h>
#include <string.h>

#define P(g, l, u, mn, mx, d, f) {g, l, u, mn, mx, d, offsetof(BikeSetup, f)}

/* the JSON key of each setting is its field name, kept in json_keys[] */
const BikeParam bike_params[BIKE_PARAMS] = {
    P("Power", "Engine power", "hp", 10.0f, 1000.0f, 0, power_hp),
    P("Power", "Brake power", "Nm", 0.0f, 1200.0f, 0, brake),
    P("Power", "Bike weight", "kg", 50.0f, 180.0f, 0, frame_mass),
    P("Power", "Front wheel wt", "kg", 3.0f, 20.0f, 1, front_wheel_mass),
    P("Power", "Rear wheel wt", "kg", 3.0f, 20.0f, 1, rear_wheel_mass),
    P("Geometry", "Front radius", "m", 0.20f, 0.60f, 2, front_radius),
    P("Geometry", "Rear radius", "m", 0.20f, 0.60f, 2, rear_radius),
    P("Geometry", "Front distance", "m", 0.40f, 1.30f, 2, front_distance),
    P("Geometry", "Rear distance", "m", 0.40f, 1.30f, 2, rear_distance),
    P("Geometry", "Front height", "m", 0.00f, 0.80f, 2, front_height),
    P("Geometry", "Rear height", "m", 0.00f, 0.80f, 2, rear_height),
    P("Geometry", "Rake angle", "deg", 0.0f, 45.0f, 0, rake_deg),
    P("Suspension", "Front travel", "m", 0.05f, 0.50f, 2, front_travel),
    P("Suspension", "Rear travel", "m", 0.05f, 0.50f, 2, rear_travel),
    P("Suspension", "Front spring", "N/m", 2000.0f, 60000.0f, 0, front_spring),
    P("Suspension", "Rear spring", "N/m", 2000.0f, 60000.0f, 0, rear_spring),
    P("Suspension", "Front compr.", "Ns/m", 0.0f, 6000.0f, 0, front_compression),
    P("Suspension", "Rear compr.", "Ns/m", 0.0f, 6000.0f, 0, rear_compression),
    P("Suspension", "Front rebound", "Ns/m", 0.0f, 6000.0f, 0, front_rebound),
    P("Suspension", "Rear rebound", "Ns/m", 0.0f, 6000.0f, 0, rear_rebound),
};

static const char *const json_keys[BIKE_PARAMS] = {
    "power_hp", "brake", "frame_mass", "front_wheel_mass", "rear_wheel_mass",
    "front_radius", "rear_radius", "front_distance", "rear_distance",
    "front_height", "rear_height", "rake_deg", "front_travel", "rear_travel",
    "front_spring", "rear_spring", "front_compression", "rear_compression",
    "front_rebound", "rear_rebound",
};

const char *const engine_sound_keys[ENGINE_SOUNDS] = {
    "two_stroke_250", "two_stroke_125", "four_stroke_450", "four_stroke_250",
    "vintage_two_stroke", "v_twin", "twin_two_stroke", "four_cylinder",
};

const char *const engine_sound_labels[ENGINE_SOUNDS] = {
    "1-cyl 2-stroke 250", "1-cyl 2-stroke 125", "1-cyl 4-stroke 450", "1-cyl 4-stroke 250",
    "Vintage 2-stroke", "V-twin 4-stroke", "Twin 2-stroke", "4-cyl 4-stroke",
};

int engine_sound_index(const char *key)
{
    int i;
    for (i = 0; i < ENGINE_SOUNDS; i++)
        if (!strcmp(key, engine_sound_keys[i]))
            return i;
    return 0;
}

float *bike_param(BikeSetup *b, int i)
{
    return (float *)((char *)b + bike_params[i].offset);
}

static void set_gears(BikeSetup *b, float g0, float g1, float g2, float g3, float g4, float g5)
{
    b->num_gears = 6;
    b->gears[0] = g0; b->gears[1] = g1; b->gears[2] = g2;
    b->gears[3] = g3; b->gears[4] = g4; b->gears[5] = g5;
}

void bike_preset(BikeSetup *b, int i)
{
    bike_setup_default(b);
    switch (i) {
    case 1:
        strcpy(b->name, "Summit Goat");
        b->power_hp = 55.0f;
        b->frame_mass = 88.0f;
        b->rear_distance = 0.95f;
        b->front_distance = 0.70f;
        b->front_height = 0.02f;
        b->rear_height = 0.02f;
        b->front_travel = 0.18f;
        b->rear_travel = 0.18f;
        b->front_spring = 16000.0f;
        b->rear_spring = 19000.0f;
        set_gears(b, 2.6f, 3.8f, 5.0f, 6.4f, 7.8f, 9.2f);
        b->color_hue = 0.33f;
        strcpy(b->engine_sound, "four_stroke_250");
        break;
    case 2:
        strcpy(b->name, "Skyhook 450");
        b->power_hp = 58.0f;
        b->frame_mass = 102.0f;
        b->front_travel = 0.42f;
        b->rear_travel = 0.45f;
        b->front_spring = 14000.0f;
        b->rear_spring = 17000.0f;
        b->front_compression = 1300.0f;
        b->rear_compression = 1500.0f;
        b->front_rebound = 1500.0f;
        b->rear_rebound = 1700.0f;
        set_gears(b, 4.0f, 5.8f, 7.8f, 9.8f, 11.8f, 13.8f);
        b->color_hue = 0.58f;
        strcpy(b->engine_sound, "four_stroke_450");
        break;
    case 3:
        strcpy(b->name, "Drag Dart");
        b->power_hp = 85.0f;
        b->brake = 900.0f;
        b->frame_mass = 60.0f;
        b->front_wheel_mass = 4.0f;
        b->rear_wheel_mass = 5.0f;
        b->front_distance = 0.85f;
        b->rear_distance = 1.20f;
        b->front_height = 0.0f;
        b->rear_height = 0.0f;
        b->front_travel = 0.10f;
        b->rear_travel = 0.10f;
        b->front_spring = 30000.0f;
        b->rear_spring = 34000.0f;
        set_gears(b, 5.0f, 7.5f, 10.0f, 13.0f, 16.0f, 19.0f);
        b->color_hue = 0.92f;
        strcpy(b->engine_sound, "four_cylinder");
        break;
    }
}

void bike_sanitize(BikeSetup *b)
{
    int i;
    for (i = 0; i < BIKE_PARAMS; i++) {
        float *v = bike_param(b, i);
        if (!(*v == *v))
            *v = bike_params[i].min;
        *v = m_clampf(*v, bike_params[i].min, bike_params[i].max);
    }
    if (b->num_gears <= 0) {
        BikeSetup d;
        bike_setup_default(&d);
        b->num_gears = d.num_gears;
        memcpy(b->gears, d.gears, sizeof(d.gears));
    }
    if (b->num_gears > MAX_GEARS)
        b->num_gears = MAX_GEARS;
    for (i = 0; i < b->num_gears; i++)
        b->gears[i] = m_clampf(b->gears[i], GEAR_MIN, GEAR_MAX);
    b->color_hue = m_clampf(b->color_hue, 0.0f, 1.0f);
}

float bike_total_mass(const BikeSetup *b, float rider_mass)
{
    return b->frame_mass + rider_mass + b->front_wheel_mass + b->rear_wheel_mass;
}

float bike_gear_top_speed(const BikeSetup *b, int gear)
{
    if (gear < 0 || gear >= b->num_gears)
        return 0.0f;
    return b->gears[gear] * REDLINE_RPM / 1000.0f;
}

int bike_parse_json(BikeSetup *b, const char *json)
{
    const char *obj = json;
    int i, n;
    while (*obj && *obj != '{')
        obj++;
    if (!*obj)
        return -1;
    bike_setup_default(b);
    json_str(obj, "name", b->name, sizeof(b->name));
    for (i = 0; i < BIKE_PARAMS; i++)
        *bike_param(b, i) = json_num(obj, json_keys[i], *bike_param(b, i));
    n = json_nums(obj, "gears", b->gears, MAX_GEARS);
    if (n >= 0)
        b->num_gears = n;
    b->color_hue = json_num(obj, "color_hue", b->color_hue);
    if (!json_str(obj, "engine_sound", b->engine_sound, sizeof(b->engine_sound)))
        strcpy(b->engine_sound, "two_stroke_250");
    bike_sanitize(b);
    return 0;
}

int bike_to_json(const BikeSetup *b, char *buf, int size)
{
    JsonOut w;
    int i;
    jw_begin(&w, buf, size);
    jw_obj(&w);
    jw_key(&w, "name"); jw_str(&w, b->name);
    for (i = 0; i < BIKE_PARAMS; i++) {
        jw_key(&w, json_keys[i]);
        jw_num(&w, *bike_param((BikeSetup *)b, i));
    }
    jw_key(&w, "gears");
    jw_arr(&w);
    for (i = 0; i < b->num_gears; i++)
        jw_num(&w, b->gears[i]);
    jw_end_arr(&w);
    jw_key(&w, "color_hue"); jw_num(&w, b->color_hue);
    jw_key(&w, "engine_sound"); jw_str(&w, b->engine_sound);
    jw_end_obj(&w);
    return jw_done(&w);
}
