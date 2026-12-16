/* Software renderer (port of render.rs at 320x256). World units are meters,
 * y up; screen y goes down. */
#include "render.h"
#include <string.h>

/* ------------------------------------------------------------ palette */

static unsigned long rgb(int r, int g, int b)
{
    return ((unsigned long)r << 16) | ((unsigned long)g << 8) | (unsigned long)b;
}

static float hue_to_rgb(float p, float q, float t)
{
    if (t < 0.0f) t += 1.0f;
    if (t > 1.0f) t -= 1.0f;
    if (t < 1.0f / 6.0f) return p + (q - p) * 6.0f * t;
    if (t < 0.5f) return q;
    if (t < 2.0f / 3.0f) return p + (q - p) * (2.0f / 3.0f - t) * 6.0f;
    return p;
}

static unsigned long hsl(float h, float s, float l)
{
    float q = l < 0.5f ? l * (1.0f + s) : l + s - l * s;
    float p = 2.0f * l - q;
    int r = (int)(hue_to_rgb(p, q, h + 1.0f / 3.0f) * 255.0f + 0.5f);
    int g = (int)(hue_to_rgb(p, q, h) * 255.0f + 0.5f);
    int b = (int)(hue_to_rgb(p, q, h - 1.0f / 3.0f) * 255.0f + 0.5f);
    return rgb(r, g, b);
}

static unsigned long mix(unsigned long a, unsigned long b, float t)
{
    int r = (int)(((a >> 16) & 255) + ((int)((b >> 16) & 255) - (int)((a >> 16) & 255)) * t);
    int g = (int)(((a >> 8) & 255) + ((int)((b >> 8) & 255) - (int)((a >> 8) & 255)) * t);
    int bl = (int)((a & 255) + ((int)(b & 255) - (int)(a & 255)) * t);
    return rgb(r, g, bl);
}

void render_palette(unsigned long *p)
{
    int i;
    unsigned long top = rgb(64, 148, 196), bottom = rgb(250, 206, 160);
    for (i = 0; i < 32; i++)
        p[C_SKY + i] = mix(top, bottom, (float)i / 32.0f);
    p[C_HILL1] = rgb(150, 160, 190);
    p[C_HILL2] = rgb(110, 132, 150);
    p[C_HILL3] = rgb(82, 112, 102);
    /* the sun is drawn at alpha 200/255 over the sky behind it */
    p[C_SUN] = mix(p[C_SKY + 8], rgb(255, 240, 200), 200.0f / 255.0f);
    p[C_DIRT_TOP] = rgb(176, 120, 72);
    p[C_DIRT] = rgb(122, 78, 46);
    p[C_DIRT_DEEP] = rgb(84, 52, 32);
    p[C_EDGE] = rgb(214, 168, 112);
    p[C_PEBBLE] = mix(rgb(122, 78, 46), rgb(60, 38, 24), 160.0f / 255.0f);
    p[C_PEBBLE_DEEP] = mix(rgb(84, 52, 32), rgb(60, 38, 24), 160.0f / 255.0f);
    p[C_TIRE] = rgb(26, 26, 28);
    p[C_RIM] = rgb(190, 196, 206);
    p[C_INNER] = rgb(48, 54, 64);
    p[C_METAL] = rgb(70, 76, 88);
    p[C_CHROME] = rgb(200, 205, 214);
    p[C_BODY] = hsl(0.07f, 0.85f, 0.55f);
    p[C_DARK] = rgb(32, 34, 40);
    p[C_ACCENT] = rgb(255, 138, 42);
    p[C_PLATE] = rgb(245, 245, 240);
    p[C_JERSEY] = hsl(0.58f, 0.65f, 0.47f);
    p[C_PANTS] = rgb(40, 44, 60);
    p[C_BOOT] = rgb(20, 20, 24);
    p[C_HELMET] = hsl(0.07f, 0.8f, 0.55f);
    p[C_WHITE] = rgb(245, 245, 245);
    p[C_VISOR] = rgb(30, 40, 60);
    p[C_POST] = rgb(220, 220, 225);
    p[C_TEAL] = rgb(52, 196, 178);
    p[C_PANEL] = rgb(36, 42, 54);
    p[C_PANEL_EDGE] = rgb(58, 68, 88);
    p[C_TEXT] = rgb(236, 238, 242);
    p[C_TEXT_DIM] = rgb(150, 160, 178);
    p[C_GREEN] = rgb(110, 210, 100);
    p[C_GAUGE_BG] = rgb(70, 78, 92);
    p[C_RED] = rgb(235, 72, 64);
    p[C_ORANGE] = rgb(255, 138, 42);
}

