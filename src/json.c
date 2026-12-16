/* Small JSON reader and writer (see json.h). */
#include "json.h"
#include <stdio.h>
#include <string.h>

static const char *ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
        p++;
    return p;
}

static const char *skip_string(const char *p) /* p at the opening quote */
{
    p++;
    while (*p && *p != '"') {
        if (*p == '\\' && p[1])
            p++;
        p++;
    }
    return *p ? p + 1 : p;
}

/* skips one value of any kind */
static const char *skip_value(const char *p)
{
    p = ws(p);
    if (*p == '"')
        return skip_string(p);
    if (*p == '{' || *p == '[') {
        int depth = 0;
        while (*p) {
            if (*p == '"') {
                p = skip_string(p);
                continue;
            }
            if (*p == '{' || *p == '[')
                depth++;
            else if (*p == '}' || *p == ']') {
                if (--depth == 0)
                    return p + 1;
            }
            p++;
        }
        return p;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n' && *p != '\r' &&
           *p != '\t')
        p++;
    return p;
}

const char *json_get(const char *obj, const char *key)
{
    size_t kl = strlen(key);
    const char *p;
    if (!obj)
        return 0;
    p = ws(obj);
    if (*p != '{')
        return 0;
    p = ws(p + 1);
    while (*p == '"') {
        const char *k = p + 1;
        const char *e = skip_string(p);
        int match = (size_t)(e - 1 - k) == kl && memcmp(k, key, kl) == 0;
        p = ws(e);
        if (*p != ':')
            return 0;
        p = ws(p + 1);
        if (match)
            return p;
        p = ws(skip_value(p));
        if (*p == ',')
            p = ws(p + 1);
    }
    return 0;
}

static const char *parse_num(const char *p, float *out)
{
    int neg = 0;
    double v = 0.0;
    p = ws(p);
    if (*p == '-') {
        neg = 1;
        p++;
    }
    if (*p < '0' || *p > '9')
        return 0;
    while (*p >= '0' && *p <= '9')
        v = v * 10.0 + (*p++ - '0');
    if (*p == '.') {
        double f = 0.1;
        p++;
        while (*p >= '0' && *p <= '9') {
            v += (*p++ - '0') * f;
            f *= 0.1;
        }
    }
    if (*p == 'e' || *p == 'E') {
        int eneg = 0, e = 0;
        p++;
        if (*p == '+' || *p == '-')
            eneg = *p++ == '-';
        while (*p >= '0' && *p <= '9')
            e = e * 10 + (*p++ - '0');
        while (e-- > 0)
            v = eneg ? v * 0.1 : v * 10.0;
    }
    *out = (float)(neg ? -v : v);
    return p;
}

float json_num(const char *obj, const char *key, float dflt)
{
    float v;
    const char *p = json_get(obj, key);
    if (!p || !parse_num(p, &v))
        return dflt;
    return v;
}

int json_bool(const char *obj, const char *key, int dflt)
{
    const char *p = json_get(obj, key);
    if (!p)
        return dflt;
    if (strncmp(p, "true", 4) == 0)
        return 1;
    if (strncmp(p, "false", 5) == 0)
        return 0;
    return dflt;
}

int json_str(const char *obj, const char *key, char *out, int size)
{
    const char *p = json_get(obj, key);
    int n = 0;
    if (!p || *p != '"')
        return 0;
    p++;
    while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\' && *p) {
            c = *p++;
            if (c == 'n') c = ' ';
            else if (c == 't') c = ' ';
            else if (c == 'u') {
                /* \uXXXX: keep Latin-1, replace the rest */
                unsigned v = 0;
                int i;
                for (i = 0; i < 4 && *p; i++, p++)
                    v = v * 16 + (unsigned)(*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10);
                c = v < 256 ? (char)v : '?';
            }
        } else if ((unsigned char)c >= 0xC0 && (p[0] & 0xC0) == 0x80) {
            /* two-byte UTF-8 to Latin-1 where it fits (the Amiga's charset) */
            unsigned v = (((unsigned)c & 0x1F) << 6) | ((unsigned)*p & 0x3F);
            p++;
            while ((*p & 0xC0) == 0x80)
                p++;
            c = v < 256 ? (char)v : '?';
        }
        if (n < size - 1)
            out[n++] = c;
    }
    out[n] = 0;
    return 1;
}

