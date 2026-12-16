/* MX Bike for the Amiga: the platform side (display, input, sound, files).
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

#include <proto/keymap.h>
#include "app.h"
#include "plat.h"
#include "c2p.h"
#include "engine_data.h"


extern struct ExecBase *SysBase;
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
struct Device *TimerBase;

static volatile struct Custom *const hw = (volatile struct Custom *)0xdff000;

static const char version[] = "$VER: MXBike 0.2 (16.12.2026)";

/* ------------------------------------------------------------ globals */

static struct Screen *screen;
static struct Window *window;
static struct TextFont *font;
static UWORD *blank_pointer;
static unsigned char *chunky;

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

/* ------------------------------------------------------------- files */

const char *plat_base(void) { return "PROGDIR:"; }

long plat_read_file(const char *path, char *buf, long max)
{
    BPTR fh = Open((CONST_STRPTR)path, MODE_OLDFILE);
    LONG n;
    if (!fh)
        return -1;
    n = Read(fh, buf, max - 1);
    Close(fh);
    if (n < 0)
        return -1;
    buf[n] = 0;
    return n;
}

int plat_write_file(const char *path, const char *buf, long len)
{
    BPTR fh = Open((CONST_STRPTR)path, MODE_NEWFILE);
    LONG n;
    if (!fh)
        return -1;
    n = Write(fh, (APTR)buf, len);
    Close(fh);
    return n == len ? 0 : -1;
}

int plat_delete_file(const char *path) { return DeleteFile((CONST_STRPTR)path) ? 0 : -1; }

void plat_mkdir(const char *path)
{
    BPTR l = Lock((CONST_STRPTR)path, ACCESS_READ);
    if (!l)
        l = CreateDir((CONST_STRPTR)path);
    if (l)
        UnLock(l);
}

int plat_list_dir(const char *dir, char (*names)[64], int max)
{
    struct FileInfoBlock *fib;
    BPTR l = Lock((CONST_STRPTR)dir, ACCESS_READ);
    int n = 0;
    if (!l)
        return 0;
    fib = AllocDosObject(DOS_FIB, NULL);
    if (fib && Examine(l, fib)) {
        while (n < max && ExNext(l, fib)) {
            if (fib->fib_DirEntryType < 0 && strlen((char *)fib->fib_FileName) < 64)
                strcpy(names[n++], (char *)fib->fib_FileName);
        }
    }
    if (fib)
        FreeDosObject(DOS_FIB, fib);
    UnLock(l);
    return n;
}

void plat_today(char *out)
{
    /* days since 1 January 1978 to a date */
    struct DateStamp ds;
    long days, y = 1978, m;
    static const int mdays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    DateStamp(&ds);
    days = ds.ds_Days;
    for (;;) {
        int leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
        if (days < 365 + leap)
            break;
        days -= 365 + leap;
        y++;
    }
    for (m = 0; m < 12; m++) {
        int len = mdays[m] + (m == 1 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0));
        if (days < len)
            break;
        days -= len;
    }
    sprintf(out, "%04ld-%02ld-%02ld", y, m + 1, days + 1);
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

static UWORD *copper_pal; /* where the colours sit in the list */

/* 256 colours: each of the 8 banks of 32 takes the high nibbles, then (with
 * LOCT set) the low nibbles. Rewriting it in place changes the colours on
 * screen. */
static UWORD *write_palette(UWORD *c, const unsigned long *rgb)
{
    int i, bank;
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
    return c;
}

void plat_set_palette(const unsigned long *rgb, int n)
{
    static unsigned long all[256];
    memcpy(all, rgb, sizeof(unsigned long) * (n > 256 ? 256 : n));
    if (copper_pal)
        write_palette(copper_pal, all);
}