/* --------------------------------------------------------- primitives */

void fill_rect(unsigned char *buf, int x, int y, int w, int h, int c)
{
    int j;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > SCR_W) w = SCR_W - x;
    if (y + h > SCR_H) h = SCR_H - y;
    if (w <= 0 || h <= 0)
        return;
    for (j = 0; j < h; j++)
        memset(buf + (y + j) * SCR_W + x, c, w);
}

static void span(unsigned char *buf, int y, int x0, int x1, int c)
{
    if (y < 0 || y >= SCR_H)
        return;
    if (x0 < 0) x0 = 0;
    if (x1 > SCR_W - 1) x1 = SCR_W - 1;
    if (x1 >= x0)
        memset(buf + y * SCR_W + x0, c, x1 - x0 + 1);
}

/* Filled convex polygon, screen coordinates (pixel centers at +0.5). */
static void fill_poly(unsigned char *buf, const V2 *pt, int n, int c)
{
    float ymin = pt[0].y, ymax = pt[0].y;
    int i, y, y0, y1;
    for (i = 1; i < n; i++) {
        if (pt[i].y < ymin) ymin = pt[i].y;
        if (pt[i].y > ymax) ymax = pt[i].y;
    }
    y0 = (int)m_floorf(ymin + 0.5f);
    y1 = (int)m_floorf(ymax - 0.5f);
    if (y0 < 0) y0 = 0;
    if (y1 > SCR_H - 1) y1 = SCR_H - 1;
    for (y = y0; y <= y1; y++) {
        float sy = (float)y + 0.5f;
        float xl = 1e9f, xr = -1e9f;
        for (i = 0; i < n; i++) {
            V2 a = pt[i], b = pt[(i + 1) % n];
            if ((a.y <= sy && b.y > sy) || (b.y <= sy && a.y > sy)) {
                float x = a.x + (sy - a.y) * (b.x - a.x) / (b.y - a.y);
                if (x < xl) xl = x;
                if (x > xr) xr = x;
            }
        }
        if (xr >= xl)
            span(buf, y, (int)m_floorf(xl + 0.5f), (int)m_floorf(xr - 0.5f), c);
    }
}

static void fill_circle(unsigned char *buf, float cx, float cy, float r, int c)
{
    int y, y0, y1;
    if (r < 0.5f) r = 0.5f;
    y0 = (int)m_floorf(cy - r + 0.5f);
    y1 = (int)m_floorf(cy + r - 0.5f);
    if (y0 < 0) y0 = 0;
    if (y1 > SCR_H - 1) y1 = SCR_H - 1;
    for (y = y0; y <= y1; y++) {
        float dy = (float)y + 0.5f - cy;
        float d2 = r * r - dy * dy;
        float dx;
        if (d2 <= 0.0f)
            continue;
        dx = m_sqrtf(d2);
        span(buf, y, (int)m_floorf(cx - dx + 0.5f), (int)m_floorf(cx + dx - 0.5f), c);
    }
}

/* thick line with round ends, width w in pixels */
static void thick_px(unsigned char *buf, V2 a, V2 b, float w, int c)
{
    V2 d = v2_sub(b, a);
    float l = v2_len(d);
    float hw = w * 0.5f;
    if (hw < 0.5f) hw = 0.5f;
    if (l > 1e-3f) {
        V2 n = v2_scale(v2(-d.y, d.x), hw / l);
        V2 q[4];
        q[0] = v2_add(a, n);
        q[1] = v2_add(b, n);
        q[2] = v2_sub(b, n);
        q[3] = v2_sub(a, n);
        fill_poly(buf, q, 4, c);
    }
    if (hw >= 0.75f) {
        fill_circle(buf, a.x, a.y, hw, c);
        fill_circle(buf, b.x, b.y, hw, c);
    }
}

