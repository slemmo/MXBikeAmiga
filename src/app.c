/* The game's screens (port of main.rs and the menus of race.rs), laid out
 * for 320x256 with an 8x8 font. */
#include "app.h"
#include "plat.h"
#include <stdio.h>
#include <string.h>

int cur_screen;
int app_robot;
int cur_track, cur_bike, cur_rider;

static const UiInput *in;
static AppIO *aio;
static int want_quit;

/* ------------------------------------------------------------- colours */

static float pal_hue[3] = {-1.0f, -1.0f, -1.0f};

void set_colours(float body_hue, float jersey_hue, float helmet_hue)
{
    unsigned long rgb[C_COUNT];
    if (body_hue == pal_hue[0] && jersey_hue == pal_hue[1] && helmet_hue == pal_hue[2])
        return;
    pal_hue[0] = body_hue;
    pal_hue[1] = jersey_hue;
    pal_hue[2] = helmet_hue;
    render_palette(rgb, body_hue, jersey_hue, helmet_hue);
    plat_set_palette(rgb, C_COUNT);
}

static void colours_for(const BikeSetup *b)
{
    const Rider *r = &riders[cur_rider];
    set_colours(b->color_hue, r->jersey_hue, r->helmet_hue);
}

/* ------------------------------------------------------------- preview */

static float flat_heights[400];
static Track flat_track;

void preview_reset(Preview *p, const BikeSetup *b, float drop, float rider_mass)
{
    int i;
    if (!flat_track.n)
        track_flat(&flat_track, "preview", 200.0f, flat_heights);
    memset(p, 0, sizeof(*p));
    sim_init(&p->sim, b, &flat_track, 100.0f, rider_mass);
    p->sim.engine_on = 0;
    p->sim.frame.pos.y += drop;
    for (i = 0; i < 2; i++)
        p->sim.wheels[i].pos.y += drop;
    pose_from_sim(&p->cur, &p->sim);
    p->prev = p->cur;
}

/* the bike changed: rebuild it where it stands, as the Win/Mac builder does */
void preview_rebuild(Preview *p, const BikeSetup *b, float rider_mass)
{
    float x = p->sim.frame.pos.x;
    sim_init(&p->sim, b, &flat_track, x, rider_mass);
    p->sim.engine_on = 0;
    pose_from_sim(&p->cur, &p->sim);
    p->prev = p->cur;
}

void preview_update(Preview *p, float dt)
{
    int n = 0;
    p->accum += m_minf(dt, 0.1f);
    while (p->accum >= TICK && n < 24) {
        p->prev = p->cur;
        sim_tick(&p->sim, &flat_track);
        pose_from_sim(&p->cur, &p->sim);
        p->accum -= TICK;
        n++;
    }
    if (n == 24)
        p->accum = 0.0f;
    p->sim.events = 0;
}

void preview_draw(Preview *p, const BikeSetup *b, int x, int y, int w, int h, int show_cog)
{
    Pose pose;
    View v;
    /* 3.6 m across, or more so that 2.7 m fit from top to bottom */
    float width_m = m_maxf(3.6f, 2.7f * (float)w / (float)h);
    float ppm = (float)w / width_m, height_m = width_m * (float)h / (float)w;
    int gy, i;
    V2 c;
    pose_lerp(&pose, &p->prev, &p->cur, p->accum / TICK);
    v.width = (float)SCR_W / ppm;
    /* box center shows (bike x, 36% of the box height above the ground) */
    v.center = v2(pose.pos.x - ((float)(x + w / 2) - SCR_W * 0.5f) / ppm,
                  height_m * 0.36f + ((float)(y + h / 2) - SCR_H * 0.5f) / ppm);
    ui_fill(x, y, w, h, C_SKY + 6);
    gy = (int)view_to_screen(&v, v2(0.0f, 0.0f)).y;
    if (gy < y + h) {
        ui_fill(x, gy, w, y + h - gy, C_DIRT);
        ui_fill(x, gy, w, 1, C_EDGE);
        for (i = 0; i < 16; i++) {
            float gx = m_floorf(pose.pos.x - width_m * 0.5f) + (float)i * 0.5f;
            int sx = (int)view_to_screen(&v, v2(gx, 0.0f)).x;
            if (sx > x && sx < x + w)
                ui_fill(sx, gy + 1, 1, 2, C_DIRT_TOP);
        }
    }
    render_bike(ui.buf, &v, &pose, b);
    if (show_cog) {
        c = view_to_screen(&v, p->sim.frame.pos);
        ui_fill((int)c.x - 1, (int)c.y - 1, 3, 3, C_WHITE);
        ui_fill((int)c.x, (int)c.y, 1, 1, C_DARK);
    }
    /* the bike can poke out of the box; tidy the edges */
    ui_fill(x - 6, y - 6, w + 12, 6, C_BG);
    ui_fill(x - 6, y + h, w + 12, 6, C_BG);
    ui_fill(x - 6, y, 6, h, C_BG);
    ui_fill(x + w, y, 6, h, C_BG);
    ui_frame(x - 1, y - 1, w + 2, h + 2, C_PANEL_EDGE);
}

