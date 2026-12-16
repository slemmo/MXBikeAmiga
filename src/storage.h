/* The game's files: built-in and saved tracks, bikes, riders, top tens and
 * settings (port of storage.rs). All files are the same JSON the Win/Mac
 * versions write, so a game files folder can be copied over to the Amiga. */
#ifndef STORAGE_H
#define STORAGE_H

#include "bike.h"

#define MAX_TRACKS 64
#define MAX_BIKES 48
#define MAX_RIDERS 32
#define MAX_SCORES 10

typedef struct {
    Track track; /* heights are allocated for each track */
    int builtin;
} TrackEntry;

typedef struct {
    BikeSetup bike;
    int builtin;
} BikeEntry;

typedef struct {
    char name[32];
    float jersey_hue, helmet_hue;
    int number;
    float weight;
} Rider;

typedef struct {
    char rider[32], bike[32];
    float time;
    char date[12];
    int modern;
} Score;

typedef struct {
    char track[64], bike[32], rider[32];
    int auto_shift, sound, modern;
    float edit_speed;
} Settings;

extern TrackEntry tracks[MAX_TRACKS];
extern int ntracks;
extern BikeEntry bikes[MAX_BIKES];
extern int nbikes;
extern Rider riders[MAX_RIDERS];
extern int nriders;
extern Settings settings;

/* io_buf is a big scratch buffer for file text, also used by the editor */
#define IO_BUF_SIZE (160 * 1024)
extern char *io_buf;

/* Returns 0 if the built-in tracks are missing. */
int storage_init(void);
void rider_default(Rider *r);

int find_track(const char *name);
int find_bike(const char *name);
int find_rider(const char *name);
int is_builtin_track_name(const char *name);
int is_builtin_bike_name(const char *name);

/* Save, and add to (or replace in) the list. Return the entry's index, or -1. */
int save_track(const Track *t);
int save_bike(const BikeSetup *b);
int save_rider(const Rider *r);
int delete_rider(int i);
void delete_rider_file(const char *name);

int load_scores(const Track *t, Score *out);
/* Records a finished run; returns its place (1-10), or 0. */
int add_score(const Track *t, const Score *s);

void save_settings(void);

#endif
