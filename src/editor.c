/* Track editor (port of editor.rs).
 *
 * Press on the track surface and drag to draw: the red pen follows the
 * pointer at the pen speed (Options). Press above or below the surface and
 * drag to scroll (the farther, the faster); drag with the right button to
 * pan; Shift-drag moves the whole track up or down. +/- zoom, the arrow
 * keys pan, Ctrl-Z or U undoes. The strip at the bottom shows the whole
 * track; click it to jump. */
#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TOP 16
#define BOTTOM 218
#define UNDO_MAX 12

enum { T_DRAW, T_SMOOTH };
enum { D_NONE, D_DRAW, D_SMOOTH, D_SCROLL, D_GRAB, D_SHIFT, D_MINIMAP };

static float heights[TRACK_MAX_SAMPLES];
static Track track;
static View view;
static int tool, drag, info_open, confirm_exit, dirty;
static V2 pen, drag_start;
static float shift_last_y;
static char status[48];
static float status_t;
static float *undo_h[UNDO_MAX];
static int undo_n[UNDO_MAX], undo_count;

static void say(const char *s)
{
    strncpy(status, s, sizeof(status) - 1);
    status_t = 4.0f;
}

void editor_open(const Track *t)
{
    int i;
    track = *t;
    memcpy(heights, t->heights, sizeof(float) * t->n);
    track.heights = heights;
    view.center = v2(20.0f, track_height(&track, 20.0f) + 3.0f);
    view.width = 70.0f;
    for (i = 0; i < undo_count; i++)
        free(undo_h[i]);
    undo_count = 0;
    tool = T_DRAW;
    drag = D_NONE;
    info_open = confirm_exit = dirty = 0;
    say("Drag on the ground to draw it");
    status_t = 6.0f;
    cur_screen = S_EDITOR;
}

static void push_undo(void)
{
    float *h = malloc(sizeof(float) * track.n);
    dirty = 1;
    if (!h)
        return;
    if (undo_count == UNDO_MAX) {
        free(undo_h[0]);
        memmove(undo_h, undo_h + 1, sizeof(undo_h[0]) * (UNDO_MAX - 1));
        memmove(undo_n, undo_n + 1, sizeof(undo_n[0]) * (UNDO_MAX - 1));
        undo_count--;
    }
    memcpy(h, heights, sizeof(float) * track.n);
    undo_h[undo_count] = h;
    undo_n[undo_count++] = track.n;
}

static void do_undo(void)
{
    if (!undo_count) {
        say("Nothing to undo.");
        return;
    }
    undo_count--;
    track.n = undo_n[undo_count];
    memcpy(heights, undo_h[undo_count], sizeof(float) * track.n);
    free(undo_h[undo_count]);
    say("Undone.");
}

static int index_of(int i)
{
    int n = track.n;
    if (track.looped) {
        i %= n;
        return i < 0 ? i + n : i;
    }
    return i >= 0 && i < n ? i : -1;
}

/* lay the pen line from a to b into the height field */
static void stroke(V2 a, V2 b)
{
    float sp = track.spacing;
    V2 lo = a.x <= b.x ? a : b, hi = a.x <= b.x ? b : a;
    int i0 = (int)(-m_floorf(-lo.x / sp)), i1 = (int)m_floorf(hi.x / sp), i;
    for (i = i0; i <= i1; i++) {
        float x = (float)i * sp;
        float t = m_absf(hi.x - lo.x) < 1e-5f ? 1.0f : (x - lo.x) / (hi.x - lo.x);
        int k = index_of(i);
        if (k >= 0)
            heights[k] = m_clampf(lo.y + (hi.y - lo.y) * t, -200.0f, 400.0f);
    }
}

/* when the pen lifts, ease the new line back into the old ground ahead */
static void blend_after_pen(float meters)
{
    float sp = track.spacing;
    int i0 = (int)(-m_floorf(-pen.x / sp)), n = (int)(meters / sp), j;
    for (j = 0; j < n; j++) {
        float t = (float)(j + 1) / (float)(n + 1), s = t * t * (3.0f - 2.0f * t);
        int k = index_of(i0 + j);
        if (k >= 0)
            heights[k] = pen.y + (heights[k] - pen.y) * s;
    }
}

