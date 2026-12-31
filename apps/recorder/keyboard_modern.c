/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 by the Rockbox contributors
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

/* The modern on-screen keyboard: a phone's rows of keys below the text, in
 * the theme's colours. By touch a key is typed as it is let go, or as the
 * next finger lands (two thumbs), and shows above the finger meanwhile; held,
 * a letter offers its accents, Delete repeats, and the space bar dragged
 * moves the caret. With buttons a cursor moves over the same keys.
 *
 * The layouts are constants and the state is on the caller's stack: nothing
 * here takes RAM while no text is edited. An input method with candidates
 * (Chinese) has its place in the digits' row, and every key's character
 * passes through type_char(). */

#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include "system.h"
#include "kernel.h"
#include "action.h"
#include "backlight.h"
#include "bidi.h"
#include "font.h"
#include "lang.h"
#include "misc.h"
#include "rbunicode.h"
#include "screens.h"
#include "settings.h"
#include "string-extra.h"
#include "tick.h"
#include "viewport.h"
#include "keyboard_internal.h"
#ifdef HAVE_DEVLOG
#include "devlog.h"
#endif
#ifdef HAVE_SKIN_FX
#include "rounded.h"
#endif
#ifdef HAVE_TOUCHSCREEN
#include "touchscreen.h"
#endif
#ifdef HAVE_TOUCH_GESTURES
#include "transition.h"
#endif

#define ROWS        5
#define MAX_KEYS    14          /* in a row */
#define PAGE_KEYS   37          /* a page of symbols: rows of 10, 10, 10, 7 */

/* A small screen has no room for touch: thin gaps, no Cancel key */
#define SMALL       (LCD_WIDTH < 200)
#define GAP         (SMALL ? 1 : 2)
#define RADIUS      (SMALL ? 2 : 6)
#define HEADER_H    (SMALL ? 20 : 54)

/* What a key does, where that is not its character (private use area) */
enum {
    K_NONE = 0,
    K_SHIFT = 0xE000,
    K_PAGE,                     /* the next page of symbols */
    K_BACKSPACE,
    K_SYMBOLS,                  /* letters <-> symbols */
    K_LANGUAGE,                 /* the other layout; held, all of them */
    K_DONE,
    K_CANCEL,                   /* touch only, beside the text */
    K_TEXT,                     /* the text itself */
    K_LAYOUT,                   /* + enum kbd_layout_id: that layout */
};

enum layer { LETTERS, SYMBOLS, LAYOUTS };
enum shift { SHIFT_OFF, SHIFT_ONCE, SHIFT_LOCK };

struct letters {
    const char *label;          /* on the language key */
    const char *lower[3];
    const char *upper[3];       /* NULL: the script has no case */
};

static const struct letters letters[] = {
    [KBD_LAYOUT_QWERTY] = { "EN",
        { "qwertyuiop", "asdfghjkl", "zxcvbnm" },
        { "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM" } },
    [KBD_LAYOUT_QWERTZ] = { "DE",
        { "qwertzuiopü", "asdfghjklöä", "yxcvbnmß" },
        { "QWERTZUIOPÜ", "ASDFGHJKLÖÄ", "YXCVBNMß" } },
    [KBD_LAYOUT_AZERTY] = { "FR",
        { "azertyuiop", "qsdfghjklm", "wxcvbn'" },
        { "AZERTYUIOP", "QSDFGHJKLM", "WXCVBN'" } },
    [KBD_LAYOUT_RUSSIAN] = { "RU",
        { "йцукенгшщзхъ", "фывапролджэ", "ячсмитьбю" },
        { "ЙЦУКЕНГШЩЗХЪ", "ФЫВАПРОЛДЖЭ", "ЯЧСМИТЬБЮ" } },
    [KBD_LAYOUT_UKRAINIAN] = { "UK",
        { "йцукенгшщзхї", "фівапролджє", "ячсмитьбю" },
        { "ЙЦУКЕНГШЩЗХЇ", "ФІВАПРОЛДЖЄ", "ЯЧСМИТЬБЮ" } },
    [KBD_LAYOUT_GREEK] = { "EL",
        { "ςερτυθιοπ", "ασδφγηξκλ", "ζχψωβνμ" },
        { "ΣΕΡΤΥΘΙΟΠ", "ΑΣΔΦΓΗΞΚΛ", "ΖΧΨΩΒΝΜ" } },
    [KBD_LAYOUT_HEBREW] = { "HE",
        { "קראטוןםפ", "שדגכעיחלךף", "זסבהנמצתץ" }, { NULL } },
    [KBD_LAYOUT_ARABIC] = { "AR",
        { "ضصثقفغعهخحجد", "شسيبلاتنمكط", "ئءؤرىةوزظذ" }, { NULL } },
    [KBD_LAYOUT_KOREAN] = { "KO",
        { "ㅂㅈㄷㄱㅅㅛㅕㅑㅐㅔ", "ㅁㄴㅇㄹㅎㅗㅓㅏㅣ", "ㅋㅌㅊㅍㅠㅜㅡ" },
        { "ㅃㅉㄸㄲㅆㅛㅕㅑㅒㅖ", "ㅁㄴㅇㄹㅎㅗㅓㅏㅣ", "ㅋㅌㅊㅍㅠㅜㅡ" } },
};

static const char * const layout_names[] = { KBD_LAYOUT_NAMES };

static const char digits[] = "1234567890";

/* Pages of PAGE_KEYS */
static const char symbols[] =
    "1234567890" "!@#$%^&*()" "-_=+/\\:;'\"" "?[]{}<>"
    "~`|¡¿«»°·¦" "€£¥¢¤§¶©®ª" "±×÷¬µº¹²³¼" "½¾¯´¨¸–"
    "àáâãäåæçèé" "êëìíîïðñòó" "ôõöøœùúûüý" "ÿþßąćęł"
    "ÀÁÂÃÄÅÆÇÈÉ" "ÊËÌÍÎÏÐÑÒÓ" "ÔÕÖØŒÙÚÛÜÝ" "ŸÞŃĄĆĘŁ"
    "ńśźżčďěňřš" "ťůžđğışőűŞ" "ŚŹŻČĎĚŇŘŠŤ" "ŮŽĐĞİŐŰ";

#ifdef HAVE_TOUCHSCREEN
/* What a held key offers, after the key itself */
static const char * const held[] = {
    "aáàâäãåæą", "cçćč", "dďđð", "eéèêëęě", "gğ", "iíìîïı", "lł", "nñńň",
    "oóòôöõøœő", "rř", "sßśšş", "tťþ", "uúùûüůű", "yýÿ", "zžźż",
    "AÁÀÂÄÃÅÆĄ", "CÇĆČ", "DĎĐÐ", "EÉÈÊËĘĚ", "GĞ", "IÍÌÎÏİ", "LŁ", "NÑŃŇ",
    "OÓÒÔÖÕØŒŐ", "RŘ", "SŚŠŞ", "TŤÞ", "UÚÙÛÜŮŰ", "YÝŸ", "ZŽŹŻ",
    "еёє", "ЕЁЄ", "гґ", "ГҐ", "иі", "ИІ", "ьъ", "ЬЪ",
    "αά", "εέ", "ηή", "ιίϊΐ", "οό", "υύϋΰ", "ωώ", "ςσ",
    "ΑΆ", "ΕΈ", "ΗΉ", "ΙΊΪ", "ΟΌ", "ΥΎΫ", "ΩΏ",
    "اأإآ",
    "1!¹½¼", "2@²", "3#³¾", "4$€£¥", "5%", "6^", "7&", "8*", "9([{", "0)]}",
    ".-_!?:", ",;'\"",
};
#endif

