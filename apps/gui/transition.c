/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Screen transitions (transition.h).
 *
 * Frames are rendered whole into PSRAM, from two whole screens (a kept one
 * and the framebuffer), and each is started by the panel's refresh in one
 * DMA (lcd_frame_show()): one goes out while the next waits and the one
 * after renders, so a thread that runs long (a codec) costs at worst a
 * frame, never tearing. Each frame shows where the animation should be
 * when it reaches the panel, so a late frame skips ahead rather than
 * slowing the animation down.
 *
 * Push moves the way current phones do: the new screen slides over on a
 * critically damped spring, the old one drifts back by 0.3 of the travel
 * and dims a little, and the top rows the two share (the status bar) stay
 * still. Going back undoes it, by a key or by dragging the screen away from
 * the left edge; the drag shows the screen beneath as it was left, kept on a
 * small stack. A sheet rises the same way over a dimmed screen.
 *
 * Cube and tiles are faces turning about an upright axis, seen in
 * perspective: each screen column shows one source column, scaled about a
 * centre line, so a frame is set up as a column map (a few divisions per
 * column) and rendered with a multiply per pixel.
 *
 * The touch gestures are here too: the edges' swipes, the swipe back and
 * Home (HAVE_TOUCH_GESTURES). Without HAVE_UI_TRANSITIONS they build alone,
 * none of the frames: each is decided on release, as with the setting off.
 */
#include "config.h"
#include <string.h>
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "action.h"
#include "fixedpoint.h"
#include "button.h"
#include "gesture.h"
#include "touchscreen.h"
#if defined(HAVE_TOUCHSCREEN) && !defined(HAVE_TOUCH_FLING)
#error "the swipe back takes its speed from touchscreen_fling(): define HAVE_TOUCH_FLING"
#endif
#include "viewport.h"
#include "audio.h"
#include "misc.h"
#include "root_menu.h"
#if CONFIG_TUNER
#include "fmradio.h"
#endif
#ifdef HAVE_DEVLOG
#include "pcmbuf.h"
#endif
#include "devlog.h"
#include "transition.h"
#include "spring.h"

#define W LCD_WIDTH
#define H LCD_HEIGHT
#define ONE 65536                   /* progress, fractions: Q16 */
#define HOLD_TICKS (HZ * 3 / 10)    /* a screen slower to draw shows as it draws */

#ifdef HAVE_UI_TRANSITIONS
int transition_style = TRANSITION_PUSH;    /* the setting's, or the dev shell's */
#ifdef HAVE_DEVLOG
int transition_slowdown = 1;     /* frames on camera */
#endif

void transition_set_style(int style)
{
    transition_style = style;
}
const char * const transition_style_names[TRANSITION_STYLES] =
    { "off", "push", "cube", "tiles" };

extern struct frame_buffer_t lcd_framebuffer_default;

/* Screens as they were: the one being left (snap) and those beneath this
 * one (the stack's), KEPT at most */
#define KEPT 3
static fb_data shots[KEPT + 1][W * H] __attribute__((aligned(32)));
static fb_data *snap = shots[0];

static struct {
    bool pending;
    bool shown;                     /* a drag already showed it */
    enum transition_kind kind;
    int32_t from;                   /* a drag ran it this far (Q16) */
    int x, y;                       /* the touch that asked, or -1 */
} next;

/* The screens behind this one: how each was entered, so that going back
 * undoes it (a sheet sinks, a push slides back), and how it looked when
 * left (NULL: not kept) */
static struct {
    uint8_t way_in;
    fb_data *shot;
} stack[8];
static int depth;

/* A shot the stack doesn't hold; else the oldest it does */
static fb_data *free_shot(void)
{
    for (int i = 0; i <= KEPT; i++) {
        bool held = false;
        for (int j = 0; j < depth; j++)
            held |= stack[j].shot == shots[i];
        if (!held)
            return shots[i];
    }
    for (int j = 0; ; j++)
        if (stack[j].shot) {
            fb_data *shot = stack[j].shot;
            stack[j].shot = NULL;
            return shot;
        }
}

/* Entered a screen by WAY_IN, leaving the one in snap */
static void stack_push(enum transition_kind way_in)
{
    if (depth == (int)ARRAYLEN(stack)) {
        memmove(stack, stack + 1, sizeof stack - sizeof stack[0]);
        depth--;
    }
    stack[depth].way_in = way_in;
    stack[depth].shot = snap;
    depth++;
    snap = free_shot();
}

static const fb_data *framebuffer(void)
{
    return lcd_framebuffer_default.fb_ptr;
}

/* RGB565 darkened by N eighths (0..8), each channel on its own */
static inline fb_data dim(fb_data c, int n)
{
    return c - n * ((c >> 3) & 0x18e3);
}

/* RGB565 times K/32 (0..32), each channel on its own */
static inline fb_data scale565(uint32_t c, int k)
{
    uint32_t s = (c | c << 16) & 0x07e0f81f;
    s = (s * k >> 5) & 0x07e0f81f;
    return s | s >> 16;
}

/* The springs: the push's matches current phones' (measured off a 60 fps
 * recording: x = (1 + wt) e^-wt, w = 23/s, settled in ~350 ms); sheets are
 * a little softer */
#define PUSH_OMEGA 23
#define SHEET_OMEGA 18

/* The rows outside the theme's UI viewport (status bar, mini player, a
 * panel at the bottom) stay still, as the framebuffer has them: those above
 * STILL_TOP and from STILL_END down. The bars are still only where both
 * screens have them: the UI viewport of the screen left counts too (the
 * WPS, full screen, moves whole). */
static int still_top, still_end = H;
static int left_top, left_end = H;

static void ui_rows(int *top, int *end)
{
    struct viewport vp;
    viewport_set_defaults(&vp, SCREEN_MAIN);
    *top = vp.y;
    *end = vp.y + vp.height;
}

static void still_rows(bool any, bool leaving)
{
    ui_rows(&still_top, &still_end);
    if (leaving) {
        still_top = MIN(still_top, left_top);
        still_end = MAX(still_end, left_end);
    }
    if (!any || still_end - still_top < H / 3) {    /* hardly a list: all moves */
        still_top = 0;
        still_end = H;
    }
}

static int32_t ease_in_out(int32_t p)       /* 3p^2 - 2p^3 */
{
    int64_t p2 = (int64_t)p * p >> 16;
    return (int32_t)(3 * p2 - (2 * p2 * p >> 16));
}

/* Sine and cosine (Q16) of TURN (Q16 of a whole turn) */
static void sincos16(int32_t turn, int32_t *s, int32_t *c)
{
    long cl;
    *s = fp_sincos((unsigned long)turn << 16, &cl) >> 15;
    *c = cl >> 15;
}

