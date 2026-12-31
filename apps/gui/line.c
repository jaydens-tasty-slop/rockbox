/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2013 Thomas Martitz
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

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>

#include "scroll_engine.h"
#include "system.h"
#include "line.h"
#include "gcc_extensions.h"
#include "icon.h"
#include "screens.h"
#include "settings.h"
#include "debug.h"
#include "viewport.h"
#ifdef HAVE_SKIN_FX
#include "rounded.h"
#endif
#include "debug.h"

#ifdef HAVE_REMOTE_LCD
#define MAX_LINES (LCD_SCROLLABLE_LINES + LCD_REMOTE_SCROLLABLE_LINES)
#else
#define MAX_LINES  LCD_SCROLLABLE_LINES
#endif


#if defined(HAVE_SKIN_FX) && defined(HAVE_LCD_COLOR)
#define ROUNDED_SELECTOR    /* the colour bar drawn rounded */
static int style_line(struct screen *display, int x, int y, struct line_desc *line);
static bool rounded_bar(struct screen *display, int x, int y, int bar_height,
                        unsigned colour);
static void rounded_cap(struct screen *display, int y, int bar_height,
                        unsigned colour);
#else
static void style_line(struct screen *display, int x, int y, struct line_desc *line);
#endif

static void put_text(struct screen *display, int x, int y, struct line_desc *line,
                      const char *text, bool prevent_scroll, int text_skip_pixels);

struct line_desc_scroll {
    struct line_desc desc;
    bool used;
};

#ifdef HAVE_LCD_ROUNDED_CORNERS
/* A line flagged clear_corners stays on the part of its row that the
 * panel's rounded corners leave visible: it starts right of the left
 * corner, and the viewport's width shrinks to clear the right one.
 * Right-aligned (RTL) text starts at the right, so the narrower width
 * clears its start; its far end can still meet the left corner. x may be
 * NULL when the line's start is already placed. */
static void clear_corners(struct screen *display, const struct viewport *vp,
                          int y, const struct line_desc *line,
                          int *x, int *width)
{
    if (line->clear_corners && display->screen_type == SCREEN_MAIN)
    {
        int height = line->height == -1 ? display->getcharheight()
                                        : line->height;
        int left, right;
        viewport_corner_insets(vp->y + y, height, &left, &right);
        if (x && !VP_IS_RTL(vp))
            *x = MAX(*x, left - vp->x);
        right -= LCD_WIDTH - (vp->x + vp->width);
        if (right > 0)
            *width = vp->width - right;
    }
}
#endif

/* Allocate MAX_LINES+1 because at the time get_line_desc() is called
 * the scroll engine did not yet determine that it ran out of lines
 * (because puts_scroll_func() wasn't called yet. Therefore we can
 * run out of lines before setting the used field. By allocating
 * one item more we can survive that point and set used to false
 * if the scroll engine runs out of lines */
static struct line_desc_scroll lines[MAX_LINES+1];

static struct line_desc_scroll *get_line_desc(void)
{
    static unsigned line_index;
    struct line_desc_scroll *this;

    do
    {
        this = &lines[line_index++];
        if (line_index >= ARRAYLEN(lines))
            line_index = 0;
    } while (this->used);

    return this;
}

static void scroller(struct scrollinfo *s, struct screen *display)
{
    /* style_line() expects the entire line rect, including padding, to
     * draw selector properly across the text+padding. however struct scrollinfo
     * has only the rect for the text itself, which is off depending on the
     * line padding. this needs to be corrected for calling style_line().
     * The alternative would be to really redraw only the text area,
     * but that would complicate the code a lot */ 
    struct line_desc_scroll *line = s->userdata;
    if (!s->line)
    {
        line->used = false;
    }
    else
    {
#ifdef HAVE_LCD_ROUNDED_CORNERS
        /* draw into a narrowed copy: this runs in the scroll thread, and
         * the UI thread owns the line's viewport */
        struct viewport *vp = *display->current_viewport;
        struct viewport clip = *vp;
        clear_corners(display, vp,
                      s->y - (line->desc.height/2 - display->getcharheight()/2),
                      &line->desc, NULL, &clip.width);
        display->set_viewport_ex(&clip, 0);
#endif
#ifdef ROUNDED_SELECTOR
        int y = s->y - (line->desc.height/2 - display->getcharheight()/2);
        int rounded = style_line(display, s->x, y, &line->desc);
        put_text(display, s->x, s->y, &line->desc, s->line, true, s->offset);
        if (rounded)
            rounded_cap(display, y, rounded, line->desc.line_color);
#else
        style_line(display, s->x, s->y - (line->desc.height/2 - display->getcharheight()/2), &line->desc);
        put_text(display, s->x, s->y, &line->desc, s->line, true, s->offset);
#endif
#ifdef HAVE_LCD_ROUNDED_CORNERS
        display->set_viewport_ex(vp, 0);
#endif
    }
}