/* ---------------------------------------------------------- menu demo */

static struct {
    BikeSim sim;
    Pose prev, cur;
    View view;
    float accum;
    BikeSetup setup;
    int track;
} demo;

static void demo_init(void)
{
    int t = find_track("Meadow Loop");
    demo.track = t >= 0 ? t : 0;
    bike_setup_default(&demo.setup);
    sim_init(&demo.sim, &demo.setup, &tracks[demo.track].track, 30.0f, RIDER_MASS);
    demo.sim.auto_shift = 1;
    pose_from_sim(&demo.cur, &demo.sim);
    demo.prev = demo.cur;
    demo.view.center = demo.sim.frame.pos;
    demo.view.width = 30.0f;
}

static void demo_frame(float dt)
{
    const Track *t = &tracks[demo.track].track;
    Pose pose;
    V2 target;
    int n = 0;
    demo.accum += m_minf(dt, 0.1f);
    while (demo.accum >= TICK && n < 24) {
        float th, br;
        autopilot(&demo.sim, t, 0.75f, &th, &br);
        demo.sim.lean_input = autopilot_lean(&demo.sim, t);
        demo.sim.throttle = th;
        demo.sim.brake = br;
        demo.prev = demo.cur;
        sim_tick(&demo.sim, t);
        if (demo.sim.crashed && (!demo.sim.rider_off || v2_len(demo.sim.rider.vel) < 0.5f))
            sim_remount(&demo.sim, t);
        pose_from_sim(&demo.cur, &demo.sim);
        demo.accum -= TICK;
        n++;
    }
    if (n == 24)
        demo.accum = 0.0f;
    demo.sim.events = 0;
    /* keep the numbers small on a loop that goes round forever */
    if (t->looped && demo.sim.frame.pos.x > track_length(t) * 4.0f)
        demo_init();
    target = v2_add(demo.sim.frame.pos, v2(6.0f, 1.0f));
    demo.view.center = v2_add(demo.view.center, v2_scale(v2_sub(target, demo.view.center), m_minf(dt * 3.0f, 1.0f)));
    pose_lerp(&pose, &demo.prev, &demo.cur, demo.accum / TICK);
    /* the menu panel covers the left half; center the bike on the right */
    {
        View v = demo.view;
        v.center.x -= v.width * 0.25f;
        render_world(ui.buf, t, &v);
        render_markers(ui.buf, t, &v);
        render_bike(ui.buf, &v, &pose, &demo.setup);
    }
}

/* ---------------------------------------------------------------- race */

static Game game;
static int race_back;
static Score race_scores[MAX_SCORES];
static int race_nscores, race_placed;

void race_start(const Track *t, const BikeSetup *b, int test_mode, int back)
{
    const Rider *r = &riders[cur_rider];
    game_init(&game, t, b, r->weight, settings.auto_shift, settings.modern, test_mode);
    game.last_mouse_y = in ? in->my : 0;
    game.robot = app_robot;
    race_back = back;
    race_placed = 0;
    race_nscores = test_mode ? 0 : load_scores(t, race_scores);
    cur_screen = S_RACE;
}

static void draw_top_ten(int x, int y, int w, const char *track_name, const Score *s, int n, int highlight)
{
    char line[64], tm[16], fit[40];
    int i;
    ui_panel(x, y, w, 26 + 10 * 11);
    sprintf(line, "Top ten: %s", track_name);
    ui_fit(fit, line, w - 12);
    ui_text(x + 6, y + 6, C_ACCENT, fit);
    if (!n)
        ui_text(x + 6, y + 24, C_TEXT_DIM, "No times yet. Be the first!");
    for (i = 0; i < n; i++) {
        int ry = y + 20 + i * 11, c = i == 0 ? C_ACCENT : C_TEXT;
        if (highlight == i + 1)
            ui_fill(x + 2, ry - 1, w - 4, 10, C_ACCENT_DIM);
        sprintf(line, "%2d", i + 1);
        ui_text(x + 4, ry, C_TEXT_DIM, line);
        ui_fit(fit, s[i].rider, 96);
        ui_text(x + 24, ry, c, fit);
        ui_fit(fit, s[i].bike, w - 24 - 96 - 4 - 88);
        ui_text(x + 124, ry, C_TEXT_DIM, fit);
        fmt_time(tm, s[i].time);
        ui_text_right(x + w - 22, ry, c, tm);
        ui_text_right(x + w - 4, ry, C_TEXT_DIM, s[i].modern ? "M" : "Cl");
    }
}

