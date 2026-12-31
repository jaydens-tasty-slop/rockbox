/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player on-screen display. Everything is placed by the pixel: a
 * 5x7 font of its own, sprites at their real size, panels of darkened
 * picture with dithered edges, slides in whole-pixel steps.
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
#include "video.h"
#include "osd.h"
#include "osd_font.h"

/* ---- palette, RGB565 ---- */
#define RGB(r, g, b)    ((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
#define INK             RGB( 12,  10,  24)
#define PANEL           RGB( 26,  28,  56)
#define PANEL_HI        RGB( 54,  58, 110)
#define TRACK           RGB( 74,  82, 136)
#define TRACK_LO        RGB( 42,  46,  90)
#define ACCENT          RGB(255, 178,  46)
#define ACCENT_HI       RGB(255, 226, 140)
#define ACCENT_LO       RGB(208, 106,  16)
#define TEXT            RGB(246, 236, 214)
#define TEXT_LO         RGB(196, 180, 150)
#define DIM             RGB(150, 156, 200)
#define RED             RGB(255,  90,  74)
#define GREEN           RGB( 94, 224, 138)
#define BLUE            RGB( 74, 180, 255)
/* Under a panel: a quarter of the picture over this */
#define GLASS           RGB( 16,  20,  40)
#define INK_GLASS       (((INK >> 2) & 0x39e7) + GLASS)     /* INK under it */

#define TOP_H           12      /* top bar rows, then two dithered ones */
#define BOT_H           26      /* bottom panel rows, two dithered above */
#ifdef HAVE_TOUCHSCREEN
#define BTN             (LCD_DPI * 48 / 160)    /* a finger's target */
#define BTN_GAP         (LCD_DPI * 4 / 160)
/* the timeline's reach above its panel */
#define TIMELINE_PAD    (LCD_DPI * 10 / 160)
#define TOP_BAR         BTN
#else
#define TOP_BAR         TOP_H
#endif
#define VOL_W           21
#define VOL_STEPS       12
#define SLIDE_PX        3       /* per tick */
#define BARS_TICKS      (HZ * 3)
#define VOLUME_TICKS    (HZ * 3 / 2)
#define POP_TICKS       (HZ / 2)
#define HINT_TICKS      (HZ * 3 / 4)
#define TOAST_TICKS     (HZ * 3)

/* Sprites: one character per pixel, '.' clear */
struct sprite {
    uint8_t w, h;
    const char *px;
};

static const struct sprite spr_cc = { 11, 7,
    ".WWWWWWWWW."
    "WWW##WW##WW"
    "WW#WWW#WWWW"
    "WW#WWW#WWWW"
    "WW#WWW#WWWW"
    "WWW##WW##WW"
    ".WWWWWWWWW." };

static const struct sprite spr_bt = { 5, 7,
    "..B.."
    "..BB."
    "B.B.B"
    ".BBB."
    "B.B.B"
    "..BB."
    "..B.." };

static const struct sprite spr_speaker = { 8, 7,
    "...W..W."
    "..WW...W"
    "WWWW.W.W"
    "WWWW.W.W"
    "WWWW.W.W"
    "..WW...W"
    "...W..W." };

static const struct sprite spr_mute = { 8, 7,
    "...W...."
    "..WW...."
    "WWWW.W.W"
    "WWWW..W."
    "WWWW.W.W"
    "..WW...."
    "...W...." };

static const struct sprite spr_warning = { 11, 9,
    ".....A....."
    "....AAA...."
    "....A#A...."
    "...AA#AA..."
    "...AA#AA..."
    "..AAA#AAA.."
    "..AAAAAAA.."
    ".AAAA#AAAA."
    "AAAAAAAAAAA" };

struct slide {
    int16_t off, target;
    long tick;
};

static const struct canvas *canvas;
static int canvas_w, canvas_h;

static struct {
    long drawn;                 /* the tick osd_draw() last ran */
    long bars_until;
    struct slide bars;          /* 0 shown .. BOT_H hidden */
#ifdef VIDEO_KEEP_BARS
    bool bars_drawn;            /* with the last picture, in full */
#endif
    long volume_until;
    struct slide volume;
    long pop_tick;
    bool popped;
    int hint_dir;
    long hint_until;
    char hint[12];              /* how far (or fast), kept once a seek lands */
    struct slide card;
    char toast[64];
    long toast_until;
#ifdef HAVE_TOUCHSCREEN
    bool has_cc;                /* the captions button is there */
    int first, last_sel;        /* the menu's scroll, the row it followed */
    int card_x, card_y, card_w; /* the menu card's box once in place */
    int card_rows, card_n;      /* the rows shown, the items */
    int pressed;                /* the control under a finger */
#endif
} osd;

/* ---- pixels ---- */

static inline fb_data pix(unsigned colour)
{
#if LCD_PIXELFORMAT == RGB565SWAPPED
    return swap16(colour);
#else
    return colour;
#endif
}

#ifdef HAVE_LCD_PALETTE
/* A rectangle clipped and in the screen's coordinates; false if empty */
static bool to_screen(int *x, int *y, int *w, int *h)
{
    int x2 = MIN(*x + *w, canvas_w), y2 = MIN(*y + *h, canvas_h);
    *x = MAX(*x, 0);
    *y = MAX(*y, 0);
    *w = x2 - *x;
    *h = y2 - *y;
    if (*w <= 0 || *h <= 0)
        return false;
    video_to_screen(x, y, w, h);
    return true;
}

static void fill(int x, int y, int w, int h, unsigned colour)
{
    if (!to_screen(&x, &y, &w, &h))
        return;
    rb->lcd_set_foreground(pix(colour));
    rb->lcd_fillrect(x, y, w, h);
}

static void put(int x, int y, unsigned colour)
{
    fill(x, y, 1, 1, colour);
}

/* The picture as seen through the panels' dark glass */
static void shade(int x, int y, int w, int h)
{
    static fb_data row[LCD_WIDTH];
    if (!to_screen(&x, &y, &w, &h))
        return;
    for (; h > 0; h--, y++)
    {
        rb->lcd_read_row(x, y, w, row);
        for (int i = 0; i < w; i++)
            row[i] = pix(((pix(row[i]) >> 2) & 0x39e7) + GLASS);
        rb->lcd_bitmap(row, x, y, w, 1);
    }
}

static inline void shade_px(int x, int y)
{
    shade(x, y, 1, 1);
}
#else /* !HAVE_LCD_PALETTE */
static inline fb_data *at(int x, int y)
{
    return canvas->origin + x * canvas->dx + y * canvas->dy;
}

static inline bool inside(int x, int y)
{
    return (unsigned)x < (unsigned)canvas_w && (unsigned)y < (unsigned)canvas_h;
}

static void put(int x, int y, unsigned colour)
{
    if (inside(x, y))
        *at(x, y) = pix(colour);
}

/* A rectangle's part on the screen as the framebuffer has it, whichever way
 * the canvas is turned: `rows` of `cols` pixels, LCD_WIDTH apart. In that
 * order the cache takes them best. */
struct area {
    fb_data *p;
    int cols, rows;
};