struct key {
    short x, w;
    ucschar_t code;
};

#ifdef HAVE_TOUCHSCREEN
#define FINGERS     2
#define HOLD_TIME   (HZ * 35 / 100)
#define REPEAT_TIME (HZ * 7 / 100)
#define CARET_STEP  8           /* px of the space bar's drag a character */
#define TOUCH_EVENTS 32

struct touch_event {
    enum { TOUCH_DOWN,
           TOUCH_WAKE,          /* down on a dark screen: only lights it */
           TOUCH_MOVE, TOUCH_UP } __attribute__((packed)) type;
    unsigned char id;
    short x, y;
};

/* The fingers' comings and goings, noted by a tick task: a tap shorter than
 * a redraw, or a second finger's, is not missed */
struct touch_log {
    struct touch_event ev[TOUCH_EVENTS];
    volatile unsigned head, tail;
    int count;                          /* fingers down, as logged */
    bool lit;                           /* the light, a tick ago */
    struct { short x, y; unsigned char id; } last[FINGERS];
};

static struct touch_log *touch_log;     /* while the keyboard is up */

struct finger {
    enum {
        F_UP, F_DEAD,           /* down, but nothing to do any more */
        F_KEY,                  /* on a key, not typed yet */
        F_HELD,                 /* among the held key's characters */
        F_SHIFT, F_BACKSPACE, F_CARET,
    } __attribute__((packed)) state;
    unsigned char id;
    signed char row;
    bool chorded;               /* a key was typed while Shift was down */
    struct key key;
    short x0, y0;
    short caret;                /* characters moved so far */
    long tick;                  /* pressed, or the next repeat */
    int repeats;
};
#endif

struct kbd {
    struct keyboard_parameters *pm;
    struct edit_state *state;
    struct screen *sc;
    const ucschar_t *custom;    /* a .kbd file's layout, or NULL */
    struct viewport vp;         /* the whole screen */
    unsigned shown;             /* a bit for each layout the list offers */
    int layout, other;          /* shown, and the language key's (0: none) */
    enum layer layer;
    enum shift shift;
    long shift_tick;
    int page;
    int key_y, row_h;
    int font, font_h;           /* the keys' */
#ifdef HAVE_LCD_ROUNDED_CORNERS
    int hint_y;                 /* the line under the keys */
#endif
    /* the buttons' cursor: a row (-1: the text) and the x it keeps */
    bool focus;
    int focus_row, focus_x;
    int dirty_y1, dirty_y2;     /* to draw */
    int result;                 /* 1: still editing */
    unsigned bg, fg, key, fkey, accent, on_accent;
#ifdef HAVE_TOUCHSCREEN
    struct finger finger[FINGERS];
    /* the held key's characters, above it */
    const char *held;
    int held_n, held_x, held_y, held_w, held_sel;
#endif
};

static void dirty(struct kbd *k, int y1, int y2)
{
    k->dirty_y1 = MIN(k->dirty_y1, MAX(y1, 0));
    k->dirty_y2 = MAX(k->dirty_y2, MIN(y2, LCD_HEIGHT));
}

static void dirty_all(struct kbd *k)
{
    dirty(k, 0, LCD_HEIGHT);
}

static int row_y(const struct kbd *k, int row)
{
    return k->key_y + row * k->row_h;
}

static void dirty_row(struct kbd *k, int row)
{
    if (row < 0)
        dirty(k, 0, k->key_y);
    else
        dirty(k, row_y(k, row), row_y(k, row + 1));
}

/** the layouts' keys **/

/* The characters of the .kbd file (its rows run together) or of the symbols
 * from START on: up to MAX, and their number */
static int page_chars(const struct kbd *k, int start, int max, ucschar_t *out)
{
    int n = 0;
    if (k->layer == LETTERS)
    {
        for (const ucschar_t *p = k->custom; *p != 0xFEFF; p += *p + 1)
            for (int i = 1; i <= (int)*p; i++)
            {
                if (p[i] == ' ' || p[i] == KBD_SPACE ||
                    (p[i] >= K_SHIFT && p[i] <= K_LAYOUT + KBD_LAYOUT_COUNT))
                    continue;       /* the space bar's, or a key's code here */
                if (start-- > 0)
                    continue;
                if (n >= max)
                    return n;
                if (out)
                    out[n] = p[i];
                n++;
            }
        return n;
    }
    for (const unsigned char *p = symbols; *p && n < max; )
    {
        ucschar_t ch;
        p = utf8decode(p, &ch);
        if (start-- > 0)
            continue;
        if (out)
            out[n] = ch;
        n++;
    }
    return n;
}

/* the keys come from page_chars(), in pages */
static bool paged(const struct kbd *k)
{
    return k->layer == SYMBOLS ||
           (k->layer == LETTERS && k->layout == KBD_LAYOUT_FILE);
}

static int pages(const struct kbd *k)
{
    return MAX(1, (page_chars(k, 0, INT_MAX, NULL) + PAGE_KEYS - 1) / PAGE_KEYS);
}

static bool has_case(const struct kbd *k)
{
    return k->layer == LETTERS && !paged(k) && letters[k->layout].upper[0];
}

/* the keys' font has the layout's letters: a missing one draws as the font's
 * default character, often a box, as a letter may be of its own (a final
 * mem). Only the last letter of each row, which other languages' fonts lack:
 * each is read from the card, and the list asks for every layout */
static bool can_show(const struct kbd *k, int layout)
{
    if (layout == KBD_LAYOUT_FILE)
        return k->custom != NULL;
    font_fallback_prepare(letters[layout].lower[2], k->font);

    /* its glyphs come from the card: it must not move meanwhile */
    font_lock(k->font, true);
    struct font *pf = font_get(k->font);
    unsigned char missing[64];
    const int missing_w = font_get_width(pf, pf->defaultchar);
    size_t size = pf->depth ? (missing_w * pf->height + 1) / 2 :
                              missing_w * ((pf->height + 7) / 8);

    size = MIN(size, sizeof(missing));
    memcpy(missing, font_get_bits(pf, pf->defaultchar), size);
    int boxes = 0;
    for (int row = 0; row < 3; row++)
    {
        ucschar_t ch = 0;
        for (const unsigned char *p = letters[layout].lower[row]; *p; )
            p = utf8decode(p, &ch);
        if (font_get_width(pf, ch) == missing_w &&
            !memcmp(missing, font_get_bits(pf, ch), size))
            boxes++;
    }
    font_lock(k->font, false);
    return boxes < 2;
}

#ifdef HAVE_LCD_ROUNDED_CORNERS
/* Where a row of keys from Y to Y + H starts, and its width, for the keys'
 * faces to clear the panel's rounded corners */
static int row_span(int y, int h, int *width)
{
    int left, right;
    viewport_corner_insets(y + GAP, h - 2 * GAP, &left, &right);
    left = MAX(left - GAP, 0);
    *width = LCD_WIDTH - left - MAX(right - GAP, 0);
    return left;
}
#endif

/* N keys of equal width from X to X + W, their edges on whole pixels */
static struct key *spread(struct key *out, const ucschar_t *ch, int n, int x, int w)
{
    for (int i = 0; i < n; i++)
    {
        int a = x + w * i / n;
        *out++ = (struct key){ .x = a, .w = x + w * (i + 1) / n - a, .code = ch[i] };
    }
    return out;
}

