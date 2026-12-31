/***************************************************************************
*             __________               __   ___.
*   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
*   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
*   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
*   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
*                     \/            \/     \/    \/            \/
*
* This program is free software; you can redistribute it and/or
* modify it under the terms of the GNU General Public License
* as published by the Free Software Foundation; either version 2
* of the License, or (at your option) any later version.
*
* This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
* KIND, either express or implied.
*
****************************************************************************/

#include "plugin.h"
#include "np_sheet.h"
#include "touch_edges.h"
#include "ui/ui_corners.h"

#ifdef HAVE_TOUCH_GESTURES

#define P16(v) ((v) * 16)

#define OPEN_MS 220
#define CLOSE_MS 170
#define REPEAT_AFTER (HZ / 2)       /* a volume button held this long repeats */
#define REPEAT_EVERY (HZ / 7)
#define FLICK 500                   /* px/s that decides a pull or a drag */

enum { H_NONE, H_PREV, H_PLAY, H_NEXT, H_VOLM, H_VOLP, H_OPEN, H_MAX };

/* everything the sheet shows, so a redraw happens only on a change */
struct snapshot
{
    int status, vol, elapsed_s, length_s;
    const struct mp3entry *id3;
    const char *title;
    int hit;
};

static struct
{
    const struct np_sheet_cfg *c;
    const struct np_sheet_style *st;
    fb_data *fb;
    ptrdiff_t stride;
    int th, h;                      /* text height, the sheet's height */
    int m;                          /* margin */
    int d, dv;                      /* transport and volume buttons */
    int y_title, y_artist, y_track, y_times, y_trans, y_vol, y_open;
    struct rect hit[H_MAX];         /* relative to the sheet's top */
    int pressed;                    /* the button the finger is on */
    fb_data *under;                 /* the plugin's screen as last drawn, or NULL */
    bool under_ok;
    long under_tick;
    int shown_bottom, shown_level;  /* the sheet's bottom and dimming on the LCD */
    bool boosted;
} S;

#define SHEET_R 16                  /* the sheet's bottom corners */

/* ---- drawing ---- */

static int isqrt(unsigned n)
{
    unsigned r = 0, bit = 1u << 30;

    while (bit > n)
        bit >>= 2;
    while (bit)
    {
        if (n >= r + bit)
        {
            n -= r + bit;
            r = (r >> 1) + bit;
        }
        else
            r >>= 1;
        bit >>= 2;
    }
    return r;
}

/* alpha 0..255 of col (a native pixel) over the pixel */
static void blend(int x, int y, unsigned col, int a)
{
    if (a <= 0 || x < 0 || y < 0 || x >= LCD_WIDTH || y >= LCD_HEIGHT)
        return;
    fb_data *p = S.fb + y * S.stride + x;
    if (a >= 255)
    {
        *p = col;
        return;
    }
    unsigned v = *p;
    int r = RGB_UNPACK_RED(v), g = RGB_UNPACK_GREEN(v), b = RGB_UNPACK_BLUE(v);
    int cr = RGB_UNPACK_RED(col), cg = RGB_UNPACK_GREEN(col),
        cb = RGB_UNPACK_BLUE(col);
    *p = LCD_RGBPACK(r + ((cr - r) * a + 127) / 255,
                     g + ((cg - g) * a + 127) / 255,
                     b + ((cb - b) * a + 127) / 255);
}

static void rect(int x, int y, int w, int h, unsigned col)
{
    rb->lcd_set_foreground(col);
    rb->lcd_fillrect(x, y, w, h);
}

/* a disc: centre and radius in 1/16 px */
static void disc(int cx, int cy, int r, unsigned col, int alpha)
{
    int x0 = (cx - r) / 16 - 1, x1 = (cx + r) / 16 + 1;
    int y0 = (cy - r) / 16 - 1, y1 = (cy + r) / 16 + 1;

    for (int y = y0; y <= y1; y++)
    {
        if (y < 0 || y >= LCD_HEIGHT)
            continue;
        for (int x = x0; x <= x1; x++)
        {
            int dx = x * 16 + 8 - cx, dy = y * 16 + 8 - cy;
            int cov = r - isqrt(dx * dx + dy * dy) + 8;
            cov = cov < 0 ? 0 : cov > 16 ? 16 : cov;
            if (cov)
                blend(x, y, col, cov * alpha / 16);
        }
    }
}