static struct area area(int x, int y, int w, int h)
{
    int x1 = MIN(x + w, canvas_w) - 1, y1 = MIN(y + h, canvas_h) - 1;
    x = MAX(x, 0);
    y = MAX(y, 0);
    if (x > x1 || y > y1)
        return (struct area){ NULL, 0, 0 };
    bool upright = canvas->dx == 1 || canvas->dx == -1;
    w = x1 - x + 1;
    h = y1 - y + 1;
    return (struct area){ at(canvas->dx < 0 ? x1 : x, canvas->dy < 0 ? y1 : y),
                          upright ? w : h, upright ? h : w };
}

static void fill(int x, int y, int w, int h, unsigned colour)
{
    const fb_data pixel = pix(colour);
    struct area part = area(x, y, w, h);
    for (; part.rows > 0; part.rows--, part.p += LCD_WIDTH)
        for (int i = 0; i < part.cols; i++)
            part.p[i] = pixel;
}

#if LCD_PIXELFORMAT == RGB565SWAPPED
#define PIX2(v)     swap_odd_even32(v)
#else
#define PIX2(v)     (v)
#endif
#define GLASS2(v)   PIX2(((PIX2(v) >> 2) & 0x39e739e7u) + GLASS * 0x10001u)

/* The picture as seen through the panels' dark glass */
static inline void shade_at(fb_data *p)
{
    unsigned v = pix(*p);       /* the swap is its own inverse */
    *p = pix(((v >> 2) & 0x39e7) + GLASS);
}

/* The same, two pixels at a time: over every picture while the bars show */
static void shade_row(fb_data *p, int n)
{
    if (n > 0 && ((uintptr_t)p & 2))
    {
        shade_at(p++);
        n--;
    }
    uint32_t *two = (uint32_t *)p;
    for (; n >= 8; n -= 8, two += 4)
    {
        uint32_t v0 = two[0], v1 = two[1], v2 = two[2], v3 = two[3];
        two[0] = GLASS2(v0);
        two[1] = GLASS2(v1);
        two[2] = GLASS2(v2);
        two[3] = GLASS2(v3);
    }
    for (p = (fb_data *)two; n > 0; n--)
        shade_at(p++);
}

static void shade(int x, int y, int w, int h)
{
    struct area a = area(x, y, w, h);
    for (; a.rows > 0; a.rows--, a.p += LCD_WIDTH)
        shade_row(a.p, a.cols);
}

static inline void shade_px(int x, int y)
{
    shade_at(at(x, y));
}
#endif /* !HAVE_LCD_PALETTE */

/* A dithered edge row: every other pixel shaded next to a panel (spacing 1),
 * every fourth one further out (2) */
static void fringe(int y, int spacing)
{
    if (y < 0 || y >= canvas_h)
        return;
    for (int x = (y & 1) * spacing; x < canvas_w; x += 2 * spacing)
        shade_px(x, y);
}

/* A box with its corner pixels cut */
static void box(int x, int y, int w, int h, unsigned border, unsigned inner)
{
    fill(x + 1, y, w - 2, 1, border);
    fill(x + 1, y + h - 1, w - 2, 1, border);
    fill(x, y + 1, 1, h - 2, border);
    fill(x + w - 1, y + 1, 1, h - 2, border);
    fill(x + 1, y + 1, w - 2, h - 2, inner);
}

static unsigned sprite_colour(char letter)
{
    switch (letter)
    {
    case '#': return INK;
    case 'A': return ACCENT;
    case 'B': return BLUE;
    case 'D': return DIM;
    default:  return TEXT;
    }
}

static void sprite(int x, int y, const struct sprite *art)
{
    const char *pixel = art->px;
    for (int row = 0; row < art->h; row++)
        for (int column = 0; column < art->w; column++, pixel++)
            if (*pixel != '.')
                put(x + column, y + row, sprite_colour(*pixel));
}

#ifndef HAVE_TOUCHSCREEN
/* Like sprite(), its body ('W') and ink ('#') in other colours */
static void sprite_tint(int x, int y, const struct sprite *art, unsigned body,
                        unsigned ink)
{
    const char *pixel = art->px;
    for (int row = 0; row < art->h; row++)
        for (int column = 0; column < art->w; column++, pixel++)
            if (*pixel != '.')
                put(x + column, y + row,
                    *pixel == '#' ? ink : *pixel == 'W' ? body
                                  : sprite_colour(*pixel));
}
#endif

/* Play: rows 1, 3, 5 .. h, .. 3, 1 pixels wide (h odd) */
static void icon_play(int x, int y, int h, unsigned colour)
{
    for (int row = 0; row < h; row++)
        fill(x, y + row, 2 * MIN(row, h - 1 - row) + 1, 1, colour);
}

static void icon_pause(int x, int y, int h, unsigned colour)
{
    int bar = (h + 2) / 3;
    fill(x, y, bar, h, colour);
    fill(x + h - bar, y, bar, h, colour);
}

/* A two-pixel chevron, 5 x 7, pointing right (direction > 0) or left */
static void chevron(int x, int y, int direction, unsigned colour)
{
    for (int row = 0; row < 7; row++)
    {
        int inset = MIN(row, 6 - row);
        fill(direction > 0 ? x + inset : x + 3 - inset, y + row, 2, 1, colour);
    }
}

/* ---- text ---- */

#define ELLIPSIS_W  5

static ucschar_t fold(ucschar_t ch)
{
    if (ch >= 0xc0 && ch <= 0xff)
        return latin1_base[ch - 0xc0];
    if (ch == 0x2018 || ch == 0x2019)
        return '\'';
    if (ch == 0x201c || ch == 0x201d)
        return '"';
    if (ch == 0x2013 || ch == 0x2014)
        return '-';
    if (ch == 0xa0)
        return ' ';
    return ch;
}

/* Text drawn this many times its size (the touch cards' labels) */
static int text_scale = 1;

static void glyph_px(int x, int y, int column, int row, unsigned colour)
{
    if (text_scale == 1)
        put(x + column, y + row, colour);
    else
        fill(x + column * text_scale, y + row * text_scale, text_scale,
             text_scale, colour);
}

/* Draws ch with its top at y, or only measures it. Returns its advance.
 * Glyphs not in the font come from the UI font, made 1-bit. */
static int glyph(int x, int y, ucschar_t ch, unsigned colour, bool draw)
{
    ch = fold(ch);
    if (ch >= 32 && ch < 127)
    {
        int width = font_width[ch - 32];
        if (draw)
        {
            const uint8_t *rows = font_rows[ch - 32];
            for (int row = 0; row < 9; row++)
                for (int column = 0; column < width; column++)
                    if (rows[row] & (1 << column))
                        glyph_px(x, y, column, row, colour);
        }
        return (width + 1) * text_scale;
    }

    struct font *font = rb->font_get(FONT_UI);
    int width = rb->font_get_width(font, ch);
    if (draw)
    {
        const unsigned char *bits = rb->font_get_bits(font, ch);
        int top = y + (7 - font->ascent) * text_scale;
        for (int row = 0; row < (int)font->height; row++)
        {
            for (int column = 0; column < width; column++)
            {
                bool on;
                if (font->depth)
                {
                    int pixel = row * width + column;
                    on = ((bits[pixel >> 1] >> ((pixel & 1) * 4)) & 15) >= 8;
                }
                else
                    on = bits[(row >> 3) * width + column] & (1 << (row & 7));
                if (on)
                    glyph_px(x, top, column, row, colour);
            }
        }
    }
    return (width + 1) * text_scale;
}

