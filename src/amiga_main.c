/* MX Bike for the Amiga: tech demo.
 *
 * Starts from Workbench or the Shell. Opens its own 320x256 AGA screen with
 * 256 colours and two screen buffers, draws each frame into a chunky buffer
 * in fast RAM, converts it to bitplanes and swaps buffers. Paula plays the
 * engine loops after audio.device has handed over the channels. Everything
 * goes back to the system on exit, so quitting returns to Workbench.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfxbase.h>
#include <graphics/modeid.h>
#include <graphics/text.h>
#include <graphics/rastport.h>
#include <devices/audio.h>
#include <devices/timer.h>
#include <devices/inputevent.h>
#include <hardware/custom.h>
#include <hardware/dmabits.h>
#include <hardware/intbits.h>
#include <exec/interrupts.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/timer.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "c2p.h"
#include "engine_data.h"

#define TRACK_PATH "PROGDIR:tracks/01_meadow_loop.json"
#define TRACK_JSON_MAX 65536

extern struct ExecBase *SysBase;
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Device *TimerBase;

static volatile struct Custom *const hw = (volatile struct Custom *)0xdff000;

static const char version[] = "$VER: MXBike 0.1 (16.12.2026) tech demo";

/* ------------------------------------------------------------ globals */

static struct Screen *screen;
static struct Window *window;
static struct TextFont *font;
static UWORD *blank_pointer;
static unsigned char *chunky;
static char *json_text;
static float track_heights[TRACK_MAX_SAMPLES];
static Track track;
static Game game;

static struct MsgPort *timer_port;
static struct timerequest *timer_req;
static ULONG eclock_freq;

static struct MsgPort *audio_port;
static struct IOAudio *audio_req;
static int audio_ok;
static BYTE *chip_samples;

/* -------------------------------------------------------------- utils */

#ifdef DEBUG_LOG
/* make CFLAGS+=-DDEBUG_LOG writes PROGDIR:mxbike.log, for emulator tests */
static void dlog(const char *fmt, long a, long b, long c)
{
    /* written straight to the serial port, which emulators can log to a file */
    char line[160];
    const char *p;
    sprintf(line, fmt, a, b, c);
    strcat(line, "\n");
    hw->serper = 30; /* fast; the emulator doesn't care */
    for (p = line; *p; p++) {
        while (!(hw->serdatr & 0x2000))
            ;
        hw->serdat = 0x100 | (unsigned char)*p;
    }
}
#else
#define dlog(fmt, a, b, c) ((void)0)
#endif

static void message(const char *text)
{
    struct EasyStruct es;
    es.es_StructSize = sizeof(es);
    es.es_Flags = 0;
    es.es_Title = (UBYTE *)"MX Bike";
    es.es_TextFormat = (UBYTE *)text;
    es.es_GadgetFormat = (UBYTE *)"OK";
    if (IntuitionBase)
        EasyRequestArgs(NULL, &es, NULL, NULL);
}

static double eclock_now(void)
{
    struct EClockVal ev;
    ReadEClock(&ev);
    return ((double)ev.ev_hi * 4294967296.0 + (double)ev.ev_lo) / (double)eclock_freq;
}

static int load_track(void)
{
    BPTR fh = Open((CONST_STRPTR)TRACK_PATH, MODE_OLDFILE);
    LONG n;
    if (!fh)
        return 0;
    n = Read(fh, json_text, TRACK_JSON_MAX - 1);
    Close(fh);
    if (n <= 0)
        return 0;
    json_text[n] = 0;
    return track_parse_json(&track, json_text, track_heights) == 0;
}

/* -------------------------------------------------------------- sound */

static void audio_open(void)
{
    static UBYTE all_four[] = {15};
    audio_port = CreateMsgPort();
    if (!audio_port)
        return;
    audio_req = (struct IOAudio *)CreateIORequest(audio_port, sizeof(struct IOAudio));
    if (!audio_req)
        return;
    audio_req->ioa_Request.io_Message.mn_Node.ln_Pri = 127;
    audio_req->ioa_Request.io_Command = ADCMD_ALLOCATE;
    audio_req->ioa_Request.io_Flags = ADIOF_NOWAIT;
    audio_req->ioa_AllocKey = 0;
    audio_req->ioa_Data = all_four;
    audio_req->ioa_Length = sizeof(all_four);
    if (OpenDevice((CONST_STRPTR)AUDIONAME, 0, (struct IORequest *)audio_req, 0) != 0) {
        DeleteIORequest((struct IORequest *)audio_req);
        audio_req = NULL;
        return;
    }
    chip_samples = AllocMem(engine_data_size, MEMF_CHIP);
    if (!chip_samples)
        return;
    CopyMem((APTR)engine_data, chip_samples, engine_data_size);
    audio_ok = 1;
}

