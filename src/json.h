/* A small JSON reader and writer for MX Bike's game files (tracks, bikes,
 * riders, top tens, settings), which are the same files the Win/Mac
 * versions write. The reader works on the text in place: a value is a
 * pointer into it. */
#ifndef JSON_H
#define JSON_H

/* --- reading */

/* The value of "key" in the object starting at obj (which points at its
 * '{'), or 0 if missing. Only the object's own keys are matched. */
const char *json_get(const char *obj, const char *key);
float json_num(const char *obj, const char *key, float dflt);
int json_bool(const char *obj, const char *key, int dflt);
/* copies a string value (at most size-1 chars); returns 0 if missing */
int json_str(const char *obj, const char *key, char *out, int size);
/* reads an array of numbers; returns how many (at most max), -1 if missing */
int json_nums(const char *obj, const char *key, float *out, int max);
/* For an array value: the first element, then each next one, or 0 at the end. */
const char *json_first(const char *array);
const char *json_next(const char *value);

/* --- writing into a fixed buffer (output is cut short if it's too small) */

typedef struct {
    char *buf;
    int size, len;
    int need_comma;
} JsonOut;

void jw_begin(JsonOut *w, char *buf, int size);
void jw_obj(JsonOut *w);        /* { */
void jw_end_obj(JsonOut *w);    /* } */
void jw_arr(JsonOut *w);        /* [ */
void jw_end_arr(JsonOut *w);    /* ] */
void jw_key(JsonOut *w, const char *key);
void jw_str(JsonOut *w, const char *s);
void jw_num(JsonOut *w, float v);
void jw_int(JsonOut *w, long v);
void jw_bool(JsonOut *w, int v);
/* returns the length written, or -1 if the buffer was too small */
int jw_done(JsonOut *w);

#endif