/* ------------------------------------------------------------- camera */

static float ppm_of(const View *v) { return (float)SCR_W / v->width; }

static V2 to_screen(const View *v, V2 w)
{
    float ppm = ppm_of(v);
    return v2((w.x - v->center.x) * ppm + SCR_W * 0.5f, (v->center.y - w.y) * ppm + SCR_H * 0.5f);
}

/* ----------------------------------------------------------- backdrop */

void render_backdrop(unsigned char *buf, const View *v)
{
    const float sw = SCR_W, sh = SCR_H;
    int i, k, x;
    float ppm = ppm_of(v);
    static const float par[3] = {0.08f, 0.2f, 0.4f};
    static const float base[3] = {0.55f, 0.66f, 0.78f};
    static const float amp[3] = {0.20f, 0.16f, 0.12f};
    static short top[3][SCR_W / 2];

    for (i = 0; i < 32; i++)
        memset(buf + i * (SCR_H / 32) * SCR_W, C_SKY + i, (SCR_H / 32) * SCR_W);
    fill_circle(buf, sw * 0.78f, sh * 0.26f, sh * 0.07f, C_SUN);

    /* three parallax hill layers, two pixels per column */
    for (k = 0; k < 3; k++) {
        float vy = m_clampf(v->center.y * ppm * par[k] * 0.25f, -sh * 0.2f, sh * 0.2f);
        for (x = 0; x < SCR_W / 2; x++) {
            float wx = (v->center.x * ppm * par[k] + (float)(x * 2)) / (sh * 0.9f);
            float n = m_sinf(wx * 1.3f + (float)k * 7.0f) * 0.5f +
                      m_sinf(wx * 3.1f + (float)k * 3.0f) * 0.25f +
                      m_sinf(wx * 7.7f + (float)k) * 0.1f;
            float y = sh * (base[k] - amp[k] * (0.5f + 0.5f * n)) + vy;
            int yi = (int)y;
            top[k][x] = (short)(yi < 0 ? 0 : (yi > SCR_H ? SCR_H : yi));
        }
    }
    /* fill each column from the nearest layer's top down */
    for (x = 0; x < SCR_W / 2; x++) {
        int y, yend = SCR_H;
        for (k = 2; k >= 0; k--) {
            int ys = top[k][x];
            unsigned char *p;
            if (ys >= yend)
                continue;
            p = buf + ys * SCR_W + x * 2;
            for (y = ys; y < yend; y++, p += SCR_W) {
                p[0] = (unsigned char)(C_HILL1 + k);
                p[1] = (unsigned char)(C_HILL1 + k);
            }
            yend = ys;
        }
    }
}

/* ------------------------------------------------------------ terrain */