static void audio_close(void)
{
    if (audio_ok) {
        hw->dmacon = DMAF_AUD0 | DMAF_AUD1 | DMAF_AUD2 | DMAF_AUD3;
        hw->aud[0].ac_vol = hw->aud[1].ac_vol = hw->aud[2].ac_vol = hw->aud[3].ac_vol = 0;
    }
    if (audio_req) {
        CloseDevice((struct IORequest *)audio_req);
        DeleteIORequest((struct IORequest *)audio_req);
    }
    if (audio_port)
        DeleteMsgPort(audio_port);
    if (chip_samples)
        FreeMem(chip_samples, engine_data_size);
}

/* Engine sound (port of Audio::engine). Paula channels 0 and 3 are on the
 * left, 1 and 2 on the right: the on-throttle loop plays on 0 and 1, the
 * off-throttle loop on 2 and 3, so both sit in the middle. */
static int cur_loop = -1;
static float snd_load;
static int dma_on;

static void engine_sound(float rpm, float load, int on, float dt)
{
    float norm, vrpm, master, w_on, w_off, s, c, per;
    int k, i, vol_on, vol_off;
    if (!audio_ok)
        return;
    snd_load += (m_clampf(load, 0.0f, 1.0f) - snd_load) * m_minf(dt * 14.0f, 1.0f);
    if (!on) {
        for (i = 0; i < 4; i++)
            hw->aud[i].ac_vol = 0;
        return;
    }
    norm = (rpm - IDLE_RPM) / (REDLINE_RPM - IDLE_RPM);
    vrpm = engine_idle + norm * (engine_redline - engine_idle);
    /* nearest loop on a log scale */
    k = 0;
    while (k + 1 < engine_loops && engine_rpm[k + 1] < vrpm)
        k++;
    if (k + 1 < engine_loops && vrpm * vrpm > engine_rpm[k] * engine_rpm[k + 1])
        k++;
    per = engine_period[k] * engine_rpm[k] / m_maxf(vrpm, 100.0f);
    per = m_clampf(per, 124.0f, 1000.0f);
    master = 0.3f + 0.12f * snd_load;
    m_sincos(snd_load * 0.5f * M_PIF, &s, &c);
    w_on = s;
    w_off = c;
    vol_on = (int)(64.0f * w_on * master / 0.42f + 0.5f);
    vol_off = (int)(64.0f * w_off * master / 0.42f + 0.5f);
    if (k != cur_loop) {
        /* the new loop starts when the current one ends */
        UWORD len = (UWORD)(engine_len[k] / 2);
        for (i = 0; i < 4; i++) {
            const BYTE *p = chip_samples + (i < 2 ? engine_on[k] : engine_off[k]);
            hw->aud[i].ac_ptr = (UWORD *)p;
            hw->aud[i].ac_len = len;
        }
        cur_loop = k;
    }
    for (i = 0; i < 4; i++) {
        hw->aud[i].ac_per = (UWORD)per;
        hw->aud[i].ac_vol = (UWORD)(i < 2 ? vol_on : vol_off);
    }
    if (!dma_on) {
        hw->dmacon = DMAF_SETCLR | DMAF_AUD0 | DMAF_AUD1 | DMAF_AUD2 | DMAF_AUD3;
        dma_on = 1;
    }
}

/* ------------------------------------------------------------ display
 *
 * The game shows its picture with its own copper list: 320x256 PAL lores,
 * 8 bitplanes, 64-bit fetch mode and a 24-bit palette. It borrows the
 * display the way the OS allows (LoadView(NULL), then our copper list) and
 * gives it back on exit. A plain 1-bitplane Intuition screen with a backdrop
 * window stays open underneath to receive the keyboard and mouse, so key
 * presses don't reach Workbench.
 */

#define PLANE_SIZE (SCR_W / 8 * SCR_H)
#define COPPER_WORDS 2048

#define NBUF 3
static UBYTE *planes_mem[NBUF]; /* 7 planes each, chip RAM */
static UWORD *copper;          /* chip RAM */
static UWORD *null_sprite;     /* chip RAM */
static UWORD *copper_bplpt;    /* where the bitplane pointers sit in the list */
static struct View *old_view;
static int display_taken;

