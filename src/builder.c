/* Bike builder (port of tune.rs): every setting of a bike on four tabs,
 * a bike settling on its suspension, a test ride and saving. */
#include "app.h"
#include <stdio.h>
#include <stddef.h>
#include <string.h>

static int bike_equal(const BikeSetup *a, const BikeSetup *b)
{
    size_t lo = offsetof(BikeSetup, power_hp), hi = offsetof(BikeSetup, engine_sound);
    return !strcmp(a->name, b->name) && !strcmp(a->engine_sound, b->engine_sound) &&
           !memcmp((const char *)a + lo, (const char *)b + lo, hi - lo);
}

static BikeSetup setup, original;
static Preview pv;
static int tab, confirm_exit;
static char status[48];
static float status_t;

static const char *const tabs[4] = {"Power", "Geometry", "Suspension", "Gears"};

static void say(const char *s)
{
    strncpy(status, s, sizeof(status) - 1);
    status_t = 4.0f;
}

void builder_open(const BikeSetup *b)
{
    setup = *b;
    original = *b;
    tab = 0;
    confirm_exit = 0;
    status_t = 0.0f;
    preview_reset(&pv, &setup, 0.6f, riders[cur_rider].weight);
    cur_screen = S_BUILDER;
}

static int save(void)
{
    char *p = setup.name, *e;
    int k;
    while (*p == ' ')
        p++;
    memmove(setup.name, p, strlen(p) + 1);
    e = setup.name + strlen(setup.name);
    while (e > setup.name && e[-1] == ' ')
        *--e = 0;
    if (!setup.name[0] || is_builtin_bike_name(setup.name)) {
        say("Give your bike its own name.");
        return 0;
    }
    k = save_bike(&setup);
    if (k < 0) {
        say("Could not save the bike.");
        return 0;
    }
    original = setup;
    cur_bike = k;
    strcpy(settings.bike, setup.name);
    save_settings();
    say("Saved.");
    return 1;
}

static void value_text(char *out, float v, int decimals, const char *unit)
{
    if (decimals == 0)
        sprintf(out, "%d %s", (int)(v + 0.5f), unit);
    else if (decimals == 1)
        sprintf(out, "%d.%d %s", (int)v, (int)((v - (float)(int)v) * 10.0f + 0.5f) % 10, unit);
    else {
        int c = (int)(v * 100.0f + 0.5f);
        sprintf(out, "%d.%02d %s", c / 100, c % 100, unit);
    }
}

static void stat(int y, const char *s) { ui_text(196, y, C_TEXT, s); }