int json_nums(const char *obj, const char *key, float *out, int max)
{
    const char *p = json_get(obj, key);
    int n = 0;
    if (!p || *p != '[')
        return -1;
    p = ws(p + 1);
    while (*p && *p != ']') {
        float v;
        const char *q = parse_num(p, &v);
        if (!q)
            return n;
        if (n < max)
            out[n] = v;
        n++;
        p = ws(q);
        if (*p == ',')
            p = ws(p + 1);
    }
    return n < max ? n : max;
}

const char *json_first(const char *array)
{
    const char *p;
    if (!array)
        return 0;
    p = ws(array);
    if (*p != '[')
        return 0;
    p = ws(p + 1);
    return *p == ']' || !*p ? 0 : p;
}

const char *json_next(const char *value)
{
    const char *p = ws(skip_value(value));
    if (*p != ',')
        return 0;
    p = ws(p + 1);
    return *p == ']' || !*p ? 0 : p;
}

/* -------------------------------------------------------------- writer */

static void put(JsonOut *w, const char *s)
{
    while (*s) {
        if (w->len < w->size - 1)
            w->buf[w->len] = *s;
        w->len++;
        s++;
    }
}

static void comma(JsonOut *w)
{
    if (w->need_comma)
        put(w, ",");
    w->need_comma = 0;
}

void jw_begin(JsonOut *w, char *buf, int size)
{
    w->buf = buf;
    w->size = size;
    w->len = 0;
    w->need_comma = 0;
}

void jw_obj(JsonOut *w) { comma(w); put(w, "{"); }
void jw_end_obj(JsonOut *w) { put(w, "}"); w->need_comma = 1; }
void jw_arr(JsonOut *w) { comma(w); put(w, "["); }
void jw_end_arr(JsonOut *w) { put(w, "]"); w->need_comma = 1; }

void jw_key(JsonOut *w, const char *key)
{
    comma(w);
    jw_str(w, key);
    put(w, ":");
    w->need_comma = 0;
}

void jw_str(JsonOut *w, const char *s)
{
    char b[8];
    comma(w);
    put(w, "\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') {
            b[0] = '\\';
            b[1] = (char)c;
            b[2] = 0;
        } else if (c < 32) {
            b[0] = ' ';
            b[1] = 0;
        } else if (c >= 128) {
            /* Latin-1 to UTF-8, as the Win/Mac versions write */
            b[0] = (char)(0xC0 | (c >> 6));
            b[1] = (char)(0x80 | (c & 0x3F));
            b[2] = 0;
        } else {
            b[0] = (char)c;
            b[1] = 0;
        }
        put(w, b);
    }
    put(w, "\"");
    w->need_comma = 1;
}

void jw_num(JsonOut *w, float v)
{
    char b[32];
    long whole;
    int frac;
    int neg = v < 0.0f;
    float a = neg ? -v : v;
    comma(w);
    /* fixed 3 decimals without printf %f (smaller, and exact enough) */
    whole = (long)a;
    frac = (int)((a - (float)whole) * 1000.0f + 0.5f);
    if (frac >= 1000) {
        whole++;
        frac -= 1000;
    }
    if (frac == 0)
        sprintf(b, "%s%ld.0", neg ? "-" : "", whole);
    else {
        sprintf(b, "%s%ld.%03d", neg ? "-" : "", whole, frac);
        /* trim trailing zeros */
        {
            int l = (int)strlen(b);
            while (b[l - 1] == '0')
                b[--l] = 0;
        }
    }
    put(w, b);
    w->need_comma = 1;
}

void jw_int(JsonOut *w, long v)
{
    char b[24];
    comma(w);
    sprintf(b, "%ld", v);
    put(w, b);
    w->need_comma = 1;
}

void jw_bool(JsonOut *w, int v)
{
    comma(w);
    put(w, v ? "true" : "false");
    w->need_comma = 1;
}

int jw_done(JsonOut *w)
{
    if (w->len >= w->size)
        return -1;
    w->buf[w->len] = 0;
    return w->len;
}