/* The width of up to len bytes of string (len < 0: all of it) */
static int text_width_n(const char *string, int len)
{
    const unsigned char *next = (const unsigned char *)string;
    const unsigned char *end = len < 0 ? NULL : next + len;
    int width = 0;
    while (*next && (!end || next < end))
    {
        ucschar_t ch;
        next = rb->utf8decode(next, &ch);
        width += glyph(0, 0, ch, 0, false);
    }
    return width > 0 ? width - text_scale : 0;
}

int osd_text_width(const char *string)
{
    return text_width_n(string, -1);
}

/* Draws len bytes (len < 0: all) of string, cut short with an ellipsis to
 * fit in max_width (0: no limit). Returns the x after it. */
static int text_n(int x, int y, const char *string, int len, unsigned colour,
                  int max_width)
{
    const unsigned char *next = (const unsigned char *)string;
    const unsigned char *end = len < 0 ? NULL : next + len;
    bool cut = max_width > 0 && text_width_n(string, len) > max_width;
    int limit = x + max_width - (ELLIPSIS_W + 1) * text_scale;

    while (*next && (!end || next < end))
    {
        ucschar_t ch;
        next = rb->utf8decode(next, &ch);
        int advance = glyph(0, 0, ch, 0, false);
        if (cut && x + advance - text_scale > limit)
            break;
        x += glyph(x, y, ch, colour, true);
    }
    if (cut)
    {
        for (int i = 0; i < 3; i++)
            glyph_px(x, y, i * 2, 6, colour);
        x += (ELLIPSIS_W + 1) * text_scale;
    }
    return x;
}

static int text(int x, int y, const char *string, unsigned colour)
{
    return text_n(x, y, string, -1, colour, 0);
}

static void text_right(int right, int y, const char *string, unsigned colour)
{
    text(right - osd_text_width(string) + 1, y, string, colour);
}

/* With a one-pixel ink outline all round */
static void text_outlined(int x, int y, const char *string, int len,
                          unsigned colour)
{
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++)
            if (dx || dy)
                text_n(x + dx, y + dy, string, len, INK, 0);
    text_n(x, y, string, len, colour, 0);
}

void osd_format_time(char *buf, size_t size, uint32_t ms)
{
    const unsigned long seconds = ms / 1000, minutes = seconds / 60;

    if (minutes >= 60)
        rb->snprintf(buf, size, "%lu:%02lu:%02lu", minutes / 60, minutes % 60,
                     seconds % 60);
    else
        rb->snprintf(buf, size, "%lu:%02lu", minutes, seconds % 60);
}

/* ---- animation ---- */

/* Move slide towards target, SLIDE_PX pixels per tick since the last step */
static int slide_to(struct slide *slide, int target)
{
    long now = *rb->current_tick;
    if (target != slide->target)
    {
        slide->target = target;
        slide->tick = now - 1;
    }
    if (slide->off != target)
    {
        int pixels = MAX(now - slide->tick, 1) * SLIDE_PX;
        slide->tick = now;
        slide->off = slide->off < target ? MIN(slide->off + pixels, target)
                                         : MAX(slide->off - pixels, target);
    }
    return slide->off;
}

static inline bool sliding(const struct slide *slide)
{
    return slide->off != slide->target;
}

void osd_init(void)
{
    rb->memset(&osd, 0, sizeof(osd));
    osd.bars.off = osd.bars.target = BOT_H;
    osd.volume.off = osd.volume.target = VOL_W + 2;
#ifdef HAVE_LCD_PALETTE
    /* the bars' own colours; the rest is a mix for pictures */
    static const fb_data colors[] = {
        FB_RGBPACK(255, 178, 46), FB_RGBPACK(26, 28, 56),
        FB_RGBPACK(246, 236, 214), FB_RGBPACK(74, 82, 136),
    };
    rb->lcd_set_palette(colors, ARRAYLEN(colors));
    rb->lcd_set_dither(true);
#endif
}

void osd_show_bars(void)
{
    osd.bars_until = *rb->current_tick + BARS_TICKS;
}

void osd_toggle_bars(void)
{
    if (TIME_BEFORE(*rb->current_tick, osd.bars_until))
        osd.bars_until = *rb->current_tick;
    else
        osd_show_bars();
}

void osd_show_volume(void)
{
    osd.volume_until = *rb->current_tick + VOLUME_TICKS;
}

void osd_pop(void)
{
    osd.pop_tick = *rb->current_tick;
    osd.popped = true;
}

void osd_seek_hint(int direction)
{
    osd.hint_dir = direction;
    osd.hint_until = *rb->current_tick + HINT_TICKS;
}

void osd_toast(const char *msg)
{
    rb->strlcpy(osd.toast, msg, sizeof(osd.toast));
    osd.toast_until = *rb->current_tick + TOAST_TICKS;
}

static bool bars_wanted(const struct osd_state *state)
{
    return state->paused || state->seeking || state->scan ||
           TIME_BEFORE(*rb->current_tick, osd.bars_until);
}

/* When a pop's wipe changes next, from its start */
static long pop_step(long age)
{
    static const uint8_t steps[] = { 2, 4, 6, POP_TICKS, POP_TICKS + 2,
                                     POP_TICKS + 4, POP_TICKS + 6 };
    for (unsigned i = 0; i < ARRAYLEN(steps); i++)
        if (age < steps[i])
            return steps[i];
    return age;
}

long osd_next_change(void)
{
    /* from the last draw, not from now: woken right at a step, now's next
       step is already the one after, and the due one never drew */
    long drawn = osd.drawn, next = 0;
#define SOON(when) \
    do { \
        long when_ = (when); \
        if (!next || TIME_BEFORE(when_, next)) \
            next = when_; \
    } while (0)
    /* a slide's next step */
    if (sliding(&osd.bars))
        SOON(osd.bars.tick + 1);
    if (sliding(&osd.volume))
        SOON(osd.volume.tick + 1);
    if (sliding(&osd.card))
        SOON(osd.card.tick + 1);
    /* timeouts */
    if (TIME_BEFORE(drawn, osd.bars_until))
        SOON(osd.bars_until);
    if (TIME_BEFORE(drawn, osd.volume_until))
        SOON(osd.volume_until);
    if (TIME_BEFORE(drawn, osd.toast_until))
        SOON(osd.toast_until);
    if (osd.popped)
        SOON(osd.pop_tick + pop_step(drawn - osd.pop_tick));
    if (TIME_BEFORE(drawn, osd.hint_until))
        SOON((drawn | 7) + 1);  /* the next chevron lit */
    else if (osd.hint_dir)
        SOON(osd.hint_until);     /* gone */
#undef SOON
    return next;
}

long osd_card_next_change(void)
{
    return sliding(&osd.card) ? osd.card.tick + 1 : 0;
}