void render_terrain(unsigned char *buf, const Track *t, const View *v)
{
    float ppm = ppm_of(v);
    float left = v->center.x - v->width * 0.5f;
    float edge_px = m_maxf(v->width / 400.0f, 0.07f) * ppm;
    float band_px = 0.45f * ppm, deep_px = 2.2f * ppm;
    float cy = v->center.y * ppm + SCR_H * 0.5f;
    int x;
    for (x = 0; x < SCR_W; x++) {
        float wx = left + ((float)x + 0.5f) / ppm;
        float sy = cy - track_height(t, wx) * ppm;
        int y0 = (int)m_floorf(sy + 0.5f);
        int ye = (int)m_floorf(sy + edge_px * 0.5f + 0.5f);
        int yb = (int)m_floorf(sy + band_px + 0.5f);
        int yd = (int)m_floorf(sy + deep_px + 0.5f);
        int y;
        unsigned char *p;
        if (y0 >= SCR_H)
            continue;
        if (ye <= y0) ye = y0 + 1;
        y = (int)m_floorf(sy - edge_px * 0.5f + 0.5f);
        if (y < 0) y = 0;
        p = buf + y * SCR_W + x;
        for (; y < SCR_H; y++, p += SCR_W) {
            if (y < ye)
                *p = C_EDGE;
            else if (y < yb)
                *p = C_DIRT_TOP;
            else if (y < yd)
                *p = C_DIRT;
            else
                break;
        }
        for (; y < SCR_H; y++, p += SCR_W)
            *p = C_DIRT_DEEP;
    }
    /* small pebbles for texture (deterministic by index) */
    if (v->width < 80.0f) {
        int j = (int)m_floorf(left / 2.0f);
        float right = left + v->width;
        for (; (float)j * 2.0f < right; j++) {
            unsigned long hsh = ((unsigned long)((long)j * 2654435761UL)) >> 7;
            float px = (float)j * 2.0f + (float)(hsh % 100) / 60.0f;
            float depth = 0.6f + (float)(hsh % 37) / 12.0f;
            float r = (0.06f + (float)(hsh % 5) * 0.02f) * ppm;
            V2 s = to_screen(v, v2(px, track_height(t, px) - depth));
            fill_circle(buf, s.x, s.y, r, depth > 2.2f ? C_PEBBLE_DEEP : C_PEBBLE);
        }
    }
}

/* Start/finish gate and a post every 50 m. */
void render_markers(unsigned char *buf, const Track *t, const View *v)
{
    float ppm = ppm_of(v);
    float left = v->center.x - v->width * 0.5f, right = left + v->width;
    float len = track_length(t);
    int k;
    /* start/finish gate at x = 0 (every lap on a looped track) */
    for (k = (int)m_floorf(left / len) - 1; (float)k * len < right + 3.0f; k++) {
        float x = (float)k * len;
        float g = track_height(t, x);
        int side;
        for (side = -1; side <= 1; side += 2) {
            V2 a = to_screen(v, v2(x + 2.2f * side, track_height(t, x + 2.2f * side)));
            V2 b = to_screen(v, v2(x + 2.2f * side, g + 3.0f));
            thick_px(buf, a, b, 0.12f * ppm, C_POST);
        }
        {
            /* checkered banner */
            int i;
            float cw = 4.4f / 8.0f;
            for (i = 0; i < 8; i++) {
                V2 q[4];
                float x0 = x - 2.2f + cw * (float)i;
                q[0] = to_screen(v, v2(x0, g + 3.0f));
                q[1] = to_screen(v, v2(x0 + cw, g + 3.0f));
                q[2] = to_screen(v, v2(x0 + cw, g + 2.6f));
                q[3] = to_screen(v, v2(x0, g + 2.6f));
                fill_poly(buf, q, 4, (i & 1) ? C_DARK : C_WHITE);
            }
        }
    }
    /* distance posts with a teal flag */
    for (k = (int)m_floorf(left / 50.0f); (float)k * 50.0f < right; k++) {
        float m = (float)k * 50.0f;
        float g = track_height(t, m);
        V2 a = to_screen(v, v2(m, g)), b = to_screen(v, v2(m, g + 1.0f));
        V2 q[4];
        if (k % (int)(len / 50.0f + 0.5f) == 0)
            continue;
        thick_px(buf, a, b, 0.06f * ppm, C_POST);
        q[0] = to_screen(v, v2(m, g + 0.95f));
        q[1] = to_screen(v, v2(m + 0.35f, g + 0.95f));
        q[2] = to_screen(v, v2(m + 0.35f, g + 0.7f));
        q[3] = to_screen(v, v2(m, g + 0.7f));
        fill_poly(buf, q, 4, C_TEAL);
    }
    (void)ppm;
}

/* --------------------------------------------------------------- bike */

void pose_from_sim(Pose *p, const BikeSim *s)
{
    int i;
    p->pos = s->frame.pos;
    p->angle = s->frame.angle;
    for (i = 0; i < 2; i++) {
        p->wheels[i] = s->wheels[i].pos;
        p->wheel_angle[i] = s->wheels[i].angle;
        p->radii[i] = s->wheels[i].radius;
    }
    p->rider_on = !s->crashed;
    p->rider_off = s->rider_off;
    p->rider_pos = s->rider.pos;
    p->rider_angle = s->rider.angle;
    p->lean = s->lean;
}