/* Push: OVER covers the screen from EDGE rightwards; UNDER, shifted left
 * by SHIFT, KEEP 32nds as bright, shows left of it with a shadow */
static struct {
    const fb_data *under, *over;
    int edge, shift, keep;
} push;

/* A soft shadow: brightness kept (32nds) at 0, 1, ... pixels from an edge */
#define SHADOW 10
static const uint8_t shadow[SHADOW] = { 26, 27, 28, 29, 29, 30, 31, 31, 32, 32 };

/* The kernels: from SRAM, optimised for speed. They read and write the
 * PSRAM screens through the data cache, line by line (built in SRAM line
 * buffers instead, a fade took 22 ms a frame rather than 18) */
#define KERNEL ICODE_ATTR __attribute__((optimize("O2")))

/* COUNT pixels at P times KEEP/32, in place */
static void KERNEL dim_run(fb_data *p, int count, int keep)
{
    if (keep < 32)
        for (int i = 0; i < count; i++)
            p[i] = scale565(p[i], keep);
}

static void KERNEL render_push(int y, int rows, fb_data *out)
{
    const int edge = push.edge, plain = MAX(edge - SHADOW, 0);
    for (int line = y; line < y + rows; line++, out += W) {
        if (line < still_top || line >= still_end) {
            memcpy(out, framebuffer() + line * W, W * sizeof(fb_data));
            continue;
        }
        memcpy(out, push.under + line * W + push.shift, edge * sizeof(fb_data));
        dim_run(out, plain, push.keep);
        for (int x = plain; x < edge; x++)
            out[x] = scale565(out[x], push.keep * shadow[edge - 1 - x] >> 5);
        memcpy(out + edge, push.over + line * W, (W - edge) * sizeof(fb_data));
    }
}

/* AMOUNT (Q16): how much of the screen OVER covers */
static void setup_push(const fb_data *under, const fb_data *over, int32_t amount)
{
    push.under = under;
    push.over = over;
    push.edge = W - ((W * amount + ONE / 2) >> 16);
    push.shift = (W * 3 * amount / 10 + ONE / 2) >> 16;
    push.keep = 32 - ((4 * amount + ONE / 2) >> 16);
}

/* Sheet: SHEET's moving lines over UNDER, KEEP 32nds as bright, with a
 * shadow at the sheet's edge, line EDGE. Risen from the bottom, the sheet
 * shows from EDGE down to the still lines; dropped from the top (DOWN), its
 * bottom shows from the still lines down to EDGE. */
static struct {
    const fb_data *sheet, *under;
    int edge, keep;
    bool down;
} sheet;

static void KERNEL render_sheet(int y, int rows, fb_data *out)
{
    for (int line = y; line < y + rows; line++, out += W) {
        if (line < still_top || line >= still_end) {
            memcpy(out, framebuffer() + line * W, W * sizeof(fb_data));
        } else if (!sheet.down && line >= sheet.edge) {
            memcpy(out, sheet.sheet + (line - sheet.edge + still_top) * W,
                   W * sizeof(fb_data));
        } else if (sheet.down && line < sheet.edge) {
            memcpy(out, sheet.sheet + (line - sheet.edge + still_end) * W,
                   W * sizeof(fb_data));
        } else {
            int keep = sheet.keep;
            int d = sheet.down ? line - sheet.edge : sheet.edge - 1 - line;
            if (d < SHADOW)
                keep = keep * shadow[d] >> 5;
            if (sheet.under) {
                memcpy(out, sheet.under + line * W, W * sizeof(fb_data));
                dim_run(out, W, keep);
            } else {
                memset(out, 0, W * sizeof(fb_data));
            }
        }
    }
}

/* AMOUNT (Q16): how far SHEET has risen over UNDER, or dropped (DOWN) */
static void setup_sheet(const fb_data *under, const fb_data *sheet_,
                        int32_t amount, bool down)
{
    const int moved = ((still_end - still_top) * amount + ONE / 2) >> 16;
    sheet.under = under;
    sheet.sheet = sheet_;
    sheet.down = down;
    sheet.edge = down ? still_top + moved : still_end - moved;
    sheet.keep = 32 - ((14 * amount + ONE / 2) >> 16);
}

/* Fade: FROM and TO mixed, TO's share K 32nds */
static struct {
    const fb_data *from, *to;
    int k;
} fade;

static void KERNEL render_fade(int y, int rows, fb_data *out)
{
    const fb_data *a = fade.from + y * W, *b = fade.to + y * W;
    const uint32_t ka = 32 - fade.k, kb = fade.k;
    for (int i = 0; i < rows * W; i++) {
        /* green apart from red and blue, room for the products between */
        uint32_t sa = (a[i] | (uint32_t)a[i] << 16) & 0x07e0f81f;
        uint32_t sb = (b[i] | (uint32_t)b[i] << 16) & 0x07e0f81f;
        uint32_t s = ((sa * ka + sb * kb) >> 5) & 0x07e0f81f;
        out[i] = s | s >> 16;
    }
}

/* Column maps (cube, tiles): bands of lines; in each, screen column x shows
 * the source column at col[x].src (NULL: black), lines scaled about YC by
 * col[x].inv (Q12, source lines per screen line), clipped to [Y0, Y1) */

struct col {
    const fb_data *src;
    uint16_t inv;
    uint8_t dark;
};

#define TILE_COLS 4
#define TILE_ROWS 5
#define TILE_W (W / TILE_COLS)
#define TILE_H (H / TILE_ROWS)

static struct band {
    int16_t y0, y1, yc;
    struct col col[W];
} bands[TILE_ROWS] IBSS_ATTR;
static int band_lines;

static void KERNEL render_map(int y, int rows, fb_data *out)
{
    for (int line = y; line < y + rows; line++, out += W) {
        const struct band *b = &bands[line / band_lines];
        const int dy = line - b->yc, top = b->y0, from_top = b->yc - top;
        const unsigned span = b->y1 - b->y0;
        const struct col *c = b->col;
        for (int x = 0; x < W; x++, c++) {
            fb_data px = 0;
            if (c->src) {
                unsigned v = from_top + ((dy * c->inv) >> 12);
                if (v < span) {
                    px = c->src[(v + top) * W];
                    if (c->dark)
                        px = dim(px, c->dark);
                }
            }
            out[x] = px;
        }
    }
}

static void clear_band(struct band *b, int y0, int y1)
{
    b->y0 = y0;
    b->y1 = y1;
    b->yc = (y0 + y1) / 2;
    for (int x = 0; x < W; x++)
        b->col[x].src = NULL;
}

/* A flat face seen from distance D (Q8 pixels) in front of the screen
 * plane: its left edge at (X0, Z0), its right at (X1, Z1), x from screen
 * column CX and z the depth from the eye (Q8). It shows SRC's columns
 * [U0, U0 + UW), within screen columns [CLIP0, CLIP1). Seen from behind or
 * edge-on it shows nothing. */