static void smooth_at(float x, float radius, float dt)
{
    static float old[300];
    float sp = track.spacing;
    int c = (int)m_floorf(x / sp + 0.5f), r = (int)(radius / sp), i;
    if (r > 140)
        r = 140;
    for (i = -r - 2; i <= r + 2; i++)
        old[i + r + 2] = track_sample(&track, c + i);
    for (i = -r; i <= r; i++) {
        const float *o = old + i + r + 2;
        float avg = (o[-2] + o[-1] * 2.0f + o[0] * 2.0f + o[1] * 2.0f + o[2]) / 8.0f;
        float w = 1.0f - m_absf((float)i / ((float)r + 1.0f));
        float k = m_minf(dt * 12.0f * w, 1.0f);
        int idx = index_of(c + i);
        if (idx >= 0)
            heights[idx] += (avg - heights[idx]) * k;
    }
}

static int save(void)
{
    char *p = track.name, *e;
    int k;
    while (*p == ' ')
        p++;
    memmove(track.name, p, strlen(p) + 1);
    e = track.name + strlen(track.name);
    while (e > track.name && e[-1] == ' ')
        *--e = 0;
    if (!track.name[0] || is_builtin_track_name(track.name)) {
        info_open = 1;
        say("Give your track its own name.");
        return 0;
    }
    k = save_track(&track);
    if (k < 0) {
        say("Could not save the track.");
        return 0;
    }
    dirty = 0;
    cur_track = k;
    strcpy(settings.track, track.name);
    save_settings();
    say("Saved to data/tracks.");
    return 1;
}

/* ---------------------------------------------------------------- draw */

static float grid_step(void) { return view.width > 300.0f ? 50.0f : view.width > 100.0f ? 10.0f : 5.0f; }

static void draw_grid(unsigned char *buf)
{
    V2 lo = view_to_world(&view, 0.0f, (float)BOTTOM), hi = view_to_world(&view, (float)SCR_W, (float)TOP);
    float step = grid_step(), x, y;
    int sx, sy, k;
    for (x = m_floorf(lo.x / step) * step; x < hi.x; x += step) {
        sx = (int)view_to_screen(&view, v2(x, 0.0f)).x;
        if (sx < 0 || sx >= SCR_W)
            continue;
        for (k = TOP; k < BOTTOM; k += 2)
            buf[k * SCR_W + sx] = C_GRID;
    }
    for (y = m_floorf(lo.y / step) * step; y < hi.y; y += step) {
        sy = (int)view_to_screen(&view, v2(0.0f, y)).y;
        if (sy < TOP || sy >= BOTTOM)
            continue;
        for (k = y == 0.0f ? 0 : (sy & 1); k < SCR_W; k += y == 0.0f ? 1 : 3)
            buf[sy * SCR_W + k] = C_GRID;
    }
    /* shade beyond the ends of an open track */
    if (!track.looped) {
        int x0 = (int)view_to_screen(&view, v2(0.0f, 0.0f)).x;
        int x1 = (int)view_to_screen(&view, v2(track_length(&track), 0.0f)).x;
        for (sy = TOP; sy < BOTTOM; sy++)
            for (sx = sy & 1; sx < SCR_W; sx += 2)
                if (sx < x0 || sx > x1)
                    buf[sy * SCR_W + sx] = C_DARK;
    }
}

static void draw_red_line(unsigned char *buf)
{
    V2 lo = view_to_world(&view, 0.0f, 0.0f), hi = view_to_world(&view, (float)SCR_W, 0.0f);
    float sp = track.spacing;
    int i0 = (int)m_floorf(lo.x / sp) - 1, i1 = (int)(-m_floorf(-hi.x / sp)) + 1;
    int step = (int)(-m_floorf(-(view.width / 320.0f) / sp)), i;
    if (step < 1)
        step = 1;
    for (i = i0; i < i1; i += step) {
        V2 a = view_to_screen(&view, track_vertex(&track, i));
        V2 b = view_to_screen(&view, track_vertex(&track, i + step));
        draw_line(buf, a.x, a.y, b.x, b.y, 2.0f, C_RED);
    }
}