static float lerp_angle(float a, float b, float t)
{
    float d = b - a;
    if (d > M_PIF) d -= M_TAUF;
    else if (d < -M_PIF) d += M_TAUF;
    return a + d * t;
}

static V2 lerp2(V2 a, V2 b, float t) { return v2_add(a, v2_scale(v2_sub(b, a), t)); }

void pose_lerp(Pose *o, const Pose *a, const Pose *b, float t)
{
    int i;
    t = m_clampf(t, 0.0f, 1.0f);
    *o = *b;
    o->pos = lerp2(a->pos, b->pos, t);
    o->angle = lerp_angle(a->angle, b->angle, t);
    for (i = 0; i < 2; i++) {
        o->wheels[i] = lerp2(a->wheels[i], b->wheels[i], t);
        o->wheel_angle[i] = a->wheel_angle[i] + (b->wheel_angle[i] - a->wheel_angle[i]) * t;
    }
    if (a->rider_off && b->rider_off) {
        o->rider_pos = lerp2(a->rider_pos, b->rider_pos, t);
        o->rider_angle = lerp_angle(a->rider_angle, b->rider_angle, t);
    }
    o->lean = a->lean + (b->lean - a->lean) * t;
}

/* drawing context for one bike: world-to-screen through the bike frame */
typedef struct {
    const View *v;
    unsigned char *buf;
    float ppm;
    V2 pos;
    float s, c;
} Ctx;

static V2 bw(const Ctx *x, V2 local) /* bike-local -> world */
{
    return v2_add(x->pos, v2_rot_sc(local, x->s, x->c));
}

static V2 scr(const Ctx *x, V2 world) { return to_screen(x->v, world); }

static void poly_w(const Ctx *x, const V2 *world, int n, int c)
{
    V2 q[8];
    int i;
    for (i = 0; i < n; i++)
        q[i] = scr(x, world[i]);
    fill_poly(x->buf, q, n, c);
}

static void poly_local(const Ctx *x, const V2 *local, int n, int c)
{
    V2 q[8];
    int i;
    for (i = 0; i < n; i++)
        q[i] = bw(x, local[i]);
    poly_w(x, q, n, c);
}

static void thick_w(const Ctx *x, V2 a, V2 b, float t, int c)
{
    thick_px(x->buf, scr(x, a), scr(x, b), t * x->ppm, c);
}

static void circle_w(const Ctx *x, V2 p, float r, int c)
{
    V2 s = scr(x, p);
    fill_circle(x->buf, s.x, s.y, r * x->ppm, c);
}

static void draw_wheel(const Ctx *x, V2 p, float r, float angle)
{
    int k;
    circle_w(x, p, r, C_TIRE);
    circle_w(x, p, r - 0.06f, C_RIM);
    circle_w(x, p, r - 0.08f, C_INNER);
    /* six spokes read better than twelve at this size */
    for (k = 0; k < 6; k++) {
        float a = angle + (float)k * M_TAUF / 6.0f;
        float sn, cs;
        V2 q;
        m_sincos(a, &sn, &cs);
        q = v2_add(p, v2_scale(v2(cs, sn), r - 0.08f));
        thick_px(x->buf, scr(x, p), scr(x, q), 1.0f, C_RIM);
    }
    circle_w(x, p, 0.05f, C_RIM);
}