static void map_face(struct band *b, int cx, int32_t d, int32_t x0, int32_t z0,
                     int32_t x1, int32_t z1, const fb_data *src, int u0, int uw,
                     int dark, int clip0, int clip1)
{
    int left = cx + (int)(((int64_t)x0 * d / z0) >> 8);
    int right = cx + (int)(((int64_t)x1 * d / z1) >> 8);
    if (right <= left)
        return;
    left = MAX(left, clip0);
    right = MIN(right, clip1);
    const int64_t dx = x1 - x0, dz = z1 - z0;
    for (int x = left; x < right; x++) {
        /* the column's centre is (x0 + t dx) d / (z0 + t dz) from CX */
        int64_t xs = ((int64_t)(x - cx) << 8) + 128;
        int64_t den = xs * dz - d * dx;
        if (!den)
            continue;
        int64_t t = (((int64_t)d * x0 - xs * z0) << 16) / den;
        if (t < 0 || t >= ONE)
            continue;
        int32_t z = z0 + (int32_t)(t * dz >> 16);
        b->col[x].src = src + u0 + (int)(t * uw >> 16);
        b->col[x].inv = (uint16_t)MIN(((int64_t)z << 12) / d, 0xffff);
        b->col[x].dark = dark;
    }
}

/* Cube: TURN (Q16 of a whole turn, within a quarter either way) turns the
 * cube whose front is FRONT; a positive turn brings its right face, SIDE,
 * to the front, a negative one its left face */
static void setup_cube(const fb_data *front, const fb_data *side, int32_t turn)
{
    const int32_t h = W << 7;               /* half the side, Q8 */
    const int32_t d = (2 * W) << 8;         /* the eye's distance */
    int32_t s, c;
    sincos16(turn, &s, &c);
    /* the square's corners from its centre, turned: x' = x c + z s,
     * z' = z c - x s; depth from the eye d + z' + h */
#define TX(x, z) ((int32_t)(((int64_t)(x) * c + (int64_t)(z) * s) >> 16))
#define TZ(x, z) (d + h + (int32_t)(((int64_t)(z) * c - (int64_t)(x) * s) >> 16))
    int32_t fl_x = TX(-h, -h), fl_z = TZ(-h, -h);     /* front left */
    int32_t fr_x = TX(h, -h), fr_z = TZ(h, -h);       /* front right */
    int32_t br_x = TX(h, h), br_z = TZ(h, h);         /* back right */
    int32_t bl_x = TX(-h, h), bl_z = TZ(-h, h);       /* back left */
#undef TX
#undef TZ
    int32_t as = s < 0 ? -s : s;
    struct band *b = &bands[0];
    clear_band(b, 0, H);
    band_lines = H;
    map_face(b, W / 2, d, fl_x, fl_z, fr_x, fr_z, front, 0, W,
             4 * (ONE - c) >> 16, 0, W);
    if (turn > 0)
        map_face(b, W / 2, d, fr_x, fr_z, br_x, br_z, side, 0, W,
                 4 * (ONE - as) >> 16, 0, W);
    else if (turn < 0)
        map_face(b, W / 2, d, bl_x, bl_z, fl_x, fl_z, side, 0, W,
                 4 * (ONE - as) >> 16, 0, W);
}

/* Tiles: each turns half a turn about its upright centre line, OLD on its
 * front and NEW on its back, starting later the further it is from the
 * touch (OX, OY): a wave across the screen. P: the whole wave's progress. */
#define TILE_WAVE (ONE * 2 / 5)     /* the last tile starts this far in */

static void setup_tiles(const fb_data *old, const fb_data *new, int32_t p,
                        int ox, int oy)
{
    const int32_t d = (4 * TILE_W) << 8;
    const int far = W + H;          /* more than any tile's distance */
    band_lines = TILE_H;
    for (int j = 0; j < TILE_ROWS; j++) {
        struct band *b = &bands[j];
        clear_band(b, j * TILE_H, (j + 1) * TILE_H);
        for (int i = 0; i < TILE_COLS; i++) {
            int tx = i * TILE_W, cx = tx + TILE_W / 2, cy = b->yc;
            int dist = abs(cx - ox) + abs(cy - oy);
            int32_t start = (int64_t)TILE_WAVE * dist / far;
            int32_t f = (int64_t)(p - start) * ONE / (ONE - TILE_WAVE);
            f = ease_in_out(MAX(0, MIN(ONE, f)));
            /* the front turns 0..1/4, the back -1/4..0 */
            bool back = f > ONE / 2;
            int32_t turn = (back ? f - ONE : f) / 2, s, c;
            sincos16(turn, &s, &c);
            const int32_t h = (TILE_W / 2) << 8;
            int32_t x0 = -(int32_t)((int64_t)h * c >> 16);
            int32_t z0 = d + (int32_t)((int64_t)h * s >> 16);
            int32_t x1 = (int32_t)((int64_t)h * c >> 16);
            int32_t z1 = d - (int32_t)((int64_t)h * s >> 16);
            int32_t as = s < 0 ? -s : s;
            map_face(b, cx, d, x0, z0, x1, z1, back ? new : old, tx, TILE_W,
                     5 * as >> 16, tx, tx + TILE_W);
        }
    }
}

#ifdef HAVE_DEVLOG
/* The PCM buffer's lowest fill in a run (ms; -1: not playing), for its log
 * line: how near the animation took playback to a dropout */
static int pcm_low_ms;

static void watch_pcm(void)
{
    if (!(audio_status() & AUDIO_STATUS_PLAY))
        return;
    int ms = (int)((pcmbuf_get_bufsize() - pcmbuf_free()) / (44100 * 4 / 1000));
    pcm_low_ms = pcm_low_ms < 0 ? ms : MIN(pcm_low_ms, ms);
}
#define WATCH_PCM() watch_pcm()
#else
#define WATCH_PCM() do {} while (0)
#endif

/* Frames go out whole from these (PSRAM), in turn: one is sent while the
 * next waits for its refresh and the one after renders (lcd_frame_show()) */
static fb_data frames[2][W * H] __attribute__((aligned(32)));

/* A run of frames, one every INTERVAL refreshes, each drawn as of the
 * refresh it will show at. The interval holds for the whole run, so that
 * frames come evenly. Each renderer learns its own, apart for while audio
 * plays (a codec, Bluetooth's encoder): one longer after a run with more
 * than one frame in eight not ready for its refresh (LATE: it showed at the
 * next one of the interval), one shorter after CLEAN_RUNS runs without. */