/* a row's keys, left to right, and their number */
static int row_keys(const struct kbd *k, int row, struct key *out)
{
#ifdef HAVE_LCD_ROUNDED_CORNERS
    int W;
    const int X = row_span(row_y(k, row), k->row_h, &W);
#else
    const int X = 0, W = LCD_WIDTH;
#endif
    struct key *o = out;
    ucschar_t ch[MAX_KEYS];
    int n = 0;

    if (k->layer == LAYOUTS)
    {
        /* those that can be shown, two a row */
        int skip = row * 2;
        for (int i = KBD_LAYOUT_QWERTY; n < 2 && i < KBD_LAYOUT_COUNT; i++)
            if ((k->shown & (1 << i)) && skip-- <= 0)
                ch[n++] = K_LAYOUT + i;
        return spread(out, ch, n, X, W * n / 2) - out;
    }

    if (row == 4)
    {
        static const struct { unsigned char units; ucschar_t code; } bottom[] = {
#ifdef HAVE_LCD_ROUNDED_CORNERS     /* a narrower row: room for "?12" */
            { 4, K_SYMBOLS }, { 3, K_LANGUAGE }, { 2, ',' }, { 5, ' ' },
#else
            { 3, K_SYMBOLS }, { 3, K_LANGUAGE }, { 2, ',' }, { 6, ' ' },
#endif
            { 2, '.' }, { 4, K_DONE } };
        int at = 0;
        for (size_t i = 0; i < ARRAYLEN(bottom); i++)
        {
            int x = W * at / 20;
            at += bottom[i].units;
            *o++ = (struct key){ X + x, W * at / 20 - x, bottom[i].code };
        }
        return o - out;
    }

    int cols = 10;
    if (paged(k))
    {
        n = page_chars(k, k->page * PAGE_KEYS + row * 10, row == 3 ? 7 : 10, ch);
        for (; n < (row == 3 ? 7 : 10); n++)
            ch[n] = K_NONE;
    }
    else
    {
        const struct letters *l = &letters[k->layout];
        const char * const *rows = k->shift && has_case(k) ? l->upper : l->lower;
        const unsigned char *p = row ? rows[row - 1] : digits;
        while (*p && n < MAX_KEYS - 2)
            p = utf8decode(p, &ch[n++]);
        if (row == 1 || row == 2)
            cols = MAX(cols, (int)MAX(utf8length(rows[0]), utf8length(rows[1])));
    }

    if (row != 3)
    {
        int w = W * n / cols;
        return spread(out, ch, n, X + (W - w) / 2, w) - out;
    }
    /* the last row of letters, between Shift (or the next page) and Delete */
    bool left = paged(k) || has_case(k);
    int side = MAX(W * 3 / 20, (W - n * W / 10) / 2);
    if (n > 7)
        side = W * 3 / (2 * n + 6);
    ucschar_t code = paged(k) ? K_PAGE : K_SHIFT;
    if (left)
        o = spread(o, &code, 1, X, side);
    o = spread(o, ch, n, X + (left ? side : 0), W - side - (left ? side : 0));
    code = K_BACKSPACE;
    o = spread(o, &code, 1, X + W - side, side);
    return o - out;
}

/* the key nearest X in the row: the gaps and the ends are the nearest key's */
static struct key key_near(const struct kbd *k, int row, int x)
{
    struct key keys[MAX_KEYS], best = { 0, 0, K_NONE };
    int n = row_keys(k, row, keys), best_d = INT_MAX;
    for (int i = 0; i < n; i++)
    {
        int d = x < keys[i].x ? keys[i].x - x :
                x >= keys[i].x + keys[i].w ? x - keys[i].x - keys[i].w + 1 : 0;
        if (keys[i].code != K_NONE && d < best_d)
        {
            best_d = d;
            best = keys[i];
        }
    }
    return best;
}

/** drawing **/

#ifndef HAVE_SKIN_FX
static unsigned mix_native(unsigned c1, unsigned c2, int frac)
{
    int r = RGB_UNPACK_RED(c1), g = RGB_UNPACK_GREEN(c1), b = RGB_UNPACK_BLUE(c1);
    r += (RGB_UNPACK_RED(c2) - r) * frac / 256;
    g += (RGB_UNPACK_GREEN(c2) - g) * frac / 256;
    b += (RGB_UNPACK_BLUE(c2) - b) * frac / 256;
    return LCD_RGBPACK(r, g, b);
}

/* hardly to be told apart: no channel differs by a quarter of its range */
static bool alike(unsigned c1, unsigned c2)
{
    return abs((int)RGB_UNPACK_RED(c1) - (int)RGB_UNPACK_RED(c2)) < 64 &&
           abs((int)RGB_UNPACK_GREEN(c1) - (int)RGB_UNPACK_GREEN(c2)) < 64 &&
           abs((int)RGB_UNPACK_BLUE(c1) - (int)RGB_UNPACK_BLUE(c2)) < 64;
}
#endif

static void set_colour(struct kbd *k, unsigned colour)
{
    k->vp.fg_pattern = colour;
}

static void fill(struct kbd *k, int x, int y, int w, int h, unsigned colour)
{
    set_colour(k, colour);
    k->sc->fillrect(x, y, w, h);
}

static void box(struct kbd *k, int x, int y, int w, int h, unsigned colour)
{
#ifdef HAVE_SKIN_FX
    fill_rounded_rect(&k->vp, x, y, w, h, RADIUS, colour, false);
#else
    set_colour(k, colour);
    k->sc->fillrect(x + 1, y, w - 2, h);
    k->sc->vline(x, y + 1, y + h - 2);
    k->sc->vline(x + w - 1, y + 1, y + h - 2);
#endif
}

/* a line of an icon, as thick as the screen is large */
static void stroke(struct kbd *k, int x1, int y1, int x2, int y2)
{
    k->sc->drawline(x1, y1, x2, y2);
    if (!SMALL)
    {
        if (abs(x2 - x1) > abs(y2 - y1))
            k->sc->drawline(x1, y1 + 1, x2, y2 + 1);
        else
            k->sc->drawline(x1 + 1, y1, x2 + 1, y2);
    }
}

/* an icon about the point CX, CY */
static void icon(struct kbd *k, ucschar_t code, int cx, int cy)
{
    const int s = SMALL ? 3 : 6;
    switch (code)
    {
    case K_SHIFT:
        for (int i = 0; i <= s; i++)
        {
            /* solid while it is on */
            if (k->shift)
                k->sc->hline(cx - i, cx + i, cy - s + i);
            else
            {
                k->sc->hline(cx - i, cx - MAX(i - 1, 0), cy - s + i);
                k->sc->hline(cx + MAX(i - 1, 0), cx + i, cy - s + i);
            }
        }
        if (k->shift)
            k->sc->fillrect(cx - s / 2, cy + 1, s / 2 * 2 + 1, s - 1);
        else
        {
            k->sc->hline(cx - s, cx - s / 2, cy);
            k->sc->hline(cx + s / 2, cx + s, cy);
            k->sc->vline(cx - s / 2, cy, cy + s - 1);
            k->sc->vline(cx + s / 2, cy, cy + s - 1);
            k->sc->hline(cx - s / 2, cx + s / 2, cy + s - 1);
        }
        if (k->shift == SHIFT_LOCK)
            k->sc->fillrect(cx - s / 2, cy + s + 1, s / 2 * 2 + 1, SMALL ? 1 : 2);
        break;
    case K_BACKSPACE:
        stroke(k, cx - s - 2, cy, cx - s / 2, cy - s + 1);
        stroke(k, cx - s - 2, cy, cx - s / 2, cy + s - 1);
        stroke(k, cx - s / 2, cy - s + 1, cx + s + 1, cy - s + 1);
        stroke(k, cx - s / 2, cy + s - 1, cx + s + 1, cy + s - 1);
        stroke(k, cx + s + 1, cy - s + 1, cx + s + 1, cy + s - 1);
        if (!SMALL)
        {
            k->sc->drawline(cx - 1, cy - 2, cx + 4, cy + 3);
            k->sc->drawline(cx - 1, cy + 3, cx + 4, cy - 2);
        }
        break;
    case K_DONE:
        stroke(k, cx - s, cy, cx - s / 3, cy + s * 2 / 3);
        stroke(k, cx - s / 3, cy + s * 2 / 3, cx + s, cy - s * 2 / 3);
        break;
    case K_CANCEL:
        stroke(k, cx - s, cy - s, cx + s, cy + s);
        stroke(k, cx - s, cy + s, cx + s, cy - s);
        break;
    }
}