/* a triangle, corners in 1/16 px, 4x4 samples a pixel */
static void tri(int ax, int ay, int bx, int by, int cx, int cy, unsigned col)
{
    int x0 = MIN(ax, MIN(bx, cx)) / 16, x1 = MAX(ax, MAX(bx, cx)) / 16 + 1;
    int y0 = MIN(ay, MIN(by, cy)) / 16, y1 = MAX(ay, MAX(by, cy)) / 16 + 1;
    int area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);

    if (!area)
        return;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
        {
            int n = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++)
                {
                    int px = x * 16 + sx * 4 + 2, py = y * 16 + sy * 4 + 2;
                    int w0 = (bx - ax) * (py - ay) - (by - ay) * (px - ax);
                    int w1 = (cx - bx) * (py - by) - (cy - by) * (px - bx);
                    int w2 = (ax - cx) * (py - cy) - (ay - cy) * (px - cx);
                    if (area > 0 ? (w0 >= 0 && w1 >= 0 && w2 >= 0)
                                 : (w0 <= 0 && w1 <= 0 && w2 <= 0))
                        n++;
                }
            if (n)
                blend(x, y, col, n * 255 / 16);
        }
}

/* The sheet's body: full width, the bottom corners rounded. top may be
 * above the screen. */
static void body(int top, int h, int r, unsigned col)
{
    rect(0, top, LCD_WIDTH, h - r, col);
    rect(r, top + h - r, LCD_WIDTH - 2 * r, r, col);
    for (int yy = 0; yy < r; yy++)
    {
        int y = top + h - r + yy;
        if (y < 0 || y >= LCD_HEIGHT)
            continue;
        for (int xx = 0; xx < r; xx++)
        {
            int dx = (r - xx) * 16 - 8, dy = yy * 16 + 8;
            int cov = r * 16 - isqrt(dx * dx + dy * dy) + 8;
            cov = cov < 0 ? 0 : cov > 16 ? 16 : cov;
            if (cov)
            {
                blend(xx, y, col, cov * 255 / 16);
                blend(LCD_WIDTH - 1 - xx, y, col, cov * 255 / 16);
            }
        }
    }
}

enum align { LEFT, CENTER, RIGHT };

static void text(int x, int y, const char *s, unsigned col, enum align al)
{
    int w, h;

    rb->lcd_getstringsize((const unsigned char *)s, &w, &h);
    if (al == CENTER)
        x -= w / 2;
    else if (al == RIGHT)
        x -= w;
    rb->lcd_set_foreground(col);
    rb->lcd_putsxy(x, y, (const unsigned char *)s);
}

/* s cut at a character boundary to fit max_w, "..." after a cut */
static const char *clip(const char *s, int max_w)
{
    static char buf[MAX_PATH];
    int w, h, n = rb->strlen(s);

    rb->lcd_getstringsize((const unsigned char *)s, &w, &h);
    if (w <= max_w)
        return s;
    if (n > (int)sizeof(buf) - 4)
        n = sizeof(buf) - 4;
    while (n > 0)
    {
        n--;
        while (n > 0 && (s[n] & 0xc0) == 0x80)
            n--;
        rb->memcpy(buf, s, n);
        rb->strcpy(buf + n, "...");
        rb->lcd_getstringsize((const unsigned char *)buf, &w, &h);
        if (w <= max_w)
            break;
    }
    return buf;
}

static void ms_text(char *buf, int len, int s)
{
    rb->snprintf(buf, len, "%d:%02d", s / 60, s % 60);
}

/* ---- the layout ---- */

static void layout(void)
{
    int w, h, y;

    rb->lcd_getstringsize((const unsigned char *)"Ag", &w, &h);
    S.th = h;
    S.m = LCD_WIDTH / 24;
    S.d = LCD_WIDTH / 6;
    S.dv = S.d * 4 / 5;
    y = 12;
    S.y_title = y;
    S.y_artist = y + S.th;
    y += 2 * S.th + 14;
    S.y_track = y;                  /* the line's middle */
    y += 8;
    S.y_times = y;
    y += S.th + 10;
    S.y_trans = y;
    y += S.d + 12;
    S.y_vol = y;
    y += S.dv + 10;
    S.y_open = y;
    S.h = MIN(y + S.th + 22, LCD_HEIGHT);       /* a very large font */

    int cx = LCD_WIDTH / 2, step = S.d + 20, hp = S.d + 10;
    for (int i = 0; i < 3; i++)
        S.hit[H_PREV + i] = (struct rect){ cx + (i - 1) * step - hp / 2,
                                           S.y_trans - 5, hp, S.d + 10 };
    int vb = S.dv + 12;
    S.hit[H_VOLM] = (struct rect){ S.m - 6, S.y_vol - 6, vb, S.dv + 12 };
    S.hit[H_VOLP] = (struct rect){ LCD_WIDTH - S.m + 6 - vb, S.y_vol - 6, vb,
                                   S.dv + 12 };
    S.hit[H_OPEN] = (struct rect){ 0, S.y_open - 8, LCD_WIDTH, S.th + 16 };
}