static void draw_minimap(int allow)
{
    int x = 4, y = 220, w = 312, h = 20, px, n = track.n;
    float mn = 1e9f, mx = -1e9f, range, len = track_length(&track), c, a, b;
    int i;
    for (i = 0; i < n; i++) {
        mn = m_minf(mn, heights[i]);
        mx = m_maxf(mx, heights[i]);
    }
    range = m_maxf(mx - mn, 4.0f);
    ui_panel(x, y, w, h);
    for (px = 0; px < w - 4; px++) {
        int k = px * n / (w - 4);
        int py = y + h - 3 - (int)((heights[k] - mn) / range * (float)(h - 6));
        ui_fill(x + 2 + px, py, 1, 1, C_ACCENT);
    }
    c = track.looped ? view.center.x - m_floorf(view.center.x / len) * len : view.center.x;
    a = m_clampf((c - view.width * 0.5f) / len, 0.0f, 1.0f);
    b = m_clampf((c + view.width * 0.5f) / len, 0.0f, 1.0f);
    {
        int vx = x + 2 + (int)(a * (float)(w - 4)), vw = (int)((b - a) * (float)(w - 4));
        ui_frame(vx, y + 1, vw < 3 ? 3 : vw, h - 2, C_TEXT);
    }
    if (allow && ui_hit(x, y, w, h) && ui.in->lmb_pressed && !ui.clicked) {
        drag = D_MINIMAP;
        ui.clicked = 1;
    }
    if (drag == D_MINIMAP) {
        float t = m_clampf((float)(ui.in->mx - x - 2) / (float)(w - 4), 0.0f, 1.0f);
        view.center.x = t * len;
        view.center.y = track_height(&track, view.center.x) + view.width * 0.6f * 0.15f;
    }
}

/* --------------------------------------------------------------- input */

static void world_input(const UiInput *in, float dt)
{
    V2 mw = view_to_world(&view, (float)in->mx, (float)in->my);
    int in_world = in->my >= TOP && in->my < BOTTOM;
    int shift = in->held[K_LSHIFT] || in->held[K_RSHIFT];
    float pan = view.width * 0.8f * dt;
    float zoom = 0.0f;

    if (in->held[K_LEFT]) view.center.x -= pan;
    if (in->held[K_RIGHT]) view.center.x += pan;
    if (in->held[K_UP]) view.center.y += pan;
    if (in->held[K_DOWN]) view.center.y -= pan;
    if (in->held[K_EQUAL] || in->held[K_KP_PLUS]) zoom = -1.5f * dt;
    if (in->held[K_MINUS] || in->held[K_KP_MINUS]) zoom = 1.5f * dt;
    if (zoom != 0.0f) {
        V2 before = mw, after;
        view.width = m_clampf(view.width * (1.0f + zoom), 12.0f, 600.0f);
        after = view_to_world(&view, (float)in->mx, (float)in->my);
        if (in_world)
            view.center = v2_add(view.center, v2_sub(before, after));
        mw = view_to_world(&view, (float)in->mx, (float)in->my);
    }

    if (in_world && in->lmb_pressed && !ui.clicked) {
        float surface = track_height(&track, mw.x);
        int near = m_absf(mw.y - surface) < m_maxf(view.width / 45.0f, 0.8f);
        if (shift) {
            push_undo();
            drag = D_SHIFT;
            shift_last_y = mw.y;
        } else if (tool == T_SMOOTH) {
            push_undo();
            drag = D_SMOOTH;
        } else if (near) {
            push_undo();
            pen = v2(mw.x, surface);
            drag = D_DRAW;
        } else {
            drag = D_SCROLL;
            drag_start = v2((float)in->mx, (float)in->my);
        }
    }
    if (in_world && in->rmb_pressed) {
        drag = D_GRAB;
        drag_start = v2((float)in->mx, (float)in->my);
    }
    if (!in->lmb && !in->rmb) {
        if (drag == D_DRAW)
            blend_after_pen(3.0f);
        drag = D_NONE;
        return;
    }
    switch (drag) {
    case D_DRAW: {
        float sp = settings.edit_speed;
        float k = m_minf(6.0f * sp * dt, 1.0f);
        V2 old = pen, nw = v2_add(pen, v2_scale(v2_sub(mw, pen), k)), d;
        float max_step = view.width * 0.02f * m_maxf(sp, 0.5f), len = track_length(&track);
        d = v2_sub(nw, old);
        if (v2_len(d) > max_step)
            nw = v2_add(old, v2_scale(d, max_step / v2_len(d)));
        if (track.looped && ((nw.x >= len && old.x < len) || (nw.x < 0.0f && old.x >= 0.0f))) {
            /* reached the end: join it to the start */
            float edge = nw.x >= len ? len - 0.01f : 0.0f;
            float t = (edge - old.x) / (nw.x - old.x);
            stroke(old, v2_add(old, v2_scale(v2_sub(nw, old), t)));
            track_close_loop(&track, 15.0f);
            drag = D_NONE;
            say("Reached the end: joined it to the start.");
            return;
        }
        if (!track.looped)
            nw.x = m_clampf(nw.x, 0.0f, len - track.spacing);
        stroke(old, nw);
        pen = nw;
        /* keep the pen on screen */
        {
            float edge = view.width * 0.35f, f = m_minf(dt * 4.0f, 1.0f);
            if (pen.x > view.center.x + edge)
                view.center.x += (pen.x - view.center.x - edge) * f;
            else if (pen.x < view.center.x - edge)
                view.center.x += (pen.x - view.center.x + edge) * f;
        }
        break;
    }
    case D_SMOOTH:
        smooth_at(mw.x, m_maxf(view.width / 40.0f, 1.5f), dt);
        break;
    case D_SCROLL: {
        float ppm = (float)SCR_W / view.width;
        view.center.x += ((float)in->mx - drag_start.x) / ppm * dt * 3.0f;
        view.center.y -= ((float)in->my - drag_start.y) / ppm * dt * 3.0f;
        break;
    }
    case D_GRAB: {
        float ppm = (float)SCR_W / view.width;
        view.center.x -= ((float)in->mx - drag_start.x) / ppm;
        view.center.y += ((float)in->my - drag_start.y) / ppm;
        drag_start = v2((float)in->mx, (float)in->my);
        break;
    }
    case D_SHIFT: {
        float dy = mw.y - shift_last_y;
        int i;
        for (i = 0; i < track.n; i++)
            heights[i] += dy;
        shift_last_y = mw.y;
        break;
    }
    }
}