static void race_exit(void)
{
    cur_screen = race_back;
    aio->engine_on = 0;
}

static void race_frame(float dt)
{
    GameInput gi;
    HudInfo hud;
    HudText texts[HUD_MAX_TEXT];
    int n, i, cx = SCR_W / 2;
    float rpm, load;
    int on;

    colours_for(&game.setup);
    memset(&gi, 0, sizeof(gi));
    gi.gas = in->held[K_UP] || in->held[K_W];
    gi.brake = in->held[K_DOWN] || in->held[K_S];
    gi.lean_fwd = in->held[K_RIGHT] || in->held[K_D];
    gi.lean_back = in->held[K_LEFT] || in->held[K_A];
    gi.shift_up = in->pressed[K_E] || in->pressed[K_PERIOD];
    gi.shift_down = in->pressed[K_Q] || in->pressed[K_COMMA];
    gi.toggle_gearbox = in->pressed[K_T];
    gi.mouse_y = in->my;

    if (in->pressed[K_ESC] || in->pressed[K_P]) {
        if (game.phase == PH_FINISHED || game.phase == PH_DNF) {
            if (in->pressed[K_ESC]) {
                race_exit();
                return;
            }
        } else
            game.paused = !game.paused;
    }
    if (in->pressed[K_R] && !game.paused) {
        game_restart(&game);
        race_placed = 0;
    }
    game_update(&game, &gi, dt);
    if (game.just_finished && !game.test_mode) {
        Score s;
        memset(&s, 0, sizeof(s));
        strncpy(s.rider, riders[cur_rider].name, sizeof(s.rider) - 1);
        strncpy(s.bike, game.setup.name, sizeof(s.bike) - 1);
        s.time = game.finish_time;
        plat_today(s.date);
        s.modern = game.modern;
        race_placed = add_score(game.track, &s);
        race_nscores = load_scores(game.track, race_scores);
    }
    game_engine(&game, &rpm, &load, &on);
    aio->rpm = rpm;
    aio->load = load;
    aio->engine_on = on && settings.sound;

    memset(&hud, 0, sizeof(hud));
    hud.fps = aio->fps;
    hud.pointer = (float)in->my / (float)SCR_H;
    hud.sound = aio->sound_ok;
    hud.debug = aio->debug;
    game_draw(&game, ui.buf, &hud);
    n = hud_text(&hud, texts);
    for (i = 0; i < n; i++)
        ui_text_shadow(texts[i].x, texts[i].y, texts[i].pen, texts[i].text);

    if (game.flash_t > 0.0f)
        ui_text_shadow(cx - ui_text_width(game.flash) / 2, 60, C_TEXT, game.flash);

    switch (game.phase) {
    case PH_COUNTDOWN: {
        char s[12];
        sprintf(s, "%d", (int)game.countdown + 1);
        ui_text_big(cx - 16, 64, C_ACCENT, s, 4);
        ui_panel(cx - 110, 104, 220, 58);
        ui_text_center(cx, 110, C_TEXT, "Pointer high = gas, low = brake");
        ui_text_center(cx, 120, C_TEXT, "or Up = gas, Down = brake");
        ui_text_center(cx, 136, C_TEXT_DIM, game.modern ? "Left/Right lean back/forward" : "Classic physics: no lean");
        ui_text_center(cx, 146, C_TEXT_DIM, "Esc pause, R restart");
        break;
    }
    case PH_RUNNING:
        if (game.sim.crashed) {
            const char *m = game.track->allow_remount ? "Crashed! Getting back on" : "Crashed!";
            ui_text_shadow(cx - ui_text_width(m) / 2, 80, C_RED, m);
        }
        break;
    case PH_FINISHED: {
        char tm[16], line[48];
        int pc = C_TEAL;
        ui_panel(10, 36, 300, 72);
        ui_text_center(cx, 42, C_ACCENT, "Finished");
        fmt_time(tm, game.finish_time);
        ui_text_big(cx - ui_text_width(tm), 54, C_TEXT, tm, 2);
        if (game.test_mode) {
            strcpy(line, "Test ride: times are not saved.");
            pc = C_TEXT_DIM;
        } else if (race_placed == 1)
            strcpy(line, "New track record!");
        else if (race_placed)
            sprintf(line, "#%d in the top ten", race_placed);
        else {
            strcpy(line, "Not fast enough for the top ten.");
            pc = C_TEXT_DIM;
        }
        ui_text_center(cx, 74, pc, line);
        if (ui_button(cx - 104, 88, 100, 14, "Race again")) {
            game_restart(&game);
            race_placed = 0;
        }
        if (ui_button(cx + 4, 88, 100, 14, "Done")) {
            race_exit();
            return;
        }
        if (!game.test_mode)
            draw_top_ten(10, 112, 300, game.track->name, race_scores, race_nscores, race_placed);
        ui_pointer();
        break;
    }
    case PH_DNF:
        ui_panel(50, 70, 220, 70);
        ui_text_center(cx, 78, C_RED, "Did not finish");
        ui_text_center(cx, 94, C_TEXT_DIM, "No getting back on here.");
        if (ui_button(cx - 104, 116, 100, 14, "Try again"))
            game_restart(&game);
        if (ui_button(cx + 4, 116, 100, 14, "Done")) {
            race_exit();
            return;
        }
        ui_pointer();
        break;
    }
    if (game.paused) {
        ui_panel(cx - 70, 70, 140, 96);
        ui_text_center(cx, 78, C_TEXT, "Paused");
        if (ui_button(cx - 60, 94, 120, 16, "Resume"))
            game.paused = 0;
        if (ui_button(cx - 60, 116, 120, 16, "Restart")) {
            game_restart(&game);
            race_placed = 0;
        }
        if (ui_button(cx - 60, 138, 120, 16, "Quit race")) {
            race_exit();
            return;
        }
        ui_pointer();
    }
}