/* A line of the sheet's text once the sheet is open: from margin to margin, on
 * a panel with rounded corners clear of them too */
static struct rect text_row(int y)
{
    return ui_inside_corners((struct rect){ S.m, y, LCD_WIDTH - 2 * S.m, S.th }, 0);
}

static int hit_at(int x, int y, int off)
{
    for (int i = H_PREV; i < H_MAX; i++)
    {
        const struct rect *r = &S.hit[i];
        if (x >= r->x && x < r->x + r->w && y >= off + r->y &&
            y < off + r->y + r->h)
            return i;
    }
    return H_NONE;
}

/* ---- what is playing ---- */

static const struct mp3entry *track(void)
{
    const struct mp3entry *id3 = rb->audio_current_track();

    return id3 && id3->path[0] ? id3 : NULL;
}

static const char *title_of(const struct mp3entry *id3)
{
    if (!id3)
        return "Nothing playing";
    if (id3->title && id3->title[0])
        return id3->title;
    const char *s = rb->strrchr(id3->path, '/');
    return s ? s + 1 : id3->path;
}

static int volume_percent(void)
{
    int lo = rb->sound_min(SOUND_VOLUME), hi = rb->sound_max(SOUND_VOLUME);

    if (hi <= lo)
        return 0;
    return (rb->sound_current(SOUND_VOLUME) - lo) * 100 / (hi - lo);
}

static void snap(struct snapshot *s)
{
    const struct mp3entry *id3 = track();

    s->status = rb->audio_status();
    s->vol = rb->sound_current(SOUND_VOLUME);
    s->id3 = id3;
    s->title = id3 ? id3->title : NULL;
    s->elapsed_s = id3 ? (int)(id3->elapsed / 1000) : 0;
    s->length_s = id3 ? (int)(id3->length / 1000) : 0;
    s->hit = S.pressed;
}

static bool snap_same(const struct snapshot *a, const struct snapshot *b)
{
    return a->status == b->status && a->vol == b->vol &&
           a->elapsed_s == b->elapsed_s && a->length_s == b->length_s &&
           a->id3 == b->id3 && a->title == b->title && a->hit == b->hit;
}

static bool paused(void)
{
    int st = rb->audio_status();

    return !(st & AUDIO_STATUS_PLAY) || (st & AUDIO_STATUS_PAUSE);
}

/* ---- the sheet ---- */

/* the title or the artist, centred where the corners leave the first line less
 * room than the second */
static void track_line(int off, int y, const char *s, unsigned col)
{
    struct rect row = text_row(y);

#ifdef HAVE_LCD_ROUNDED_CORNERS
    text(row.x + row.w / 2, off + y, clip(s, row.w), col, CENTER);
#else
    text(row.x, off + y, clip(s, row.w), col, LEFT);
#endif
}