static UWORD *cmove(UWORD *c, UWORD reg, UWORD val)
{
    *c++ = reg;
    *c++ = val;
    return c;
}

#define REG(r) ((UWORD)((ULONG) & ((struct Custom *)0)->r))

static void build_copper(void)
{
    unsigned long rgb[256];
    UWORD *c = copper;
    int i, bank;

    memset(rgb, 0, sizeof(rgb));
    render_palette(rgb);

    c = cmove(c, REG(fmode), 3);           /* 64-bit bitplane fetch */
    c = cmove(c, REG(bplcon0), 0x7201);    /* 7 bitplanes, colour on, ECSENA */
    c = cmove(c, REG(bplcon1), 0);
    c = cmove(c, REG(bplcon2), 0x0224);
    c = cmove(c, REG(bplcon4), 0x0011);
    c = cmove(c, REG(diwstrt), 0x2c81);
    c = cmove(c, REG(diwstop), 0x2cc1);
    c = cmove(c, REG(ddfstrt), 0x0038);
    c = cmove(c, REG(ddfstop), 0x00b8);
    c = cmove(c, REG(bpl1mod), 0);
    c = cmove(c, REG(bpl2mod), 0);
    for (i = 0; i < 8; i++) {
        c = cmove(c, REG(sprpt[i]), (UWORD)((ULONG)null_sprite >> 16));
        c = cmove(c, (UWORD)(REG(sprpt[i]) + 2), (UWORD)((ULONG)null_sprite & 0xffff));
    }
    /* 256 colours: each of the 8 banks of 32 takes the high nibbles, then
     * (with LOCT set) the low nibbles */
    for (bank = 0; bank < 8; bank++) {
        c = cmove(c, REG(bplcon3), (UWORD)((bank << 13) | 0x0c20));
        for (i = 0; i < 32; i++) {
            unsigned long v = rgb[bank * 32 + i];
            UWORD hi = (UWORD)(((v >> 12) & 0xf00) | ((v >> 8) & 0x0f0) | ((v >> 4) & 0x00f));
            c = cmove(c, (UWORD)(REG(color[0]) + 2 * i), hi);
        }
        c = cmove(c, REG(bplcon3), (UWORD)((bank << 13) | 0x0e20));
        for (i = 0; i < 32; i++) {
            unsigned long v = rgb[bank * 32 + i];
            UWORD lo = (UWORD)(((v >> 8) & 0xf00) | ((v >> 4) & 0x0f0) | (v & 0x00f));
            c = cmove(c, (UWORD)(REG(color[0]) + 2 * i), lo);
        }
    }
    c = cmove(c, REG(bplcon3), 0x0c20); /* border blank: black border */
    copper_bplpt = c;
    for (i = 0; i < 8; i++) {
        c = cmove(c, REG(bplpt[i]), 0);
        c = cmove(c, (UWORD)(REG(bplpt[i]) + 2), 0);
    }
    *c++ = 0xffff; /* end of list */
    *c++ = 0xfffe;
}

/* point the copper list at buffer b (call during vertical blank) */
static void show_buffer(int b)
{
    UWORD *c = copper_bplpt;
    int i;
    for (i = 0; i < 8; i++) {
        /* plane 8 isn't fetched; point it at plane 7 so it's a valid address */
        ULONG a = (ULONG)(planes_mem[b] + (i < 7 ? i : 6) * PLANE_SIZE);
        c[1] = (UWORD)(a >> 16);
        c[3] = (UWORD)(a & 0xffff);
        c += 4;
    }
}

/* Triple buffering: the main loop hands a finished buffer to the vertical
 * blank interrupt, which shows it, and goes straight on to draw the next
 * frame into the third buffer. A frame that takes 42 ms then shows after
 * 60 ms or 40 ms instead of always waiting for the 60 ms vblank. */
static volatile WORD vbl_pending = -1; /* buffer waiting to be shown */
static volatile WORD vbl_shown;        /* buffer on screen */
static struct Interrupt vbl_irq;
static int vbl_added;

void vbl_handler(void) /* called from vbl_stub.s in interrupt time */
{
    WORD p = vbl_pending;
    if (p >= 0) {
        show_buffer(p);
        vbl_shown = p;
        vbl_pending = -1;
    }
}

