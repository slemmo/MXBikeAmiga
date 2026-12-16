/* Track model (port of track.rs) plus a small reader for the JSON track
 * files the Windows and Mac versions use. */
#include "track.h"
#include "json.h"
#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------- JSON */

int track_parse_json(Track *t, const char *json, float *heights)
{
    const char *obj = json;
    while (*obj && *obj != '{')
        obj++;
    memset(t, 0, sizeof(*t));
    if (!json_str(obj, "name", t->name, sizeof(t->name)))
        strcpy(t->name, "Track");
    json_str(obj, "description", t->description, sizeof(t->description));
    t->laps = (int)json_num(obj, "laps", 2.0f);
    if (t->laps < 1)
        t->laps = 1;
    t->allow_remount = json_bool(obj, "allow_remount", 1);
    t->looped = json_bool(obj, "looped", 1);
    t->spacing = json_num(obj, "spacing", 0.5f);
    if (t->spacing < 0.05f)
        t->spacing = 0.5f;
    t->heights = heights;
    t->n = json_nums(obj, "heights", heights, TRACK_MAX_SAMPLES);
    return t->n >= 8 ? 0 : -1;
}

int track_to_json(const Track *t, char *buf, int size)
{
    JsonOut w;
    int i;
    jw_begin(&w, buf, size);
    jw_obj(&w);
    jw_key(&w, "name"); jw_str(&w, t->name);
    jw_key(&w, "description"); jw_str(&w, t->description);
    jw_key(&w, "laps"); jw_int(&w, t->laps);
    jw_key(&w, "allow_remount"); jw_bool(&w, t->allow_remount);
    jw_key(&w, "looped"); jw_bool(&w, t->looped);
    jw_key(&w, "spacing"); jw_num(&w, t->spacing);
    jw_key(&w, "heights");
    jw_arr(&w);
    for (i = 0; i < t->n; i++)
        jw_num(&w, t->heights[i]);
    jw_end_arr(&w);
    jw_end_obj(&w);
    return jw_done(&w);
}

void track_flat(Track *t, const char *name, float length, float *heights)
{
    int i, n = (int)(length / 0.5f + 0.5f);
    memset(t, 0, sizeof(*t));
    strncpy(t->name, name, sizeof(t->name) - 1);
    t->laps = 2;
    t->allow_remount = 1;
    t->looped = 1;
    t->spacing = 0.5f;
    t->n = n < 8 ? 8 : n;
    t->heights = heights;
    for (i = 0; i < t->n; i++)
        heights[i] = 0.0f;
}

void track_close_loop(Track *t, float blend_m)
{
    int n = t->n, k, j;
    float offset;
    if (n < 4 || !t->looped)
        return;
    k = (int)(blend_m / t->spacing);
    if (k < 2) k = 2;
    if (k > n - 1) k = n - 1;
    offset = t->heights[0] - t->heights[n - 1];
    for (j = 0; j < k; j++) {
        float tt = (float)(j + 1) / (float)k;
        float s = tt * tt * (3.0f - 2.0f * tt);
        t->heights[n - k + j] += offset * s;
    }
}

void track_set_length(Track *t, float meters)
{
    int n, i;
    float last;
    meters = m_clampf(meters, TRACK_MIN_LENGTH, TRACK_MAX_LENGTH);
    n = (int)(meters / t->spacing + 0.5f);
    if (n > TRACK_MAX_SAMPLES)
        n = TRACK_MAX_SAMPLES;
    last = t->n ? t->heights[t->n - 1] : 0.0f;
    for (i = t->n; i < n; i++)
        t->heights[i] = last;
    t->n = n;
    track_close_loop(t, 15.0f);
}

void sanitize_name(const char *s, char *out, int size)
{
    int n = 0, i, start = 0;
    for (; *s && n < size - 2; s++) {
        unsigned char c = (unsigned char)*s;
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'))
            out[n++] = (char)c;
        else if (c >= 'A' && c <= 'Z')
            out[n++] = (char)(c + 32);
        else
            out[n++] = '_';
    }
    out[n] = 0;
    /* Rust works on chars: a non-ASCII char (one Latin-1 byte here, more in
     * UTF-8) becomes one '_' in both, so names stay the same */
    while (n > 0 && out[n - 1] == '_')
        out[--n] = 0;
    while (out[start] == '_')
        start++;
    if (start)
        for (i = 0; i <= n - start; i++)
            out[i] = out[i + start];
    if (!out[0])
        strcpy(out, "untitled");
    else if (!strcmp(out, "con") || !strcmp(out, "prn") || !strcmp(out, "aux") || !strcmp(out, "nul") ||
             ((!strncmp(out, "com", 3) || !strncmp(out, "lpt", 3)) && strlen(out) == 4 && out[3] >= '1' &&
              out[3] <= '9'))
        strcat(out, "_");
}