/* Everything of the sheet, its top at off (<= 0 pushes it up out of sight) */
static void sheet(int off)
{
    const struct np_sheet_style *st = S.st;
    const struct mp3entry *id3 = track();
    int w = LCD_WIDTH, m = S.m, th = S.th;
    char a[16], b[16];
    int cx = w / 2, step = S.d + 20;

    body(off, S.h, SHEET_R, st->surface);
    rect(w / 2 - 20, off + S.h - 12, 40, 4, st->hair);

    track_line(off, S.y_title, title_of(id3), st->text);
    if (id3 && id3->artist && id3->artist[0])
        track_line(off, S.y_artist, id3->artist, st->dim);

    /* the progress line */
    int len = id3 ? (int)(id3->length / 1000) : 0;
    int el = id3 ? (int)(id3->elapsed / 1000) : 0;
    int ty = off + S.y_track, tw = w - 2 * m;
    int fill = len > 0 ? (int)((long)tw * (id3->elapsed > id3->length ?
                                           id3->length : id3->elapsed) /
                               id3->length) : 0;
    rect(m, ty - 1, tw, 3, st->hair);
    rect(m, ty - 1, fill, 3, st->accent);
    if (id3 && len > 0)
    {
        disc(P16(m + fill), P16(ty) + 8, P16(9), st->accent, 70);
        disc(P16(m + fill), P16(ty) + 8, P16(5), st->accent, 255);
    }
    ms_text(a, sizeof(a), el);
    ms_text(b, sizeof(b), len);
    if (id3)
    {
        text(m, off + S.y_times, a, st->dim, LEFT);
        text(w - m, off + S.y_times, b, st->dim, RIGHT);
    }

    /* previous, play or pause, next */
    for (int i = 0; i < 3; i++)
    {
        int bx = cx + (i - 1) * step, by = off + S.y_trans + S.d / 2;
        bool is_play = i == 1, down = S.pressed == H_PREV + i;
        unsigned fill = is_play ? st->accent : st->hi,
                 ink = is_play ? st->surface : st->text;
        if (down)
        {
            fill = st->hair;
            ink = st->text;
        }
        disc(P16(bx), P16(by), P16(S.d) / 2, fill, 255);
        int s = S.d / 4;
        if (is_play && !paused())
        {
            rect(bx - s * 2 / 3 - s / 5, by - s, s / 2 + 1, 2 * s, ink);
            rect(bx + s * 2 / 3 - s / 3, by - s, s / 2 + 1, 2 * s, ink);
        }
        else if (is_play)
            tri(P16(bx - s / 2), P16(by - s), P16(bx - s / 2), P16(by + s),
                P16(bx + s), P16(by), ink);
        else
        {
            int dir = i == 0 ? -1 : 1;      /* |< and >| */
            tri(P16(bx + dir * (s - 3)), P16(by), P16(bx - dir * s),
                P16(by - s), P16(bx - dir * s), P16(by + s), ink);
            rect(dir < 0 ? bx - s : bx + s - 3, by - s, 3, 2 * s, ink);
        }
    }

    /* the volume: - [level] + */
    int vy = off + S.y_vol, vc = vy + S.dv / 2;
    int pct = volume_percent();
    for (int i = 0; i < 2; i++)
    {
        int bx = i ? w - m - S.dv / 2 : m + S.dv / 2;
        bool down = S.pressed == (i ? H_VOLP : H_VOLM);
        disc(P16(bx), P16(vc), P16(S.dv) / 2, down ? st->hair : st->hi, 255);
        int s = S.dv / 5;
        rect(bx - s, vc - 1, 2 * s + 1, 2, st->text);
        if (i)
            rect(bx - 1, vc - s, 2, 2 * s + 1, st->text);
    }
    int lx = m + S.dv + 12, lw = w - 2 * lx;
    char v[16];
    rb->snprintf(v, sizeof(v), "%d%%", pct);
    text(w / 2, vc - th - 1, v, st->dim, CENTER);
    int by = vc + 6;
    rect(lx, by - 1, lw, 3, st->hair);
    rect(lx, by - 1, lw * pct / 100, 3, st->text);
    disc(P16(lx + lw * pct / 100), P16(by) + 8, P16(4), st->text, 255);

    /* the way to the full screen */
    {
        int oy = off + S.y_open;
        const char *s = "Open Now Playing";
        int sw, sh, ic = th / 2 + 2;
        unsigned col = S.pressed == H_OPEN ? st->dim : st->accent;
        rb->lcd_getstringsize((const unsigned char *)s, &sw, &sh);
        int x = w / 2 - (sw + 8 + ic / 2) / 2;
        text(x, oy, s, col, LEFT);
        tri(P16(x + sw + 8), P16(oy + th / 2 - ic / 2) , P16(x + sw + 8),
            P16(oy + th / 2 + ic / 2), P16(x + sw + 8 + ic / 2),
            P16(oy + th / 2), col);
    }
}

/* rows from..to-1 of the screen below the sheet, dimmed towards the
 * style's bg by amount (0: not); src NULL dims the framebuffer's rows, else
 * they are src's (one screen, LCD_WIDTH a row) */