extern void vbl_stub(void);

static int open_display(void)
{
    int i;
    for (i = 0; i < NBUF; i++) {
        planes_mem[i] = AllocMem(7 * PLANE_SIZE, MEMF_CHIP | MEMF_CLEAR);
        if (!planes_mem[i])
            return 0;
    }
    copper = AllocMem(COPPER_WORDS * 2, MEMF_CHIP | MEMF_CLEAR);
    null_sprite = AllocMem(16, MEMF_CHIP | MEMF_CLEAR);
    if (!copper || !null_sprite)
        return 0;

    /* a plain screen and window for input */
    screen = OpenScreenTags(NULL,
                            SA_Width, SCR_W,
                            SA_Height, SCR_H,
                            SA_Depth, 1,
                            SA_DisplayID, PAL_MONITOR_ID | LORES_KEY,
                            SA_Type, CUSTOMSCREEN,
                            SA_Quiet, TRUE,
                            SA_ShowTitle, FALSE,
                            SA_Title, (ULONG)"MX Bike",
                            TAG_DONE);
    if (!screen)
        return 0;
    window = OpenWindowTags(NULL,
                            WA_CustomScreen, (ULONG)screen,
                            WA_Left, 0, WA_Top, 0,
                            WA_Width, SCR_W, WA_Height, SCR_H,
                            WA_Backdrop, TRUE,
                            WA_Borderless, TRUE,
                            WA_Activate, TRUE,
                            WA_RMBTrap, TRUE,
                            WA_ReportMouse, TRUE,
                            WA_SimpleRefresh, TRUE,
                            WA_NoCareRefresh, TRUE,
                            WA_IDCMP, IDCMP_RAWKEY | IDCMP_MOUSEMOVE | IDCMP_MOUSEBUTTONS |
                                          IDCMP_ACTIVEWINDOW | IDCMP_INACTIVEWINDOW,
                            TAG_DONE);
    if (!window)
        return 0;
    blank_pointer = AllocMem(16, MEMF_CHIP | MEMF_CLEAR);
    if (blank_pointer)
        SetPointer(window, blank_pointer, 1, 16, 0, 0);
    {
        static struct TextAttr topaz8 = {(STRPTR) "topaz.font", 8, 0, 0};
        font = OpenFont(&topaz8);
    }

    build_copper();
    show_buffer(0);

    /* borrow the display */
    old_view = GfxBase->ActiView;
    LoadView(NULL);
    WaitTOF();
    WaitTOF();
    hw->cop1lc = (ULONG)copper;
    /* a blank view may have switched bitplane DMA off */
    hw->dmacon = DMAF_SETCLR | DMAF_MASTER | DMAF_RASTER | DMAF_COPPER;
    display_taken = 1;

    vbl_shown = 0;
    vbl_pending = -1;
    vbl_irq.is_Node.ln_Type = NT_INTERRUPT;
    vbl_irq.is_Node.ln_Pri = 0;
    vbl_irq.is_Node.ln_Name = (char *)"MX Bike";
    vbl_irq.is_Code = (void (*)(void))vbl_stub;
    vbl_irq.is_Data = NULL;
    AddIntServer(INTB_VERTB, &vbl_irq);
    vbl_added = 1;
    return 1;
}

static void close_display(void)
{
    int i;
    if (vbl_added) {
        RemIntServer(INTB_VERTB, &vbl_irq);
        vbl_added = 0;
    }
    if (display_taken) {
        WaitTOF();
        hw->cop1lc = (ULONG)GfxBase->copinit;
        LoadView(old_view);
        WaitTOF();
        WaitTOF();
        RethinkDisplay();
    }
    if (window) {
        ClearPointer(window);
        CloseWindow(window);
    }
    if (blank_pointer)
        FreeMem(blank_pointer, 16);
    if (screen)
        CloseScreen(screen);
    if (font)
        CloseFont(font);
    if (copper)
        FreeMem(copper, COPPER_WORDS * 2);
    if (null_sprite)
        FreeMem(null_sprite, 16);
    for (i = 0; i < NBUF; i++)
        if (planes_mem[i])
            FreeMem(planes_mem[i], 7 * PLANE_SIZE);
}

/* HUD text with the system's topaz 8 font, drawn into the chunky buffer
 * (much faster than Text() on a 7-bitplane screen) */