/* ---- the bars ---- */

static void draw_battery(int x, int y)
{
    int level = rb->battery_level();
    bool charging = rb->charging_state();
    unsigned colour = level >= 0 && level < 15 && !charging ? RED : TEXT;

    fill(x, y, 11, 1, colour);
    fill(x, y + 6, 11, 1, colour);
    fill(x, y + 1, 1, 5, colour);
    fill(x + 10, y + 1, 1, 5, colour);
    fill(x + 11, y + 2, 1, 3, colour);
    int segments = level < 0 ? 0 : level > 66 ? 3 : level > 33 ? 2 :
                   level >= 10 ? 1 : 0;
    if (charging)   /* the segments fill up, one a half second */
        segments = (*rb->current_tick / (HZ / 2)) % 4;
    for (int i = 0; i < segments; i++)
        fill(x + 2 + i * 3, y + 2, 2, 3, charging ? GREEN : colour);
}

#ifdef HAVE_TOUCHSCREEN
/* The timeline stops short of the glass's edge strips (on a turned video it
 * lies along the left edge, its ends in the top and bottom ones) */
static int timeline_inset(void)
{
#ifdef HAVE_TOUCH_GESTURES
    if (video_turned())
        return rb->transition_edge_zone();
#endif
    return 0;
}

struct rect {
    int x, y, w, h;
};

/* Where a control is, in the canvas (the top bar and the timeline at
 * their places with the bars in) */
static struct rect control_rect(enum osd_ctl control)
{
    const int centre_x = (canvas_w - BTN) / 2, centre_y = (canvas_h - BTN) / 2;

    switch (control)
    {
    case OSD_CTL_BACK:
        return (struct rect){ 0, 0, BTN, BTN };
    case OSD_CTL_MENU:
        return (struct rect){ canvas_w - BTN, 0, BTN, BTN };
    case OSD_CTL_CAPTIONS:
        return (struct rect){ canvas_w - 2 * BTN, 0, BTN, BTN };
    case OSD_CTL_PLAY:
        return (struct rect){ centre_x, centre_y, BTN, BTN };
    case OSD_CTL_REW:
        return (struct rect){ centre_x - BTN - BTN_GAP, centre_y, BTN, BTN };
    case OSD_CTL_FWD:
        return (struct rect){ centre_x + BTN + BTN_GAP, centre_y, BTN, BTN };
    default:
        return (struct rect){ timeline_inset(),
                              canvas_h - BOT_H - TIMELINE_PAD,
                              canvas_w - 2 * timeline_inset(),
                              BOT_H + TIMELINE_PAD };
    }
}

static bool control_shown(enum osd_ctl control)
{
    return osd.bars.target == 0 && (control != OSD_CTL_CAPTIONS || osd.has_cc);
}

/* The canvas's pixel for a screen's */
void osd_to_canvas(int x, int y, int *canvas_x, int *canvas_y)
{
    const struct canvas *now = video_canvas();

    if (now->dx == 1)
    {
        *canvas_x = x;
        *canvas_y = y;
    }
    else if (now->dy == -1)
    {
        *canvas_x = y;
        *canvas_y = LCD_WIDTH - 1 - x;
    }
    else
    {
        *canvas_x = LCD_HEIGHT - 1 - y;
        *canvas_y = x;
    }
}

enum osd_ctl osd_hit(int x, int y)
{
    const struct canvas *now = video_canvas();
    int canvas_x, canvas_y;

    canvas_w = now->w;
    canvas_h = now->h;
    osd_to_canvas(x, y, &canvas_x, &canvas_y);
    for (int i = OSD_CTL_BACK; i <= OSD_CTL_TIMELINE; i++)
    {
        struct rect rect = control_rect(i);
        if (control_shown(i) &&
            canvas_x >= rect.x && canvas_x < rect.x + rect.w &&
            canvas_y >= rect.y && canvas_y < rect.y + rect.h)
            return i;
    }
    return OSD_CTL_NONE;
}

int osd_timeline_at(int x, int y)
{
    const struct canvas *now = video_canvas();
    int canvas_x, canvas_y;

    osd_to_canvas(x, y, &canvas_x, &canvas_y);
    int left = 5 + timeline_inset(), width = now->w - 10 - 2 * timeline_inset();
    return MAX(0, MIN(1000, (canvas_x - left) * 1000 / width));
}

void osd_press(enum osd_ctl control)
{
    osd.pressed = control;
}

/* A control's button, dy down from its place: a box in the panels' style, lit
 * while pressed. Returns the box. */
static struct rect button(enum osd_ctl control, int dy)
{
    struct rect box_at = control_rect(control);
    const bool lit = osd.pressed == (int)control;

    box_at.y += dy;
    box_at.x += 2;
    box_at.y += 2;
    box_at.w -= 4;
    box_at.h -= 4;
    box(box_at.x, box_at.y, box_at.w, box_at.h, INK, lit ? ACCENT : INK_GLASS);
    if (!lit)
    {
        fill(box_at.x + 1, box_at.y + 1, 1, box_at.h - 2, PANEL_HI);
        fill(box_at.x + box_at.w - 2, box_at.y + 1, 1, box_at.h - 2, INK);
    }
    return box_at;
}

/* What is drawn on a control's button */
static unsigned button_ink(enum osd_ctl control)
{
    return osd.pressed == (int)control ? INK : TEXT;
}

static void icon_back(int centre_x, int centre_y, unsigned colour)
{
    for (int step = 0; step <= 7; step++)
    {
        fill(centre_x - 9 + step, centre_y - step, 3, 1, colour);
        fill(centre_x - 9 + step, centre_y + step, 3, 1, colour);
    }
    fill(centre_x - 9, centre_y - 1, 19, 3, colour);
}

static void icon_menu(int centre_x, int centre_y, unsigned colour)
{
    for (int i = -1; i <= 1; i++)
        fill(centre_x - 9, centre_y + i * 7 - 1, 18, 3, colour);
}

/* Two chevrons side by side, pointing right (direction > 0) or left */
static void icon_skip(int centre_x, int centre_y, int direction,
                      unsigned colour)
{
    for (int which = 0; which < 2; which++)
        for (int row = -8; row <= 8; row++)
        {
            int from_middle = row < 0 ? -row : row;
            fill(centre_x - 10 + which * 9 +
                 (direction > 0 ? 8 - from_middle : from_middle),
                 centre_y + row, 3, 1, colour);
        }
}

/* A sprite at twice its size */
static void sprite_2x(int x, int y, const struct sprite *art, unsigned body,
                      unsigned ink)
{
    const char *pixel = art->px;
    for (int row = 0; row < art->h; row++)
        for (int column = 0; column < art->w; column++, pixel++)
            if (*pixel != '.')
                fill(x + 2 * column, y + 2 * row, 2, 2,
                     *pixel == '#' ? ink : body);
}