static void scrim(int from, int to, int amount, const fb_data *src)
{
    if (from < 0)
        from = 0;
    for (int y = from; y < to; y++)
    {
        fb_data *p = S.fb + y * S.stride;
        const fb_data *q = src ? src + y * LCD_WIDTH : p;
#if LCD_PIXELFORMAT == RGB565
        unsigned bg = S.st->bg;
        if (amount == 1)
        {
            unsigned k = (bg >> 2) & 0x39e7;
            for (int x = 0; x < LCD_WIDTH; x++)
                p[x] = q[x] - ((q[x] >> 2) & 0x39e7) + k;
        }
        else if (amount == 2)
        {
            unsigned k = (bg >> 1) & 0x7bef;
            for (int x = 0; x < LCD_WIDTH; x++)
                p[x] = ((q[x] >> 1) & 0x7bef) + k;
        }
        else
#else
        (void)amount;
#endif
        if (src)
            rb->memcpy(p, q, LCD_WIDTH * sizeof(fb_data));
    }
}

static int scrim_amount(int off)
{
    int open = (off + S.h) * 100 / S.h;     /* % of the sheet showing */

    return open > 66 ? 2 : open > 10 ? 1 : 0;
}

/* The plugin's screen is drawn again (draw_under) only when the sheet
 * stands still, at most once a second; while it moves, each frame copies
 * the screen as last drawn, and the LCD gets only the rows that changed. A
 * full redraw of a busy screen takes longer than a frame (Clock's
 * dashboard: ~115 ms on the TS28, the panel ~19 ms). */
static void under_take(void)
{
    if (!S.under)
        return;
    for (int y = 0; y < LCD_HEIGHT; y++)
        rb->memcpy(S.under + y * LCD_WIDTH, S.fb + y * S.stride,
                   LCD_WIDTH * sizeof(fb_data));
    S.under_ok = true;
    S.under_tick = *rb->current_tick;
}

/* faster while the sheet moves */
static void motion(bool on)
{
#ifdef HAVE_ADJUSTABLE_CPU_FREQ
    if (on != S.boosted)
    {
        S.boosted = on;
        rb->cpu_boost(on);
    }
#else
    (void)on;
#endif
}

/* the sheet at off over the plugin's screen; still: the sheet stands
 * still, so the plugin's screen may be drawn afresh */
static void render(int off, bool still)
{
    int bottom = off + S.h, amount = scrim_amount(off);
    bool fresh = !S.under_ok ||
                 (still && TIME_AFTER(*rb->current_tick, S.under_tick + HZ));

    rb->lcd_setfont(FONT_UI);
    rb->lcd_set_drawmode(DRMODE_FG);
    if (fresh)
    {
        S.c->draw_under(S.c->ctx);
        under_take();
        scrim(bottom, LCD_HEIGHT, amount, NULL);
    }
    else
    {
        /* the corners blend over the rows above the bottom, undimmed */
        scrim(bottom - SHEET_R, bottom, 0, S.under);
        scrim(bottom, LCD_HEIGHT, amount, S.under);
    }
    rb->lcd_set_drawmode(DRMODE_FG);
    sheet(off);
    int rows = MIN(LCD_HEIGHT, MAX(bottom, S.shown_bottom));
    if (fresh || amount != S.shown_level)
        rb->lcd_update();
    else if (rows > 0)
        rb->lcd_update_rect(0, 0, LCD_WIDTH, rows);
    S.shown_bottom = bottom;
    S.shown_level = amount;
}

/* ---- the loop ---- */

static int ease_out(int t, int dur)         /* 0..1000 of the way */
{
    int u = 1000 - t * 1000 / dur;
    return 1000 - u * u / 1000;
}

/* The sheet slides from one offset to another */
static void animate(int from, int to, int ms)
{
    long t0 = *rb->current_tick;

    motion(true);
    for (;;)
    {
        int t = (*rb->current_tick - t0) * 1000 / HZ;
        if (t >= ms)
            break;
        render(from + (to - from) * ease_out(t, ms) / 1000, false);
        rb->yield();
    }
    render(to, false);
    motion(false);
}

static int ms_for(int from, int to, int full)
{
    int d = to > from ? to - from : from - to;

    return full * d / S.h + 40;
}

static void volume_step(int dir)
{
    rb->adjust_volume(dir);
}