static void build_copper(void)
{
    unsigned long rgb[256];
    UWORD *c = copper;
    int i;

    memset(rgb, 0, sizeof(rgb));
    render_palette(rgb, 0.07f, 0.58f, 0.07f);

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
    copper_pal = c;
    c = write_palette(c, rgb);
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

/* the ROM's topaz 8, for all text (drawn into the chunky buffer) */
static PlatFont pfont;

const PlatFont *plat_font(void)
{
    if (!font)
        return NULL;
    pfont.data = (const unsigned char *)font->tf_CharData;
    pfont.loc = (const unsigned long *)font->tf_CharLoc;
    pfont.lo = font->tf_LoChar;
    pfont.hi = font->tf_HiChar;
    pfont.modulo = font->tf_Modulo;
    pfont.height = font->tf_YSize;
    pfont.width = font->tf_XSize;
    return &pfont;
}

/* ------------------------------------------------------------ input */

struct Library *KeymapBase;
static UiInput input;

static void poll_input(int *show_debug)
{
    struct IntuiMessage *msg;
    memset(input.pressed, 0, sizeof(input.pressed));
    input.lmb_pressed = input.lmb_released = input.rmb_pressed = 0;
    input.ntyped = 0;
    while ((msg = (struct IntuiMessage *)GetMsg(window->UserPort))) {
        ULONG cls = msg->Class;
        UWORD code = msg->Code;
        UWORD qual = msg->Qualifier;
        APTR iaddr = msg->IAddress;
        int key = code & 0x7f, up = code & IECODE_UP_PREFIX;
        if (cls == IDCMP_RAWKEY) {
            input.held[key] = !up;
            if (!up) {
                if (!(qual & IEQUALIFIER_REPEAT))
                    input.pressed[key] = 1;
                if (key == K_F1 && !(qual & IEQUALIFIER_REPEAT))
                    *show_debug = !*show_debug;
                /* the character it types, with the user's keymap */
                if (KeymapBase && input.ntyped < 16) {
                    struct InputEvent ie;
                    UBYTE ch[4];
                    LONG n;
                    memset(&ie, 0, sizeof(ie));
                    ie.ie_Class = IECLASS_RAWKEY;
                    ie.ie_Code = code;
                    ie.ie_Qualifier = qual;
                    ie.ie_EventAddress = iaddr ? *(APTR *)iaddr : NULL;
                    n = MapRawKey(&ie, (STRPTR)ch, sizeof(ch), NULL);
                    if (n == 1 && (ch[0] >= 32 || ch[0] == 8 || ch[0] == 13 || ch[0] == 27))
                        input.typed[input.ntyped++] = ch[0];
                }
            }
        } else if (cls == IDCMP_MOUSEBUTTONS) {
            if (code == SELECTDOWN) {
                input.lmb = 1;
                input.lmb_pressed = 1;
            } else if (code == SELECTUP) {
                input.lmb = 0;
                input.lmb_released = 1;
            } else if (code == MENUDOWN) {
                input.rmb = 1;
                input.rmb_pressed = 1;
            } else if (code == MENUUP) {
                input.rmb = 0;
            }
        } else if (cls == IDCMP_INACTIVEWINDOW) {
            memset(input.held, 0, sizeof(input.held));
            input.lmb = input.rmb = 0;
        }
        ReplyMsg((struct Message *)msg);
    }
    input.mx = window->MouseX < 0 ? 0 : window->MouseX >= SCR_W ? SCR_W - 1 : window->MouseX;
    input.my = window->MouseY < 0 ? 0 : window->MouseY >= SCR_H ? SCR_H - 1 : window->MouseY;
}

/* ------------------------------------------------------------- main */

static int machine_ok(void)
{
    UWORD f = SysBase->AttnFlags;
    if (!(f & AFF_68040) || !(f & AFF_FPU40)) {
        message("MX Bike needs a 68040 (or 68060)\nwith an FPU.");
        return 0;
    }
    /* AGA is checked by opening the display: GfxBase's chip flags aren't
     * set on every Kickstart replacement */
    return 1;
}

int main(void)
{
    AppIO io;
    int cur = 1, run = 1, frames = 0, fps = 0, show_debug = 0;
    double last, fps_t0, t_app = 0, t_c2p = 0;
    char debug[40];
    (void)version;

    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    GfxBase = (struct GfxBase *)OpenLibrary((CONST_STRPTR)"graphics.library", 39);
    KeymapBase = OpenLibrary((CONST_STRPTR)"keymap.library", 37);
    if (!IntuitionBase || !GfxBase)
        goto out; /* Kickstart 3.0 or newer is needed */
    if (!machine_ok())
        goto out;

    chunky = AllocMem(SCR_W * SCR_H, MEMF_ANY | MEMF_CLEAR);
    if (!chunky) {
        message("Not enough memory.");
        goto out;
    }
    if (!app_init()) {
        message("Can't read the tracks in\nthe tracks drawer next to MX Bike.");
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

    memset(&io, 0, sizeof(io));
    debug[0] = 0;
    last = fps_t0 = eclock_now();

    while (run) {
        double now, t1, t2;
        float dt;
        int n;
        unsigned char *planes[8];

        poll_input(&show_debug);
        now = eclock_now();
        dt = (float)(now - last);
        last = now;

        io.fps = fps;
        io.sound_ok = audio_ok;
        io.debug = show_debug ? debug : NULL;
        run = app_frame(chunky, &input, dt, &io);
        engine_sound(io.rpm, io.load, io.engine_on, dt);
        t1 = eclock_now();

        /* convert into a buffer that is neither on screen nor waiting to be
         * shown; the palette has under 128 colours, so 7 bitplanes do */
        for (n = 0; n < 7; n++)
            planes[n] = planes_mem[cur] + n * PLANE_SIZE;
        planes[7] = NULL;
        c2p_8(chunky, planes, SCR_W / 8, SCR_W, SCR_H);
        t2 = eclock_now();
        /* if the last frame is still waiting for a vblank, wait for it */
        while (vbl_pending >= 0)
            WaitTOF();
        vbl_pending = (WORD)cur;
        {
            int shown = vbl_shown, next;
            for (next = 0; next == cur || next == shown; next++)
                ;
            cur = next;
        }

        /* timings in milliseconds, averaged over a second (F1 shows them) */
        t_app += t1 - now;
        t_c2p += t2 - t1;
        frames++;
        if (now - fps_t0 >= 1.0) {
            fps = (int)(frames / (now - fps_t0) + 0.5);
            sprintf(debug, "game %d c2p %d ms", (int)(t_app * 1000.0 / frames + 0.5),
                    (int)(t_c2p * 1000.0 / frames + 0.5));
            dlog("fps %ld screen %ld %s", fps, cur_screen, (long)debug);
            frames = 0;
            t_app = t_c2p = 0;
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
    if (KeymapBase)
        CloseLibrary(KeymapBase);
    if (GfxBase)
        CloseLibrary((struct Library *)GfxBase);
    if (IntuitionBase)
        CloseLibrary((struct Library *)IntuitionBase);
    return 0;
}