#define MAX_INTERVAL 3
#define CLEAN_RUNS 16
static enum render_mode {
    RENDER_PUSH, RENDER_SHEET, RENDER_MAP, RENDER_FADE, RENDER_MODES
} render_mode;
static struct {
    uint8_t interval[2], clean[2];      /* by audio playing; interval 0 is 1 */
    unsigned long render;               /* a frame's rendering, averaged (us) */
} modes[RENDER_MODES];

static struct {
    int frames, late, interval, overruns;
    bool playing;
    unsigned long at;           /* when the frame last queued shows */
    unsigned long period;       /* the panel's refresh */
#ifdef HAVE_DEVLOG
    unsigned long render_sum, render_max;
    uint32_t late_at;           /* which frames (bits 0-31) were late */
#endif
} pace;

/* A run of MODE's frames */
static bool frames_begin(enum render_mode mode)
{
    if (!lcd_frames_begin())
        return false;
    cpu_boost(true);
    render_mode = mode;
    pace.frames = pace.late = 0;
    pace.playing = audio_status() & AUDIO_STATUS_PLAY;
    pace.interval = MAX(modes[mode].interval[pace.playing], 1);
    if (!modes[mode].render)
        modes[mode].render = 10000;
#ifdef HAVE_DEVLOG
    pace.render_sum = pace.render_max = 0;
    pace.late_at = 0;
    pcm_low_ms = -1;
#endif
    return true;
}

/* When the next frame shows, to draw it as of then */
static unsigned long frame_time(void)
{
    unsigned long last;
    lcd_te_phase(&last, &pace.period);
    const unsigned long step = pace.interval * pace.period;
    /* when it can be queued: once rendered, with a margin */
    const unsigned long ready = lcd_usec() + modes[render_mode].render + 2000;
    /* the first a refresh later: the frames after it get the slack they
     * have once two are in flight (a codec's turn at the CPU, a slow first
     * render, would make them late) */
    unsigned long at = pace.frames ? pace.at + step : ready + pace.period;
    if (last) {             /* on the refresh nearest, as last measured */
        long d = MAX((long)(at - last), 0);
        at = last + (d + (long)pace.period / 2) / (long)pace.period * pace.period;
    }
    while ((long)(at - ready) < 0) {
        at += step;
        pace.late += pace.frames > 0;
#ifdef HAVE_DEVLOG
        if (pace.frames > 0 && pace.frames < 32)
            pace.late_at |= 1u << pace.frames;
#endif
    }
    return at;
}

/* The frame as set up, into the next buffer, and off to show at AT */
static void frame_show(unsigned long at)
{
    fb_data *out = frames[pace.frames & 1];
    const unsigned long t0 = lcd_usec();
    if (render_mode == RENDER_PUSH)
        render_push(0, H, out);
    else if (render_mode == RENDER_SHEET)
        render_sheet(0, H, out);
    else if (render_mode == RENDER_FADE)
        render_fade(0, H, out);
    else
        render_map(0, H, out);
    const unsigned long took = lcd_usec() - t0;
    modes[render_mode].render = (modes[render_mode].render * 3 + took) / 4;
#ifdef HAVE_DEVLOG
    pace.render_sum += took;
    pace.render_max = MAX(pace.render_max, took);
#endif
    lcd_frame_show(out, at - pace.period / 2);
    pace.at = at;
    pace.frames++;
    WATCH_PCM();
}

static void frames_end(void)
{
    pace.overruns = lcd_frames_end();
    cpu_boost(false);
    uint8_t *interval = &modes[render_mode].interval[pace.playing];
    uint8_t *clean = &modes[render_mode].clean[pace.playing];
    if (pace.late * 8 > pace.frames) {
        *interval = MIN(pace.interval + 1, MAX_INTERVAL);
        *clean = 0;
    } else if (pace.interval > 1 && ++*clean >= CLEAN_RUNS) {
        *interval = pace.interval - 1;
        *clean = 0;
    }
}

static bool is_sheet(enum transition_kind kind, enum transition_kind way_in)
{
    return kind == TRANSITION_SHEET || kind == TRANSITION_DROP ||
           kind == TRANSITION_HOME ||
           (kind == TRANSITION_BACK &&
            (way_in == TRANSITION_SHEET || way_in == TRANSITION_DROP));
}

/* One frame at time P (Q16 of the run) of KIND (BACK: undoing WAY_IN) */
static void setup_frame(enum transition_kind kind, enum transition_kind way_in,
                        int32_t p)
{
    const fb_data *old = snap, *new = framebuffer();
    bool back = kind == TRANSITION_BACK || kind == TRANSITION_HOME;
    if (kind == TRANSITION_OVERLAY) {
        render_mode = RENDER_FADE;
        fade.from = old;
        fade.to = new;
        fade.k = (32 * p + ONE / 2) >> 16;
        return;
    }
    if (is_sheet(kind, way_in)) {
        /* Home: this screen rises away, as one pulled down goes back */
        const bool down = kind == TRANSITION_DROP || kind == TRANSITION_HOME ||
                          way_in == TRANSITION_DROP;
        render_mode = RENDER_SHEET;
        if (back)
            setup_sheet(new, old, ONE - p, down);
        else
            setup_sheet(old, new, p, down);
        return;
    }
    switch (transition_style) {
    case TRANSITION_CUBE:
        render_mode = RENDER_MAP;
        setup_cube(old, new, (back ? -ease_in_out(p) : ease_in_out(p)) / 4);
        break;
    case TRANSITION_TILES:
        render_mode = RENDER_MAP;
        setup_tiles(old, new, p, next.x >= 0 ? next.x : W / 2,
                    next.x >= 0 ? next.y : H / 2);
        break;
    default:
        render_mode = RENDER_PUSH;
        if (back)
            setup_push(new, old, ONE - p);
        else
            setup_push(old, new, p);
        break;
    }
}

/* The run's progress (Q16) T us in: a spring of OMEGA (0: none) or LENGTH
 * us; DONE at the end */
static int32_t progress(int omega, uint32_t length, uint32_t t, bool *done)
{
    if (omega) {
        int32_t left = spring(ONE, 0, omega, t);
        *done = left * W < ONE / 2;     /* within half a pixel */
        return *done ? ONE : ONE - left;
    }
    *done = t >= length;
    return *done ? ONE : (int32_t)(((uint64_t)t << 16) / length);
}

#define FADE_US 200000      /* an alert appears or goes */