static void draw_helmet(const Ctx *x, V2 p, V2 fwd)
{
    V2 up = v2(-fwd.y, fwd.x);
    V2 vz;
    circle_w(x, p, HEAD_RADIUS, C_HELMET);
    thick_w(x, v2_add(v2_sub(p, v2_scale(fwd, 0.10f)), v2_scale(up, 0.08f)),
            v2_add(v2_add(p, v2_scale(fwd, 0.08f)), v2_scale(up, 0.10f)), 0.04f, C_WHITE);
    vz = v2_add(v2_add(p, v2_scale(fwd, 0.08f)), v2_scale(up, 0.01f));
    thick_w(x, vz, v2_sub(v2_add(vz, v2_scale(fwd, 0.07f)), v2_scale(up, 0.03f)), 0.06f, C_VISOR);
    thick_w(x, v2_add(v2_add(p, v2_scale(fwd, 0.09f)), v2_scale(up, 0.12f)),
            v2_add(v2_add(p, v2_scale(fwd, 0.22f)), v2_scale(up, 0.10f)), 0.035f, C_HELMET);
}

static void draw_rider_on_bike(const Ctx *x, V2 bar, float lean)
{
    V2 hip_p, shoulder_p, head_p;
    V2 hip, knee, foot, shoulder, hand, elbow, toe;
    rider_points(lean, &hip_p, &shoulder_p, &head_p);
    hip = bw(x, hip_p);
    knee = bw(x, v2(0.16f, 0.12f));
    foot = bw(x, v2(-0.06f, -0.12f));
    toe = bw(x, v2(0.1f, -0.12f));
    shoulder = bw(x, shoulder_p);
    hand = bw(x, bar);
    elbow = bw(x, v2_add(v2_scale(v2_add(shoulder_p, bar), 0.5f),
                         v2(0.04f - 0.04f * lean, -0.12f - 0.04f * m_maxf(lean, 0.0f))));
    thick_w(x, hip, knee, 0.15f, C_PANTS);
    thick_w(x, knee, foot, 0.12f, C_PANTS);
    thick_w(x, foot, toe, 0.09f, C_BOOT);
    thick_w(x, hip, shoulder, 0.2f, C_JERSEY);
    thick_w(x, shoulder, elbow, 0.09f, C_JERSEY);
    thick_w(x, elbow, hand, 0.08f, C_JERSEY);
    draw_helmet(x, bw(x, head_p), v2(x->c, x->s));
}

static void draw_rider_tumbling(const Ctx *bx, V2 p, float ang)
{
    Ctx x = *bx;
    V2 hip, shoulder;
    x.pos = p;
    m_sincos(ang, &x.s, &x.c);
    hip = bw(&x, v2(-0.1f, -0.1f));
    shoulder = bw(&x, v2(0.0f, 0.35f));
    thick_w(&x, hip, shoulder, 0.2f, C_JERSEY);
    thick_w(&x, hip, bw(&x, v2(0.25f, -0.35f)), 0.14f, C_PANTS);
    thick_w(&x, hip, bw(&x, v2(-0.2f, -0.45f)), 0.14f, C_PANTS);
    thick_w(&x, shoulder, bw(&x, v2(0.35f, 0.3f)), 0.08f, C_JERSEY);
    thick_w(&x, shoulder, bw(&x, v2(-0.3f, 0.15f)), 0.08f, C_JERSEY);
    draw_helmet(&x, bw(&x, v2(0.02f, 0.55f)), v2(x.c, x.s));
}