static void scroller_main(struct scrollinfo *s)
{
    scroller(s, &screens[SCREEN_MAIN]);
}

#ifdef HAVE_REMOTE_LCD
static void scroller_remote(struct scrollinfo *s)
{
    scroller(s, &screens[SCREEN_REMOTE]);
}
#endif

static void (*scrollers[NB_SCREENS])(struct scrollinfo *s) = {
    scroller_main,
#ifdef HAVE_REMOTE_LCD
    scroller_remote,
#endif
};

static void put_icon(struct screen *display, int x, int y,
                     struct line_desc *line,
                     enum themable_icons icon)
{
    unsigned drmode = DRMODE_FG;
    /* Need to change the drawmode:
     * mono icons should behave like text, inverted on the selector bar
     * native (colored) icons should be drawn as-is */
    if (get_icon_format(display->screen_type) == FORMAT_MONO && (line->style & STYLE_INVERT))
        drmode = DRMODE_SOLID | DRMODE_INVERSEVID;

    display->set_drawmode(drmode);
#ifdef HAVE_SKIN_FX
    if (global_settings.icon_tint && display->depth > 1)
    {
        /* the foreground is the line's text colour here: keep it on the
         * selector, use the tint colour elsewhere */
        unsigned fg = display->get_foreground();
        bool selected = line->style & (STYLE_INVERT|STYLE_COLORBAR|STYLE_GRADIENT);
        if (!selected)
            display->set_foreground(global_settings.icon_tint_color);
        screen_put_iconxy_tinted(display, x, y, icon);
        display->set_foreground(fg);
        return;
    }
#endif
    screen_put_iconxy(display, x, y, icon);
}


static void put_text(struct screen *display,
                      int x, int y, struct line_desc *line,
                      const char *text, bool prevent_scroll,
                      int text_skip_pixels)
{
    /* set drawmode because put_icon() might have changed it */
    unsigned drmode = DRMODE_FG;
    if (line->style & STYLE_INVERT)
        drmode = DRMODE_SOLID | DRMODE_INVERSEVID;

    display->set_drawmode(drmode);

    if (line->scroll && !prevent_scroll)
    {
        bool scrolls;
        struct line_desc_scroll *line_data = get_line_desc();
        line_data->desc = *line;
        /* precalculate to avoid doing it in the scroller, it's save to
         * do this on the copy of the original line_desc*/
        if (line_data->desc.height == -1)
            line_data->desc.height = display->getcharheight();
        scrolls = display->putsxy_scroll_func(x, y, text,
            scrollers[display->screen_type], line_data, text_skip_pixels);
        line_data->used = scrolls;
    }
    else
        display->putsxy_scroll_func(x, y, text, NULL, NULL, text_skip_pixels);
}

/* A line consists of:
 * |[Ss]|[i]|[Ss]|[t]|, where s is empty space (pixels), S is empty space
 * (n space characters), i is an icon and t is the text.
 *
 * All components are optional. However, even if none are specified the whole
 * line will be cleared and redrawn.
 *
 * For empty space with the width of an icon use i and pass Icon_NOICON as
 * corresponding argument.
 */
