/* A small immediate-mode UI drawn into the chunky buffer: text, panels,
 * buttons, sliders, toggles, text fields and the mouse pointer. Port of
 * the parts of ui.rs the menus, bike builder and track editor use, laid out
 * for 320x256 with an 8x8 font. */
#ifndef UI_H
#define UI_H

#include "render.h"

/* Amiga raw key codes; the PC test build uses the same numbers */
enum {
    K_ESC = 0x45, K_RETURN = 0x44, K_ENTER = 0x43, K_BACKSPACE = 0x41, K_DEL = 0x46,
    K_TAB = 0x42, K_SPACE = 0x40, K_UP = 0x4C, K_DOWN = 0x4D, K_RIGHT = 0x4E, K_LEFT = 0x4F,
    K_F1 = 0x50, K_HELP = 0x5F, K_W = 0x11, K_S = 0x21, K_A = 0x20, K_D = 0x22, K_R = 0x13,
    K_T = 0x14, K_E = 0x12, K_Q = 0x10, K_P = 0x19, K_Z = 0x31, K_PERIOD = 0x39,
    K_COMMA = 0x38, K_MINUS = 0x0B, K_EQUAL = 0x0C, K_KP_MINUS = 0x4A, K_KP_PLUS = 0x5E,
    K_LSHIFT = 0x60, K_RSHIFT = 0x61, K_CTRL = 0x63, K_LAMIGA = 0x66, K_RAMIGA = 0x67
};

typedef struct {
    int mx, my;                         /* pointer in screen pixels */
    int lmb, lmb_pressed, lmb_released; /* left button */
    int rmb, rmb_pressed;               /* right button */
    unsigned char held[128];            /* keys down */
    unsigned char pressed[128];         /* keys pressed this frame */
    unsigned char typed[16];            /* characters typed (8 = backspace) */
    int ntyped;
} UiInput;

typedef struct {
    unsigned char *buf;
    const UiInput *in;
    float time;
    int block;        /* widgets draw but don't react (a dialog is open) */
    const void *focus;  /* text field being typed in */
    const void *active; /* slider being dragged */
    int clicked;      /* a widget took this frame's click */
} Ui;

extern Ui ui;

void ui_begin(unsigned char *buf, const UiInput *in, float dt);
int ui_typing(void);
int ui_key(int k); /* pressed this frame, and not typing in a field */

#define CH 8 /* character cell */
int ui_text_width(const char *s);
void ui_text(int x, int y, int pen, const char *s);
void ui_text_shadow(int x, int y, int pen, const char *s);
void ui_text_center(int cx, int y, int pen, const char *s);
void ui_text_right(int rx, int y, int pen, const char *s);
void ui_text_big(int x, int y, int pen, const char *s, int scale);
/* word-wraps text into lines of at most w pixels; returns the height used */
int ui_text_wrap(int x, int y, int w, int pen, const char *s);
/* copies s into out, cut to fit w pixels with ".." */
void ui_fit(char *out, const char *s, int w);

void ui_fill(int x, int y, int w, int h, int c);
void ui_frame(int x, int y, int w, int h, int c);
void ui_panel(int x, int y, int w, int h);
int ui_hit(int x, int y, int w, int h);

int ui_button(int x, int y, int w, int h, const char *label);
int ui_button_sel(int x, int y, int w, int h, const char *label, int selected);
/* a bar the value can be dragged along; returns 1 when it changed */
int ui_slider(int x, int y, int w, float *v, float min, float max);
int ui_toggle(int x, int y, int w, int h, const char *label, int *v);
/* returns 1 when the text changed */
int ui_text_field(int x, int y, int w, char *s, int size);

void ui_pointer(void);

#endif