/* ---------------------------------------------------------------- menu */

static void open_list(int which);

static void menu_frame(float dt)
{
    char s[64];
    int x = 8, w = 148, y;
    set_colours(demo.setup.color_hue, 0.58f, 0.07f);
    demo_frame(dt);
    ui_fill(0, 0, 164, SCR_H, C_BG);
    ui_frame(163, 0, 1, SCR_H, C_PANEL_EDGE);
    ui_text_big(6, 8, C_ACCENT, "MX", 3);
    ui_text_big(6 + 56, 8, C_TEXT, "BIKE", 3);
    ui_text(8, 38, C_TEXT_DIM, "dirt bike physics,");
    ui_text(8, 48, C_TEXT_DIM, "builder & editor");

    y = 64;
    if (ui_button(x, y, w, 18, "Ride") || ui_key(K_RETURN))
        race_start(&tracks[cur_track].track, &bikes[cur_bike].bike, 0, S_MENU);
    y += 23;
    sprintf(s, "Track: %s", tracks[cur_track].track.name);
    if (ui_button(x, y, w, 14, s))
        open_list(S_TRACKS);
    y += 17;
    sprintf(s, "Bike: %s", bikes[cur_bike].bike.name);
    if (ui_button(x, y, w, 14, s))
        open_list(S_BIKES);
    y += 17;
    sprintf(s, "Rider: %s", riders[cur_rider].name);
    if (ui_button(x, y, w, 14, s))
        open_list(S_RIDERS);
    y += 22;
    if (ui_button(x, y, w, 14, "Bike Builder")) {
        BikeSetup b = bikes[cur_bike].bike;
        if (bikes[cur_bike].builtin) {
            char nm[40];
            sprintf(nm, "My %s", b.name);
            strncpy(b.name, nm, sizeof(b.name) - 1);
        }
        builder_open(&b);
    }
    y += 17;
    if (ui_button(x, y, w, 14, "Track Editor")) {
        Track t = tracks[cur_track].track;
        if (tracks[cur_track].builtin) {
            char nm[72];
            sprintf(nm, "My %s", t.name);
            strncpy(t.name, nm, sizeof(t.name) - 1);
        }
        editor_open(&t);
    }
    y += 22;
    if (ui_button(x, y, w, 14, "Top Ten"))
        open_list(S_TOPTEN);
    y += 17;
    if (ui_button(x, y, w, 14, "Options"))
        cur_screen = S_OPTIONS;
    y += 22;
    if (ui_button(x, y, w, 14, "Quit") || ui_key(K_Q))
        want_quit = 1;
    ui_text(8, 244, C_TEXT_DIM, "Files: data/");
    ui_pointer();
}