static void print_line(struct screen *display,
                      int x, int y, struct line_desc *line,
                      const char *fmt, va_list ap)
{
    const char *str;
    bool num_is_valid;
    int ch, num, height;
    int xpos = x;
    int icon_y, icon_h, icon_w;
    enum themable_icons icon;
    char tempbuf[MAX_PATH+32];
    unsigned int tempbuf_idx;
    int max_width = display->getwidth();

    height = line->height == -1 ? display->getcharheight() : line->height;
    icon_h = get_icon_height(display->screen_type);
    icon_w = get_icon_width(display->screen_type);
    tempbuf_idx = 0;
    /* For the icon use a differnet calculation which to round down instead.
     * This tends to align better with the font's baseline for small heights.
     * A proper aligorithm would take the baseline into account but this has
     * worked sufficiently well for us (fix this if needed) */
    icon_y = y + (height - icon_h)/2;
    /* vertically center string on the line
     * x/2 - y/2 rounds up compared to (x-y)/2 if one of x and y is odd */
    y += height/2 - display->getcharheight()/2;

    /* parse format string */
    while (xpos < max_width)
    {
        ch = *fmt++;
        /* need to check for escaped '$' */
        if (ch == '$' && *fmt != '$')
        {
            /* extra flag as num == 0 can be valid */
            num_is_valid = false;
            num = 0;
            if (tempbuf_idx)
            {   /* flush pending inline text */
                tempbuf_idx = tempbuf[tempbuf_idx] = 0;
                put_text(display, xpos, y, line, tempbuf, false, 0);
                xpos += display->getstringsize(tempbuf, NULL, NULL);
                if (xpos >= max_width)
                    return;
            }
next:
            ch = *fmt++;
            switch(ch)
            {
                case '*': /* num from parameter list */
                    num = va_arg(ap, int);
                    num_is_valid = true;
                    goto next;

                case 'i': /* icon (without pad) */
                case 'I': /* icon with pad */
                    if (ch == 'i')
                        num = 0;
                    else /* 'I' */
                        if (!num_is_valid)
                            num = 1;
                    icon = va_arg(ap, int);
                    /* draw it, then skip over */
                    if (icon != Icon_NOICON)
                        put_icon(display, xpos + num, icon_y, line, icon);
                    xpos += icon_w + num*2;
                    break;

                case 'S':
                    if (!num_is_valid)
                        num = 1;
                    xpos += num * display->getcharwidth();
                    break;

                case 's':
                    if (!num_is_valid)
                        num = 1;
                    xpos += num;
                    break;

                case 't':
                    str = va_arg(ap, const char *);
                    put_text(display, xpos, y, line, str, false, num);
                    xpos += display->getstringsize(str, NULL, NULL);
                    break;

                default:
                    if (LIKELY(isdigit(ch)))
                    {
                        num_is_valid = true;
                        num = 10*num + ch - '0';
                        goto next;
                    }
                    else
                    {
                        /* any other character here is an erroneous format string */
                        display->putsxyf(xpos, y, "<E:%c>", ch);
                        /* Don't consider going forward, fix the caller */
                        return;
                    }
            }
        }
        else
        {   /* handle string constant in format string */
            if (tempbuf_idx < sizeof(tempbuf)-1)
            {
                tempbuf[tempbuf_idx++] = ch;
            }
            else if (tempbuf_idx == sizeof(tempbuf)-1)
            {
                tempbuf[tempbuf_idx++] = '\0';
                DEBUGF("%s ", ch ? "put_line: String truncated" : "");
            }
            if (!ch)
            {   /* end of format string. flush pending inline string, if any */
                if (tempbuf[0])
                    put_text(display, xpos, y, line, tempbuf, false, 0);
                return;
            }
            else if (ch == '$')
                fmt++; /* escaped '$', display just once */
        }
    }
}

#ifdef ROUNDED_SELECTOR
/* the colour bar's inset from the list's sides, and a quarter of that from
 * the row's edges */
static int bar_inset(int width)
{
    return MIN(MAX(global_settings.selector_inset, 0), width / 4);
}

static int bar_vinset(int inset, int bar_height)
{
    return MIN(inset / 4, bar_height / 8);
}

/* the colour bar as a rounded rectangle, inset (bar_inset()), optionally
 * outlined (Breeze). The scroller redraws from the text's x: clip there, so
 * the icon and the left corners stay. */
