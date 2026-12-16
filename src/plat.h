/* What the game needs from the machine it runs on. amiga_main.c has the
 * Amiga versions, tests/host_app.c the PC versions used for testing. */
#ifndef PLAT_H
#define PLAT_H

/* Folder the game's files are in, ending in ':' or '/' ("PROGDIR:" on the
 * Amiga). The built-in tracks are in tracks/, the player's own files in
 * data/tracks, data/bikes, data/riders and data/scores. */
const char *plat_base(void);

/* Reads a whole file and puts a 0 after it. Returns its length, or -1. */
long plat_read_file(const char *path, char *buf, long max);
/* Returns 0 on success. */
int plat_write_file(const char *path, const char *buf, long len);
int plat_delete_file(const char *path);
void plat_mkdir(const char *path);
/* Names of the files in a folder, at most max of them, 64 chars each. */
int plat_list_dir(const char *dir, char (*names)[64], int max);
/* Today's date as YYYY-MM-DD. */
void plat_today(char *out);

/* Set colours 0..n-1 (0xRRGGBB) on the screen. */
void plat_set_palette(const unsigned long *rgb, int n);

/* A bitmap font laid out like an Amiga TextFont: one long bit row per
 * line of glyphs, and an offset/width pair for each character. */
typedef struct {
    const unsigned char *data;
    const unsigned long *loc; /* (bit offset << 16) | width */
    int lo, hi;               /* first and last character */
    int modulo;               /* bytes per row of data */
    int height, width;        /* cell size */
} PlatFont;
const PlatFont *plat_font(void);

#endif