/* --------------------------------------------------------------- lists */

static int list_cursor, list_scroll, list_drag;
static Preview list_preview;
static int list_preview_bike = -1;
static int topten_track;

#define LIST_X 4
#define LIST_Y 22
#define LIST_W 156
#define LIST_ROWS 19
#define ROW_H 11

static void open_list(int which)
{
    cur_screen = which;
    list_cursor = which == S_TRACKS ? cur_track : which == S_BIKES ? cur_bike : which == S_RIDERS ? cur_rider : 0;
    if (which == S_TOPTEN)
        topten_track = cur_track;
    list_scroll = list_cursor - LIST_ROWS / 2;
    list_drag = 0;
    list_preview_bike = -1;
}

typedef const char *(*ItemName)(int i);
static const char *track_name(int i) { return tracks[i].track.name; }
static const char *bike_name(int i) { return bikes[i].bike.name; }
static const char *rider_name(int i) { return riders[i].name; }

/* A scrolling list: click a row to highlight it; click it again, or press
 * Return, to pick it. Up/Down keys move; drag the bar on the right to
 * scroll. Returns 1 when an item is picked. */
static int list_widget(int count, ItemName name)
{
    int i, picked = 0, bar_x = LIST_X + LIST_W - 6, bar_h = LIST_ROWS * ROW_H;
    char fit[40];
    if (ui_key(K_UP) && list_cursor > 0)
        list_cursor--;
    if (ui_key(K_DOWN) && list_cursor < count - 1)
        list_cursor++;
    if (ui_key(K_UP) || ui_key(K_DOWN)) {
        if (list_cursor < list_scroll)
            list_scroll = list_cursor;
        if (list_cursor >= list_scroll + LIST_ROWS)
            list_scroll = list_cursor - LIST_ROWS + 1;
    }
    if (ui_key(K_RETURN))
        picked = 1;
    /* scroll bar */
    if (count > LIST_ROWS) {
        if (in->lmb_pressed && !ui.block && ui_hit(bar_x - 2, LIST_Y, 8, bar_h))
            list_drag = 1;
        if (!in->lmb)
            list_drag = 0;
        if (list_drag)
            list_scroll = (in->my - LIST_Y) * (count - LIST_ROWS + 1) / bar_h - 0;
    }
    if (list_scroll > count - LIST_ROWS)
        list_scroll = count - LIST_ROWS;
    if (list_scroll < 0)
        list_scroll = 0;
    ui_panel(LIST_X - 2, LIST_Y - 2, LIST_W + 4, bar_h + 4);
    for (i = 0; i < LIST_ROWS && list_scroll + i < count; i++) {
        int k = list_scroll + i, ry = LIST_Y + i * ROW_H;
        int hot = !ui.block && !list_drag && ui_hit(LIST_X, ry, LIST_W - 8, ROW_H);
        if (k == list_cursor)
            ui_fill(LIST_X, ry, LIST_W - 8, ROW_H, C_ACCENT_DIM);
        else if (hot)
            ui_fill(LIST_X, ry, LIST_W - 8, ROW_H, C_BUTTON_HOT);
        ui_fit(fit, name(k), LIST_W - 12);
        ui_text(LIST_X + 2, ry + 2, C_TEXT, fit);
        if (hot && in->lmb_pressed && !ui.clicked) {
            ui.clicked = 1;
            if (k == list_cursor)
                picked = 1;
            list_cursor = k;
        }
    }
    if (count > LIST_ROWS) {
        int th = bar_h * LIST_ROWS / count, ty = LIST_Y + (bar_h - th) * list_scroll / (count - LIST_ROWS);
        ui_fill(bar_x, LIST_Y, 4, bar_h, C_GAUGE_BG);
        ui_fill(bar_x, ty, 4, th, list_drag ? C_ACCENT : C_TEXT_DIM);
    }
    return picked;
}

static void header(const char *title)
{
    ui_fill(0, 0, SCR_W, SCR_H, C_BG);
    ui_fill(0, 0, SCR_W, 16, C_PANEL);
    ui_text(6, 4, C_ACCENT, title);
}