static void label(struct kbd *k, const char *s, int cx, int cy)
{
    int w;
    k->sc->setfont(k->font);
    k->sc->getstringsize(s, &w, NULL);
    k->vp.drawmode = DRMODE_FG;
    k->sc->putsxy(cx - w / 2, cy - k->font_h / 2, s);
    k->vp.drawmode = DRMODE_SOLID;
}

/* a name on its key: in the system's font if a large one would run over the next */
static void key_name(struct kbd *k, const struct key *key, const char *s, int cx, int cy)
{
#ifdef HAVE_TOUCHSCREEN
    const int font = k->font, font_h = k->font_h;
    int w;
    k->sc->setfont(font);
    k->sc->getstringsize(s, &w, NULL);
    if (w > key->w - 2 * GAP)
    {
        k->font = FONT_SYSFIXED;
        k->font_h = font_get(FONT_SYSFIXED)->height;
    }
    label(k, s, cx, cy);
    k->font = font;
    k->font_h = font_h;
#else
    (void)key;
    label(k, s, cx, cy);
#endif
}

static const char *layout_name(int layout)
{
    return layout == KBD_LAYOUT_FILE ? (const char *)str(LANG_KEYBOARD_FILE) :
                                       layout_names[layout - KBD_LAYOUT_QWERTY];
}

static void draw_key(struct kbd *k, const struct key *key, int y, int h, bool lit)
{
    const ucschar_t code = key->code;
    const int cx = key->x + key->w / 2, cy = y + h / 2;
    char buf[12];
    bool plain = code < K_SHIFT || code > K_LAYOUT + KBD_LAYOUT_COUNT;
    /* (Done is the accent's by touch only: with buttons, only the cursor) */
    bool strong = lit || (code == K_DONE && !k->focus) || (code == K_SHIFT && k->shift) ||
                  code == (ucschar_t)(K_LAYOUT + k->layout);

    if (code == K_NONE)
        return;
    unsigned face = strong ? k->accent : plain ? k->key : k->fkey;
    unsigned ink = strong ? k->on_accent : k->fg;
    if (lit && code == K_DONE)
    {
        face = k->fg;
        ink = k->bg;
    }
    box(k, key->x + GAP, y + GAP, key->w - 2 * GAP, h - 2 * GAP, face);
    set_colour(k, ink);

    if (code >= K_LAYOUT && !plain)
        key_name(k, key, layout_name(code - K_LAYOUT), cx, cy);
    else if (code == K_SYMBOLS)
        key_name(k, key, k->layer == LETTERS ? "?12" : "abc", cx, cy);
    else if (code == K_LANGUAGE)
        key_name(k, key, k->layout == KBD_LAYOUT_FILE ? "..." : letters[k->layout].label, cx, cy);
    else if (code == K_PAGE)
    {
        snprintf(buf, sizeof(buf), "%d/%d", k->page + 1, pages(k));
        key_name(k, key, buf, cx, cy);
    }
    else if (code == ' ')
    {
        int w = key->w / 3;
        k->sc->hline(cx - w / 2, cx + w / 2, cy + 3);
        k->sc->vline(cx - w / 2, cy, cy + 3);
        k->sc->vline(cx + w / 2, cy, cy + 3);
    }
    else if (plain)
    {
        *utf8encode(code, buf) = '\0';
        label(k, buf, cx, cy);
    }
    else
        icon(k, code, cx, cy);
}

static bool key_lit(const struct kbd *k, int row, const struct key *key)
{
#ifdef HAVE_TOUCHSCREEN
    for (int i = 0; i < FINGERS; i++)
    {
        const struct finger *f = &k->finger[i];
        if (f->state > F_DEAD && f->row == row && f->key.x == key->x)
            return true;
    }
#endif
    return k->focus && k->focus_row == row && k->focus_x >= key->x &&
           k->focus_x < key->x + key->w;
}

#ifdef HAVE_TOUCHSCREEN
/* the pressed key's character above the finger, or what it offers held */
static void draw_bubbles(struct kbd *k)
{
    char buf[8];
    for (int i = 0; i < FINGERS; i++)
    {
        const struct finger *f = &k->finger[i];
        if (f->state == F_HELD)
        {
            const unsigned char *p = k->held;
            int h = k->row_h;
            box(k, k->held_x - 2, k->held_y - 2, k->held_w * k->held_n + 4, h + 4, k->fg);
            box(k, k->held_x - 1, k->held_y - 1, k->held_w * k->held_n + 2, h + 2, k->bg);
            for (int j = 0; j < k->held_n; j++)
            {
                ucschar_t ch;
                p = utf8decode(p, &ch);
                *utf8encode(ch, buf) = '\0';
                int x = k->held_x + j * k->held_w;
                if (j == k->held_sel)
                    box(k, x, k->held_y, k->held_w, h, k->accent);
                set_colour(k, j == k->held_sel ? k->on_accent : k->fg);
                label(k, buf, x + k->held_w / 2, k->held_y + h / 2);
            }
        }
        else if (f->state == F_KEY && f->row >= 0 && f->key.code != K_NONE && f->key.code != ' ' &&
                 (f->key.code < K_SHIFT || f->key.code > K_LAYOUT + KBD_LAYOUT_COUNT))
        {
            int w = MAX(f->key.w + 12, 36), h = k->row_h - 4;
            int x = MAX(1, MIN(LCD_WIDTH - w - 1, f->key.x + (f->key.w - w) / 2));
            int y = row_y(k, f->row) - h;
            box(k, x - 1, y - 1, w + 2, h + 2, k->fg);
            box(k, x, y, w, h, k->bg);
            *utf8encode(f->key.code, buf) = '\0';
            set_colour(k, k->fg);
            label(k, buf, x + w / 2, y + h / 2);
        }
    }
}
#endif

static void draw_text(struct kbd *k)
{
    struct viewport *vp = &k->pm->kbd_viewports[eKBD_VP_TEXT];
    box(k, vp->x - GAP * 2, vp->y - GAP, vp->width + GAP * 4, vp->height + GAP * 2, k->key);
    k->pm->line_edit = k->focus && k->focus_row < 0;
    k->state->len_utf8 = utf8length(k->state->text);
    kbd_draw_edit_line(k->pm, k->sc, k->state);
    k->sc->set_viewport(&k->vp);
}

/* (inlined, its rows of keys would be on the stack while an event is handled:
 * USB with settings changed on the PC loads the theme again, which is deep) */
