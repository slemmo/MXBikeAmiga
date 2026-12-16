/* The game's files (port of storage.rs). */
#include "storage.h"
#include "plat.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

TrackEntry tracks[MAX_TRACKS];
int ntracks;
BikeEntry bikes[MAX_BIKES];
int nbikes;
Rider riders[MAX_RIDERS];
int nriders;
Settings settings;
char *io_buf;

static char names[MAX_TRACKS + 16][64];

static void path(char *out, const char *dir, const char *file)
{
    sprintf(out, "%s%s/%s", plat_base(), dir, file);
}

static int by_name(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

static int list_json(const char *dir)
{
    char d[160];
    int n, i, k = 0;
    sprintf(d, "%s%s", plat_base(), dir);
    n = plat_list_dir(d, names, MAX_TRACKS + 16);
    for (i = 0; i < n; i++) {
        int l = (int)strlen(names[i]);
        if (l > 5 && !strcmp(names[i] + l - 5, ".json"))
            memmove(names[k++], names[i], 64);
    }
    qsort(names, k, 64, by_name);
    return k;
}

static float *heights_copy(const float *h, int n)
{
    float *p = malloc(sizeof(float) * (n > 0 ? n : 1));
    if (p)
        memcpy(p, h, sizeof(float) * n);
    return p;
}

/* parses the track in io_buf into a new list entry */
static int add_track(int builtin)
{
    static float tmp[TRACK_MAX_SAMPLES];
    Track t;
    if (ntracks >= MAX_TRACKS || track_parse_json(&t, io_buf, tmp) != 0)
        return -1;
    t.heights = heights_copy(tmp, t.n);
    if (!t.heights)
        return -1;
    tracks[ntracks].track = t;
    tracks[ntracks].builtin = builtin;
    return ntracks++;
}

static void load_tracks(void)
{
    char p[200];
    int n, i;
    n = list_json("tracks");
    for (i = 0; i < n; i++) {
        sprintf(p, "%stracks/%s", plat_base(), names[i]);
        if (plat_read_file(p, io_buf, IO_BUF_SIZE) > 0)
            add_track(1);
    }
    n = list_json("data/tracks");
    for (i = 0; i < n; i++) {
        path(p, "data/tracks", names[i]);
        if (plat_read_file(p, io_buf, IO_BUF_SIZE) > 0)
            add_track(0);
    }
}

static void load_bikes(void)
{
    char p[200];
    int n, i;
    for (i = 0; i < BIKE_PRESETS; i++) {
        bike_preset(&bikes[nbikes].bike, i);
        bikes[nbikes++].builtin = 1;
    }
    n = list_json("data/bikes");
    for (i = 0; i < n && nbikes < MAX_BIKES; i++) {
        path(p, "data/bikes", names[i]);
        if (plat_read_file(p, io_buf, IO_BUF_SIZE) > 0 && bike_parse_json(&bikes[nbikes].bike, io_buf) == 0)
            bikes[nbikes++].builtin = 0;
    }
}

void rider_default(Rider *r)
{
    memset(r, 0, sizeof(*r));
    strcpy(r->name, "Rider");
    r->jersey_hue = 0.58f;
    r->helmet_hue = 0.07f;
    r->number = 7;
    r->weight = 70.0f;
}

static int parse_rider(Rider *r, const char *json)
{
    const char *o = json;
    while (*o && *o != '{')
        o++;
    if (!*o)
        return -1;
    rider_default(r);
    json_str(o, "name", r->name, sizeof(r->name));
    r->jersey_hue = m_clampf(json_num(o, "jersey_hue", r->jersey_hue), 0.0f, 1.0f);
    r->helmet_hue = m_clampf(json_num(o, "helmet_hue", r->helmet_hue), 0.0f, 1.0f);
    r->number = (int)json_num(o, "number", (float)r->number);
    r->weight = m_clampf(json_num(o, "weight", r->weight), 30.0f, 200.0f);
    return r->name[0] && r->name[0] != ' ' ? 0 : -1;
}

static void load_riders(void)
{
    char p[200];
    int n, i;
    n = list_json("data/riders");
    for (i = 0; i < n && nriders < MAX_RIDERS; i++) {
        path(p, "data/riders", names[i]);
        if (plat_read_file(p, io_buf, IO_BUF_SIZE) > 0 && parse_rider(&riders[nriders], io_buf) == 0)
            nriders++;
    }
    if (!nriders)
        rider_default(&riders[nriders++]);
}

static void load_settings(void)
{
    char p[200];
    const char *o;
    memset(&settings, 0, sizeof(settings));
    strcpy(settings.track, "Meadow Loop");
    strcpy(settings.bike, "Trailblazer 250");
    strcpy(settings.rider, "Rider");
    settings.auto_shift = 1;
    settings.sound = 1;
    settings.modern = 1;
    settings.edit_speed = 1.0f;
    sprintf(p, "%sdata/settings.json", plat_base());
    if (plat_read_file(p, io_buf, IO_BUF_SIZE) <= 0)
        return;
    o = io_buf;
    while (*o && *o != '{')
        o++;
    json_str(o, "track", settings.track, sizeof(settings.track));
    json_str(o, "bike", settings.bike, sizeof(settings.bike));
    json_str(o, "rider", settings.rider, sizeof(settings.rider));
    settings.auto_shift = json_bool(o, "auto_shift", 1);
    settings.sound = json_bool(o, "sound", 1);
    {
        char ph[16] = "modern";
        json_str(o, "physics", ph, sizeof(ph));
        settings.modern = strcmp(ph, "classic") != 0;
    }
    settings.edit_speed = m_clampf(json_num(o, "edit_speed", 1.0f), 0.2f, 3.0f);
}

void save_settings(void)
{
    char p[200];
    JsonOut w;
    int n;
    jw_begin(&w, io_buf, IO_BUF_SIZE);
    jw_obj(&w);
    jw_key(&w, "track"); jw_str(&w, settings.track);
    jw_key(&w, "bike"); jw_str(&w, settings.bike);
    jw_key(&w, "rider"); jw_str(&w, settings.rider);
    jw_key(&w, "auto_shift"); jw_bool(&w, settings.auto_shift);
    jw_key(&w, "sound"); jw_bool(&w, settings.sound);
    jw_key(&w, "physics"); jw_str(&w, settings.modern ? "modern" : "classic");
    jw_key(&w, "edit_speed"); jw_num(&w, settings.edit_speed);
    jw_end_obj(&w);
    n = jw_done(&w);
    sprintf(p, "%sdata/settings.json", plat_base());
    if (n > 0)
        plat_write_file(p, io_buf, n);
}

int storage_init(void)
{
    char p[160];
    static const char *const dirs[] = {"data", "data/tracks", "data/bikes", "data/riders", "data/scores"};
    int i;
    io_buf = malloc(IO_BUF_SIZE);
    if (!io_buf)
        return 0;
    for (i = 0; i < 5; i++) {
        sprintf(p, "%s%s", plat_base(), dirs[i]);
        plat_mkdir(p);
    }
    load_settings();
    load_tracks();
    load_bikes();
    load_riders();
    return ntracks > 0;
}

static int ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        int x = (unsigned char)*a, y = (unsigned char)*b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y)
            return 0;
    }
    return *a == *b;
}