/* a track's shape, scaled into a box */
static void track_profile(const Track *t, int x, int y, int w, int h)
{
    float mn = 1e9f, mx = -1e9f, range;
    int i, px, prev = -1;
    for (i = 0; i < t->n; i++) {
        mn = m_minf(mn, t->heights[i]);
        mx = m_maxf(mx, t->heights[i]);
    }
    range = m_maxf(mx - mn, 4.0f);
    ui_panel(x - 2, y - 2, w + 4, h + 4);
    for (px = 0; px < w; px++) {
        int k = (int)((float)px * (float)t->n / (float)w);
        int py = y + h - 1 - (int)((t->heights[k] - mn) / range * (float)(h - 1));
        int top = prev < 0 ? py : prev;
        if (top > py) { int tt = top; top = py; py = tt; }
        ui_fill(x + px, top, 1, py - top + 1, C_ACCENT);
        ui_fill(x + px, py + 1, 1, y + h - py - 1, C_DIRT_DEEP);
        prev = y + h - 1 - (int)((t->heights[k] - mn) / range * (float)(h - 1));
    }
}

static void tracks_frame(float dt)
{
    const Track *t;
    char s[64];
    int picked, x = 168;
    (void)dt;
    colours_for(&bikes[cur_bike].bike);
    header("Choose a track");
    picked = list_widget(ntracks, track_name);
    t = &tracks[list_cursor].track;
    ui_fit(s, t->name, SCR_W - x - 4);
    ui_text(x, LIST_Y, C_TEXT, s);
    ui_text(x, LIST_Y + 10, C_TEXT_DIM, tracks[list_cursor].builtin ? "built-in" : "saved track");
    ui_text_wrap(x, LIST_Y + 24, SCR_W - x - 4, C_TEXT_DIM, t->description);
    sprintf(s, "%d m, %d lap%s", (int)(track_length(t) + 0.5f), track_laps(t), track_laps(t) == 1 ? "" : "s");
    ui_text(x, 140, C_TEXT, s);
    ui_text(x, 150, C_TEXT_DIM, t->looped ? "Looped" : "Open (start to end)");
    ui_text(x, 160, C_TEXT_DIM, t->allow_remount ? "Get back on: yes" : "Get back on: no");
    track_profile(t, x, 176, SCR_W - x - 6, 36);
    if (ui_button(x, 226, 70, 14, "Choose") || picked) {
        cur_track = list_cursor;
        strcpy(settings.track, tracks[cur_track].track.name);
        save_settings();
        cur_screen = S_MENU;
    }
    if (ui_button(x + 76, 226, 70, 14, "Back") || ui_key(K_ESC))
        cur_screen = S_MENU;
    ui_pointer();
}

static void bikes_frame(float dt)
{
    const BikeSetup *b;
    char s[64];
    int picked, x = 168, y;
    header("Choose a bike");
    picked = list_widget(nbikes, bike_name);
    b = &bikes[list_cursor].bike;
    colours_for(b);
    if (list_preview_bike != list_cursor) {
        preview_reset(&list_preview, b, 0.3f, riders[cur_rider].weight);
        list_preview_bike = list_cursor;
    }
    preview_update(&list_preview, dt);
    preview_draw(&list_preview, b, x, LIST_Y, SCR_W - x - 6, 80, 0);
    y = LIST_Y + 88;
    ui_fit(s, b->name, SCR_W - x - 4);
    ui_text(x, y, C_TEXT, s);
    y += 10;
    ui_text(x, y, C_TEXT_DIM, bikes[list_cursor].builtin ? "built-in" : "saved bike");
    y += 14;
    sprintf(s, "%d hp, %d kg", (int)(b->power_hp + 0.5f), (int)(b->frame_mass + 0.5f));
    ui_text(x, y, C_TEXT, s);
    y += 10;
    sprintf(s, "%d gears, %d km/h", b->num_gears, (int)(bike_gear_top_speed(b, b->num_gears - 1) + 0.5f));
    ui_text(x, y, C_TEXT, s);
    y += 10;
    sprintf(s, "Travel %d/%d cm", (int)(b->front_travel * 100.0f + 0.5f), (int)(b->rear_travel * 100.0f + 0.5f));
    ui_text(x, y, C_TEXT, s);
    y += 10;
    ui_text(x, y, C_TEXT_DIM, engine_sound_labels[engine_sound_index(b->engine_sound)]);
    if (ui_button(x, 226, 70, 14, "Choose") || picked) {
        cur_bike = list_cursor;
        strcpy(settings.bike, bikes[cur_bike].bike.name);
        save_settings();
        cur_screen = S_MENU;
    }
    if (ui_button(x + 76, 226, 70, 14, "Back") || ui_key(K_ESC))
        cur_screen = S_MENU;
    ui_pointer();
}

/* ------------------------------------------------------------- riders */

static char rider_orig[32];
static int rider_editing = -1;

