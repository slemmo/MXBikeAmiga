/* Race HUD, laid out like the Win/Mac version at 320x256: time and lap top
 * left, speed/gear/rpm bottom left, gas/brake gauge on the right. */
#include "hud.h"
#include "render.h"
#include "physics.h"
#include <stdio.h>
#include <string.h>

#define GAUGE_X 306
#define GAUGE_Y 24
#define GAUGE_W 6
#define GAUGE_H 208

static void panel(unsigned char *buf, int x, int y, int w, int h)
{
    fill_rect(buf, x, y, w, h, C_PANEL_EDGE);
    fill_rect(buf, x + 1, y + 1, w - 2, h - 2, C_PANEL);
}

void hud_draw_chunky(unsigned char *buf, const HudInfo *h)
{
    int rpm_w, mark, gas_h, brake_h, mid;
    float r;
    panel(buf, 4, 4, 82, 30);
    panel(buf, 4, 222, 104, 30);
    /* rpm bar */
    r = m_clampf((h->rpm - IDLE_RPM) / (REDLINE_RPM - IDLE_RPM), 0.0f, 1.0f);
    rpm_w = (int)(r * 94.0f);
    fill_rect(buf, 9, 244, 94, 4, C_GAUGE_BG);
    fill_rect(buf, 9, 244, rpm_w, 4, r > 0.92f ? C_RED : C_TEAL);
    /* gas/brake gauge: top part gas, bottom part brake */
    mid = (int)(GAUGE_H * 0.62f);
    fill_rect(buf, GAUGE_X - 1, GAUGE_Y - 1, GAUGE_W + 2, GAUGE_H + 2, C_PANEL_EDGE);
    fill_rect(buf, GAUGE_X, GAUGE_Y, GAUGE_W, GAUGE_H, C_GAUGE_BG);
    gas_h = (int)(m_clampf(h->throttle, 0.0f, 1.0f) * (float)mid);
    brake_h = (int)(m_clampf(h->brake, 0.0f, 1.0f) * (float)(GAUGE_H - mid));
    fill_rect(buf, GAUGE_X, GAUGE_Y + mid - gas_h, GAUGE_W, gas_h, C_GREEN);
    fill_rect(buf, GAUGE_X, GAUGE_Y + mid, GAUGE_W, brake_h, C_RED);
    /* where the pointer is */
    mark = GAUGE_Y + (int)(m_clampf(h->pointer, 0.0f, 1.0f) * (float)(GAUGE_H - 1));
    fill_rect(buf, GAUGE_X - 3, mark, GAUGE_W + 6, 1, C_TEXT);
}

static void put(HudText *t, int x, int y, int pen, const char *s)
{
    t->x = (short)x;
    t->y = (short)y;
    t->pen = (unsigned char)pen;
    strncpy(t->text, s, sizeof(t->text) - 1);
    t->text[sizeof(t->text) - 1] = 0;
}

int hud_text(const HudInfo *h, HudText *out)
{
    int n = 0, cs, secs, mins;
    char s[40];
    float tm = h->time < 0.0f ? 0.0f : h->time;
    mins = (int)(tm / 60.0f);
    secs = (int)(tm - (float)mins * 60.0f);
    cs = (int)((tm - (float)mins * 60.0f - (float)secs) * 100.0f);
    sprintf(s, "%d:%02d.%02d", mins, secs, cs);
    put(&out[n++], 9, 8, C_TEXT, s);
    sprintf(s, "Lap %d/%d", h->lap, h->laps);
    put(&out[n++], 9, 22, C_TEXT_DIM, s);
    sprintf(s, "%3d", (int)(h->speed_kmh + 0.5f));
    put(&out[n++], 9, 228, C_TEXT, s);
    put(&out[n++], 36, 228, C_TEXT_DIM, "km/h");
    if (h->gear == 0)
        strcpy(s, "N");
    else
        sprintf(s, "%d", h->gear);
    put(&out[n++], 76, 228, C_ORANGE, s);
    put(&out[n++], 86, 228, C_TEXT_DIM, h->auto_shift ? "A" : "M");
    if (h->track_name)
        put(&out[n++], 300 - 8 * (int)strlen(h->track_name), 6, C_TEXT, h->track_name);
    if (h->bike_name)
        put(&out[n++], 300 - 8 * (int)strlen(h->bike_name), 16, C_TEXT_DIM, h->bike_name);
    sprintf(s, "%2d fps", h->fps);
    put(&out[n++], 252, 244, C_TEXT_DIM, s);
    if (h->crashed)
        put(&out[n++], 160 - 4 * 7, 90, C_RED, "Crashed");
    if (!h->sound)
        put(&out[n++], 120, 244, C_TEXT_DIM, "no sound");
    if (h->debug)
        put(&out[n++], 120, 40, C_TEXT, h->debug);
    return n;
}