static void run(enum transition_kind kind, enum transition_kind way_in)
{
    const bool fade_way = kind == TRANSITION_OVERLAY;
    const bool sheet_way = !fade_way && is_sheet(kind, way_in);
    const bool push_way = !fade_way && !sheet_way && transition_style == TRANSITION_PUSH;
    if (!frames_begin(fade_way ? RENDER_FADE : sheet_way ? RENDER_SHEET :
                      push_way ? RENDER_PUSH : RENDER_MAP))
        return;
    const int omega = sheet_way ? SHEET_OMEGA : push_way ? PUSH_OMEGA : 0;
    const uint32_t length = fade_way ? FADE_US :
                            transition_style == TRANSITION_CUBE ? 500000 : 800000;
    const unsigned long start = lcd_usec();
    still_rows((sheet_way || push_way) && kind != TRANSITION_HOME, true);
    for (bool done = false; !done; ) {
        const unsigned long at = frame_time();
        int32_t p = progress(omega, length, (at - start) / transition_slowdown, &done);
        p = next.from + (int32_t)(((int64_t)(ONE - next.from) * p) >> 16);
        setup_frame(kind, way_in, p);
        frame_show(at);
    }
    frames_end();
#ifdef HAVE_DEVLOG
    dev_log("transition %s %d: %d frames, every %d refresh of %lu us, %d late "
            "(%lx), %d overran; %lu ms; render %lu us a frame, %lu at most; "
            "rows %d-%d move; PCM low %d ms",
            transition_style_names[transition_style], kind, pace.frames,
            pace.interval, pace.period, pace.late, (unsigned long)pace.late_at,
            pace.overruns, (lcd_usec() - start) / 1000,
            pace.render_sum / pace.frames, pace.render_max, still_top,
            still_end - 1, pcm_low_ms);
#endif
}

/* More than 1/DIVISOR of a grid of every other pixel differs: fine enough
 * that two lists of thin text on black (a dark theme) tell apart */
static bool differs(const fb_data *a, const fb_data *b, int divisor)
{
    int changed = 0, n = 0;
    for (int y = 1; y < H; y += 2)
        for (int x = 1; x < W; x += 2, n++)
            changed += a[y * W + x] != b[y * W + x];
    return changed * divisor > n;
}

/* Back to the screen beneath, now in the framebuffer: off the stack. If it
 * doesn't look as it was left, screens changed without a transition (the
 * stack lost track): start it again. */
static enum transition_kind stack_pop(void)
{
    if (!depth)
        return TRANSITION_FORWARD;
    depth--;
    enum transition_kind way_in = stack[depth].way_in;
    if (stack[depth].shot && differs(stack[depth].shot, framebuffer(), 32)) {
        dev_log("transition: the screen beneath changed; stack cleared");
        depth = 0;
    }
    return way_in;
}
#endif /* HAVE_UI_TRANSITIONS */

#ifdef HAVE_TOUCHSCREEN
/* How deep the edges' swipes start, in scroll thresholds (2.5 mm each),
 * tested on a touch's first report: a fingertip at the glass's edge reads
 * 3-30 px in (TS28), and a quick swipe's first report comes a report
 * period (~12 ms, 10 px) along. The top and bottom take two (32 px, as
 * Android's strip for Home), the left two and a half (40 px, its widest
 * Back); the bottom strip's corners are Home's. A tap in a zone is the
 * screen's, as is a drag across the edge's way: deeper zones took the
 * scrolls of a list's last rows. */
static int edge_zone(void)
{
    return touchscreen_get_scroll_threshold() * 2;
}

int transition_edge_zone(void)
{
    return edge_zone();
}

static int back_zone(void)
{
    return touchscreen_get_scroll_threshold() * 5 / 2;
}

int transition_back_zone(void)
{
    return back_zone();
}

/* A swipe let go: taken if it went past a third of a zone and was not on
 * its way back, or was flung (TRAVEL px along the gesture, SPEED px/s) */
bool transition_swipe_taken(int travel, int speed)
{
    return speed > 500 || (travel > edge_zone() * 3 / 4 && speed > -150);
}

static bool back_drag;          /* a swipe back with no screen beneath kept */
static long back_drag_touch;    /* its touch's start_tick */

int transition_swipe_back(void)
{
    struct gesture_event g;
    if (!action_gesture_get_event(&g))
        return ACTION_TOUCHSCREEN;
    if (back_drag && g.start_tick != back_drag_touch)
        back_drag = false;      /* its release went elsewhere (a new screen) */
    if (back_drag) {            /* not drawn along: decided on release, as Back */
        if (g.id != GESTURE_RELEASE)
            return ACTION_NONE;
        back_drag = false;
        int speed, yv;
        touchscreen_fling(lcd_usec(), &speed, &yv);
        const bool away = transition_swipe_taken(g.x - g.ox, speed);
        dev_log("transition: swipe back undrawn, %d px, %d px/s: %s",
                g.x - g.ox, speed, away ? "back" : "stays");
        return away ? ACTION_STD_CANCEL : ACTION_NONE;
    }
    if (g.id != GESTURE_DRAGSTART || !gesture_from_left(&g, back_zone()))
        return ACTION_TOUCHSCREEN;
    const char *why = NULL;
#ifdef HAVE_UI_TRANSITIONS
    still_rows(true, false);
#endif
    if (g.x - g.ox <= abs(g.y - g.oy))
        why = "not across";
    else if (g.oy >= H - edge_zone())
        why = "Home's corner";
#ifdef HAVE_UI_TRANSITIONS
    else if (transition_style == TRANSITION_OFF || !depth ||
             stack[depth - 1].way_in != TRANSITION_FORWARD || !stack[depth - 1].shot)
#else
    else                        /* no frames to draw it with */
#endif
        why = "back, undrawn";
    dev_log("gesture: t%ld drag %d,%d>%d,%d from the left: %s", current_tick,
            g.ox, g.oy, g.x, g.y, why ? why : "back");
    if (why && why[0] != 'b')
        return ACTION_TOUCHSCREEN;
#ifdef HAVE_UI_TRANSITIONS
    if (why)
#endif
    {
        back_drag = true;       /* Back all the same, without the slide */
        back_drag_touch = g.start_tick;
        return ACTION_NONE;
    }
#ifdef HAVE_UI_TRANSITIONS

    const fb_data *under = stack[depth - 1].shot, *over = framebuffer();
    unsigned long now = lcd_usec();
    int pos = 0;

    lcd_hold(HZ * 60);
    if (!frames_begin(RENDER_PUSH)) {
        lcd_hold(0);
        return ACTION_TOUCHSCREEN;
    }
    action_wait_for_release();
    for (;;) {
        int data;
        if (!(button_status_wdata(&data) & BUTTON_TOUCHSCREEN))
            break;
        const unsigned long at = frame_time();
        pos = MAX(0, MIN(W, (data >> 16) - g.ox));
        now = lcd_usec();
        setup_push(under, over, (W - pos) * ONE / W);
        frame_show(at);
    }
    int speed, yv;                  /* pixels per second */
    touchscreen_fling(lcd_usec(), &speed, &yv);
    speed = MAX(-4000, MIN(4000, speed));
    /* drawn along, it goes from a quarter of the way: a swipe's length,
     * not half a screen (the iPhone's), so that a short one is Back too */
    const bool away = speed > 250 || (pos > W / 4 && speed > -150);
    const int target = away ? W : 0;
    for (bool done = false; !done; ) {
        const unsigned long at = frame_time();
        const uint32_t t = at - now;
        int32_t d = spring((pos - target) * ONE, speed * ONE, PUSH_OMEGA, t);
        done = (abs(d) < ONE / 2 && t > 100000) || t > 1000000;
        int x = done ? target : MAX(0, MIN(W, target + (d + ONE / 2) / ONE));
        setup_push(under, over, (W - x) * ONE / W);
        frame_show(at);
    }
    frames_end();
    action_gesture_reset();
#ifdef HAVE_DEVLOG
    dev_log("transition: swipe back, let go at %d px, %d px/s: %s; %d frames, "
            "every %d refresh, %d late, %d overran; PCM low %d ms", pos, speed,
            away ? "back" : "stays", pace.frames, pace.interval, pace.late,
            pace.overruns, pcm_low_ms);
#endif
    if (!away) {
        lcd_hold(0);
        lcd_update();
        return ACTION_NONE;
    }
    next.pending = true;
    next.shown = true;
    next.kind = TRANSITION_BACK;
    lcd_hold(HZ);       /* the screen beneath shows as kept until drawn again */
    return ACTION_STD_CANCEL;
#endif /* HAVE_UI_TRANSITIONS */
}