static NO_INLINE void draw(struct kbd *k)
{
    int y1 = k->dirty_y1, y2 = k->dirty_y2;
    if (y1 >= y2)
        return;
    k->dirty_y1 = LCD_HEIGHT;
    k->dirty_y2 = 0;

    struct viewport *last = k->sc->set_viewport(&k->vp);
    k->vp.drawmode = DRMODE_SOLID;
    /* whole rows, then only the lines asked for go to the panel */
    if (y1 < k->key_y)
    {
        fill(k, 0, 0, LCD_WIDTH, k->key_y, k->bg);
#ifdef HAVE_TOUCHSCREEN
        const struct key cancel = { 2, 36, K_CANCEL };
        draw_key(k, &cancel, 6, HEADER_H - 12, key_lit(k, -1, &cancel));
#endif
        draw_text(k);
    }
    for (int row = 0; row < ROWS; row++)
    {
        struct key keys[MAX_KEYS];
        int y = row_y(k, row);
        if (y >= y2 || y + k->row_h <= y1)
            continue;
        fill(k, 0, y, LCD_WIDTH, k->row_h, k->bg);
        int n = row_keys(k, row, keys);
        for (int i = 0; i < n; i++)
            draw_key(k, &keys[i], y, k->row_h, key_lit(k, row, &keys[i]));
#ifdef HAVE_KBD_DRAW_YIELD
        yield();
#endif
    }
    int below = row_y(k, ROWS);
    if (y2 > below)
    {
        fill(k, 0, below, LCD_WIDTH, LCD_HEIGHT - below, k->bg);
#ifdef HAVE_KBD_COMPACT_LAYOUT
        k->sc->setfont(FONT_SYSFIXED);
        if (LCD_HEIGHT - below >= (int)font_get(FONT_SYSFIXED)->height)
        {
            set_colour(k, k->fg);
#ifdef HAVE_LCD_ROUNDED_CORNERS
            int w;
            k->sc->getstringsize(str(LANG_KBD_HINT), &w, NULL);
            k->sc->putsxy(MAX((LCD_WIDTH - w) / 2, 0), k->hint_y, str(LANG_KBD_HINT));
#else
            k->sc->putsxy(0, LCD_HEIGHT - font_get(FONT_SYSFIXED)->height,
                          str(LANG_KBD_HINT));
#endif
        }
#endif
    }
#ifdef HAVE_TOUCHSCREEN
    draw_bubbles(k);
#endif
    k->sc->update_viewport_rect(0, y1, LCD_WIDTH, y2 - y1);
    k->sc->set_viewport(last);
}

/** typing **/

static void set_layer(struct kbd *k, enum layer layer)
{
    k->layer = layer;
    k->page = 0;
    if (layer == LAYOUTS)
    {
        k->shown = 0;
        for (int i = KBD_LAYOUT_QWERTY; i < KBD_LAYOUT_COUNT; i++)
            if (i == KBD_LAYOUT_QWERTY || can_show(k, i))
                k->shown |= 1 << i;
        k->focus_row = 0;
    }
    if (k->shift == SHIFT_ONCE)
        k->shift = SHIFT_OFF;
    dirty_all(k);
}

static void set_layout(struct kbd *k, int layout)
{
    if (layout != k->layout)
    {
        k->other = k->layout;
        k->layout = layout;
    }
    k->shift = SHIFT_OFF;
    k->state->hangul = false;
    set_layer(k, LETTERS);
}

static void type_char(struct kbd *k, ucschar_t ch)
{
    kbd_insert_char(k->state, ch);
    k->state->cur_blink = true;
    dirty_row(k, -1);
    if (k->shift == SHIFT_ONCE)
    {
        k->shift = SHIFT_OFF;
        dirty_all(k);
    }
}

static void backspace(struct kbd *k)
{
    k->state->len_utf8 = utf8length(k->state->text);
    kbd_backspace(k->state);
    k->state->cur_blink = true;
    dirty_row(k, -1);
}

/* DIR: to the right on the screen */
static void move_caret(struct kbd *k, int dir)
{
    struct edit_state *st = k->state;
    int pos = st->editpos + (text_is_rtl((const unsigned char *)st->text) ? -dir : dir);
    st->hangul = false;
    st->editpos = MAX(0, MIN(pos, (int)utf8length(st->text)));
    st->cur_blink = true;
    dirty_row(k, -1);
}

static void press_shift(struct kbd *k)
{
    if (k->shift == SHIFT_ONCE && TIME_BEFORE(current_tick, k->shift_tick + HZ * 2 / 5))
        k->shift = SHIFT_LOCK;
    else
        k->shift = k->shift ? SHIFT_OFF : SHIFT_ONCE;
    k->shift_tick = current_tick;
    dirty_all(k);
}

static void press(struct kbd *k, ucschar_t code)
{
    if (code > K_LAYOUT && code < K_LAYOUT + KBD_LAYOUT_COUNT)
    {
        set_layout(k, code - K_LAYOUT);
        return;
    }
    switch (code)
    {
    case K_NONE:
        break;
    case K_SHIFT:
        press_shift(k);
        break;
    case K_PAGE:
        k->page = (k->page + 1) % pages(k);
        dirty_all(k);
        break;
    case K_BACKSPACE:
        backspace(k);
        break;
    case K_SYMBOLS:
        set_layer(k, k->layer == LETTERS ? SYMBOLS : LETTERS);
        break;
    case K_LANGUAGE:
        if (k->other)
            set_layout(k, k->other);
        else
            set_layer(k, LAYOUTS);
        break;
    case K_DONE:
        k->result = 0;
        break;
    case K_CANCEL:
        k->result = -1;
        break;
    default:
        type_char(k, code);
        break;
    }
}

/** touch **/

#ifdef HAVE_TOUCHSCREEN
static bool log_touch(struct touch_log *l, int type, int id, int x, int y)
{
    /* moves leave room for the fingers' lifts */
    if (l->head - l->tail >= (type == TOUCH_MOVE ? TOUCH_EVENTS - 8 : TOUCH_EVENTS))
        return false;
    l->ev[l->head % TOUCH_EVENTS] =
        (struct touch_event){ .type = type, .id = id, .x = x, .y = y };
    l->head++;
    return true;
}

static void touch_tick(void)
{
    struct touch_log *l = touch_log;
    struct touch_point pts[FINGERS];
    int n;
#ifdef TOUCHSCREEN_POINTS
    n = touchscreen_read_points(pts, FINGERS);
#else
    int x, y, touched;
    touchscreen_last_state(&x, &y, &touched);
    n = touched ? 1 : 0;
    pts[0] = (struct touch_point){ .x = x, .y = y, .id = 0 };
#endif
    for (int i = 0; i < l->count; )
    {
        int j;
        for (j = 0; j < n && pts[j].id != l->last[i].id; j++) ;
        if (j == n)
        {
            if (!log_touch(l, TOUCH_UP, l->last[i].id, l->last[i].x, l->last[i].y))
                return;         /* full: again on the next tick */
            l->last[i] = l->last[--l->count];
            continue;
        }
        if ((abs(pts[j].x - l->last[i].x) > 2 || abs(pts[j].y - l->last[i].y) > 2) &&
            log_touch(l, TOUCH_MOVE, pts[j].id, pts[j].x, pts[j].y))
        {
            l->last[i].x = pts[j].x;
            l->last[i].y = pts[j].y;
        }
        i++;
    }
#ifdef HAVE_WAKING_TOUCH
    int down = l->lit ? TOUCH_DOWN : TOUCH_WAKE;    /* as button.c */
#else
    int down = l->lit || !global_settings.bl_filter_first_keypress ?
               TOUCH_DOWN : TOUCH_WAKE;
#endif
    l->lit = is_backlight_on(false);
    for (int j = 0; j < n; j++)
    {
        int i;
        for (i = 0; i < l->count && l->last[i].id != pts[j].id; i++) ;
        if (i == l->count && l->count < FINGERS &&
            log_touch(l, down, pts[j].id, pts[j].x, pts[j].y))
        {
            l->last[i].id = pts[j].id;
            l->last[i].x = pts[j].x;
            l->last[i].y = pts[j].y;
            l->count++;
        }
    }
}