static void act(int id)
{
    switch (id)
    {
    case H_PREV:
        rb->audio_prev();
        break;
    case H_NEXT:
        rb->audio_next();
        break;
    case H_PLAY:
        if (rb->audio_status() & AUDIO_STATUS_PAUSE)
            rb->audio_resume();
        else if (rb->audio_status() & AUDIO_STATUS_PLAY)
            rb->audio_pause();
        break;
    case H_VOLM:
        volume_step(-1);
        break;
    case H_VOLP:
        volume_step(1);
        break;
    }
}

/* Draws the sheet at a new offset only: a finger held still keeps the
 * driver repeating its point, and a redraw slower than the repeats would
 * never let this thread block. Where a thread reads the touch panel (the
 * TS28's) the lift would then never come; the yield lets it run */
static void follow(int *off, int to)
{
    if (to == *off)
        return;
    *off = to;
    render(to, false);
    rb->yield();
}

/* The finger is pulling the sheet down from the top: its bottom edge is
 * under the finger. Returns the offset the sheet is let go at, in *off, and
 * true if it opens. */
static bool pull(int *off)
{
    int y = 0, py = 0;
    long pt = *rb->current_tick;
    int vy = 0;

    *off = -S.h;
    motion(true);
    for (;;)
    {
        long b = rb->button_get_w_tmo(HZ / 50);

        if (S.c->idle && S.c->idle(S.c->ctx))
            return false;
        if (b == BUTTON_NONE || !(b & BUTTON_TOUCHSCREEN))
            continue;
        if (!(b & BUTTON_REL))
        {
            y = rb->button_get_data() & 0xffff;
            long now = *rb->current_tick;
            if (now - pt >= 3)
            {
                vy = (y - py) * HZ / (int)(now - pt);
                py = y;
                pt = now;
            }
        }
        int o = y - S.h;
        follow(off, o > 0 ? 0 : o < -S.h ? -S.h : o);
        if (b & BUTTON_REL)
            break;
    }
    if (vy > FLICK)
        return true;
    if (vy < -FLICK)
        return false;
    return *off > -S.h * 2 / 3;
}

enum np_sheet_result np_sheet_run(const struct np_sheet_cfg *c)
{
    struct touch_edges te;
    struct snapshot shown;
    enum touchscreen_mode mode = rb->touchscreen_get_mode();
    enum np_sheet_result res = NP_SHEET_CLOSED;
    struct viewport *vp = rb->lcd_set_viewport(NULL);
    int off = -S.h;
    bool closing = false, repeated = false, back_homed = false;
    long press_tick = 0, rep_tick = 0;
    int drag_base = 0;

    S.c = c;
    S.st = &c->style;
    S.fb = vp->buffer->fb_ptr;
    S.stride = vp->buffer->stride;
    S.pressed = H_NONE;
    /* the framebuffer holds the plugin's screen: the first frames need no
     * draw_under */
    S.under = c->under_buf && c->under_size >=
              LCD_WIDTH * LCD_HEIGHT * sizeof(fb_data) ? c->under_buf : NULL;
    S.under_ok = false;
    under_take();
    S.shown_bottom = 0;
    S.shown_level = 0;
    S.boosted = false;
    rb->lcd_setfont(FONT_UI);
    layout();
    off = -S.h;
    rb->touchscreen_set_mode(TOUCHSCREEN_POINT);
    touch_edges_reset(&te);

    if (c->pulling)
    {
        if (!pull(&off))
        {
            if (off > -S.h)
                animate(off, -S.h, ms_for(off, -S.h, CLOSE_MS));
            goto out;
        }
    }
    animate(off, 0, ms_for(off, 0, OPEN_MS));
    off = 0;
    snap(&shown);

