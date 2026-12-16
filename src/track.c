/* Track model (port of track.rs) plus a small reader for the JSON track
 * files the Windows and Mac versions use. */
#include "track.h"
#include <string.h>

/* ---------------------------------------------------------------- JSON */

static const char *skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        p++;
    return p;
}

/* Finds "key": at the top level of the object and returns a pointer to the
 * value after the colon, or 0. Skips over nested strings so a key name
 * inside the description can't match. */
static const char *find_key(const char *json, const char *key)
{
    size_t kl = strlen(key);
    const char *p = json;
    int depth = 0;
    while (*p) {
        if (*p == '"') {
            const char *s = p + 1;
            const char *e = s;
            while (*e && *e != '"') {
                if (*e == '\\' && e[1])
                    e++;
                e++;
            }
            if (!*e)
                return 0;
            if (depth == 1 && (size_t)(e - s) == kl && memcmp(s, key, kl) == 0) {
                const char *q = skip_ws(e + 1);
                if (*q == ':')
                    return skip_ws(q + 1);
            }
            p = e + 1;
            continue;
        }
        if (*p == '{' || *p == '[')
            depth++;
        else if (*p == '}' || *p == ']')
            depth--;
        p++;
    }
    return 0;
}

static const char *parse_number(const char *p, float *out)
{
    int neg = 0;
    double v = 0.0;
    if (*p == '-') {
        neg = 1;
        p++;
    }
    if (*p < '0' || *p > '9')
        return 0;
    while (*p >= '0' && *p <= '9')
        v = v * 10.0 + (*p++ - '0');
    if (*p == '.') {
        double f = 0.1;
        p++;
        while (*p >= '0' && *p <= '9') {
            v += (*p++ - '0') * f;
            f *= 0.1;
        }
    }
    if (*p == 'e' || *p == 'E') {
        int eneg = 0, e = 0;
        p++;
        if (*p == '+' || *p == '-')
            eneg = *p++ == '-';
        while (*p >= '0' && *p <= '9')
            e = e * 10 + (*p++ - '0');
        while (e-- > 0)
            v = eneg ? v * 0.1 : v * 10.0;
    }
    *out = (float)(neg ? -v : v);
    return p;
}

static int get_bool(const char *json, const char *key, int dflt)
{
    const char *p = find_key(json, key);
    if (!p)
        return dflt;
    if (strncmp(p, "true", 4) == 0)
        return 1;
    if (strncmp(p, "false", 5) == 0)
        return 0;
    return dflt;
}

static float get_num(const char *json, const char *key, float dflt)
{
    float v;
    const char *p = find_key(json, key);
    if (!p || !parse_number(p, &v))
        return dflt;
    return v;
}

int track_parse_json(Track *t, const char *json, float *heights)
{
    const char *p;
    memset(t, 0, sizeof(*t));
    strcpy(t->name, "Track");
    p = find_key(json, "name");
    if (p && *p == '"') {
        int i = 0;
        p++;
        while (*p && *p != '"' && i < (int)sizeof(t->name) - 1) {
            if (*p == '\\' && p[1])
                p++;
            t->name[i++] = *p++;
        }
        t->name[i] = 0;
    }
    t->laps = (int)get_num(json, "laps", 2.0f);
    t->allow_remount = get_bool(json, "allow_remount", 1);
    t->looped = get_bool(json, "looped", 1);
    t->spacing = get_num(json, "spacing", 0.5f);
    if (t->spacing < 0.05f)
        t->spacing = 0.5f;
    t->heights = heights;
    p = find_key(json, "heights");
    if (!p || *p != '[')
        return -1;
    p = skip_ws(p + 1);
    while (*p && *p != ']') {
        float v;
        const char *q = parse_number(p, &v);
        if (!q)
            return -2;
        if (t->n >= TRACK_MAX_SAMPLES)
            return -3;
        heights[t->n++] = v;
        p = skip_ws(q);
        if (*p == ',')
            p = skip_ws(p + 1);
    }
    return t->n >= 8 ? 0 : -4;
}

/* --------------------------------------------------------------- model */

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

int track_lap_at(const Track *t, float x)
{
    int lap;
    if (!t->looped)
        return 1;
    if (x < 0.0f)
        return 1;
    lap = (int)(x / track_length(t)) + 1;
    return lap;
}
