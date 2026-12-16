/* Immediate-mode UI in the chunky buffer (see ui.h). */
#include "ui.h"
#include "plat.h"
#include <string.h>

Ui ui;

void ui_begin(unsigned char *buf, const UiInput *in, float dt)
{
    ui.buf = buf;
    ui.in = in;
    ui.time += dt;
    ui.block = 0;
    ui.clicked = 0;
    if (!in->lmb)
        ui.active = 0;
}

int ui_typing(void) { return ui.focus != 0; }

int ui_key(int k) { return !ui.focus && ui.in->pressed[k]; }

/* ---------------------------------------------------------------- text */

int ui_text_width(const char *s) { return (int)strlen(s) * CH; }

static void glyphs(int x, int y, int pen, const char *s, int scale)
{
    const PlatFont *f = plat_font();
    unsigned char *buf = ui.buf;
    if (!f)
        return;
    for (; *s; s++, x += f->width * scale) {
        int ch = (unsigned char)*s, r, i, off, w;
        if (ch < f->lo || ch > f->hi)
            ch = f->hi + 1; /* the font's "unknown" glyph */
        off = (int)(f->loc[ch - f->lo] >> 16);
        w = (int)(f->loc[ch - f->lo] & 0xffff);
        if (x >= SCR_W)
            break;
        for (r = 0; r < f->height; r++) {
            const unsigned char *row = f->data + r * f->modulo;
            for (i = 0; i < w; i++) {
                int bit = off + i;
                if (row[bit >> 3] & (0x80 >> (bit & 7))) {
                    int px = x + i * scale, py = y + r * scale, a, b;
                    for (b = 0; b < scale; b++)
                        for (a = 0; a < scale; a++) {
                            int xx = px + a, yy = py + b;
                            if (xx >= 0 && xx < SCR_W && yy >= 0 && yy < SCR_H)
                                buf[yy * SCR_W + xx] = (unsigned char)pen;
                        }
                }
            }
        }
    }
}

void ui_text(int x, int y, int pen, const char *s) { glyphs(x, y, pen, s, 1); }

void ui_text_shadow(int x, int y, int pen, const char *s)
{
    glyphs(x + 1, y + 1, C_DARK, s, 1);
    glyphs(x, y, pen, s, 1);
}

void ui_text_center(int cx, int y, int pen, const char *s) { glyphs(cx - ui_text_width(s) / 2, y, pen, s, 1); }

void ui_text_right(int rx, int y, int pen, const char *s) { glyphs(rx - ui_text_width(s), y, pen, s, 1); }

void ui_text_big(int x, int y, int pen, const char *s, int scale)
{
    glyphs(x + scale, y + scale, C_DARK, s, scale);
    glyphs(x, y, pen, s, scale);
}

int ui_text_wrap(int x, int y, int w, int pen, const char *s)
{
    int per = w / CH, y0 = y;
    char line[64];
    if (per > 63)
        per = 63;
    while (*s) {
        int n = (int)strlen(s), cut = n;
        if (n > per) {
            cut = per;
            while (cut > 0 && s[cut] != ' ')
                cut--;
            if (cut == 0)
                cut = per;
        }
        memcpy(line, s, cut);
        line[cut] = 0;
        ui_text(x, y, pen, line);
        y += 10;
        s += cut;
        while (*s == ' ')
            s++;
    }
    return y - y0;
}

void ui_fit(char *out, const char *s, int w)
{
    int max = w / CH, n = (int)strlen(s);
    if (max < 3)
        max = 3;
    if (max > 63)
        max = 63;
    if (n <= max) {
        strcpy(out, s);
        return;
    }
    memcpy(out, s, max - 2);
    out[max - 2] = '.';
    out[max - 1] = '.';
    out[max] = 0;
}

/* -------------------------------------------------------------- shapes */

void ui_fill(int x, int y, int w, int h, int c) { fill_rect(ui.buf, x, y, w, h, c); }

void ui_frame(int x, int y, int w, int h, int c)
{
    fill_rect(ui.buf, x, y, w, 1, c);
    fill_rect(ui.buf, x, y + h - 1, w, 1, c);
    fill_rect(ui.buf, x, y, 1, h, c);
    fill_rect(ui.buf, x + w - 1, y, 1, h, c);
}

void ui_panel(int x, int y, int w, int h)
{
    ui_fill(x, y, w, h, C_PANEL);
    ui_frame(x, y, w, h, C_PANEL_EDGE);
}

int ui_hit(int x, int y, int w, int h)
{
    const UiInput *in = ui.in;
    return in->mx >= x && in->mx < x + w && in->my >= y && in->my < y + h;
}

/* ------------------------------------------------------------- widgets */