/* The captions' button: dim while they are off */
static void draw_captions_button(int dy, bool on)
{
    const struct rect at = button(OSD_CTL_CAPTIONS, dy);
    const bool lit = osd.pressed == OSD_CTL_CAPTIONS;
    unsigned body = on ? TEXT : TRACK, ink = on ? INK : PANEL;

    if (lit)
    {
        body = INK;
        ink = ACCENT;
    }
    sprite_2x(at.x + (at.w - 22) / 2, at.y + (at.h - 14) / 2, &spr_cc, body,
              ink);
}

/* The top bar's, dy down from their places */
static void draw_top_buttons(const struct osd_state *state, int dy)
{
    struct rect at = button(OSD_CTL_BACK, dy);
    icon_back(at.x + at.w / 2, at.y + at.h / 2, button_ink(OSD_CTL_BACK));
    at = button(OSD_CTL_MENU, dy);
    icon_menu(at.x + at.w / 2, at.y + at.h / 2, button_ink(OSD_CTL_MENU));
    if (state->captions)
        draw_captions_button(dy, state->captions > 1);
}

/* The three in the middle of the picture */
static void draw_play_buttons(bool paused)
{
    struct rect at = button(OSD_CTL_REW, 0);
    icon_skip(at.x + at.w / 2, at.y + at.h / 2, -1, button_ink(OSD_CTL_REW));
    at = button(OSD_CTL_FWD, 0);
    icon_skip(at.x + at.w / 2, at.y + at.h / 2, 1, button_ink(OSD_CTL_FWD));
    at = button(OSD_CTL_PLAY, 0);
    if (paused)
        icon_play(at.x + (at.w - 19) / 2 + 3, at.y + (at.h - 19) / 2, 19,
                  button_ink(OSD_CTL_PLAY));
    else
        icon_pause(at.x + (at.w - 19) / 2, at.y + (at.h - 19) / 2, 19,
                   button_ink(OSD_CTL_PLAY));
}
#endif /* HAVE_TOUCHSCREEN */

/* Outside the bars, on the picture */
static void draw_top_edge(int y)
{
    fringe(y + TOP_BAR, 1);
    fringe(y + TOP_BAR + 1, 2);
}

static void draw_bottom_edge(int y)
{
    fringe(y - 1, 1);
    fringe(y - 2, 2);
}

/* How far the top bar is out when the bottom one is out by `out` rows */
static int bars_top_off(int out)
{
    return out * (TOP_BAR + 2) / BOT_H;
}

static void draw_top(const struct osd_state *state, int y)
{
    shade(0, y, canvas_w, TOP_BAR);
    fill(0, y + TOP_BAR - 1, canvas_w, 1, PANEL_HI);
    draw_top_edge(y);
#ifdef HAVE_TOUCHSCREEN
    osd.has_cc = state->captions != 0;
    draw_top_buttons(state, y);
    int right = canvas_w - BTN * (state->captions ? 2 : 1) - 4;
    text_n(BTN + 2, y + (TOP_BAR - 7) / 2, state->title, -1, TEXT,
           right - (BTN + 2));
#else
    fill(0, y + 2, 2, 7, ACCENT);

    int right = canvas_w - 4;
    draw_battery(right - 11, y + 2);
    right -= 16;
    if (state->bluetooth)
    {
        sprite(right - 4, y + 2, &spr_bt);
        right -= 9;
    }
    text_n(4, y + 2, state->title, -1, TEXT, right - 4);
#endif
}

/* Ticks along the bar: chapters, else every so many minutes */
static void draw_ticks(const struct osd_state *state, int left, int width,
                       int y)
{
    if (!state->duration)
        return;
    if (state->nchapters > 1)
    {
        for (int i = 1; i < state->nchapters; i++)
        {
            int x = left + (int)((uint64_t)width * state->chapters[i] /
                                 state->duration);
            fill(x, y - 1, 1, 2, TEXT);
            fill(x, y + 2, 1, 4, INK);     /* a gap in the bar */
        }
        return;
    }
    static const uint16_t minutes[] = { 1, 2, 5, 10, 15, 30, 60 };
    uint32_t step = 0;
    for (unsigned i = 0; i < ARRAYLEN(minutes); i++)
    {
        step = minutes[i] * 60000u;
        if ((uint64_t)width * step / state->duration >= 8)
            break;
    }
    for (uint32_t ms = step; ms < state->duration; ms += step)
    {
        int x = (int)((uint64_t)width * ms / state->duration);
        if (x < width - 3)
            put(left + x, y, DIM);
    }
}

static int bar_x(const struct osd_state *state, uint32_t ms, int left,
                 int width)
{
    if (!state->duration)
        return left;
    return left + (int)((uint64_t)width * MIN(ms, state->duration) /
                        state->duration);
}

/* The bar's fill, rows y .. y + 3 */
static void bar_fill(int x, int width, int y, bool done)
{
    if (width <= 0)
        return;
    if (done)
    {
        fill(x, y, width, 1, ACCENT_HI);
        fill(x, y + 1, width, 2, ACCENT);
        fill(x, y + 3, width, 1, ACCENT_LO);
    }
    else
    {
        fill(x, y, width, 1, TRACK_LO);
        fill(x, y + 1, width, 3, TRACK);
    }
}

/* Between the playing point and a seek's target: stripes */
static void bar_hatch(int x, int width, int y)
{
    for (int row = 0; row < 4; row++)
        for (int column = 0; column < width; column++)
            put(x + column, y + row,
                ((x + column + row) & 3) < 2 ? ACCENT_LO : TRACK_LO);
}

static void playhead(int x, int y, bool target)
{
    unsigned body = target ? ACCENT : TEXT, side = target ? ACCENT_LO : TEXT_LO;
    box(x - 3, y, 7, 10, INK, body);
    fill(x + 2, y + 1, 1, 8, side);
    fill(x - 2, y + 8, 5, 1, side);
}

/* The timeline with its ticks and playhead, in the panel at y */
static void draw_timeline(const struct osd_state *state, int left, int width,
                          int y, int head_x)
{
    const int pos_x = bar_x(state, state->pos, left, width);
    const int end = left + width;

    box(left - 1, y + 5, width + 2, 6, INK, INK);
    if (state->seeking && head_x != pos_x)
    {
        const int from = MIN(head_x, pos_x), to = MAX(head_x, pos_x);
        bar_fill(left, from - left, y + 6, true);
        bar_hatch(from, to - from, y + 6);
        bar_fill(to, end - to, y + 6, false);
    }
    else
    {
        bar_fill(left, head_x - left, y + 6, true);
        bar_fill(head_x, end - head_x, y + 6, false);
    }
    draw_ticks(state, left, width, y + 3);
    if (state->duration)
        playhead(head_x, y + 3, state->seeking);
}