/* the finger's key and what shows above it are drawn again */
static void dirty_finger(struct kbd *k, const struct finger *f)
{
    if (f->row < 0)
        dirty_row(k, -1);
    else
        dirty(k, row_y(k, f->row) - k->row_h - 4, row_y(k, f->row + 1));
}

static void drop_finger(struct kbd *k, struct finger *f, int state)
{
    dirty_finger(k, f);
    f->state = state;
}

/* the touches so far were not the keys' (a gesture's, another screen's):
 * forgotten, and the fingers still down type nothing */
static void forget_touches(struct kbd *k)
{
    struct touch_log *l = touch_log;
    for (int i = 0; i < FINGERS; i++)
        if (k->finger[i].state == F_SHIFT && k->finger[i].chorded)
            k->shift = SHIFT_OFF;
    int irq = disable_irq_save();       /* the tick task's */
    l->tail = l->head;
    for (int i = 0; i < FINGERS; i++)
        k->finger[i] = (struct finger){ .state = i < l->count ? F_DEAD : F_UP,
                                        .id = i < l->count ? l->last[i].id : 0 };
    restore_irq(irq);
    dirty_all(k);
}

/* type the key under F, which stays down for nothing or is let go */
static void type_finger(struct kbd *k, struct finger *f, int state)
{
    ucschar_t code = f->key.code;
    if (f->state == F_HELD)
    {
        const unsigned char *p = k->held;
        for (int i = 0; i <= k->held_sel; i++)
            p = utf8decode(p, &code);
    }
    else if (f->state != F_KEY)
        code = K_NONE;
    drop_finger(k, f, state);
    if (code == K_NONE)
        return;
    for (int i = 0; i < FINGERS; i++)
        if (k->finger[i].state == F_SHIFT)
        {
            /* Shift held by the other thumb: on until that lifts */
            k->finger[i].chorded = true;
            k->shift = SHIFT_LOCK;
        }
    press(k, code);
}

static int row_at(const struct kbd *k, int y)
{
    return y < k->key_y ? -1 : MIN((y - k->key_y) / k->row_h, ROWS - 1);
}

static void finger_down(struct kbd *k, const struct touch_event *e)
{
    struct finger *f = NULL;
    /* the next finger down: the key under the last one is meant */
    for (int i = 0; i < FINGERS; i++)
    {
        if (k->finger[i].state == F_KEY || k->finger[i].state == F_HELD)
            type_finger(k, &k->finger[i], F_DEAD);
        if (k->finger[i].state == F_UP)
            f = &k->finger[i];
    }
    if (!f || k->result != 1)
        return;
    if (e->type == TOUCH_WAKE)
    {
        *f = (struct finger){ .state = F_DEAD, .id = e->id };
        return;
    }
    if (k->focus)               /* the buttons' cursor goes */
    {
        k->focus = false;
        dirty_all(k);
    }
    *f = (struct finger){ .state = F_KEY, .id = e->id, .row = row_at(k, e->y),
                          .x0 = e->x, .y0 = e->y, .tick = current_tick };
    if (f->row < 0)
        f->key = (struct key){ 2, 36, e->x < 42 ? K_CANCEL : K_TEXT };
    else
        f->key = key_near(k, f->row, e->x);
    dirty_finger(k, f);
    if (f->key.code == K_TEXT)
    {
        /* the caret goes where the text is touched */
        const struct viewport *vp = &k->pm->kbd_viewports[eKBD_VP_TEXT];
        k->state->editpos = kbd_caret_at(k->pm, k->sc, k->state, e->x - vp->x);
        k->state->hangul = false;
        k->state->cur_blink = true;
        f->state = F_DEAD;
    }
    else if (f->key.code == K_SHIFT)
    {
        f->state = F_SHIFT;
        press_shift(k);
    }
    else if (f->key.code == K_BACKSPACE)
    {
        f->state = F_BACKSPACE;
        f->tick += HOLD_TIME;
        backspace(k);
    }
}

static void finger_move(struct kbd *k, struct finger *f, int x, int y)
{
    if (f->state == F_HELD)
    {
        int sel = MAX(0, MIN((x - k->held_x) / k->held_w, k->held_n - 1));
        if (sel != k->held_sel)
        {
            k->held_sel = sel;
            dirty_finger(k, f);
        }
        return;
    }
    if (f->state == F_KEY && f->key.code == ' ' && abs(x - f->x0) > CARET_STEP)
    {
        f->state = F_CARET;
        f->x0 = x;
    }
    if (f->state == F_CARET)
    {
        int at = (x - f->x0) / CARET_STEP;
        if (at != f->caret)
            move_caret(k, at - f->caret);
        f->caret = at;
        return;
    }
    if (f->state != F_KEY)
        return;
#ifdef HAVE_TOUCH_GESTURES
    /* in from the left edge and across half the screen: Back, as on the
     * other screens, but not for a thumb that slips from Q to W */
    if (f->row >= 0 && f->x0 < transition_back_zone() &&
        x - f->x0 > LCD_WIDTH / 2 && abs(y - f->y0) < k->row_h)
    {
        k->result = -1;
        return;
    }
#endif
    /* slid onto another key: that one, if it is clearly on it (a fingertip
     * rolls a little as it lands) */
    int row = row_at(k, y);
    if (f->row < 0)
    {
        if (row >= 0 || x > 50)
            drop_finger(k, f, F_DEAD);
        return;
    }
    if (row < 0 || (x >= f->key.x - 4 && x < f->key.x + f->key.w + 4 &&
                    y >= row_y(k, f->row) - 6 && y < row_y(k, f->row + 1) + 6))
        return;
    struct key key = key_near(k, row, x);
    if (key.code == K_SHIFT || key.code == K_BACKSPACE)
        return;                 /* theirs is the press, not the lift */
    if (key.code == ' ')
        f->x0 = x;              /* its drag starts here */
    dirty_finger(k, f);
    f->key = key;
    f->row = row;
    f->tick = current_tick;
    dirty_finger(k, f);
}

static void finger_up(struct kbd *k, struct finger *f, int y)
{
#ifdef HAVE_TOUCH_GESTURES
    /* a flick up from the bottom edge is on its way Home, not a key's */
    if (f->state == F_KEY && f->y0 >= LCD_HEIGHT - transition_edge_zone() &&
        f->y0 - y > k->row_h / 4)
        f->state = F_DEAD;
#else
    (void)y;
#endif
    if (f->state == F_SHIFT && f->chorded)
    {
        k->shift = SHIFT_OFF;
        dirty_all(k);
    }
    if (f->state == F_DEAD)
        f->state = F_UP;
    else
        type_finger(k, f, F_UP);
}

/* what K's key F offers held: its characters above it, the first under the
 * finger, the rest to the side with the room */