static void glyph_text(unsigned char *buf, int x, int y, int pen, const char *str)
{
    const UBYTE *data;
    const ULONG *loc;
    int lo, hi, mod, h;
    if (!font)
        return;
    data = (const UBYTE *)font->tf_CharData;
    loc = (const ULONG *)font->tf_CharLoc;
    lo = font->tf_LoChar;
    hi = font->tf_HiChar;
    mod = font->tf_Modulo;
    h = font->tf_YSize;
    for (; *str; str++, x += font->tf_XSize) {
        int ch = (unsigned char)*str, r, i, off, w;
        if (ch < lo || ch > hi)
            ch = hi + 1; /* the font's "unknown" glyph */
        off = (int)(loc[ch - lo] >> 16);
        w = (int)(loc[ch - lo] & 0xffff);
        for (r = 0; r < h; r++) {
            int yy = y + r;
            unsigned char *dst;
            if (yy < 0 || yy >= SCR_H)
                continue;
            dst = buf + yy * SCR_W;
            for (i = 0; i < w; i++) {
                int bit = off + i, xx = x + i;
                if ((data[r * mod + (bit >> 3)] & (0x80 >> (bit & 7))) && xx >= 0 && xx < SCR_W)
                    dst[xx] = (unsigned char)pen;
            }
        }
    }
}

static void draw_text(unsigned char *buf, const HudText *t, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        glyph_text(buf, t[i].x + 1, t[i].y + 1, C_DARK, t[i].text);
        glyph_text(buf, t[i].x, t[i].y, t[i].pen, t[i].text);
    }
}

/* ------------------------------------------------------------ input */

static unsigned char keys[128];

enum {
    K_ESC = 0x45, K_UP = 0x4C, K_DOWN = 0x4D, K_RIGHT = 0x4E, K_LEFT = 0x4F,
    K_W = 0x11, K_S = 0x21, K_A = 0x20, K_D = 0x22, K_R = 0x13, K_T = 0x14,
    K_E = 0x12, K_Q = 0x10, K_P = 0x19, K_PERIOD = 0x39, K_COMMA = 0x38, K_F1 = 0x50
};

/* returns 0 when the player wants to quit */
static int poll_input(GameInput *in, int *show_debug)
{
    struct IntuiMessage *msg;
    int run = 1;
    memset(in, 0, sizeof(*in));
    while ((msg = (struct IntuiMessage *)GetMsg(window->UserPort))) {
        ULONG cls = msg->Class;
        UWORD code = msg->Code;
        UWORD qual = msg->Qualifier;
        ReplyMsg((struct Message *)msg);
        if (cls == IDCMP_RAWKEY) {
            int key = code & 0x7f;
            int up = code & IECODE_UP_PREFIX;
            keys[key] = !up;
            if (up || (qual & IEQUALIFIER_REPEAT))
                continue;
            switch (key) {
            case K_ESC: run = 0; break;
            case K_R: in->restart = 1; break;
            case K_P: in->pause = 1; break;
            case K_T: in->toggle_gearbox = 1; break;
            case K_E: case K_PERIOD: in->shift_up = 1; break;
            case K_Q: case K_COMMA: in->shift_down = 1; break;
            case K_F1: *show_debug = !*show_debug; break;
            }
        } else if (cls == IDCMP_INACTIVEWINDOW) {
            memset(keys, 0, sizeof(keys));
        }
    }
    in->gas = keys[K_UP] || keys[K_W];
    in->brake = keys[K_DOWN] || keys[K_S];
    in->lean_fwd = keys[K_RIGHT] || keys[K_D];
    in->lean_back = keys[K_LEFT] || keys[K_A];
    in->mouse_y = window->MouseY;
    return run;
}

/* ------------------------------------------------------------- main */

static int machine_ok(void)
{
    UWORD f = SysBase->AttnFlags;
    if (!(f & AFF_68040) || !(f & AFF_FPU40)) {
        message("MX Bike needs a 68040 (or 68060)\nwith an FPU.");
        return 0;
    }
    /* AGA is checked by opening the 256-colour screen: GfxBase's chip
     * flags aren't set on every Kickstart replacement */
    return 1;
}