/* The row under the timeline: what plays, the time, what is left of it */
static void draw_times(const struct osd_state *state, int left, int width,
                       int y, uint32_t head)
{
    char time[16];
    int right = left + width - 1;

    if (state->paused)
        icon_pause(left, y, 7, TEXT);
    else if (state->scan)
        chevron(left + (state->scan < 0), y, state->scan, ACCENT);
    else
        icon_play(left, y, 7, TEXT);
    osd_format_time(time, sizeof(time), head);
    text(left + 10, y, time, state->seeking ? ACCENT : TEXT);

    if (state->duration)
    {
        time[0] = '-';
        osd_format_time(time + 1, sizeof(time) - 1,
                        state->duration - MIN(head, state->duration));
        text_right(right, y, time, DIM);
        right -= osd_text_width(time) + 5;
    }
#ifdef HAVE_TOUCHSCREEN
    /* the captions are a button in the top bar; the battery and the sound's
       way stand here */
    draw_battery((canvas_w - 12) / 2 + 4, y);
    if (state->bluetooth)
        sprite((canvas_w - 12) / 2 - 8, y, &spr_bt);
#else
    if (state->captions)
        sprite_tint(right - 10, y, &spr_cc, state->captions > 1 ? TEXT : TRACK,
                    state->captions > 1 ? INK : PANEL);
#endif
}

/* A seek's target above the panel at y, pointing at head_x */
static void draw_seek_target(uint32_t ms, int head_x, int y)
{
    char time[16];

    osd_format_time(time, sizeof(time), ms);
    const int width = osd_text_width(time) + 6;
    const int x = MIN(MAX(head_x - width / 2, 1), canvas_w - 1 - width);
    const int top = y - 14;
    box(x, top, width, 11, INK, ACCENT);
    text(x + 3, top + 2, time, INK);
    /* its pointer */
    fill(head_x - 2, top + 10, 5, 1, ACCENT);
    fill(head_x - 1, top + 11, 3, 1, ACCENT);
    put(head_x - 3, top + 10, INK);
    put(head_x + 3, top + 10, INK);
    put(head_x - 2, top + 11, INK);
    put(head_x + 2, top + 11, INK);
    put(head_x - 1, top + 12, INK);
    put(head_x, top + 12, ACCENT);
    put(head_x + 1, top + 12, INK);
    put(head_x, top + 13, INK);
}

static void draw_bottom(const struct osd_state *state, int y)
{
    int left = 5, width = canvas_w - 10;
#ifdef HAVE_TOUCHSCREEN
    left += timeline_inset();
    width -= 2 * timeline_inset();
#endif
    const uint32_t head = state->seeking ? state->seek_ms : state->pos;
    const int head_x = bar_x(state, head, left, width);

    draw_bottom_edge(y);
    shade(0, y, canvas_w, BOT_H);
    fill(0, y, canvas_w, 1, PANEL_HI);
    draw_timeline(state, left, width, y, head_x);
    draw_times(state, left, width, y + 15, head);
    if (state->seeking && state->duration)
        draw_seek_target(state->seek_ms, head_x, y);
}

/* ---- the rest ---- */

static void draw_volume(int off)
{
    int vol = rb->global_status->volume;
    int min = rb->sound_min(SOUND_VOLUME), max = rb->sound_max(SOUND_VOLUME);
    int steps_lit = max > min ? (VOL_STEPS * (vol - min) + (max - min) / 2) /
                                (max - min) : 0;
    int height = 14 + VOL_STEPS * 4 + 12;
    int x = canvas_w - VOL_W - 3 + off, y = (canvas_h - height) / 2;
    char text_db[8];

    box(x, y, VOL_W, height, INK, PANEL);
    fill(x + 1, y + 1, VOL_W - 2, 1, PANEL_HI);
    sprite(x + 5, y + 4, vol <= min ? &spr_mute : &spr_speaker);
    for (int i = 0; i < VOL_STEPS; i++)
    {
        int step_y = y + 14 + (VOL_STEPS - 1 - i) * 4;
        bool on = i < steps_lit;
        fill(x + 4, step_y, VOL_W - 8, 3, on ? ACCENT : TRACK_LO);
        if (on)
            fill(x + 4, step_y, VOL_W - 8, 1, ACCENT_HI);
    }
    rb->snprintf(text_db, sizeof(text_db), "%d",
                 rb->sound_val2phys(SOUND_VOLUME, vol) / 10);
    text(x + (VOL_W - osd_text_width(text_db)) / 2, y + height - 10, text_db,
         TEXT);
}

/* Play or pause, big, in a box that opens and closes as a wipe */
static void draw_pop(const struct osd_state *state)
{
    long age = *rb->current_tick - osd.pop_tick;
    static const uint8_t open[] = { 5, 15, 25 };
    int full = 25, height;

    if (age >= POP_TICKS + 6)
    {
        osd.popped = false;
        return;
    }
    if (age < 6)
        height = open[age / 2];
    else if (age < POP_TICKS)
        height = full;
    else
        height = open[2 - (age - POP_TICKS) / 2];
    int x = (canvas_w - full) / 2, y = (canvas_h - height) / 2;
    shade(x + 1, y + 1, full - 2, height - 2);
    box(x, y, full, height, INK, INK);
    shade(x + 2, y + 1, full - 4, height - 2);
    fill(x + 1, y + 1, 1, height - 2, PANEL_HI);
    if (height == full)
    {
        if (state->paused)
            icon_pause(x + 7, y + 7, 11, TEXT);
        else
            icon_play(x + 8, y + 7, 11, TEXT);
    }
}

/* How far a seek goes or how fast a scan; what it was, once it is over */
static void describe_hint(const struct osd_state *state)
{
    if (state->scan)
        rb->snprintf(osd.hint, sizeof(osd.hint), "x%d",
                     state->scan < 0 ? -state->scan : state->scan);
    else if (state->seeking)
    {
        int32_t distance = state->seek_ms - state->seek_from;
        distance = (distance + (distance < 0 ? -500 : 500)) / 1000;
        rb->snprintf(osd.hint, sizeof(osd.hint), "%c%ld s",
                     distance < 0 ? '-' : '+',
                     (long)(distance < 0 ? -distance : distance));
    }
}

/* Three outlined chevrons, one lit after the other */
static void draw_chevrons(int x, int y, int direction)
{
    const int lit = (*rb->current_tick / 8) % 3;

    for (int i = 0; i < 3; i++, x += 6)
    {
        const int order = direction > 0 ? i : 2 - i;
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++)
                chevron(x + dx, y + dy, direction, INK);
        chevron(x, y, direction, order == lit ? ACCENT : TEXT);
    }
}

/* Chevrons at the side seeked to, and how far (or how fast) */
static void draw_hint(const struct osd_state *state)
{
    int centre_x = osd.hint_dir > 0 ? canvas_w * 3 / 4 : canvas_w / 4;
    int text_y = canvas_h / 2 - 1;

    describe_hint(state);
#ifdef HAVE_TOUCHSCREEN
    /* the buttons are in the way: only the distance, under them */
    if (osd.bars.target == 0)
    {
        centre_x = canvas_w / 2;
        text_y = (canvas_h + BTN) / 2 + 4;
    }
    else
#endif
        draw_chevrons(centre_x - 9, text_y - 11, osd.hint_dir);
    text_outlined(centre_x - osd_text_width(osd.hint) / 2, text_y, osd.hint,
                  -1, TEXT);
}

/* Word wrap string into up to max_lines lines of at most max_width pixels:
 * where each starts and its length. Returns how many. */