static void rider_commit(void)
{
    Rider *r;
    if (rider_editing < 0 || rider_editing >= nriders)
        return;
    r = &riders[rider_editing];
    if (!r->name[0])
        strcpy(r->name, rider_orig[0] ? rider_orig : "Rider");
    if (rider_orig[0] && strcmp(r->name, rider_orig)) {
        delete_rider_file(rider_orig); /* renamed: the old file goes */
        if (!strcmp(settings.rider, rider_orig)) {
            strcpy(settings.rider, r->name);
            save_settings();
        }
    }
    save_rider(r);
    strcpy(rider_orig, r->name);
}

static void riders_frame(float dt)
{
    Rider *r;
    char s[48];
    int picked, x = 168, y;
    header("Riders");
    if (rider_editing != list_cursor) {
        rider_commit();
        rider_editing = list_cursor;
        strcpy(rider_orig, riders[list_cursor].name);
        list_preview_bike = -1;
    }
    picked = list_widget(nriders, rider_name);
    r = &riders[list_cursor];
    set_colours(bikes[cur_bike].bike.color_hue, r->jersey_hue, r->helmet_hue);
    if (list_preview_bike != list_cursor) {
        preview_reset(&list_preview, &bikes[cur_bike].bike, 0.0f, r->weight);
        list_preview_bike = list_cursor;
    }
    preview_update(&list_preview, dt);
    preview_draw(&list_preview, &bikes[cur_bike].bike, x, LIST_Y, SCR_W - x - 6, 64, 0);
    y = LIST_Y + 72;
    ui_text(x, y, C_TEXT_DIM, "Name");
    ui_text_field(x, y + 10, SCR_W - x - 6, r->name, sizeof(r->name));
    y += 28;
    sprintf(s, "Number %d", r->number);
    ui_text(x, y + 3, C_TEXT, s);
    if (ui_button(x + 96, y, 20, 13, "-") && r->number > 0)
        r->number--;
    if (ui_button(x + 120, y, 20, 13, "+") && r->number < 999)
        r->number++;
    y += 18;
    sprintf(s, "Weight %d kg", (int)(r->weight + 0.5f));
    ui_text(x, y, C_TEXT, s);
    if (ui_slider(x, y + 10, SCR_W - x - 10, &r->weight, 40.0f, 150.0f))
        list_preview_bike = -1;
    y += 22;
    ui_text(x, y, C_TEXT, "Jersey");
    ui_fill(x + 56, y, 20, 8, C_JERSEY);
    ui_slider(x, y + 10, SCR_W - x - 10, &r->jersey_hue, 0.0f, 1.0f);
    y += 22;
    ui_text(x, y, C_TEXT, "Helmet");
    ui_fill(x + 56, y, 20, 8, C_HELMET);
    ui_slider(x, y + 10, SCR_W - x - 10, &r->helmet_hue, 0.0f, 1.0f);
    if (ui_button(LIST_X, 236, 50, 14, "New") && nriders < MAX_RIDERS) {
        rider_commit();
        rider_default(&riders[nriders]);
        sprintf(riders[nriders].name, "Rider %d", nriders + 1);
        list_cursor = nriders++;
        rider_editing = -1;
    }
    if (ui_button(LIST_X + 54, 236, 56, 14, "Delete") && nriders > 1) {
        delete_rider(list_cursor);
        rider_editing = -1;
        if (list_cursor >= nriders)
            list_cursor = nriders - 1;
    }
    if (ui_button(x, 236, 70, 14, "Ride as") || picked) {
        rider_commit();
        cur_rider = list_cursor;
        strcpy(settings.rider, riders[cur_rider].name);
        save_settings();
        rider_editing = -1;
        cur_screen = S_MENU;
    }
    if (ui_button(x + 76, 236, 70, 14, "Back") || ui_key(K_ESC)) {
        rider_commit();
        rider_editing = -1;
        cur_screen = S_MENU;
    }
    ui_pointer();
}

/* -------------------------------------------------------------- top ten */