static unsigned long long fnv(unsigned long long h, unsigned long v)
{
    int i;
    for (i = 0; i < 4; i++) {
        h ^= (v >> (8 * i)) & 0xff;
        h *= 0x100000001b3ULL;
    }
    return h;
}

void track_key(const Track *t, char *out, int size)
{
    unsigned long long h = 0xcbf29ce484222325ULL;
    union { float f; unsigned long u; } sp;
    char name[80];
    int i;
    h = fnv(h, (unsigned long)t->laps);
    h = fnv(h, (unsigned long)(t->looped ? 1 : 0));
    sp.f = t->spacing;
    h = fnv(h, sp.u);
    for (i = 0; i < t->n; i++) {
        /* f32 maths as in Rust: the store rounds the FPU's extended result */
        volatile float v = t->heights[i] * 100.0f;
        float r = v >= 0.0f ? m_floorf(v + 0.5f) : -m_floorf(-v + 0.5f);
        h = fnv(h, (unsigned long)(long)r);
    }
    sanitize_name(t->name, name, sizeof(name));
    snprintf(out, size, "%s-%08lx%08lx", name, (unsigned long)(h >> 32), (unsigned long)(h & 0xffffffffUL));
}

float track_length(const Track *t) { return t->spacing * (float)t->n; }

int track_laps(const Track *t)
{
    if (!t->looped)
        return 1;
    return t->laps < 1 ? 1 : t->laps;
}

float track_sample(const Track *t, int i)
{
    int n = t->n;
    if (n == 0)
        return 0.0f;
    if (t->looped) {
        i %= n;
        if (i < 0)
            i += n;
    } else {
        if (i < 0)
            i = 0;
        if (i > n - 1)
            i = n - 1;
    }
    return t->heights[i];
}

V2 track_vertex(const Track *t, int i)
{
    return v2((float)i * t->spacing, track_sample(t, i));
}

float track_height(const Track *t, float x)
{
    float f = x / t->spacing;
    float i0 = m_floorf(f);
    float tt = f - i0;
    int i = (int)i0;
    float a = track_sample(t, i);
    float b = track_sample(t, i + 1);
    return a + (b - a) * tt;
}

static float slope(const Track *t, float x)
{
    const float d = 0.75f;
    return (track_height(t, x + d) - track_height(t, x - d)) / (2.0f * d);
}

float track_slope_angle(const Track *t, float x) { return m_atanf(slope(t, x)); }

V2 track_slope_normal(const Track *t, float x)
{
    /* (-sin(atan s), cos(atan s)) without the trig */
    float s = slope(t, x);
    float k = 1.0f / m_sqrtf(1.0f + s * s);
    return v2(-s * k, k);
}

float track_point_depth(const Track *t, V2 p) { return track_height(t, p.x) - p.y; }

int track_circle_contact(const Track *t, V2 c, float r, Contact *out)
{
    int i0 = (int)m_floorf((c.x - r) / t->spacing) - 1;
    int i1 = (int)(-m_floorf(-(c.x + r) / t->spacing)) + 1;
    float best_d2 = 3.0e38f;
    V2 best_p = c;
    int i, below;
    float best_d;
    for (i = i0; i < i1; i++) {
        V2 a = track_vertex(t, i);
        V2 b = track_vertex(t, i + 1);
        V2 ab = v2_sub(b, a);
        float tt = m_clampf(v2_dot(v2_sub(c, a), ab) / v2_len2(ab), 0.0f, 1.0f);
        V2 p = v2_add(a, v2_scale(ab, tt));
        float d2 = v2_len2(v2_sub(c, p));
        if (d2 < best_d2) {
            best_d2 = d2;
            best_p = p;
        }
    }
    best_d = m_sqrtf(best_d2);
    below = c.y < track_height(t, c.x);
    if (below) {
        if (best_d > 1e-5f)
            out->normal = v2_scale(v2_sub(best_p, c), 1.0f / best_d);
        else
            out->normal = track_slope_normal(t, c.x);
        out->depth = r + best_d;
        return 1;
    }
    if (best_d < r) {
        if (best_d > 1e-5f)
            out->normal = v2_scale(v2_sub(c, best_p), 1.0f / best_d);
        else
            out->normal = v2(0.0f, 1.0f);
        out->depth = r - best_d;
        return 1;
    }
    return 0;
}

float track_start_x(const Track *t) { return t->looped ? -2.5f : 3.0f; }

float track_finish_x(const Track *t)
{
    return t->looped ? track_length(t) * (float)track_laps(t) : track_length(t) - 5.0f;
}

int track_lap_at(const Track *t, float x)
{
    int lap;
    if (!t->looped)
        return 1;
    if (x < 0.0f)
        return 1;
    lap = (int)(x / track_length(t)) + 1;
    return lap > track_laps(t) ? track_laps(t) : lap;
}
