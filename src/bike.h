/* Bike files and the bike builder's list of settings (port of bike.rs). */
#ifndef BIKE_H
#define BIKE_H

#include "physics.h"

typedef struct {
    const char *group;
    const char *label; /* short enough for 8-pixel text */
    const char *unit;
    float min, max;
    int decimals;
    int offset; /* of the float in BikeSetup */
} BikeParam;

#define BIKE_PARAMS 20
extern const BikeParam bike_params[BIKE_PARAMS];
#define GEAR_MIN 1.5f
#define GEAR_MAX 22.0f

#define ENGINE_SOUNDS 8
extern const char *const engine_sound_keys[ENGINE_SOUNDS];
extern const char *const engine_sound_labels[ENGINE_SOUNDS];
int engine_sound_index(const char *key);

float *bike_param(BikeSetup *b, int i);
#define BIKE_PRESETS 4
void bike_preset(BikeSetup *b, int i);
/* clamp everything into range, as the Win/Mac versions do on loading */
void bike_sanitize(BikeSetup *b);
float bike_total_mass(const BikeSetup *b, float rider_mass);
float bike_gear_top_speed(const BikeSetup *b, int gear);
int bike_parse_json(BikeSetup *b, const char *json);
int bike_to_json(const BikeSetup *b, char *buf, int size);

#endif