int main(void)
{
    GameInput in;
    HudInfo hud;
    HudText texts[HUD_MAX_TEXT];
    int cur = 1, run = 1, frames = 0, fps = 0, show_debug = 0;
    double last, fps_t0, t_phys = 0, t_draw = 0, t_c2p = 0;
    char debug[40];
    (void)version;

    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
    if (!IntuitionBase || !GfxBase)
        goto out; /* Kickstart 3.0 or newer is needed */
    if (!machine_ok())
        goto out;

    json_text = AllocMem(TRACK_JSON_MAX, MEMF_ANY);
    chunky = AllocMem(SCR_W * SCR_H, MEMF_ANY | MEMF_CLEAR);
    if (!json_text || !chunky) {
        message("Not enough memory.");
        goto out;
    }
    if (!load_track()) {
        message("Can't read the track file\n" TRACK_PATH);
        goto out;
    }

    timer_port = CreateMsgPort();
    timer_req = timer_port ? (struct timerequest *)CreateIORequest(timer_port, sizeof(*timer_req)) : NULL;
    if (!timer_req || OpenDevice((CONST_STRPTR)TIMERNAME, UNIT_ECLOCK, (struct IORequest *)timer_req, 0)) {
        if (timer_req) {
            DeleteIORequest((struct IORequest *)timer_req);
            timer_req = NULL;
        }
        message("Can't open timer.device.");
        goto out;
    }
    TimerBase = timer_req->tr_node.io_Device;
    {
        struct EClockVal ev;
        eclock_freq = ReadEClock(&ev);
    }

    if (!open_display()) {
        message("Not enough chip memory\nfor the display.");
        goto out;
    }
    audio_open();
    dlog("audio %ld", audio_ok, 0, 0);

    game_init(&game, &track);
    memset(&hud, 0, sizeof(hud));
    last = fps_t0 = eclock_now();

    while (run) {
        double now, t0, t1, t2, t3;
        float dt, rpm, load;
        int on, n;
        unsigned char *planes[8];

        run = poll_input(&in, &show_debug);
        now = eclock_now();
        dt = (float)(now - last);
        last = now;

        t0 = eclock_now();
        game_update(&game, &in, dt);
        game_engine(&game, &rpm, &load, &on);
        engine_sound(rpm, load, on, dt);

        t1 = eclock_now();
        hud.fps = fps;
        hud.pointer = (float)in.mouse_y / (float)SCR_H;
        hud.sound = audio_ok;
        hud.debug = show_debug ? debug : NULL;
        game_draw(&game, chunky, &hud);
        n = hud_text(&hud, texts);
        draw_text(chunky, texts, n);
        t2 = eclock_now();

        /* convert into a buffer that is neither on screen nor waiting to be
         * shown; the palette has under 128 colours, so 7 bitplanes do */
        for (n = 0; n < 7; n++)
            planes[n] = planes_mem[cur] + n * PLANE_SIZE;
        planes[7] = NULL;
        c2p_8(chunky, planes, SCR_W / 8, SCR_W, SCR_H);
        t3 = eclock_now();
        /* if the last frame is still waiting for a vblank, wait for it */
        while (vbl_pending >= 0)
            WaitTOF();
        vbl_pending = (WORD)cur;
        /* the next buffer: neither the one on screen nor this one */
        {
            int shown = vbl_shown, next;
            for (next = 0; next == cur || next == shown; next++)
                ;
            cur = next;
        }

        /* timings in milliseconds, averaged over a second (F1 shows them) */
        t_phys += t1 - t0;
        t_draw += t2 - t1;
        t_c2p += t3 - t2;
        frames++;
        if (now - fps_t0 >= 1.0) {
            fps = (int)(frames / (now - fps_t0) + 0.5);
            sprintf(debug, "phys %d draw %d c2p %d ms",
                    (int)(t_phys * 1000.0 / frames + 0.5),
                    (int)(t_draw * 1000.0 / frames + 0.5),
                    (int)(t_c2p * 1000.0 / frames + 0.5));
            dlog("fps %ld x %ld %s", fps, (long)game.sim.frame.pos.x, (long)debug);
            frames = 0;
            t_phys = t_draw = t_c2p = 0;
            fps_t0 = now;
        }
    }


out:
    audio_close();
    close_display();
    if (timer_req) {
        CloseDevice((struct IORequest *)timer_req);
        DeleteIORequest((struct IORequest *)timer_req);
    }
    if (timer_port)
        DeleteMsgPort(timer_port);
    if (chunky)
        FreeMem(chunky, SCR_W * SCR_H);
    if (json_text)
        FreeMem(json_text, TRACK_JSON_MAX);
    if (GfxBase)
        CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase)
        CloseLibrary((struct Library *)IntuitionBase);
    return 0;
}