static bool rounded_bar(struct screen *display, int x, int y, int bar_height,
                        unsigned colour)
{
    struct viewport *vp = display->set_viewport_ex(NULL, 0);
    struct viewport clip;
    int width = vp->width;
    int inset = bar_inset(width);
    int vinset = bar_vinset(inset, bar_height);
    int r = global_settings.selector_radius;

    display->set_viewport_ex(vp, 0);
    if (display->screen_type != SCREEN_MAIN || r <= 0 || x >= width)
        return false;
    clip = *vp;
    clip.x += x;
    clip.width -= x;
    display->set_viewport_ex(&clip, 0);
    int bx = inset - x, by = y + vinset;
    int bw = width - 2 * inset, bh = bar_height - 2 * vinset;
    int ol = MIN(MAX(global_settings.selector_outline, 0), bh / 4);
    if (ol > 0)
    {
        fill_rounded_rect(&clip, bx, by, bw, bh, r,
                          global_settings.selector_outline_color, true);
        fill_rounded_rect(&clip, bx + ol, by + ol, bw - 2 * ol, bh - 2 * ol,
                          MAX(0, r - ol), colour, false);
    }
    else
        fill_rounded_rect(&clip, bx, by, bw, bh, r, colour, true);
    display->set_viewport_ex(vp, 0);
    display->set_drawmode(DRMODE_FG);
    return true;
}

/* the bar's right end again, over text that ran into its curve */
static void rounded_cap(struct screen *display, int y, int bar_height,
                        unsigned colour)
{
    int width = display->getwidth();
    int inset = bar_inset(width);
    /* as the bar draws it: a large setting is clamped to the bar */
    int r = rounded_radius(global_settings.selector_radius, width - 2 * inset,
                           bar_height - 2 * bar_vinset(inset, bar_height));

    /* text also ran on past the bar, into the inset: clear it to what's
     * behind (the backdrop where there is one) */
    display->set_drawmode(DRMODE_SOLID | DRMODE_INVERSEVID);
    display->fillrect(width - inset, y, inset, bar_height);
    rounded_bar(display, width - inset - MAX(r / 2, 4), y, bar_height, colour);
}

/* where a line's text starts when nothing (icon, cursor) comes before it:
 * clear of the rounded bar's inset and left end, as rounded_cap() keeps
 * the right one. 0 without a rounded bar. */
int line_text_indent(struct screen *display, int height)
{
    int width = display->getwidth();
    int inset = bar_inset(width);
    if (global_settings.selector_radius <= 0)
        return 0;
    if (height <= 0)
        height = display->getcharheight();
    int r = rounded_radius(global_settings.selector_radius, width - 2 * inset,
                           height - 2 * bar_vinset(inset, height));
    return inset + MAX(r / 2, 4);
}
#endif

#ifdef ROUNDED_SELECTOR
/* returns the bar's height when it was drawn rounded (the text's caller
 * then redraws its right end), else 0 */
static int style_line(struct screen *display,
                      int x, int y, struct line_desc *line)
#else
static void style_line(struct screen *display,
                       int x, int y, struct line_desc *line)
