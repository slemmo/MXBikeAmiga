/* Race HUD: panels and gauges are drawn into the chunky buffer; text is
 * returned as a list so the Amiga side can print it with the ROM font
 * after the chunky-to-planar step. */
#ifndef HUD_H
#define HUD_H

typedef struct {
    float time;
    int lap, laps;
    float speed_kmh;
    int gear, auto_shift;
    float rpm, throttle, brake;
    float pointer; /* 0 top .. 1 bottom, where the mouse throttle is */
    int fps;
    int crashed;
    int sound;
    const char *track_name;
    const char *bike_name;
    const char *debug; /* timing line (F1), or 0 */
} HudInfo;

typedef struct {
    short x, y; /* top-left of the text in pixels */
    unsigned char pen;
    char text[40];
} HudText;

#define HUD_MAX_TEXT 16

void hud_draw_chunky(unsigned char *buf, const HudInfo *h);
/* Fills out[] and returns how many lines of text to print. */
int hud_text(const HudInfo *h, HudText *out);

#endif