static int wrap(const char *string, int max_width, const char **lines,
                int *lens, int max_lines)
{
    int count = 0;

    while (*string && count < max_lines)
    {
        const char *end = string, *word = string;
        while (*word && *word != '\n')
        {
            const char *word_end = word;
            while (*word_end && *word_end != ' ' && *word_end != '\n')
                word_end++;
            if (end > string &&
                text_width_n(string, word_end - string) > max_width)
                break;
            end = word_end;
            word = word_end;
            while (*word == ' ')
                word++;
        }
        lines[count] = string;
        lens[count++] = end - string;
        string = end;
        while (*string == ' ')
            string++;
        if (*string == '\n')
            string++;
    }
    return count;
}

/* A note at the top, with an accent stripe */
static void draw_toast(int y)
{
    int width = MIN(osd_text_width(osd.toast) + 10, canvas_w - 8);
    int x = (canvas_w - width) / 2;

    box(x, y, width, 13, INK, PANEL);
    fill(x + 1, y + 1, 2, 11, ACCENT);
    text_n(x + 6, y + 3, osd.toast, -1, TEXT, width - 9);
}

/* Up to 4 lines centred, their bottom at y */
static void draw_caption(const char *cue, int y)
{
    const char *lines[4];
    int lens[4], own_lines = 1;
    const int max_width = canvas_w - 8;
    int count = wrap(cue, max_width, lines, lens, 4);
    char flow[160];

    /* the cue's own lines too long: flowed as one, but for dialogue
       ("- ...") lines, rather than leave a word alone on a line */
    for (const char *next = cue; *next; next++)
        own_lines += *next == '\n';
    if (count > own_lines && rb->strlen(cue) < sizeof(flow))
    {
        for (int i = 0; ; i++)
        {
            flow[i] = cue[i] == '\n' && cue[i + 1] != '-' ? ' ' : cue[i];
            if (!cue[i])
                break;
        }
        count = wrap(flow, max_width, lines, lens, 4);
    }

    for (int i = 0; i < count; i++)
    {
        const int width = MIN(text_width_n(lines[i], lens[i]), max_width);
        text_outlined((canvas_w - width) / 2, y - (count - i) * 10 + 1,
                      lines[i], lens[i], TEXT);
    }
}

/* The canvas as the video lies now */
static void take_canvas(void)
{
    canvas = video_canvas();
    canvas_w = canvas->w;
    canvas_h = canvas->h;
}

/* The bars and the buttons, slid out by `out` rows (BOT_H: hidden).
 * keep_bars: they are on the screen already, but for their edges, which lie
 * on the picture. */
static void draw_bars(const struct osd_state *state, int out, bool keep_bars)
{
    if (keep_bars)
    {
        draw_top_edge(0);
        draw_bottom_edge(canvas_h - BOT_H);
    }
    else
    {
        draw_top(state, -bars_top_off(out));
        draw_bottom(state, canvas_h - BOT_H + out);
    }
#ifdef HAVE_TOUCHSCREEN
    if (out == 0)
        draw_play_buttons(state->paused);
#endif
}

/* The seek's hint and the play or pause pop, while they last */
static bool draw_hint_and_pop(const struct osd_state *state)
{
    if (osd.hint_dir && !TIME_BEFORE(*rb->current_tick, osd.hint_until) &&
        !state->scan)
        osd.hint_dir = 0;
#ifdef HAVE_TOUCHSCREEN
    /* the play button shows it */
    if (osd.popped && osd.bars.target == 0)
        osd.popped = false;
#endif
    const bool drew = osd.hint_dir || osd.popped;
    if (osd.hint_dir)
        draw_hint(state);
    if (osd.popped)
        draw_pop(state);
    return drew;
}

bool osd_draw(const struct osd_state *state, bool keep_bars)
{
    bool drew = false;

    take_canvas();
    osd.drawn = *rb->current_tick;

    const int bars_out = slide_to(&osd.bars, keep_bars || bars_wanted(state) ?
                                             0 : BOT_H);
    int caption_y = canvas_h - 3;
#ifdef VIDEO_KEEP_BARS
    osd.bars_drawn = bars_out == 0 && !keep_bars;
#endif
    if (bars_out < BOT_H)
    {
        draw_bars(state, bars_out, keep_bars);
        caption_y -= BOT_H - bars_out;
        drew = true;
    }
    /* the cue on screen belongs to where a seek leaves */
    if (state->caption && *state->caption && !state->seeking)
    {
        draw_caption(state->caption, caption_y);
        drew = true;
    }
    if (TIME_BEFORE(*rb->current_tick, osd.toast_until))
    {
        draw_toast(TOP_BAR + 4 - bars_top_off(bars_out));
        drew = true;
    }
    if (draw_hint_and_pop(state))
        drew = true;
    const bool volume = TIME_BEFORE(*rb->current_tick, osd.volume_until);
    const int volume_out = slide_to(&osd.volume, volume ? 0 : VOL_W + 3);
    if (volume_out < VOL_W + 3)
    {
        draw_volume(volume_out);
        drew = true;
    }
    return drew;
}

#ifdef VIDEO_KEEP_BARS
bool osd_keep_bars(const struct osd_state *state, int *top, int *bottom)
{
    *top = TOP_BAR;
    *bottom = BOT_H;
    return osd.bars_drawn && bars_wanted(state) && !osd.pressed &&
           !state->paused && !state->seeking && !state->scan;
}
#endif

/* ---- cards ---- */

#ifdef HAVE_TOUCHSCREEN
#define ITEM_H      (LCD_DPI * 40 / 160)    /* a row for a finger */
#define LABEL_SCALE 2
#define MENU_W      260
#define HEAD_H      26      /* a "<" and the title: a tap there closes */
#else
#define ITEM_H      11
#define LABEL_SCALE 1
#define MENU_W      140
#define HEAD_H      15
#endif
#define PARA_GAP    4       /* between a message's paragraphs */
#define CARD_RISE   24      /* it slides up this far into place */

void osd_card_open(void)
{
    osd.card.off = osd.card.target = CARD_RISE;
    osd.card.tick = *rb->current_tick;
#ifdef HAVE_TOUCHSCREEN
    osd.last_sel = -1;
#endif
}

/* The menu's first row shown. By touch the rows scroll apart from the
 * selection, which they follow only when it moves. */
static int card_first(int count, int rows, int selected)
{
#ifdef HAVE_TOUCHSCREEN
    if (selected != osd.last_sel)
    {
        if (osd.last_sel < 0)
            osd.first = selected - rows / 2;
        else if (selected < osd.first)
            osd.first = selected;
        else if (selected >= osd.first + rows)
            osd.first = selected - rows + 1;
        osd.last_sel = selected;
    }
    osd.first = MIN(MAX(osd.first, 0), count - rows);
    return osd.first;
#else
    return MIN(MAX(selected - rows / 2, 0), count - rows);
#endif
}

/* The dimmed picture and an empty card for rows of content; returns its
 * top left in *x, *y */