#endif
{
    int style = line->style;
    int width = display->getwidth();
    int height = line->height == -1 ? display->getcharheight() : line->height;
    int bar_height = height;

    /* mask out gradient and colorbar styles for non-color displays */
    if (display->depth < 16 && (style & (STYLE_COLORBAR|STYLE_GRADIENT)))
    {
        style &= ~(STYLE_COLORBAR|STYLE_GRADIENT);
        style |= STYLE_INVERT;
    }

    if (line->separator_height > 0 && (line->line == line->nlines-1))
    {
        int sep_height = MIN(line->separator_height, height);
        display->set_drawmode(DRMODE_FG);
#ifdef HAVE_LCD_COLOR
        display->set_foreground(global_settings.list_separator_color);
#endif
        display->fillrect(x, y + height - sep_height, width, sep_height);
        bar_height -= sep_height;
#ifdef HAVE_LCD_COLOR
        display->set_foreground(global_settings.fg_color);
#endif
    }

    /* mask out gradient and colorbar styles for non-color displays */
    if (display->depth < 16)
    {
        if (style & (STYLE_COLORBAR|STYLE_GRADIENT))
        {
            style &= ~(STYLE_COLORBAR|STYLE_GRADIENT);
            style |= STYLE_INVERT;
        }
        style &= ~STYLE_COLORED;
    }

    switch (style & _STYLE_DECO_MASK)
    {
#ifdef HAVE_LCD_COLOR
        case STYLE_GRADIENT:
            display->set_drawmode(DRMODE_FG);
            display->gradient_fillrect_part(x, y, width, bar_height,
                                            line->line_color,
                                            line->line_end_color,
                                            height*line->nlines,
                                            height*line->line);
            break;
        case STYLE_COLORBAR:
#ifdef ROUNDED_SELECTOR
            if (rounded_bar(display, x, y, bar_height, line->line_color))
            {
                display->set_foreground(line->text_color);
                return bar_height;
            }
#endif
            /*display->set_drawmode(DRMODE_FG);*/
            display->set_foreground(line->line_color);
            /*display->fillrect(x, y, width - x, bar_height);*/
            /* Fall through */
#endif
        case STYLE_INVERT:
            display->set_drawmode(DRMODE_FG);
            display->fillrect(x, y, width - x, bar_height);
            break;
        case STYLE_DEFAULT: default:
            display->set_drawmode(DRMODE_BG | DRMODE_INVERSEVID);
            display->fillrect(x, y, width - x, bar_height);
            break;
        case STYLE_NONE:
            break;
    }
#if (LCD_DEPTH > 1 || (defined(LCD_REMOTE_DEPTH) && LCD_REMOTE_DEPTH > 1))
    /* prepare fg and bg colors for text drawing, be careful to not
     * override any previously set colors unless mandated by the style */
    if (display->depth > 1)
    {
        if (style & STYLE_COLORED)
        {
            if (style & STYLE_INVERT)
                display->set_background(line->text_color);
            else
                display->set_foreground(line->text_color);
        }
        else if (style & (STYLE_GRADIENT|STYLE_COLORBAR))
            display->set_foreground(line->text_color);
    }
#endif
#ifdef ROUNDED_SELECTOR
    return 0;
#endif
}

void vput_line(struct screen *display,
              int x, int y, struct line_desc *line,
              const char *fmt, va_list ap)
{
#if (LCD_DEPTH > 1 || (defined(LCD_REMOTE_DEPTH) && LCD_REMOTE_DEPTH > 1))
    /* push and pop fg and bg colors as to not compromise unrelated lines */
    unsigned fg = 0, bg = 0; /* shut up gcc */
    if (display->depth > 1 && line->style > STYLE_INVERT)
    {
        fg = display->get_foreground();
        bg = display->get_background();
    }
#endif
#ifdef HAVE_LCD_ROUNDED_CORNERS
    /* narrowed in place: a scrolling line keeps this viewport */
    struct viewport *vp = *display->current_viewport;
    int vp_width = vp->width;
    clear_corners(display, vp, y, line, &x, &vp->width);
#endif
#ifdef ROUNDED_SELECTOR
    int rounded = style_line(display, x, y, line);
    print_line(display, x, y, line, fmt, ap);
    if (rounded)
        rounded_cap(display, y, rounded, line->line_color);
#else
    style_line(display, x, y, line);
    print_line(display, x, y, line, fmt, ap);
#endif
#ifdef HAVE_LCD_ROUNDED_CORNERS
    vp->width = vp_width;
#endif
#if (LCD_DEPTH > 1 || (defined(LCD_REMOTE_DEPTH) && LCD_REMOTE_DEPTH > 1))
    if (display->depth > 1 && line->style > STYLE_INVERT)
    {
         display->set_drawinfo(DRMODE_SOLID, fg, bg);
    }
    else
#endif
    display->set_drawmode(DRMODE_SOLID);
}

void put_line(struct screen *display,
              int x, int y, struct line_desc *line,
              const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vput_line(display, x, y, line, fmt, ap);
    va_end(ap);
}