void render_bike(unsigned char *buf, const View *v, const Pose *p, const BikeSetup *setup)
{
    Ctx x;
    float rake = setup->rake_deg * (M_PIF / 180.0f);
    V2 axis_f = v2(m_sinf(rake), -m_cosf(rake));
    V2 anchor_f = v2(setup->front_distance, -setup->front_height);
    V2 fork_top = v2_sub(anchor_f, v2_scale(axis_f, 0.34f));
    V2 bar = v2_add(fork_top, v2(-0.10f, 0.08f));
    V2 pivot, shock_top, shock_bot, ft, anchor_w, fd, up, side, fc;
    V2 q[4];
    float l;

    x.v = v;
    x.buf = buf;
    x.ppm = ppm_of(v);
    x.pos = p->pos;
    m_sincos(p->angle, &x.s, &x.c);

    /* rear wheel + swingarm + shock */
    draw_wheel(&x, p->wheels[1], p->radii[1], p->wheel_angle[1]);
    pivot = bw(&x, v2(-0.08f, -0.12f));
    thick_w(&x, pivot, p->wheels[1], 0.07f, C_METAL);
    shock_top = bw(&x, v2(-0.30f, 0.18f));
    shock_bot = v2_add(pivot, v2_scale(v2_sub(p->wheels[1], pivot), 0.45f));
    thick_w(&x, shock_top, shock_bot, 0.05f, C_ACCENT);

    /* engine and frame */
    q[0] = v2(-0.25f, -0.24f); q[1] = v2(0.22f, -0.24f);
    q[2] = v2(0.30f, 0.04f);   q[3] = v2(-0.20f, 0.08f);
    poly_local(&x, q, 4, C_METAL);
    thick_w(&x, bw(&x, v2_add(fork_top, v2_scale(axis_f, 0.08f))), bw(&x, v2(0.18f, -0.20f)), 0.05f, C_METAL);
    thick_w(&x, bw(&x, v2_add(fork_top, v2_scale(axis_f, 0.08f))), bw(&x, v2(-0.25f, 0.16f)), 0.05f, C_METAL);
    /* side panel / rear fender */
    q[0] = v2(-0.15f, 0.16f);
    q[1] = v2(-setup->rear_distance - 0.22f, 0.30f);
    q[2] = v2(-setup->rear_distance * 0.7f, 0.18f);
    q[3] = v2(-0.30f, 0.02f);
    poly_local(&x, q, 4, C_BODY);
    /* tank */
    q[0] = v2(-0.02f, 0.20f); q[1] = v2(0.42f, 0.34f);
    q[2] = v2(0.55f, 0.20f);  q[3] = v2(0.12f, 0.05f);
    poly_local(&x, q, 4, C_BODY);
    /* seat */
    q[0] = v2(-0.72f, 0.24f); q[1] = v2(-0.02f, 0.27f);
    q[2] = v2(0.0f, 0.21f);   q[3] = v2(-0.70f, 0.18f);
    poly_local(&x, q, 4, C_DARK);

    if (p->rider_on)
        draw_rider_on_bike(&x, bar, p->lean);

    /* front fork + wheel + fender */
    draw_wheel(&x, p->wheels[0], p->radii[0], p->wheel_angle[0]);
    ft = bw(&x, fork_top);
    anchor_w = bw(&x, anchor_f);
    thick_w(&x, ft, v2_add(anchor_w, v2_scale(v2_sub(p->wheels[0], anchor_w), 0.2f)), 0.055f, C_CHROME);
    thick_w(&x, anchor_w, p->wheels[0], 0.075f, C_METAL);
    thick_w(&x, ft, bw(&x, bar), 0.04f, C_DARK);
    fd = v2_sub(p->wheels[0], anchor_w);
    l = v2_len(fd);
    up = l > 1e-4f ? v2_scale(fd, -1.0f / l) : v2(-x.s, x.c);
    side = v2(up.y, -up.x);
    fc = v2_add(p->wheels[0], v2_scale(up, p->radii[0] + 0.07f));
    {
        V2 f[4];
        f[0] = v2_sub(v2_sub(fc, v2_scale(side, 0.28f)), v2_scale(up, 0.05f));
        f[1] = v2_sub(v2_add(fc, v2_scale(side, 0.22f)), v2_scale(up, 0.02f));
        f[2] = v2_add(v2_add(fc, v2_scale(side, 0.22f)), v2_scale(up, 0.03f));
        f[3] = v2_sub(fc, v2_scale(side, 0.28f));
        poly_w(&x, f, 4, C_BODY);
    }
    /* number plate */
    q[0] = v2_add(fork_top, v2(0.02f, -0.02f));
    q[1] = v2_add(fork_top, v2(0.16f, 0.00f));
    q[2] = v2_add(fork_top, v2(0.14f, -0.22f));
    q[3] = v2_add(fork_top, v2(0.04f, -0.24f));
    poly_local(&x, q, 4, C_PLATE);

    if (p->rider_off)
        draw_rider_tumbling(&x, p->rider_pos, p->rider_angle);
}