/* A drag in from the top or bottom edge; what it does is decided on
 * release, from how far it came */
static int edge_drag;           /* 1 from the top, -1 from the bottom */
static long edge_drag_touch;    /* its touch's start_tick */
#ifdef HAVE_UI_TRANSITIONS
static bool edge_pulled;        /* it gave ACTION_TREE_WPS: Now Playing drops */
static bool pull_live;          /* given as the drag started: its drop follows */
static int pull_oy;             /* where that touch began */
static bool pull_refused;       /* let go short: Now Playing goes at once */
#endif
#endif /* HAVE_TOUCHSCREEN */

/* The last action get_action() gave was the pull's ACTION_TREE_WPS (not a
 * key's): transition_ask() shows Now Playing over the screen */
static bool pulled;

/* Something for Now Playing to show: music, or the radio left on (which
 * GO_TO_PREVIOUS_MUSIC opens instead) */
static bool playing(void)
{
#if CONFIG_TUNER
    if (get_radio_status() != FMRADIO_OFF)
        return true;
#endif
    return audio_status() & AUDIO_STATUS_PLAY;
}

#ifdef HAVE_TOUCHSCREEN

#ifdef HAVE_UI_TRANSITIONS
/* Home drawn along: this screen rises with the finger over the main menu
 * as it was left (the stack's bottom), or the dark if that's gone. Let go
 * as taken, the rest of the way runs over the menu once drawn
 * (transition_commit()); else it settles back. */
static int home_drag(const struct gesture_event *g)
{
    const fb_data *under = depth && stack[0].shot ? stack[0].shot : NULL;
    memcpy(snap, framebuffer(), sizeof shots[0]);
    still_rows(false, false);   /* Home takes the whole screen, bars too */
    const int span = still_end - still_top;
    unsigned long now = lcd_usec();
    int rise = 0;

    lcd_hold(HZ * 60);
    if (!frames_begin(RENDER_SHEET)) {
        lcd_hold(0);
        return ACTION_NONE;
    }
    action_wait_for_release();
    for (;;) {
        int data;
        if (!(button_status_wdata(&data) & BUTTON_TOUCHSCREEN))
            break;
        const unsigned long at = frame_time();
        rise = MAX(0, MIN(span, g->oy - (data & 0xffff)));
        now = lcd_usec();
        setup_sheet(under, snap, (span - rise) * ONE / span, true);
        frame_show(at);
    }
    int xv, speed;
    touchscreen_fling(lcd_usec(), &xv, &speed);
    speed = MAX(-4000, MIN(4000, -speed));      /* up */
    const bool home = transition_swipe_taken(rise, speed);
    if (!home) {
        for (bool done = false; !done; ) {
            const unsigned long at = frame_time();
            const uint32_t t = at - now;
            int32_t d = spring(rise * ONE, speed * ONE, PUSH_OMEGA, t);
            done = (abs(d) < ONE / 2 && t > 100000) || t > 1000000;
            int r = done ? 0 : MAX(0, MIN(span, (d + ONE / 2) / ONE));
            setup_sheet(under, snap, (span - r) * ONE / span, true);
            frame_show(at);
        }
    }
    frames_end();
    action_gesture_reset();
    dev_log("transition: Home drawn along, let go at %d px, %d px/s: %s",
            rise, speed, home ? "home" : "stays");
    if (!home) {
        lcd_hold(0);
        lcd_update();
        return ACTION_NONE;
    }
    next.pending = true;        /* the rest of the rise, over the menu */
    next.kind = TRANSITION_HOME;
    next.from = rise * ONE / span;
    next.x = next.y = -1;
    lcd_hold(HZ * 2);
    return ACTION_STD_MENU;
}

/* Now Playing drawn along: opened as the pull started and drawn meanwhile
 * (transition_edge_swipe()), it drops with the finger over the screen it
 * left. Let go as taken, the rest of the way runs; else it goes back up and
 * Now Playing leaves at once (transition_pull_refused()), the screen
 * beneath already shown. False without the frames: it runs as let go. */
static bool pull_drag(void)
{
    still_rows(true, true);
    const int span = still_end - still_top;
    unsigned long now = lcd_usec();
    int drop = 0;

    lcd_hold(HZ * 60);
    if (!frames_begin(RENDER_SHEET)) {
        lcd_hold(HZ * 2);
        return false;
    }
    action_wait_for_release();
    for (bool down = true; down; ) {
        int data;
        down = button_status_wdata(&data) & BUTTON_TOUCHSCREEN;
        int y = data & 0xffff;
        if (!down) {
            /* let go (often before Now Playing first drew: its skin loads
             * for longer than a 150 ms flick on the player): the status's
             * data holds no point now, the last report gives where */
            int x;
            unsigned long t;
            if (!touchscreen_last(&x, &y, &t))
                y = pull_oy;
        }
        const unsigned long at = frame_time();
        drop = MAX(0, MIN(span, y - pull_oy));
        now = lcd_usec();
        setup_sheet(snap, framebuffer(), drop * ONE / span, true);
        frame_show(at);
    }
    int xv, speed;
    touchscreen_fling(lcd_usec(), &xv, &speed);    /* at the release */
    speed = MAX(-4000, MIN(4000, speed));       /* down */
    const bool taken = transition_swipe_taken(drop, speed);
    for (bool done = taken; !done; ) {
        const unsigned long at = frame_time();
        const uint32_t t = at - now;
        int32_t d = spring(drop * ONE, speed * ONE, PUSH_OMEGA, t);
        done = (abs(d) < ONE / 2 && t > 100000) || t > 1000000;
        int r = done ? 0 : MAX(0, MIN(span, (d + ONE / 2) / ONE));
        setup_sheet(snap, framebuffer(), r * ONE / span, true);
        frame_show(at);
    }
    frames_end();
    action_gesture_reset();
    dev_log("transition: Now Playing drawn along, let go at %d px, %d px/s: %s",
            drop, speed, taken ? "drops" : "goes back");
    if (taken) {
        next.from = drop * ONE / span;
        lcd_hold(HZ * 2);
        run(TRANSITION_DROP, TRANSITION_FORWARD);
        next.from = 0;
    }
    pull_refused = !taken;
    stack_push(TRANSITION_DROP);    /* refused, popped as Now Playing goes */
    lcd_hold(taken ? 0 : HZ * 2);
    if (taken)
        lcd_update();
    return true;
}
#endif /* HAVE_UI_TRANSITIONS */