/* ---------------------------------------------------------- track info */

static void info_dialog(void)
{
    char s[40];
    int x = 16, y = 24, w = 288;
    ui_panel(x, y, w, 196);
    ui_text(x + 8, y + 6, C_ACCENT, "Track Info");
    ui_text(x + 8, y + 22, C_TEXT_DIM, "Name");
    if (ui_text_field(x + 8, y + 32, w - 16, track.name, 41))
        dirty = 1;
    ui_text(x + 8, y + 50, C_TEXT_DIM, "Description");
    if (ui_text_field(x + 8, y + 60, w - 16, track.description, 161))
        dirty = 1;
    y += 82;
    sprintf(s, "Length: %d m", (int)(track_length(&track) + 0.5f));
    ui_text(x + 8, y + 3, C_TEXT, s);
    if (ui_button(x + 160, y, 56, 14, "-50")) {
        push_undo();
        track_set_length(&track, m_maxf(track_length(&track) - 50.0f, TRACK_MIN_LENGTH));
    }
    if (ui_button(x + 222, y, 56, 14, "+50")) {
        push_undo();
        track_set_length(&track, m_minf(track_length(&track) + 50.0f, TRACK_MAX_LENGTH));
    }
    y += 18;
    sprintf(s, "Laps: %d", track_laps(&track));
    ui_text(x + 8, y + 3, C_TEXT, s);
    if (ui_button(x + 160, y, 56, 14, "-") && track.laps > 1) {
        track.laps--;
        dirty = 1;
    }
    if (ui_button(x + 222, y, 56, 14, "+") && track.laps < 20) {
        track.laps++;
        dirty = 1;
    }
    y += 20;
    if (ui_toggle(x + 8, y, 132, 14, "Get back on", &track.allow_remount))
        dirty = 1;
    if (ui_toggle(x + 146, y, 132, 14, "Looped (laps)", &track.looped))
        dirty = 1;
    y += 20;
    ui_text_wrap(x + 8, y, w - 16, C_TEXT_DIM,
                 "Hill climbs usually don't let riders get back on. Open tracks are ridden once.");
    if (ui_button(x + w - 72, 24 + 196 - 20, 64, 14, "Close") || ui_key(K_ESC))
        info_open = 0;
}

/* ---------------------------------------------------------------- frame */