static bool offer_held(struct kbd *k, struct finger *f)
{
    for (size_t i = 0; i < ARRAYLEN(held); i++)
    {
        ucschar_t ch;
        const unsigned char *p = utf8decode(held[i], &ch);
        if (ch != f->key.code)
            continue;
        k->held = p;
        k->held_n = utf8length(p);
        k->held_w = LCD_WIDTH / 10 + 2;
        int w = k->held_w * k->held_n;
        k->held_x = MAX(3, MIN(LCD_WIDTH - w - 3,
                               f->key.x + (f->key.w - k->held_w) / 2));
        k->held_y = row_y(k, f->row) - k->row_h - 1;
        int mid = f->key.x + f->key.w / 2;
        k->held_sel = MAX(0, MIN((mid - k->held_x) / k->held_w, k->held_n - 1));
        return true;
    }
    return false;
}

static void finger_hold(struct kbd *k, struct finger *f)
{
    if (f->state == F_BACKSPACE && !TIME_BEFORE(current_tick, f->tick))
    {
        f->tick = current_tick + REPEAT_TIME;
        backspace(k);
        /* held long, a word at a time */
        if (++f->repeats > 20)
        {
            const struct edit_state *st = k->state;
            while (st->editpos > 0 &&
                   st->text[utf8seek(st->text, st->editpos - 1)] != ' ')
                backspace(k);
            f->tick += REPEAT_TIME * 3;
        }
    }
    else if (f->state == F_KEY && !TIME_BEFORE(current_tick, f->tick + HOLD_TIME))
    {
        if (f->key.code == K_LANGUAGE)
        {
            drop_finger(k, f, F_DEAD);
            set_layer(k, LAYOUTS);
        }
        else if (offer_held(k, f))
        {
            f->state = F_HELD;
            dirty_finger(k, f);
        }
    }
}

/* the touches since the last call; true while a finger is down */
static bool do_touches(struct kbd *k, struct touch_log *l)
{
    bool down = false;
    while (l->tail != l->head && k->result == 1)
    {
        struct touch_event e = l->ev[l->tail % TOUCH_EVENTS];
        l->tail++;
        if (e.type == TOUCH_DOWN || e.type == TOUCH_WAKE)
        {
            finger_down(k, &e);
            continue;
        }
        for (int i = 0; i < FINGERS; i++)
        {
            struct finger *f = &k->finger[i];
            if (f->state == F_UP || f->id != e.id)
                continue;
            if (e.type == TOUCH_UP)
                finger_up(k, f, e.y);
            else
                finger_move(k, f, e.x, e.y);
            break;
        }
    }
    for (int i = 0; i < FINGERS && k->result == 1; i++)
        if (k->finger[i].state != F_UP)
        {
            down = true;
            finger_hold(k, &k->finger[i]);
        }
    return down;
}
#endif /* HAVE_TOUCHSCREEN */

/** buttons **/

static void move_focus(struct kbd *k, int dx, int dy)
{
    if (!k->focus)              /* the first press shows it */
    {
        k->focus = true;
        dirty_row(k, k->focus_row);
        return;
    }
    dirty_row(k, k->focus_row);
    if (dy)
    {
        /* -1, the text, comes between the last row and the first */
        do
            k->focus_row = (k->focus_row + 1 + dy + ROWS + 1) % (ROWS + 1) - 1;
        while (k->focus_row >= 0 &&
               key_near(k, k->focus_row, k->focus_x).code == K_NONE);
    }
    else if (k->focus_row < 0)
        move_caret(k, dx);
    else
    {
        struct key keys[MAX_KEYS];
        int n = row_keys(k, k->focus_row, keys), at = 0;
        if (n == 0)
            return;
        struct key now = key_near(k, k->focus_row, k->focus_x);
        while (at < n - 1 && keys[at].x != now.x)
            at++;
        do
            at = (at + dx + n) % n;
        while (keys[at].code == K_NONE && keys[at].x != now.x);
        k->focus_x = keys[at].x + keys[at].w / 2;
    }
    dirty_row(k, k->focus_row);
}

/* the cursor's x on its key (the rows' keys differ in width), kept as is
 * while it is still on one */
static void settle_focus(struct kbd *k)
{
    if (k->focus_row < 0)
        return;
    while (k->focus_row > 0 && key_near(k, k->focus_row, k->focus_x).code == K_NONE)
        k->focus_row--;
    struct key key = key_near(k, k->focus_row, k->focus_x);
    if (key.code != K_NONE && (k->focus_x < key.x || k->focus_x >= key.x + key.w))
        k->focus_x = key.x + key.w / 2;
}

static void do_button(struct kbd *k, int button)
{
    switch (button)
    {
    case ACTION_NONE:
        break;
    case ACTION_KBD_DONE:
        k->result = 0;
        break;
    case ACTION_KBD_ABORT:
        k->result = -1;
        break;
    case ACTION_KBD_LEFT:
        move_focus(k, -1, 0);
        break;
    case ACTION_KBD_RIGHT:
        move_focus(k, 1, 0);
        break;
    case ACTION_KBD_UP:
        move_focus(k, 0, -1);
        break;
    case ACTION_KBD_DOWN:
        move_focus(k, 0, 1);
        break;
    case ACTION_KBD_CURSOR_LEFT:
        move_caret(k, -1);
        break;
    case ACTION_KBD_CURSOR_RIGHT:
        move_caret(k, 1);
        break;
    case ACTION_KBD_BACKSPACE:
        if (k->layer == LAYOUTS)    /* the D30's and TS28's Back: only the list */
            set_layer(k, LETTERS);
        else
            backspace(k);
        break;
    case ACTION_KBD_SELECT:
        if (!k->focus)
            move_focus(k, 0, 0);
        else if (k->focus_row < 0)
            backspace(k);       /* as on the classic keyboard */
        else
            press(k, key_near(k, k->focus_row, k->focus_x).code);
        break;
    case ACTION_KBD_PAGE_FLIP:
        /* small letters, capitals, each page of symbols */
        if (has_case(k) && !k->shift)
            k->shift = SHIFT_LOCK;
        else if (paged(k) && k->page + 1 < pages(k))
            k->page++;
        else
        {
            k->shift = SHIFT_OFF;
            set_layer(k, k->layer == LETTERS ? SYMBOLS : LETTERS);
        }
        dirty_all(k);
        break;
    default:
#ifdef HAVE_TOUCHSCREEN
        if (default_event_handler(button))
            forget_touches(k);  /* else a battery reading, say: typing goes on */
#else
        default_event_handler(button);
#endif
        dirty_all(k);           /* USB's screen, or another, was over it */
        break;
    }
    if (k->focus)
        settle_focus(k);
}

#ifdef HAVE_LCD_ROUNDED_CORNERS
/* The rows' height above the panel's lower corners: the hint as low as its
 * text is whole, and the last row of keys not much narrower than the others */
static void place_rows(struct kbd *k)
{
    int width, bottom = LCD_HEIGHT;
#ifdef HAVE_KBD_COMPACT_LAYOUT
    int left, right;
    const int hint_h = font_get(FONT_SYSFIXED)->height;
    k->sc->setfont(FONT_SYSFIXED);
    k->sc->getstringsize(str(LANG_KBD_HINT), &width, NULL);
    width = MIN(width, LCD_WIDTH);
    do
        viewport_corner_insets(--bottom - hint_h, hint_h, &left, &right);
    while (MAX(left, right) > (LCD_WIDTH - width) / 2);
    k->hint_y = bottom -= hint_h;
#endif
    k->row_h = (bottom - k->key_y) / ROWS;
    while (row_span(row_y(k, ROWS - 1), k->row_h, &width),
           width < LCD_WIDTH * 7 / 8)
        k->row_h--;
#ifdef HAVE_KBD_COMPACT_LAYOUT
    /* midway below the keys, if that is higher */
    k->hint_y = MIN(k->hint_y, (row_y(k, ROWS) + LCD_HEIGHT - hint_h) / 2);
#endif
}
#endif