/* The main menu itself (not a submenu, which keeps its activity, nor a
 * screen an item opened): Home has nowhere to go, its bottom is the list's.
 * do_menu() says so, which needs no stack of frames (a target can have the
 * gestures without the transitions). */
static bool main_menu_waits;

void transition_menu_waits(bool main_menu)
{
    main_menu_waits = main_menu;
}

static bool at_home(void)
{
    return main_menu_waits && get_current_activity() == ACTIVITY_MAINMENU;
}

/* A swipe in from the glass's edge is already moving when it first
 * reports (17-36 px between its first reports on the TS28, 1.4-3 m/s);
 * a scroll from a list's last rows, which lie in the bottom zone too,
 * starts from rest. Up from the bottom is Home only if it became a drag
 * at 25 scroll thresholds a second or more (2.5 in/s; less where the
 * target says so); slower, it is the screen's (the list scrolls). */
#ifndef TOUCH_HOME_SPEED
#define TOUCH_HOME_SPEED 25
#endif
bool transition_arrived_moving(const struct gesture_event *g)
{
    const long ticks = MAX(1, g->last_tick - g->start_tick);
    return (g->oy - g->y) * HZ / ticks >= touchscreen_get_scroll_threshold() * TOUCH_HOME_SPEED;
}

int transition_edge_swipe(int screen)
{
    struct gesture_event g;
    if (!action_gesture_get_event(&g))
        return ACTION_TOUCHSCREEN;
    if (edge_drag && g.start_tick != edge_drag_touch)
        edge_drag = 0;          /* its release went elsewhere (a new screen) */
    if (g.id == GESTURE_DRAGSTART) {
        const int zone = edge_zone();
        edge_drag = 0;
        edge_drag_touch = g.start_tick;
        if (abs(g.y - g.oy) > abs(g.x - g.ox)) {
            if (g.y > g.oy && gesture_from_top(&g, zone))
                edge_drag = 1;
            else if (g.y < g.oy && gesture_from_bottom(&g, zone) &&
                     transition_arrived_moving(&g) &&
                     ((screen & EDGE_NO_HOME) || !at_home()))
                edge_drag = -1;
        }
        if (edge_drag || g.oy < zone || g.oy >= H - zone)
            dev_log("gesture: t%ld drag %d,%d>%d,%d: %s", current_tick, g.ox, g.oy,
                    g.x, g.y, edge_drag ? "the edge's" : "not along it");
#ifdef HAVE_UI_TRANSITIONS
        const bool frames = transition_style != TRANSITION_OFF &&
                            lcd_active() && !next.pending;
        if (edge_drag < 0 && !(screen & EDGE_NO_HOME) && frames) {
            edge_drag = 0;
            return home_drag(&g);
        }
        /* Now Playing opens at once, to drop with the finger (pull_drag());
         * its drag stays the edge's */
        pull_live = edge_drag > 0 && !(screen & EDGE_NO_PULL) && frames &&
                    !in_plugin_activity() && root_menu_now_playing_nests();
        if (pull_live) {
            pull_oy = g.oy;
            edge_pulled = pulled = true;
            return ACTION_TREE_WPS;
        }
#endif
    }
    if (!edge_drag)
        return ACTION_TOUCHSCREEN;
    if (g.id != GESTURE_RELEASE)
        return ACTION_NONE;     /* the edge's drag: not the screen's to scroll */
    const int from = edge_drag;
    edge_drag = 0;
#ifdef HAVE_UI_TRANSITIONS
    if (pull_live) {            /* given, and no Now Playing came over */
        pull_live = false;
        return ACTION_NONE;
    }
#endif
    int xv, yv;
    touchscreen_fling(lcd_usec(), &xv, &yv);
    const bool taken = transition_swipe_taken((g.y - g.oy) * from, yv * from);
    dev_log("transition: edge swipe from %d,%d, %d px, %d px/s: %s", g.ox, g.oy,
            (g.y - g.oy) * from, yv * from, taken ? "taken" : "let go");
    if (!taken)
        return ACTION_NONE;
    if (from < 0)               /* up from the bottom: Home, or leave */
        return screen & EDGE_NO_HOME ? ACTION_WPS_BROWSE : ACTION_STD_MENU;
    if ((screen & EDGE_NO_PULL) || !playing())
        return ACTION_NONE;
#ifdef HAVE_UI_TRANSITIONS
    edge_pulled = true;
#endif
    pulled = true;
    return ACTION_TREE_WPS;
}
#endif /* HAVE_TOUCHSCREEN */

static int asked = ACTION_NONE;     /* ACTION_STD_MENU or ACTION_TREE_WPS */
static int asked_screen = GO_TO_ROOT;   /* Home's way on (a pulled Now Playing's) */

bool transition_ask(int action)
{
    bool pull = pulled && action == ACTION_TREE_WPS;
    pulled = false;
    if (action != ACTION_STD_MENU && action != ACTION_TREE_WPS)
        return false;
    if (in_plugin_activity()) {
        asked = ACTION_NONE;
        return false;
    }
    int to;
#ifdef HAVE_UI_TRANSITIONS
    if (pull && !next.pending)  /* a screen no list's action prepared (the
                                 * EQ, the time): Now Playing drops there too */
        transition_prepare(TRANSITION_DROP, -1, -1);
#endif
    if (pull && root_menu_now_playing_over(&to)) {
        if (to == GO_TO_PREVIOUS)
            return true;            /* left for this screen again */
        action = ACTION_STD_MENU;   /* left for another: from the main menu */
        asked_screen = to;          /* (kept by the menus' Home asks) */
    }
    asked = action;
    return false;
}

void transition_unpull(void)
{
    pulled = false;
}