void editor_frame(float dt)
{
    const UiInput *in = ui.in;
    unsigned char *buf = ui.buf;
    int modal = info_open || confirm_exit;
    char s[48];
    V2 mw = view_to_world(&view, (float)in->mx, (float)in->my);

    set_colours(bikes[cur_bike].bike.color_hue, riders[cur_rider].jersey_hue, riders[cur_rider].helmet_hue);

    /* world */
    render_world(buf, &track, &view);
    draw_grid(buf);
    render_markers(buf, &track, &view);
    draw_red_line(buf);
    if (drag == D_DRAW) {
        V2 p = view_to_screen(&view, pen);
        draw_line(buf, p.x, p.y, (float)in->mx, (float)in->my, 1.0f, C_WHITE);
        ui_fill((int)p.x - 2, (int)p.y - 2, 5, 5, C_RED);
    }
    {
        float step = grid_step(), x;
        V2 lo = view_to_world(&view, 0.0f, 0.0f);
        /* labels at least 40 pixels apart */
        while (step * (float)SCR_W / view.width < 40.0f)
            step *= 2.0f;
        for (x = m_floorf(lo.x / step) * step; x < lo.x + view.width; x += step) {
            int sx = (int)view_to_screen(&view, v2(x, 0.0f)).x;
            sprintf(s, "%dm", (int)x);
            ui_text_shadow(sx + 2, BOTTOM - 10, C_TEXT_DIM, s);
        }
    }

    /* toolbar */
    ui.block = modal;
    ui_fill(0, 0, SCR_W, TOP, C_PANEL);
    if (ui_button_sel(2, 1, 36, 14, "Info", info_open))
        info_open = 1;
    if (ui_button_sel(40, 1, 36, 14, "Draw", tool == T_DRAW))
        tool = T_DRAW;
    if (ui_button_sel(78, 1, 52, 14, "Smooth", tool == T_SMOOTH))
        tool = T_SMOOTH;
    if (ui_button(132, 1, 36, 14, "Join")) {
        if (track.looped) {
            push_undo();
            track_close_loop(&track, 20.0f);
            say("Blended the end into the start.");
        } else
            say("Open tracks don't loop.");
    }
    if (ui_button(170, 1, 36, 14, "Undo"))
        do_undo();
    if (ui_button(208, 1, 14, 14, "-"))
        view.width = m_minf(view.width * 1.25f, 600.0f);
    if (ui_button(224, 1, 14, 14, "+"))
        view.width = m_maxf(view.width / 1.25f, 12.0f);
    if (ui_button(240, 1, 36, 14, "Test"))
        race_start(&track, &bikes[cur_bike].bike, 1, S_EDITOR);
    if (ui_button(278, 1, 36, 14, "Save"))
        save();

    /* bottom: minimap, status, done */
    ui_fill(0, BOTTOM, SCR_W, SCR_H - BOTTOM, C_BG);
    draw_minimap(!modal);
    if (status_t > 0.0f) {
        status_t -= dt;
        ui_fit(s, status, 256);
        ui_text(4, 245, C_TEAL, s);
    } else {
        char nm[20];
        ui_fit(nm, track.name, 96);
        sprintf(s, "%s %dm x%d h%d", nm, (int)track_length(&track), (int)mw.x, (int)mw.y);
        ui_text(4, 245, C_TEXT_DIM, s);
    }
    if (ui_button(270, 242, 46, 13, "Done") || (!modal && ui_key(K_ESC))) {
        if (dirty)
            confirm_exit = 1;
        else
            cur_screen = S_MENU;
    }

    if (!modal && !ui_typing()) {
        if (!ui.clicked)
            world_input(in, dt);
        if (((in->held[K_CTRL] || in->held[K_LAMIGA] || in->held[K_RAMIGA]) && in->pressed[K_Z]) ||
            ui_key(0x16 /* U */))
            do_undo();
    }

    if (info_open) {
        ui.block = 0;
        info_dialog();
    }
    if (confirm_exit) {
        ui.block = 0;
        ui_panel(50, 90, 220, 60);
        ui_text_center(SCR_W / 2, 100, C_TEXT, "Save changes to this track?");
        if (ui_button(60, 124, 62, 16, "Save")) {
            confirm_exit = 0;
            if (save())
                cur_screen = S_MENU;
        }
        if (ui_button(129, 124, 62, 16, "Discard")) {
            confirm_exit = 0;
            cur_screen = S_MENU;
        }
        if (ui_button(198, 124, 62, 16, "Cancel"))
            confirm_exit = 0;
    }
    ui_pointer();
}