void builder_frame(float dt)
{
    char s[48];
    int i, y, changed = 0, x = 4, w = 184;
    const Rider *r = &riders[cur_rider];
    float total;

    set_colours(setup.color_hue, r->jersey_hue, r->helmet_hue);
    preview_update(&pv, dt);
    ui_fill(0, 0, SCR_W, SCR_H, C_BG);
    ui_fill(0, 0, SCR_W, 16, C_PANEL);
    ui_text(6, 4, C_ACCENT, "Bike Builder");
    ui.block = confirm_exit;
    ui_text_field(108, 2, 208, setup.name, sizeof(setup.name));

    {
        static const short tx[5] = {4, 68, 148, 240, 316};
        for (i = 0; i < 4; i++)
            if (ui_button_sel(tx[i], 20, tx[i + 1] - tx[i] - 4, 14, tabs[i], tab == i))
                tab = i;
    }

    y = 40;
    if (tab < 3) {
        for (i = 0; i < BIKE_PARAMS; i++) {
            const BikeParam *p = &bike_params[i];
            float *v = bike_param(&setup, i);
            if (strcmp(p->group, tabs[tab]))
                continue;
            ui_text(x, y, C_TEXT_DIM, p->label);
            value_text(s, *v, p->decimals, p->unit);
            ui_text_right(x + w, y, C_TEXT, s);
            changed |= ui_slider(x, y + 10, w, v, p->min, p->max);
            y += 22;
        }
    }
    if (tab == 0) {
        int k = engine_sound_index(setup.engine_sound);
        ui_text(x, y + 2, C_TEXT_DIM, "Paint");
        ui_fill(x + 48, y + 2, 24, 8, C_BODY);
        ui_slider(x, y + 12, w, &setup.color_hue, 0.0f, 1.0f);
        y += 28;
        ui_text(x, y, C_TEXT_DIM, "Engine sound");
        y += 10;
        if (ui_button(x, y, 16, 13, "<"))
            strcpy(setup.engine_sound, engine_sound_keys[(k + ENGINE_SOUNDS - 1) % ENGINE_SOUNDS]);
        ui_text_center(x + w / 2, y + 3, C_TEXT, engine_sound_labels[k]);
        if (ui_button(x + w - 16, y, 16, 13, ">"))
            strcpy(setup.engine_sound, engine_sound_keys[(k + 1) % ENGINE_SOUNDS]);
        y += 16;
        ui_text(x, y, C_TEXT_DIM, "(saved for Win/Mac; the");
        ui_text(x, y + 10, C_TEXT_DIM, "Amiga has one engine sound)");
    } else if (tab == 3) {
        ui_text(x, y, C_TEXT_DIM, "km/h per 1000 rpm");
        y += 12;
        for (i = 0; i < setup.num_gears; i++) {
            char g[24];
            int c = (int)(setup.gears[i] * 10.0f + 0.5f);
            sprintf(g, "Gear %d", i + 1);
            ui_text(x, y, C_TEXT_DIM, g);
            sprintf(s, "%d.%d  top %d", c / 10, c % 10, (int)(bike_gear_top_speed(&setup, i) + 0.5f));
            ui_text_right(x + w, y, C_TEXT, s);
            changed |= ui_slider(x, y + 10, w, &setup.gears[i], GEAR_MIN, GEAR_MAX);
            y += 22;
        }
        if (setup.num_gears < MAX_GEARS && ui_button(x, y + 2, 88, 14, "+ Add gear")) {
            float last = setup.gears[setup.num_gears - 1];
            setup.gears[setup.num_gears++] = m_minf(last * 1.18f, GEAR_MAX);
            changed = 1;
        }
        if (setup.num_gears > 2 && ui_button(x + 96, y + 2, 88, 14, "- Remove")) {
            setup.num_gears--;
            changed = 1;
        }
    }
    if (changed)
        preview_rebuild(&pv, &setup, r->weight);

    /* preview and numbers */
    preview_draw(&pv, &setup, 196, 40, 120, 80, 1);
    total = bike_total_mass(&setup, r->weight);
    y = 126;
    sprintf(s, "Total %d kg", (int)(total + 0.5f));
    stat(y, s);
    sprintf(s, "%d hp/tonne", (int)(setup.power_hp / total * 1000.0f + 0.5f));
    stat(y + 10, s);
    {
        int wb = (int)((setup.front_distance + setup.rear_distance) * 100.0f + 0.5f);
        sprintf(s, "Wheelbase %d.%02dm", wb / 100, wb % 100);
        stat(y + 20, s);
    }
    sprintf(s, "Sag %d%% / %d%%", (int)(pv.sim.wheels[0].compression * 100.0f + 0.5f),
            (int)(pv.sim.wheels[1].compression * 100.0f + 0.5f));
    stat(y + 30, s);
    sprintf(s, "Top %d km/h", (int)(bike_gear_top_speed(&setup, setup.num_gears - 1) + 0.5f));
    stat(y + 40, s);
    ui_text_wrap(196, y + 56, 120, C_TEXT_DIM, "Keep the weight low and use all the travel.");

    if (status_t > 0.0f) {
        status_t -= dt;
        ui_text_center(SCR_W / 2, 226, C_TEAL, status);
    }
    if (ui_button(2, 238, 56, 14, "Revert")) {
        setup = original;
        preview_reset(&pv, &setup, 0.6f, r->weight);
    }
    if (ui_button(61, 238, 80, 14, "Drop test"))
        preview_reset(&pv, &setup, 1.5f, r->weight);
    if (ui_button(144, 238, 80, 14, "Test ride"))
        race_start(&tracks[cur_track].track, &setup, 1, S_BUILDER);
    if (ui_button(227, 238, 44, 14, "Save"))
        save();
    if (ui_button(274, 238, 44, 14, "Done") || ui_key(K_ESC)) {
        if (!bike_equal(&setup, &original))
            confirm_exit = 1;
        else
            cur_screen = S_MENU;
    }
    if (confirm_exit) {
        ui.block = 0;
        ui_panel(50, 90, 220, 60);
        ui_text_center(SCR_W / 2, 100, C_TEXT, "Save changes to this bike?");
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