int find_track(const char *name)
{
    int i;
    for (i = 0; i < ntracks; i++)
        if (!strcmp(tracks[i].track.name, name))
            return i;
    return -1;
}

int find_bike(const char *name)
{
    int i;
    for (i = 0; i < nbikes; i++)
        if (!strcmp(bikes[i].bike.name, name))
            return i;
    return -1;
}

int find_rider(const char *name)
{
    int i;
    for (i = 0; i < nriders; i++)
        if (!strcmp(riders[i].name, name))
            return i;
    return -1;
}

int is_builtin_track_name(const char *name)
{
    int i;
    for (i = 0; i < ntracks; i++)
        if (tracks[i].builtin && ieq(tracks[i].track.name, name))
            return 1;
    return 0;
}

int is_builtin_bike_name(const char *name)
{
    int i;
    for (i = 0; i < nbikes; i++)
        if (bikes[i].builtin && ieq(bikes[i].bike.name, name))
            return 1;
    return 0;
}

static int write_named(const char *dir, const char *name, int len)
{
    char file[80], p[200];
    sanitize_name(name, file, 70);
    strcat(file, ".json");
    path(p, dir, file);
    return len > 0 ? plat_write_file(p, io_buf, len) : -1;
}

int save_track(const Track *t)
{
    int i, k = -1;
    float *h;
    if (write_named("data/tracks", t->name, track_to_json(t, io_buf, IO_BUF_SIZE)) != 0)
        return -1;
    /* a saved track with the same file name is replaced */
    for (i = 0; i < ntracks; i++) {
        char a[80], b[80];
        sanitize_name(tracks[i].track.name, a, 70);
        sanitize_name(t->name, b, 70);
        if (!tracks[i].builtin && !strcmp(a, b))
            k = i;
    }
    if (k < 0) {
        if (ntracks >= MAX_TRACKS)
            return -1;
        k = ntracks++;
    } else
        free(tracks[k].track.heights);
    h = heights_copy(t->heights, t->n);
    tracks[k].track = *t;
    tracks[k].track.heights = h;
    tracks[k].builtin = 0;
    return k;
}