void transition_ask_home(void)
{
    transition_ask(ACTION_STD_MENU);
}

int transition_asked(void)
{
    return in_plugin_activity() ? ACTION_NONE : asked;
}

bool transition_home_asked(void)
{
    return transition_asked() == ACTION_STD_MENU;
}

int transition_asked_screen(void)
{
    return transition_home_asked() ? asked_screen : GO_TO_ROOT;
}

void transition_ask_done(void)
{
    asked = ACTION_NONE;
    asked_screen = GO_TO_ROOT;
}

bool transition_pull_refused(void)
{
#if defined(HAVE_UI_TRANSITIONS) && defined(HAVE_TOUCHSCREEN)
    if (pull_refused) {
        pull_refused = false;
        next.pending = next.shown = true;   /* the screen beneath, shown */
        return true;
    }
#endif
    return false;
}

#ifdef HAVE_UI_TRANSITIONS
static bool overlay_gone;

void transition_overlay_gone(void)
{
    /* it fades into what is drawn next once the UI waits for input again,
     * as it came (the commit, which also sees a way back). A plugin's
     * question goes at once: a plugin draws without coming back there */
    if (get_current_activity() != ACTIVITY_PLUGIN)
        transition_prepare(TRANSITION_OVERLAY, -1, -1);
    overlay_gone = !next.pending;   /* else settled once something is drawn */
}

/* After an alert went, once something else is drawn: the screen beneath
 * back is off the stack */
static void settle_overlay(void)
{
    if (!overlay_gone || next.pending)
        return;
    overlay_gone = false;
    if (depth && stack[depth - 1].shot &&
        !differs(stack[depth - 1].shot, framebuffer(), 64))
        stack_pop();
}

void transition_prepare(enum transition_kind kind, int x, int y)
{
    settle_overlay();
    if (transition_style == TRANSITION_OFF || !lcd_active() || next.shown)
        return;
    if (!next.pending) {        /* a second action before the commit keeps the first */
        memcpy(snap, framebuffer(), sizeof shots[0]);
        ui_rows(&left_top, &left_end);
    }
    next.pending = true;
    next.kind = kind;
    next.x = x;
    next.y = y;
#ifdef HAVE_TOUCHSCREEN
    pull_refused = false;
    if (pull_live) {            /* the finger's drop draws it */
        lcd_hold(HZ * 2);
        return;
    }
#endif
    lcd_hold(next.from ? HZ * 2 : HOLD_TICKS);  /* a drag's frame shows meanwhile */
}

static unsigned int ui_thread;      /* the one that commits (get_action()'s) */
static bool splash_fades;

void transition_splash(bool drawn)
{
    if (!drawn) {
        splash_fades = next.pending && !next.shown && lcd_held() &&
                       thread_self() == ui_thread;
        if (splash_fades)       /* keeps the screen as it was, now a fade */
            transition_prepare(TRANSITION_OVERLAY, -1, -1);
    } else if (splash_fades) {
        splash_fades = false;
        transition_commit();
    }
}

void transition_commit(void)
{
    ui_thread = thread_self();
    settle_overlay();
    if (!next.pending)
        return;
    next.pending = false;
    if (next.shown) {           /* a drag went back: the screen beneath is drawn */
        next.shown = false;
        stack_pop();
        lcd_hold(0);
        lcd_update();
        return;
    }
#ifdef HAVE_TOUCHSCREEN
    if (pull_live) {
        pull_live = false;
        if (next.kind == TRANSITION_DROP && lcd_held() &&
            get_current_activity() == ACTIVITY_WPS && pull_drag())
            return;
    }
#endif
    if (!lcd_held()) {          /* drawing took too long: it showed as it went, */
        next.from = 0;
        lcd_hold(0);            /* but for the parts drawn while held */
        lcd_update();
        return;
    }
    if (!differs(snap, framebuffer(), 32)) {    /* a clock or a cursor at most */
        next.from = 0;
        lcd_hold(0);
        lcd_update();
        return;
    }
    /* an OK that came back to the screen beneath (a value chosen) or an
     * alert gone over it went back */
    enum transition_kind kind = next.kind, way_in = TRANSITION_FORWARD;
    if ((kind == TRANSITION_FORWARD || kind == TRANSITION_OVERLAY) && depth &&
        stack[depth - 1].shot && !differs(stack[depth - 1].shot, framebuffer(), 64))
        kind = TRANSITION_BACK;
    if (kind == TRANSITION_BACK)
        way_in = stack_pop();
    lcd_hold(HZ * 2);
    run(kind, way_in);
    next.from = 0;
    if (kind == TRANSITION_FORWARD || kind == TRANSITION_SHEET ||
        kind == TRANSITION_DROP)
        stack_push(kind);
    if (kind == TRANSITION_HOME)
        depth = 0;              /* the main menu: nothing beneath */
    lcd_hold(0);
    lcd_update();
}

/* KIND, from where the panel was touched if it was */
static void prepare_here(enum transition_kind kind)
{
    int x = -1, y = -1;
#ifdef HAVE_TOUCHSCREEN
    struct touchevent ev;
    if (action_get_touch_event(&ev) != TOUCHEVENT_NONE) {
        x = ev.x;
        y = ev.y;
    }
#endif
    transition_prepare(kind, x, y);
}

void transition_list_action(int action)
{
    switch (action) {
    case ACTION_STD_OK:
        prepare_here(TRANSITION_FORWARD);
        break;
    case ACTION_STD_CANCEL:
        prepare_here(TRANSITION_BACK);
        break;
    case ACTION_STD_CONTEXT:
        prepare_here(TRANSITION_SHEET);
        break;
    case ACTION_STD_MENU:       /* Home: the main menu (on it, nothing changes
                                 * and nothing runs) */
        prepare_here(TRANSITION_HOME);
        break;
    case ACTION_TREE_WPS:       /* a theme's player bar: Now Playing rises;
                                 * pulled down from the top, it drops */
        if (playing())
            prepare_here(edge_pulled ? TRANSITION_DROP : TRANSITION_SHEET);
        break;
    }
    edge_pulled = false;
}

void transition_wps_action(int action)
{
    switch (action) {
    case ACTION_WPS_ID3SCREEN:
    case ACTION_WPS_VIEW_PLAYLIST:
        prepare_here(TRANSITION_FORWARD);
        break;
    case ACTION_WPS_CONTEXT:
        prepare_here(TRANSITION_SHEET);
        break;
    case ACTION_WPS_BROWSE:     /* back to the library (a sheet sinks) */
        prepare_here(TRANSITION_BACK);
        break;
    case ACTION_WPS_MENU:
        prepare_here(TRANSITION_HOME);
        break;
    }
}
#endif /* HAVE_UI_TRANSITIONS */
