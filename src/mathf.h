/* Small float math helpers.
 *
 * The 68040 FPU does add, multiply, divide and square root in hardware, but
 * not sin, cos, atan or exp: those trap into slow software emulation. These
 * polynomial versions are accurate to about 1e-6, which is plenty for the
 * physics, and they behave the same on the PC (for tests) and the Amiga.
 */
#ifndef MATHF_H
#define MATHF_H

#define M_PIF 3.14159265358979f
#define M_TAUF 6.28318530717959f

static inline float m_absf(float x) { return x < 0.0f ? -x : x; }
static inline float m_minf(float a, float b) { return a < b ? a : b; }
static inline float m_maxf(float a, float b) { return a > b ? a : b; }
static inline float m_clampf(float x, float lo, float hi)
{
    return x < lo ? lo : (x > hi ? hi : x);
}

static inline float m_sqrtf(float x) { return __builtin_sqrtf(x); }

static inline float m_floorf(float x)
{
    int i = (int)x;
    float f = (float)i;
    return f > x ? f - 1.0f : f;
}

/* sin and cos together, for any angle. */
static inline void m_sincos(float a, float *s, float *c)
{
    /* reduce to [-pi, pi] */
    float k = m_floorf(a * (1.0f / M_TAUF) + 0.5f);
    float x = a - k * M_TAUF;
    /* fold to [-pi/2, pi/2] for sin, track the sign of cos */
    float cs = 1.0f;
    if (x > 0.5f * M_PIF) {
        x = M_PIF - x;
        cs = -1.0f;
    } else if (x < -0.5f * M_PIF) {
        x = -M_PIF - x;
        cs = -1.0f;
    }
    float x2 = x * x;
    /* Taylor/minimax to x^11 for sin, x^10 for cos on [-pi/2, pi/2] */
    *s = x * (1.0f + x2 * (-1.6666667e-1f + x2 * (8.3333333e-3f +
         x2 * (-1.9841270e-4f + x2 * (2.7557319e-6f + x2 * -2.5052108e-8f)))));
    *c = cs * (1.0f + x2 * (-0.5f + x2 * (4.1666667e-2f + x2 * (-1.3888889e-3f +
         x2 * (2.4801587e-5f + x2 * -2.7557319e-7f)))));
}

static inline float m_sinf(float a) { float s, c; m_sincos(a, &s, &c); return s; }
static inline float m_cosf(float a) { float s, c; m_sincos(a, &s, &c); return c; }

/* atan for any x. */
static inline float m_atanf(float x)
{
    float ax = m_absf(x);
    int inv = ax > 1.0f;
    float t = inv ? 1.0f / ax : ax;
    /* reduce further: atan(t) = pi/6 + atan((t*sqrt3-1)/(sqrt3+t)) when t > 2-sqrt3 */
    int red = t > 0.26794919f;
    if (red)
        t = (t * 1.7320508f - 1.0f) / (1.7320508f + t);
    float t2 = t * t;
    float r = t * (1.0f + t2 * (-0.33333333f + t2 * (0.2f + t2 * (-0.14285714f +
              t2 * 0.11111111f))));
    if (red)
        r += 0.52359878f;
    if (inv)
        r = 0.5f * M_PIF - r;
    return x < 0.0f ? -r : r;
}

/* e^x, for x roughly in [-80, 80]. */
static inline float m_expf(float x)
{
    if (x < -80.0f)
        return 0.0f;
    if (x > 80.0f)
        x = 80.0f;
    /* e^x = 2^n * e^r, r in [-ln2/2, ln2/2] */
    float fn = m_floorf(x * 1.44269504f + 0.5f);
    float r = x - fn * 0.69314718f;
    float p = 1.0f + r * (1.0f + r * (0.5f + r * (1.6666667e-1f + r * (4.1666667e-2f +
              r * (8.3333333e-3f + r * 1.3888889e-3f)))));
    int n = (int)fn;
    while (n > 0) { p *= 2.0f; n--; }
    while (n < 0) { p *= 0.5f; n++; }
    return p;
}

#endif