static void card(const char *title, int w, int h, int *x, int *y)
{
    take_canvas();
#ifdef VIDEO_KEEP_BARS
    osd.bars_drawn = false;
#endif
    shade(0, 0, canvas_w, canvas_h);
    *x = (canvas_w - w) / 2;
    *y = (canvas_h - h) / 2 + slide_to(&osd.card, 0);
    box(*x, *y, w, h, INK, PANEL);
    fill(*x + 1, *y + 1, w - 2, 1, PANEL_HI);
#ifdef HAVE_TOUCHSCREEN
    /* the way out in sight, as the theme's Back */
    for (int row = 0; row < 13; row++)
        fill(*x + 14 - MIN(row, 12 - row), *y + 6 + row, 3, 1, ACCENT);
    text_scale = LABEL_SCALE;
    text_n(*x + 22, *y + (HEAD_H - 7 * text_scale) / 2, title, -1, ACCENT,
           w - 28);
    text_scale = 1;
#else
    text_n(*x + 6, *y + 4, title, -1, ACCENT, w - 12);
#endif
    fill(*x + 4, *y + HEAD_H - 2, w - 8, 1, PANEL_HI);
}

/* How many rows of count a card has room for */
static int card_rows(int count)
{
    return MIN(count, (video_canvas()->h - 8 - HEAD_H - 3) / ITEM_H);
}

/* An item's value, up to right, between arrows if it can be changed. Returns
 * where the label has to end. */
static int draw_item_value(const struct osd_item *item, int right, int y,
                           bool selected)
{
    const unsigned colour = selected ? INK : DIM;
#ifdef HAVE_TOUCHSCREEN
    const bool arrows = item->adjust;       /* tapped either side */
#else
    const bool arrows = selected && item->adjust;
#endif

    if (arrows)
    {
        chevron(right - 4, y, 1, colour);
        right -= 8;
    }
    text_right(right, y, item->value, colour);
    right -= osd_text_width(item->value) + 2;
    if (arrows)
    {
        chevron(right - 4, y, -1, colour);
        right -= 8;
    }
    return right - 4;
}

/* A menu's row in a card at x of that width */
static void draw_item(const struct osd_item *item, int x, int y, int width,
                      bool selected)
{
    int right = x + width - 6;

    if (selected)
    {
        box(x + 2, y, width - 4, ITEM_H, ACCENT, ACCENT);
        fill(x + 3, y, width - 6, 1, ACCENT_HI);
        fill(x + 3, y + ITEM_H - 1, width - 6, 1, ACCENT_LO);
    }
    if (item->value)
        right = draw_item_value(item, right, y + (ITEM_H - 7) / 2, selected);
    text_scale = LABEL_SCALE;
    text_n(x + 6, y + (ITEM_H - 7 * text_scale) / 2, item->label, -1,
           selected ? INK : TEXT, right - x - 6);
    text_scale = 1;
}

void osd_draw_menu(const char *title, const struct osd_item *items, int count,
                   int selected)
{
    const int width = MIN(video_canvas()->w - 12, MENU_W);
    const int rows = card_rows(count);
    const int first = card_first(count, rows, selected);
    const int height = HEAD_H + rows * ITEM_H + 3;
    int x, y;

    card(title, width, height, &x, &y);
#ifdef HAVE_TOUCHSCREEN
    osd.card_x = x;
    osd.card_y = (canvas_h - height) / 2;
    osd.card_w = width;
    osd.card_rows = rows;
    osd.card_n = count;
#endif
    for (int i = 0; i < rows; i++)
        draw_item(&items[first + i], x, y + HEAD_H + i * ITEM_H, width,
                  first + i == selected);
    /* more above or below */
    if (first > 0)
        icon_play(x + width - 9, y + 5, 3, DIM);
    if (first + rows < count)
        icon_play(x + width - 9, y + HEAD_H + rows * ITEM_H, 3, DIM);
}

void osd_draw_info(const char *title, const struct osd_item *items, int count)
{
    const int width = MIN(video_canvas()->w - 8, 150);
    const int rows = card_rows(count);
    int label_w = 0, x, y;

    for (int i = 0; i < rows; i++)
        label_w = MAX(label_w, osd_text_width(items[i].label));
    card(title, width, HEAD_H + rows * ITEM_H + 3, &x, &y);
    for (int i = 0; i < rows; i++)
    {
        const int row_y = y + HEAD_H + i * ITEM_H + 1;
        text(x + 6, row_y, items[i].label, DIM);
        if (items[i].value)
            text_n(x + 6 + label_w + 7, row_y, items[i].value, -1, TEXT,
                   width - 12 - label_w - 7);
    }
}

/* A message's line; a paragraph's first has its "Label:" dimmed */
static void draw_message_line(const char *line, int len, int x, int y,
                              int max_width, bool first)
{
    const char *colon = first ? (rb->memchr)(line, ':', len) : NULL;
    const int label = colon ? colon + 1 - line : 0;
    int text_x = x;

    if (label)
        text_x = text_n(x, y, line, label, DIM, max_width);
    text_n(text_x, y, line + label, len - label, TEXT,
           max_width - (text_x - x));
}

void osd_draw_message(const char *title, const char *msg)
{
    const int width = MIN(video_canvas()->w - 12, 140), max_width = width - 12;
    const char *lines[8];
    int lens[8];
    const int count = wrap(msg, max_width, lines, lens, 8);
    int gaps = 0, x, y;

    for (int i = 1; i < count; i++)
        gaps += lines[i][-1] == '\n';
    const int height = HEAD_H + 14 + count * 10 + gaps * PARA_GAP + 14;
    osd.card.off = osd.card.target = 0;     /* drawn once: no slide */
    card(title, width, height, &x, &y);
    sprite(x + (width - spr_warning.w) / 2, y + HEAD_H + 1, &spr_warning);
    int line_y = y + HEAD_H + 14;
    for (int i = 0; i < count; i++, line_y += 10)
    {
        const bool first = i == 0 || lines[i][-1] == '\n';
        if (first && i > 0)
            line_y += PARA_GAP;
        draw_message_line(lines[i], lens[i], x + 6, line_y, max_width, first);
    }
    const char *hint = "Press any key";
    text(x + (width - osd_text_width(hint)) / 2, y + height - 12, hint, DIM);
}

#ifdef HAVE_TOUCHSCREEN
int osd_card_hit(int x, int y, bool *left)
{
    int canvas_x, canvas_y;

    osd_to_canvas(x, y, &canvas_x, &canvas_y);
    if (canvas_x < osd.card_x || canvas_x >= osd.card_x + osd.card_w ||
        canvas_y < osd.card_y ||
        canvas_y >= osd.card_y + HEAD_H + osd.card_rows * ITEM_H + 3)
        return OSD_CARD_OUTSIDE;
    if (canvas_y < osd.card_y + HEAD_H)
        return OSD_CARD_OUTSIDE;        /* the head, its "<" */
    int row = (canvas_y - osd.card_y - HEAD_H) / ITEM_H;
    if (row >= osd.card_rows)
        return -1;
    *left = canvas_x < osd.card_x + osd.card_w / 4;
    return osd.first + row;
}

int osd_card_first(void)
{
    return osd.first;
}

void osd_card_scroll(int first)
{
    osd.first = MIN(MAX(first, 0), MAX(osd.card_n - osd.card_rows, 0));
}

int osd_card_row_h(void)
{
    return ITEM_H;
}
#endif