int save_bike(const BikeSetup *b)
{
    int i, k = -1;
    if (write_named("data/bikes", b->name, bike_to_json(b, io_buf, IO_BUF_SIZE)) != 0)
        return -1;
    for (i = 0; i < nbikes; i++) {
        char x[80], y[80];
        sanitize_name(bikes[i].bike.name, x, 70);
        sanitize_name(b->name, y, 70);
        if (!bikes[i].builtin && !strcmp(x, y))
            k = i;
    }
    if (k < 0) {
        if (nbikes >= MAX_BIKES)
            return -1;
        k = nbikes++;
    }
    bikes[k].bike = *b;
    bikes[k].builtin = 0;
    return k;
}

int save_rider(const Rider *r)
{
    JsonOut w;
    jw_begin(&w, io_buf, IO_BUF_SIZE);
    jw_obj(&w);
    jw_key(&w, "name"); jw_str(&w, r->name);
    jw_key(&w, "jersey_hue"); jw_num(&w, r->jersey_hue);
    jw_key(&w, "helmet_hue"); jw_num(&w, r->helmet_hue);
    jw_key(&w, "number"); jw_int(&w, r->number);
    jw_key(&w, "weight"); jw_num(&w, r->weight);
    jw_end_obj(&w);
    return write_named("data/riders", r->name, jw_done(&w));
}

void delete_rider_file(const char *name)
{
    char file[80], p[200];
    sanitize_name(name, file, 70);
    strcat(file, ".json");
    path(p, "data/riders", file);
    plat_delete_file(p);
}

int delete_rider(int i)
{
    if (i < 0 || i >= nriders)
        return -1;
    delete_rider_file(riders[i].name);
    memmove(&riders[i], &riders[i + 1], sizeof(Rider) * (nriders - i - 1));
    nriders--;
    if (!nriders)
        rider_default(&riders[nriders++]);
    return 0;
}

static void scores_path(const Track *t, char *out)
{
    char key[120];
    track_key(t, key, sizeof(key) - 6);
    strcat(key, ".json");
    path(out, "data/scores", key);
}

int load_scores(const Track *t, Score *out)
{
    char p[220];
    const char *e;
    int n = 0;
    scores_path(t, p);
    if (plat_read_file(p, io_buf, IO_BUF_SIZE) <= 0)
        return 0;
    for (e = json_first(io_buf); e && n < MAX_SCORES; e = json_next(e)) {
        Score *s = &out[n];
        char ph[16] = "classic";
        memset(s, 0, sizeof(*s));
        json_str(e, "rider", s->rider, sizeof(s->rider));
        json_str(e, "bike", s->bike, sizeof(s->bike));
        json_str(e, "date", s->date, sizeof(s->date));
        s->time = json_num(e, "time", 0.0f);
        json_str(e, "physics", ph, sizeof(ph));
        s->modern = !strcmp(ph, "modern");
        n++;
    }
    return n;
}

int add_score(const Track *t, const Score *s)
{
    Score list[MAX_SCORES + 1];
    char p[220];
    JsonOut w;
    int n = load_scores(t, list), pos = 0, i, len;
    while (pos < n && !(s->time < list[pos].time))
        pos++;
    if (pos >= MAX_SCORES)
        return 0;
    memmove(&list[pos + 1], &list[pos], sizeof(Score) * (n - pos));
    list[pos] = *s;
    if (++n > MAX_SCORES)
        n = MAX_SCORES;
    jw_begin(&w, io_buf, IO_BUF_SIZE);
    jw_arr(&w);
    for (i = 0; i < n; i++) {
        jw_obj(&w);
        jw_key(&w, "rider"); jw_str(&w, list[i].rider);
        jw_key(&w, "bike"); jw_str(&w, list[i].bike);
        jw_key(&w, "time"); jw_num(&w, list[i].time);
        jw_key(&w, "date"); jw_str(&w, list[i].date);
        jw_key(&w, "physics"); jw_str(&w, list[i].modern ? "modern" : "classic");
        jw_end_obj(&w);
    }
    jw_end_arr(&w);
    len = jw_done(&w);
    scores_path(t, p);
    if (len > 0)
        plat_write_file(p, io_buf, len);
    return pos + 1;
}