static void topten_frame(float dt)
{
    static int loaded_for = -1, n;
    static Score cache[MAX_SCORES];
    (void)dt;
    header("Top Ten");
    if (ui_button(140, 1, 20, 14, "<") || ui_key(K_LEFT)) {
        topten_track = (topten_track + ntracks - 1) % ntracks;
    }
    if (ui_button(296, 1, 20, 14, ">") || ui_key(K_RIGHT)) {
        topten_track = (topten_track + 1) % ntracks;
    }
    {
        char fit[20];
        ui_fit(fit, tracks[topten_track].track.name, 130);
        ui_text_center(228, 4, C_TEXT, fit);
    }
    if (loaded_for != topten_track || cur_screen != S_TOPTEN) {
        n = load_scores(&tracks[topten_track].track, cache);
        loaded_for = topten_track;
    }
    draw_top_ten(6, 30, 308, tracks[topten_track].track.name, cache, n, 0);
    ui_text(6, 176, C_TEXT_DIM, "M = Modern physics,");
    ui_text(6, 186, C_TEXT_DIM, "Cl = Classic physics.");
    if (ui_button(244, 236, 70, 14, "Back") || ui_key(K_ESC)) {
        cur_screen = S_MENU;
        loaded_for = -1;
    }
    ui_pointer();
}

/* -------------------------------------------------------------- options */

static void options_frame(float dt)
{
    int y = 26, changed = 0;
    char s[32];
    (void)dt;
    header("Options");
    ui_text(8, y + 3, C_TEXT, "Physics");
    if (ui_button_sel(96, y, 100, 14, "Classic", !settings.modern)) {
        settings.modern = 0;
        changed = 1;
    }
    if (ui_button_sel(204, y, 100, 14, "Modern", settings.modern)) {
        settings.modern = 1;
        changed = 1;
    }
    y += 18;
    ui_text_wrap(8, y, 300, C_TEXT_DIM,
                 settings.modern ? "Modern: wheelspin and rider lean (Left/Right keys)."
                                 : "Classic: the original physics, constant grip, no lean.");
    y += 30;
    ui_text(8, y + 3, C_TEXT, "Gearbox");
    if (ui_button_sel(96, y, 100, 14, "Automatic", settings.auto_shift)) {
        settings.auto_shift = 1;
        changed = 1;
    }
    if (ui_button_sel(204, y, 100, 14, "Manual", !settings.auto_shift)) {
        settings.auto_shift = 0;
        changed = 1;
    }
    y += 24;
    ui_text(8, y + 3, C_TEXT, "Sound");
    if (ui_toggle(96, y, 100, 14, "Engine", &settings.sound))
        changed = 1;
    y += 24;
    sprintf(s, "Editor pen %.1fx", settings.edit_speed);
    ui_text(8, y, C_TEXT, s);
    if (ui_slider(160, y, 144, &settings.edit_speed, 0.2f, 3.0f))
        changed = 1;
    y += 22;
    ui_text(8, y, C_ACCENT, "Racing keys");
    y += 12;
    ui_text(8, y, C_TEXT_DIM, "Mouse up/down  gas / brake");
    y += 10;
    ui_text(8, y, C_TEXT_DIM, "Up/W, Down/S   gas / brake");
    y += 10;
    ui_text(8, y, C_TEXT_DIM, "Left/A Right/D lean back / fwd");
    y += 10;
    ui_text(8, y, C_TEXT_DIM, "E or .  Q or , shift up / down");
    y += 10;
    ui_text(8, y, C_TEXT_DIM, "T gearbox, R restart, Esc pause");
    y += 10;
    ui_text(8, y, C_TEXT_DIM, "F1 timings");
    if (ui_button(244, 236, 70, 14, "Back") || ui_key(K_ESC)) {
        save_settings();
        cur_screen = S_MENU;
    }
    (void)changed;
    ui_pointer();
}

/* ----------------------------------------------------------------- main */

int app_init(void)
{
    int i;
    if (!storage_init())
        return 0;
    i = find_track(settings.track);
    cur_track = i >= 0 ? i : 0;
    i = find_bike(settings.bike);
    cur_bike = i >= 0 ? i : 0;
    i = find_rider(settings.rider);
    cur_rider = i >= 0 ? i : 0;
    demo_init();
    cur_screen = S_MENU;
    return 1;
}

int app_frame(unsigned char *buf, const UiInput *input, float dt, AppIO *io)
{
    in = input;
    aio = io;
    ui_begin(buf, input, dt);
    if (cur_screen != S_RACE)
        io->engine_on = 0;
    switch (cur_screen) {
    case S_MENU: menu_frame(dt); break;
    case S_TRACKS: tracks_frame(dt); break;
    case S_BIKES: bikes_frame(dt); break;
    case S_RIDERS: riders_frame(dt); break;
    case S_TOPTEN: topten_frame(dt); break;
    case S_OPTIONS: options_frame(dt); break;
    case S_RACE: race_frame(dt); break;
    case S_BUILDER: builder_frame(dt); break;
    case S_EDITOR: editor_frame(dt); break;
    }
    return !want_quit;
}