int ui_button_sel(int x, int y, int w, int h, const char *label, int selected)
{
    int hot = !ui.block && !ui.active && ui_hit(x, y, w, h);
    int c = selected ? C_ACCENT_DIM : hot ? C_BUTTON_HOT : C_BUTTON;
    char fit[64];
    ui_fill(x, y, w, h, c);
    ui_frame(x, y, w, h, hot ? C_ACCENT : C_PANEL_EDGE);
    ui_fit(fit, label, w - 4);
    ui_text_center(x + w / 2, y + (h - CH) / 2, C_TEXT, fit);
    if (hot && ui.in->lmb_pressed && !ui.clicked) {
        ui.clicked = 1;
        ui.focus = 0;
        return 1;
    }
    return 0;
}

int ui_button(int x, int y, int w, int h, const char *label) { return ui_button_sel(x, y, w, h, label, 0); }

int ui_slider(int x, int y, int w, float *v, float min, float max)
{
    int changed = 0, kx;
    float t;
    if (!ui.block && ui.in->lmb_pressed && !ui.clicked && ui_hit(x - 3, y - 3, w + 6, 12)) {
        ui.active = v;
        ui.clicked = 1;
        ui.focus = 0;
    }
    if (ui.active == v && ui.in->lmb) {
        float nv = min + (max - min) * m_clampf((float)(ui.in->mx - x) / (float)(w - 1), 0.0f, 1.0f);
        if (nv != *v) {
            *v = nv;
            changed = 1;
        }
    }
    t = m_clampf((*v - min) / (max - min), 0.0f, 1.0f);
    kx = x + (int)(t * (float)(w - 1) + 0.5f);
    ui_fill(x, y + 2, w, 3, C_GAUGE_BG);
    ui_fill(x, y + 2, kx - x, 3, C_ACCENT_DIM);
    ui_fill(kx - 2, y, 5, 7, ui.active == v ? C_ACCENT : C_TEXT);
    return changed;
}

int ui_toggle(int x, int y, int w, int h, const char *label, int *v)
{
    int r = ui_button_sel(x, y, w, h, "", 0);
    char fit[64];
    ui_fill(x + 4, y + (h - 8) / 2, 8, 8, *v ? C_TEAL : C_FIELD);
    ui_frame(x + 4, y + (h - 8) / 2, 8, 8, C_TEXT_DIM);
    ui_fit(fit, label, w - 20);
    ui_text(x + 16, y + (h - CH) / 2, C_TEXT, fit);
    if (r)
        *v = !*v;
    return r;
}

int ui_text_field(int x, int y, int w, char *s, int size)
{
    const UiInput *in = ui.in;
    int changed = 0, n, i, first, max = (w - 6) / CH;
    if (!ui.block && in->lmb_pressed && !ui.clicked) {
        if (ui_hit(x, y, w, 12)) {
            ui.focus = s;
            ui.clicked = 1;
        } else if (ui.focus == s)
            ui.focus = 0;
    }
    if (ui.focus == s && !ui.block) {
        for (i = 0; i < in->ntyped; i++) {
            int c = in->typed[i];
            n = (int)strlen(s);
            if (c == 8) {
                if (n > 0) {
                    s[n - 1] = 0;
                    changed = 1;
                }
            } else if (c == 13 || c == 27) {
                ui.focus = 0;
            } else if (c >= 32 && c != 127 && n < size - 1) {
                s[n] = (char)c;
                s[n + 1] = 0;
                changed = 1;
            }
        }
    }
    ui_fill(x, y, w, 12, C_FIELD);
    ui_frame(x, y, w, 12, ui.focus == s ? C_ACCENT : C_PANEL_EDGE);
    n = (int)strlen(s);
    first = n > max - 1 ? n - (max - 1) : 0; /* keep the end in view */
    ui_text(x + 3, y + 2, C_TEXT, s + first);
    if (ui.focus == s && ((int)(ui.time * 2.5f) & 1) == 0)
        ui_fill(x + 3 + (n - first) * CH, y + 2, 2, 8, C_ACCENT);
    return changed;
}

/* ------------------------------------------------------------- pointer */

void ui_pointer(void)
{
    static const char *const shape[] = {
        "X.........", "XX........", "XWX.......", "XWWX......", "XWWWX.....", "XWWWWX....",
        "XWWWWWX...", "XWWWWWWX..", "XWWWWXXXX.", "XWXWWX....", "XX.XWWX...", "X..XWWX...",
        "....XWWX..", "....XXX...",
    };
    int r, i;
    for (r = 0; r < 14; r++)
        for (i = 0; shape[r][i]; i++) {
            int x = ui.in->mx + i, y = ui.in->my + r;
            char c = shape[r][i];
            if (c == '.' || x < 0 || y < 0 || x >= SCR_W || y >= SCR_H)
                continue;
            ui.buf[y * SCR_W + x] = (unsigned char)(c == 'X' ? C_DARK : C_WHITE);
        }
}