    for (;;)
    {
        int tmo = HZ / 4;
        long b;

        if (c->wake)
        {
            int w = c->wake(c->ctx);
            if (w >= 0 && w < tmo)
                tmo = w ? w : 1;
        }
        if (closing || S.pressed != H_NONE)
            tmo = MIN(tmo, HZ / 25);
        b = rb->button_get_w_tmo(tmo);

        if (c->idle && c->idle(c->ctx))
            break;

        if (b & BUTTON_TOUCHSCREEN)
        {
            struct gesture_event g;
            bool press;
            bool have = touch_edges_feed(&te, b, &g, &press);

            if (press)
            {
                closing = repeated = false;
                S.pressed = hit_at(te.x, te.y, off);
                press_tick = rep_tick = *rb->current_tick;
            }
            if (have)
                switch (g.id)
                {
                case GESTURE_DRAGSTART:
                    S.pressed = H_NONE;
                    if (touch_edges_drag_start(&te, &g) != TOUCH_EDGE_NONE)
                        break;      /* Home's or Back's: decided on release */
                    /* up, on the sheet or the dimmed screen below it (where
                     * a tap closes it too) */
                    if (g.y < g.oy && g.oy - g.y > abs(g.x - g.ox))
                    {
                        closing = true;
                        drag_base = 0;
                        motion(true);
                    }
                    break;
                case GESTURE_DRAG:
                    if (closing)
                    {
                        int o = g.y - g.oy + drag_base;
                        follow(&off, o > 0 ? 0 : o < -S.h ? -S.h : o);
                    }
                    break;
                case GESTURE_RELEASE:
                {
                    int xv, yv;
                    enum touch_edge e;

                    touch_edges_up(&te);
                    S.pressed = H_NONE;
                    e = touch_edges_release(&te, &g);
                    if (e == TOUCH_EDGE_HOME)
                    {
                        res = NP_SHEET_HOME;
                        goto done;
                    }
                    if (e == TOUCH_EDGE_BACK)
                        goto done;
                    if (closing)
                    {
                        closing = false;
                        motion(false);
                        rb->gesture_vel_get(&te.v, &xv, &yv);
                        if (off < -S.h / 4 || yv < -FLICK)
                            goto done;
                        animate(off, 0, ms_for(off, 0, OPEN_MS));
                        off = 0;
                    }
                    break;
                }
                case GESTURE_TAP:
                {
                    int id = hit_at(g.x, g.y, off);

                    touch_edges_up(&te);
                    S.pressed = H_NONE;
                    if (g.y >= off + S.h)
                        goto done;          /* a tap below the sheet */
                    if (id == H_OPEN)
                    {
                        res = NP_SHEET_OPEN_WPS;
                        goto done;
                    }
                    if (!repeated)
                        act(id);
                    break;
                }
                default:
                    break;
                }
        }
        else if (b != BUTTON_NONE)
        {
            long base = b & ~(BUTTON_REL | BUTTON_REPEAT);

#ifdef BUTTON_VOL_UP
            if (base == BUTTON_VOL_UP || base == BUTTON_VOL_DOWN)
            {
                if (!(b & BUTTON_REL))
                    volume_step(base == BUTTON_VOL_UP ? 1 : -1);
            }
            else
#endif
            if (c->back_button && base == c->back_button)
            {
                if (!(b & (BUTTON_REL | BUTTON_REPEAT)))
                    back_homed = false;
                else if (b & BUTTON_REPEAT)
                {
                    if (!back_homed)
                    {
                        back_homed = true;
                        res = NP_SHEET_HOME;
                        goto done;
                    }
                }
                else if (!back_homed)
                    goto done;
            }
#ifdef HAVE_PAD_BUTTONS
            /* a game controller: B and Menu close the sheet, Home goes home */
            else if (base == BUTTON_PAD_B || base == BUTTON_PAD_MENU ||
                     base == BUTTON_PAD_HOME)
            {
                if (!(b & (BUTTON_REL | BUTTON_REPEAT)))
                {
                    if (base == BUTTON_PAD_HOME)
                        res = NP_SHEET_HOME;
                    goto done;
                }
            }
#endif
            else if (rb->default_event_handler(b) == SYS_USB_CONNECTED)
            {
                res = NP_SHEET_USB;
                goto out;
            }
        }

        /* a volume button held down repeats */
        if ((S.pressed == H_VOLM || S.pressed == H_VOLP) &&
            TIME_AFTER(*rb->current_tick, press_tick + REPEAT_AFTER) &&
            TIME_AFTER(*rb->current_tick, rep_tick + REPEAT_EVERY))
        {
            rep_tick = *rb->current_tick;
            repeated = true;
            act(S.pressed);
        }

        {
            struct snapshot now;

            snap(&now);
            if (!snap_same(&now, &shown))
            {
                shown = now;
                render(off, !closing);
            }
        }
        continue;
done:
        if (off > -S.h)
            animate(off, -S.h, ms_for(off, -S.h, CLOSE_MS));
        break;
    }
out:
    motion(false);
    rb->touchscreen_set_mode(mode);
    rb->button_clear_queue();
    return res;
}

#endif /* HAVE_TOUCH_GESTURES */
