/* 2D vector helpers (the parts of glam's Vec2 the physics uses). */
#ifndef VEC2_H
#define VEC2_H

#include "mathf.h"

typedef struct {
    float x, y;
} V2;

static inline V2 v2(float x, float y) { V2 r; r.x = x; r.y = y; return r; }
static inline V2 v2_add(V2 a, V2 b) { return v2(a.x + b.x, a.y + b.y); }
static inline V2 v2_sub(V2 a, V2 b) { return v2(a.x - b.x, a.y - b.y); }
static inline V2 v2_scale(V2 a, float s) { return v2(a.x * s, a.y * s); }
static inline V2 v2_neg(V2 a) { return v2(-a.x, -a.y); }
static inline float v2_dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
static inline float v2_cross(V2 a, V2 b) { return a.x * b.y - a.y * b.x; }
static inline float v2_len2(V2 a) { return a.x * a.x + a.y * a.y; }
static inline float v2_len(V2 a) { return m_sqrtf(v2_len2(a)); }
/* angular velocity w crossed with r */
static inline V2 v2_wxr(float w, V2 r) { return v2(-w * r.y, w * r.x); }
/* rotate by an angle given as its sin and cos */
static inline V2 v2_rot_sc(V2 v, float s, float c)
{
    return v2(v.x * c - v.y * s, v.x * s + v.y * c);
}
static inline V2 v2_rot(V2 v, float a)
{
    float s, c;
    m_sincos(a, &s, &c);
    return v2_rot_sc(v, s, c);
}

#endif
