/* Runs the game's screens on a PC with scripted input and saves
 * screenshots, to test the menus, bike builder and track editor without
 * an Amiga. Usage: host_app script.txt base-folder/
 * (the base folder holds tracks/ with the built-in tracks, as on the disk)
 *
 * Script lines:
 *   frames N            run N frames (1/25 s each)
 *   move X Y            put the pointer at X,Y
 *   click [X Y]         left click (press, then release a frame later)
 *   ldown / lup         left button down / up
 *   rdown / rup         right button down / up
 *   key CODE            press and release an Amiga raw key (hex ok)
 *   hold CODE N         hold a key for N frames
 *   type TEXT           type characters (~ is backspace)
 *   shot NAME           save build/shots/NAME.ppm
 *   robot 0|1           let the riding robot ride races
 *   expect SCREEN       fail unless the app is on this screen number
 */
#include "../src/app.h"
#include "../src/plat.h"
#include "font8x8_basic.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static unsigned long palette[256];
static unsigned char chunky[SCR_W * SCR_H];
static UiInput input;
static AppIO io;
static int running = 1;
static const char *base;

const char *plat_base(void) { return base; }

long plat_read_file(const char *path, char *buf, long max)
{
    FILE *f = fopen(path, "rb");
    long n;
    if (!f)
        return -1;
    n = (long)fread(buf, 1, max - 1, f);
    fclose(f);
    buf[n] = 0;
    return n;
}

int plat_write_file(const char *path, const char *buf, long len)
{
    FILE *f = fopen(path, "wb");
    if (!f)
        return -1;
    fwrite(buf, 1, len, f);
    fclose(f);
    return 0;
}

int plat_delete_file(const char *path) { return remove(path); }
void plat_mkdir(const char *path) { mkdir(path, 0755); }

int plat_list_dir(const char *dir, char (*names)[64], int max)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    int n = 0;
    if (!d)
        return 0;
    while ((e = readdir(d)) && n < max) {
        if (e->d_name[0] == '.' || strlen(e->d_name) > 63)
            continue;
        strcpy(names[n++], e->d_name);
    }
    closedir(d);
    return n;
}

void plat_today(char *out)
{
    time_t t = time(0);
    strftime(out, 11, "%Y-%m-%d", localtime(&t));
}

void plat_set_palette(const unsigned long *rgb, int n) { memcpy(palette, rgb, n * sizeof(*rgb)); }

static unsigned char font_data[8 * 97];
static unsigned long font_loc[97];
static PlatFont font = {font_data, font_loc, 32, 127, 97, 8, 8};

const PlatFont *plat_font(void)
{
    static int made;
    int c, r, b;
    if (!made) {
        for (c = 32; c <= 128; c++) {
            font_loc[c - 32] = ((unsigned long)(c - 32) * 8 << 16) | 8;
            for (r = 0; r < 8; r++) {
                unsigned char bits = c < 128 ? (unsigned char)font8x8_basic[c][r] : 0x7e, out = 0;
                for (b = 0; b < 8; b++)
                    if (bits & (1 << b))
                        out |= 0x80 >> b;
                font_data[r * 97 + (c - 32)] = out;
            }
        }
        made = 1;
    }
    return &font;
}

static void frame(void)
{
    if (!running)
        return;
    running = app_frame(chunky, &input, 1.0f / 25.0f, &io);
    memset(input.pressed, 0, sizeof(input.pressed));
    input.lmb_pressed = input.lmb_released = input.rmb_pressed = 0;
    input.ntyped = 0;
}

static void shot(const char *name)
{
    char p[200];
    FILE *f;
    int i;
    sprintf(p, "build/shots/%s.ppm", name);
    f = fopen(p, "wb");
    if (!f)
        return;
    fprintf(f, "P6 %d %d 255\n", SCR_W, SCR_H);
    for (i = 0; i < SCR_W * SCR_H; i++) {
        unsigned long c = palette[chunky[i]];
        fputc((int)(c >> 16) & 255, f);
        fputc((int)(c >> 8) & 255, f);
        fputc((int)c & 255, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    FILE *s;
    char line[256];
    int lineno = 0, failed = 0;
    if (argc < 3 || !(s = fopen(argv[1], "r"))) {
        fprintf(stderr, "usage: host_app script base-folder/\n");
        return 1;
    }
    base = argv[2];
    mkdir("build/shots", 0755);
    if (!app_init()) {
        fprintf(stderr, "app_init failed\n");
        return 1;
    }
    io.sound_ok = 1;
    io.fps = 25;
    while (fgets(line, sizeof(line), s)) {
        char cmd[32], arg[200];
        int a = 0, b = 0, i;
        lineno++;
        arg[0] = 0;
        if (sscanf(line, "%31s", cmd) != 1 || cmd[0] == '#')
            continue;
        if (!strcmp(cmd, "frames")) {
            sscanf(line, "%*s %d", &a);
            for (i = 0; i < a; i++)
                frame();
        } else if (!strcmp(cmd, "move")) {
            sscanf(line, "%*s %d %d", &input.mx, &input.my);
            frame();
        } else if (!strcmp(cmd, "click")) {
            if (sscanf(line, "%*s %d %d", &a, &b) == 2) {
                input.mx = a;
                input.my = b;
                frame();
            }
            input.lmb = input.lmb_pressed = 1;
            frame();
            input.lmb = 0;
            input.lmb_released = 1;
            frame();
        } else if (!strcmp(cmd, "ldown")) {
            input.lmb = input.lmb_pressed = 1;
            frame();
        } else if (!strcmp(cmd, "lup")) {
            input.lmb = 0;
            input.lmb_released = 1;
            frame();
        } else if (!strcmp(cmd, "rdown")) {
            input.rmb = input.rmb_pressed = 1;
            frame();
        } else if (!strcmp(cmd, "rup")) {
            input.rmb = 0;
            frame();
        } else if (!strcmp(cmd, "key")) {
            sscanf(line, "%*s %i", &a);
            input.pressed[a & 127] = input.held[a & 127] = 1;
            frame();
            input.held[a & 127] = 0;
            frame();
        } else if (!strcmp(cmd, "hold")) {
            sscanf(line, "%*s %i %d", &a, &b);
            input.pressed[a & 127] = 1;
            input.held[a & 127] = 1;
            for (i = 0; i < b; i++)
                frame();
            input.held[a & 127] = 0;
        } else if (!strcmp(cmd, "type")) {
            char *t = strchr(line, ' ');
            if (t) {
                t++;
                for (; *t && *t != '\n' && input.ntyped < 16; t++)
                    input.typed[input.ntyped++] = (unsigned char)(*t == '~' ? 8 : *t);
                frame();
            }
        } else if (!strcmp(cmd, "shot")) {
            sscanf(line, "%*s %199s", arg);
            shot(arg);
        } else if (!strcmp(cmd, "robot")) {
            sscanf(line, "%*s %d", &app_robot);
        } else if (!strcmp(cmd, "expect")) {
            sscanf(line, "%*s %d", &a);
            if (cur_screen != a) {
                fprintf(stderr, "line %d: expected cur_screen %d, on %d\n", lineno, a, cur_screen);
                failed = 1;
            }
        }
        if (!running)
            break;
    }
    printf("ui script done (%s)\n", failed ? "FAILED" : "ok");
    return failed;
}