static void init(struct kbd *k)
{
    struct viewport *text = &k->pm->kbd_viewports[eKBD_VP_TEXT];

    viewport_set_defaults(&k->vp, SCREEN_MAIN);
    k->vp.x = k->vp.y = 0;
    k->vp.width = LCD_WIDTH;
    k->vp.height = LCD_HEIGHT;
    k->vp.flags &= ~VP_FLAG_ALIGNMENT_MASK;     /* the keys stay in place */

    /* the theme's colours, so light or dark as it is */
    k->bg = k->vp.bg_pattern;
    k->fg = k->vp.fg_pattern;
    k->key = mix_native(k->bg, k->fg, 36);
    k->fkey = mix_native(k->bg, k->fg, 72);
#ifdef HAVE_SKIN_FX
    k->accent = global_settings.accent_color;
    k->on_accent = text_on_native(k->accent);
#else
    k->accent = global_settings.lss_color;
    k->on_accent = global_settings.lst_color;
    /* the bar of many a theme's lists is but a shade off the screen: on the
     * keys, which are that shade, nobody would find such a cursor */
    if (alike(k->accent, k->key) || alike(k->accent, k->fkey) ||
        alike(k->accent, k->on_accent))
    {
        k->accent = k->fg;
        k->on_accent = k->bg;
    }
#endif

    k->key_y = HEADER_H;
#ifdef HAVE_LCD_ROUNDED_CORNERS
    struct viewport *last = k->sc->set_viewport(&k->vp);
    place_rows(k);
    k->sc->set_viewport(last);
#elif defined(HAVE_KBD_COMPACT_LAYOUT)
    k->row_h = (LCD_HEIGHT - HEADER_H - font_get(FONT_SYSFIXED)->height) / ROWS;
#else
    k->row_h = (LCD_HEIGHT - HEADER_H) / ROWS;
#endif
    k->font = k->sc->getuifont();
    k->font_h = font_get(k->font)->height;
    if (k->font_h > k->row_h - 2 * GAP || k->font_h > HEADER_H - 4)
    {
        k->font = FONT_SYSFIXED;
        k->font_h = font_get(k->font)->height;
    }

    /* the text beside Cancel, or across the screen */
    text->x = SMALL ? 3 : 48;
    text->width = LCD_WIDTH - text->x - (SMALL ? 3 : 8);
    text->y = SMALL ? 2 : 8;
    text->height = HEADER_H - 2 * text->y;
#ifdef HAVE_LCD_ROUNDED_CORNERS
    {
        /* its box, wider than the text, clear of the upper corners */
        int left, right;
        viewport_corner_insets(text->y - GAP, text->height + 2 * GAP, &left, &right);
#ifndef HAVE_TOUCHSCREEN
        text->x = 0;            /* no Cancel */
#endif
        text->x = MAX(text->x, left + 2 * GAP);
        text->width = LCD_WIDTH - text->x - right - 2 * GAP;
    }
#endif
    text->fg_pattern = k->fg;
    text->bg_pattern = k->key;
    text->font = k->font;
    k->pm->curfont = k->font;
    k->pm->leftpos = 0;
    k->pm->font_h = k->font_h;
    k->pm->text_w = font_get_width(font_get(k->font), 'm');

    k->layout = global_settings.keyboard_layout;
    if (!can_show(k, k->layout))
        k->layout = KBD_LAYOUT_QWERTY;
    k->other = k->layout != KBD_LAYOUT_QWERTY ? KBD_LAYOUT_QWERTY :
               k->custom ? KBD_LAYOUT_FILE : 0;

    k->focus_row = 2;           /* the middle of the letters */
    k->focus_x = LCD_WIDTH / 2;
#ifndef HAVE_TOUCHSCREEN
    k->focus = true;
#endif
    k->result = 1;
    k->dirty_y1 = LCD_HEIGHT;
    dirty_all(k);
}

int kbd_modern_input(struct keyboard_parameters *pm, struct edit_state *state,
                     const ucschar_t *custom)
{
    struct kbd k = { .pm = pm, .state = state, .sc = &screens[SCREEN_MAIN],
                     .custom = custom };
    long blink = current_tick;
#if defined(HAVE_DEVLOG) && defined(HAVE_UI_TRANSITIONS)
    unsigned long slowest = 0;
#endif
    init(&k);
    settle_focus(&k);
    const int first = k.layout;     /* QWERTY if the setting's can't be shown */

#ifdef HAVE_TOUCHSCREEN
    struct touch_log log = { .count = 0, .lit = true };
    bool down = false;
    touch_log = &log;
    /* the finger that opened the keyboard is not typing */
    touch_tick();
    forget_touches(&k);
    tick_add_task(touch_tick);
#endif

    while (k.result == 1)
    {
        int timeout = HZ / 2;
#if defined(HAVE_DEVLOG) && defined(HAVE_UI_TRANSITIONS)
        const unsigned long t = lcd_usec();
        draw(&k);
        slowest = MAX(slowest, (unsigned long)lcd_usec() - t);
#else
        draw(&k);
#endif
#ifdef HAVE_TOUCHSCREEN
        if (down)
            timeout = HZ / 50;
#endif
        int button = get_action(CONTEXT_KEYBOARD, timeout);

#ifdef HAVE_TOUCH_GESTURES
        if (button == ACTION_TOUCHSCREEN)
        {
            struct gesture_event g;
            /* the edges' swipes, as on the classic keyboard; but the one in
             * from the left only beside the text (over the keys,
             * finger_move() has it) */
            button = transition_edge_swipe(in_plugin_activity() ?
                                           EDGE_NO_PULL | EDGE_NO_HOME : EDGE_NO_PULL);
            if (button == ACTION_TOUCHSCREEN && action_gesture_get_event(&g) &&
                g.oy < k.key_y)
                button = transition_swipe_back();
            if (button != ACTION_TOUCHSCREEN)
            {
                forget_touches(&k);
            }
            if (button == ACTION_STD_MENU)
                transition_ask_home();
            if (button == ACTION_STD_MENU || button == ACTION_STD_CANCEL ||
                button == ACTION_WPS_BROWSE)
                button = ACTION_KBD_ABORT;
        }
        else if (button == ACTION_STD_MENU)     /* a key's Home */
        {
            if (!in_plugin_activity())
                transition_ask_home();
            button = ACTION_KBD_ABORT;
        }
#endif
#ifdef HAVE_TOUCHSCREEN
        if (button == ACTION_TOUCHSCREEN)
            button = ACTION_NONE;       /* the log has it */
        down = do_touches(&k, &log);
        if (k.result != 1)
            break;
#endif
        do_button(&k, button);

        if (button != ACTION_NONE)
            blink = current_tick;
        else if (!TIME_BEFORE(current_tick, blink + HZ / 2))
        {
            blink = current_tick;
            state->cur_blink = !state->cur_blink;
            dirty_row(&k, -1);
        }
    }

#ifdef HAVE_TOUCHSCREEN
    tick_remove_task(touch_tick);
    /* its lift is not for the screen beneath */
    if (log.count)
        action_wait_for_release();
#endif

#if defined(HAVE_DEVLOG) && defined(HAVE_UI_TRANSITIONS)
    dev_log("kbd: slowest drawing %lu us", slowest);
#endif

    if (k.layout != first)
    {
        global_settings.keyboard_layout = k.layout;
        settings_save();
    }
    return k.result;
}
