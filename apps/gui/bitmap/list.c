/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2007 by Jonathan Gordon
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

/* This file contains the code to draw the list widget on BITMAP LCDs. */

#include "config.h"
#include "system.h"
#include "lcd.h"
#include "font.h"
#include "button.h"
#include "string.h"
#include "settings.h"
#include "kernel.h"
#include "file.h"

#include "action.h"
#include "screen_access.h"
#include "list.h"
#include "scrollbar.h"
#include "lang.h"
#include "sound.h"
#include "misc.h"
#include "viewport.h"
#include "statusbar-skinned.h"
#include "debug.h"
#include "line.h"
#include "fixedpoint.h"
#include "gui/transition.h"
#ifdef HAVE_TOUCH_FLING
#include "touchscreen.h"
#include "devlog.h"
#include "gui/spring.h"
#endif

#define ICON_PADDING 1
#define ICON_PADDING_S "1"

#ifdef HAVE_TOUCHSCREEN
/* used in gui_synclist->scroll_mode */
enum {
    SCROLL_NONE = 0,        /* no scrolling */
    SCROLL_BAR,             /* scroll by using the scrollbar */
    SCROLL_SWIPE,           /* scroll by wiping over the screen */
    SCROLL_KINETIC,         /* state after releasing swipe */
#ifdef HAVE_TOUCH_FLING
    SCROLL_RESTING,         /* a touch scroll ended: no row shows selected */
#endif
};
#endif

/* these are static to make scrolling work */
static struct viewport list_text[NB_SCREENS], title_text[NB_SCREENS];

#ifdef HAVE_TOUCH_FLING
/* How far the touched list is drawn past an end (the ends' give, below):
 * down past its top when positive, up past its bottom when negative */
static struct {
    struct gui_synclist *list;
    int over;
} edge;

static int edge_over(const struct gui_synclist *list)
{
    return edge.list == list && list->scroll_mode != SCROLL_NONE ? edge.over : 0;
}

/* under the finger, its scrollbar's or coasting */
static bool list_moving(const struct gui_synclist *list)
{
    return list->scroll_mode == SCROLL_SWIPE ||
           list->scroll_mode == SCROLL_BAR ||
           list->scroll_mode == SCROLL_KINETIC;
}
#endif

#ifdef HAVE_LCD_VSCROLL
/* A moving list's frames (list_draw_moved()): the list list_draw() drew
 * whole last, moving, and how: its rows' position (y_pos less the ends'
 * give), its viewport and title, the items' rows (list_text), its
 * scrollbar's columns (width 0: none) and knob's rows, and the scrollbar's
 * runs of rows a band frame drew (but the band's); then the rows of
 * list_text that list_draw() is to draw (band_height 0: the whole list),
 * moved by band_dy */
#define SB_RUNS 7
static struct {
    struct gui_synclist *list;          /* NULL: the next frame draws it whole */
    int pos;
    struct viewport parent, vp;         /* (their places) */
    bool title;
    int sb_x, sb_width;
    int knob, knob_size;
    int sb_runs, sb_run[SB_RUNS][2];
    long tick;
#ifdef LCD_VSCROLL_PLAIN_BACKDROP
    bool looked, plain;                 /* the backdrop is one colour behind vp */
#endif
#ifdef LCD_VSCROLL_PACED
    bool sent;                          /* the last frame was a moved one */
    bool waits;                         /* a whole one that isn't sent yet */
#endif
} moved;
static int band_top, band_height, band_dy;

#ifdef LCD_VSCROLL_PLAIN_BACKDROP
/* The backdrop, if any, shows one colour in the rows [Y, Y + HEIGHT): but for
 * the dither of a picture's loading, a step of the panel's in each channel */
static bool backdrop_plain(int y, int height)
{
    const fb_data *p = lcd_get_backdrop();
    if (!p)
        return true;
    p += y * LCD_WIDTH;
    fb_data last = *p;
    int r0 = 31, r1 = 0, g0 = 63, g1 = 0, b0 = 31, b1 = 0;
    for (int i = 0; i < height * LCD_WIDTH; i++)
    {
        if (i && p[i] == last)
            continue;
        last = p[i];
        const int r = last >> 11, g = last >> 5 & 63, b = last & 31;
        r0 = MIN(r0, r); r1 = MAX(r1, r);
        g0 = MIN(g0, g); g1 = MAX(g1, g);
        b0 = MIN(b0, b); b1 = MAX(b1, b);
        if (r1 - r0 > 1 || g1 - g0 > 1 || b1 - b0 > 1)
            return false;
    }
    return true;
}
#endif
#ifdef HAVE_LCD_VSCROLL_SWITCH
int lcd_dev_moved;
#endif

/* A band frame's scrollbar in VP (the bar at X in it). The panel moved the
 * bar's column with the rows, so only the rows where that differs from the
 * bar now are drawn: its ends, the rows the ends moved to, the knob's old
 * and new edges, and the band's. Drawing it all took 5 ms of a 17 ms
 * refresh, sending it 2: a row at a time each. */
static void band_scrollbar(struct screen *display, struct viewport *vp,
                           int x, int items, int min, int max, int knob,
                           int knob_size)
{
    const int h = vp->height, dy = band_dy;
    const int o0 = moved.knob - dy, o1 = moved.knob + moved.knob_size - dy;
    const int k1 = knob + knob_size;
    int run[SB_RUNS][2] = {
        {0, 1}, {h - 1, h}, {-dy, 1 - dy}, {h - 1 - dy, h - dy},
        {MIN(o0, knob), MAX(o0, knob)}, {MIN(o1, k1), MAX(o1, k1)},
        {band_top, band_top + band_height},
    };
    int n = 0;
    for (int i = 0; i < SB_RUNS; i++)
    {
        const int r0 = MAX(run[i][0], 0), r1 = MIN(run[i][1], h);
        if (r0 >= r1)
            continue;
        int j = n++;                    /* in order of first row */
        for (; j > 0 && run[j - 1][0] > r0; j--)
        {
            run[j][0] = run[j - 1][0];
            run[j][1] = run[j - 1][1];
        }
        run[j][0] = r0;
        run[j][1] = r1;
    }
    moved.sb_runs = 0;
    for (int i = 0; i < n; )
    {
        const int r0 = run[i][0];
        int r1 = run[i][1];
        for (i++; i < n && run[i][0] <= r1; i++)
            r1 = MAX(r1, run[i][1]);
        struct viewport sub = *vp;
        sub.y += r0;
        sub.height = r1 - r0;
        display->set_viewport(&sub);
        display->clear_viewport();
        gui_scrollbar_draw(display, x, -r0, SCROLLBAR_WIDTH - 1, h, items,
                           min, max, VERTICAL);
        moved.sb_run[moved.sb_runs][0] = r0;
        moved.sb_run[moved.sb_runs++][1] = r1;
    }
    display->set_viewport(vp);
}
#endif

/* list-private helpers from the generic list.c (move to header?) */
int gui_list_get_item_offset(struct gui_synclist * gui_list, int item_width,
                             int text_pos, struct screen * display,
                             struct viewport *vp);
bool list_display_title(struct gui_synclist *list, enum screen_type screen);
int list_get_nb_lines(struct gui_synclist *list, enum screen_type screen);

void gui_synclist_scroll_stop(struct gui_synclist *lists)
{
    FOR_NB_SCREENS(i)
    {
        screens[i].scroll_stop_viewport(&list_text[i]);
        screens[i].scroll_stop_viewport(&title_text[i]);
        screens[i].scroll_stop_viewport(lists->parent[i]);
    }
}

/* Draw the list...
    internal screen layout:
        -----------------
        |TI|  title     |   TI is title icon
        -----------------
        | | |            |
        |S|I|            |   S - scrollbar
        | | | items      |   I - icons
        | | |            |
        ------------------

        Note: This image is flipped horizontally when the language is a
        right-to-left one (Hebrew, Arabic)
*/

static int list_icon_width(enum screen_type screen)
{
    return get_icon_width(screen) + ICON_PADDING * 2;
}

static void _default_listdraw_fn(struct list_putlineinfo_t *list_info)
{
    struct screen *display = list_info->display; 
    int x = list_info->x;
    int y = list_info->y;
    int item_indent = list_info->item_indent;
    int item_offset = list_info->item_offset;
    int icon = list_info->icon;
    bool is_selected = list_info->is_selected;
    bool is_title = list_info->is_title;
    bool show_cursor = list_info->show_cursor;
    bool have_icons = list_info->have_icons;
    struct line_desc *linedes = list_info->linedes;
    const char *dsp_text = list_info->dsp_text;

    if (is_title)
    {
        if (have_icons)
            display->put_line(x, y, linedes, "$"ICON_PADDING_S"I$t",
                    icon, dsp_text);
        else
            display->put_line(x, y, linedes, "$t", dsp_text);
    }
    else if (show_cursor && have_icons)
    {
    /* the list can have both, one of or neither of cursor and item icons,
     * if both don't apply icon padding twice between the icons */
        display->put_line(x, y, 
                linedes, "$*s$"ICON_PADDING_S"I$i$"ICON_PADDING_S"s$*t",
                item_indent, is_selected ? Icon_Cursor : Icon_NOICON,
                icon, item_offset, dsp_text);
    }
    else if (show_cursor || have_icons)
    {
        display->put_line(x, y, linedes, "$*s$"ICON_PADDING_S"I$*t", item_indent,
                show_cursor ? (is_selected ? Icon_Cursor:Icon_NOICON):icon,
                item_offset, dsp_text);
    }
    else
    {
#if defined(HAVE_SKIN_FX) && defined(HAVE_LCD_COLOR)
        /* the iconset's cells place the text after an icon; without one
         * it would start in the rounded selector's left end */
        item_indent += line_text_indent(display, linedes->height);
#endif
        display->put_line(x, y, linedes, "$*s$*t", item_indent, item_offset, dsp_text);
    }
}

static bool draw_title(struct screen *display,
                       struct gui_synclist *list,
                       list_draw_item *callback_draw_item)
{
    const int screen = display->screen_type;
    struct viewport *title_text_vp = &title_text[screen];
    struct line_desc linedes = LINE_DESC_DEFINIT;

    if (sb_set_title_text(list->title, list->title_icon, screen))
        return false; /* the sbs is handling the title */
    display->scroll_stop_viewport(title_text_vp);
    if (!list_display_title(list, screen))
        return false;
    *title_text_vp = *(list->parent[screen]);
    linedes.height = list->line_height[screen];
    title_text_vp->height = linedes.height;

#if LCD_DEPTH > 1
    /* XXX: Do we want to support the separator on remote displays? */
    if (display->screen_type == SCREEN_MAIN && global_settings.list_separator_height != 0)
        linedes.separator_height = abs(global_settings.list_separator_height)
                                + (lcd_get_dpi() > 200 ? 2 : 1);
#endif

#ifdef HAVE_LCD_COLOR
    if (list->title_color >= 0)
        linedes.style |= (STYLE_COLORED|list->title_color);
#endif
    linedes.scroll = true;
#ifdef HAVE_LCD_ROUNDED_CORNERS
    linedes.clear_corners = true;
#endif

    display->set_viewport(title_text_vp);
    int icon = list->title_icon;
    int icon_w = list_icon_width(display->screen_type);
    bool have_icons = false;
    if (icon != Icon_NOICON && list->show_icons)
    {
        have_icons = true;
    }

    struct list_putlineinfo_t list_info =
    {
        .x = 0, .y = 0, .item_indent = 0, .item_offset = 0,
         .line = -1, .icon = icon, .icon_width = icon_w,
        .display = display, .vp = title_text_vp, .linedes = &linedes, .list = list,
        .dsp_text = list->title,
        .is_selected = false, .is_title = true, .show_cursor = false,
        .have_icons = have_icons
    };
    callback_draw_item(&list_info);

    return true;
}

#ifdef HAVE_PLUGIN_INFO
/* The list's divider, on the last pixels of the row that ends at BOTTOM */
void list_draw_divider(struct screen *display, int bottom)
{
#if LCD_DEPTH > 1
    const int height = global_settings.list_separator_height ? 2 : 1;
#else
    const int height = 1;
#endif

    display->set_drawmode(DRMODE_SOLID);
#ifdef HAVE_LCD_COLOR
    /* halfway from the background to the text */
    const unsigned fg = global_settings.fg_color, bg = global_settings.bg_color;
    display->set_foreground(LCD_RGBPACK(
        (RGB_UNPACK_RED(fg) + RGB_UNPACK_RED(bg)) / 2,
        (RGB_UNPACK_GREEN(fg) + RGB_UNPACK_GREEN(bg)) / 2,
        (RGB_UNPACK_BLUE(fg) + RGB_UNPACK_BLUE(bg)) / 2));
#endif
    display->fillrect(0, bottom - height, display->getwidth(), height);
#ifdef HAVE_LCD_COLOR
    display->set_foreground(fg);
#endif
}
#endif

void list_draw(struct screen *display, struct gui_synclist *list)
{
    int start, end, item_offset, i;
    const int screen = display->screen_type;
    list_draw_item *callback_draw_item;

    const int list_start_item = list->start_item[screen];
    const bool scrollbar_in_left = (list->scrollbar == SCROLLBAR_LEFT);
    const bool scrollbar_in_right = (list->scrollbar == SCROLLBAR_RIGHT);
    const bool show_cursor = (list->cursor_style == SYNCLIST_CURSOR_NOSTYLE);
    const bool have_icons = list->callback_get_item_icon && list->show_icons;

    struct viewport *parent = (list->parent[screen]);
    struct line_desc linedes = LINE_DESC_DEFINIT;
    bool show_title;
    struct viewport *list_text_vp = &list_text[screen];
    int indent = 0;

    if (list->callback_draw_item != NULL)
        callback_draw_item = list->callback_draw_item;
    else
        callback_draw_item = _default_listdraw_fn;

    struct viewport * last_vp = display->set_viewport(parent);
#ifdef HAVE_LCD_VSCROLL
    /* the rows a scroll brought in: the rest of the screen stays */
    const bool band = band_height > 0;
    if (!band)
#endif
    display->clear_viewport();
    if (!list->scroll_all)
        display->scroll_stop_viewport(list_text_vp);
    *list_text_vp = *parent;
#ifdef HAVE_LCD_VSCROLL
    if (band)
        show_title = moved.title;
    else
#endif
    show_title = draw_title(display, list, callback_draw_item);
    if (show_title)
    {
        int title_height = title_text[screen].height;
        list_text_vp->y += title_height;
        list_text_vp->height -= title_height;
    }

    const int nb_lines = list_get_nb_lines(list, screen);

    linedes.height = list->line_height[screen];
    linedes.nlines = list->selected_size;
#if LCD_DEPTH > 1
    /* XXX: Do we want to support the separator on remote displays? */
    if (display->screen_type == SCREEN_MAIN)
        linedes.separator_height = abs(global_settings.list_separator_height);
#endif
    start = list_start_item;
    end = start + nb_lines;

#ifdef HAVE_TOUCHSCREEN
    /* y_pos needs to be clamped now since it can overflow the maximum
     * in some cases, and we have no easy way to prevent this beforehand */
    int max_y_pos = list->nb_items * linedes.height - list_text[screen].height;
    if (max_y_pos > 0 && list->y_pos > max_y_pos)
        list->y_pos = max_y_pos;

    int draw_offset = list_start_item * linedes.height - list->y_pos;
    /* draw some extra items to not have empty lines at the top and bottom */
    if (draw_offset > 0)
    {
        /* make it negative for more consistent apparence when switching
         * directions */
        draw_offset -= linedes.height;
        if (start > 0)
            start--;
    }
    else if (draw_offset < 0) {
        if(end < list->nb_items)
            end++;
    }

    /* If the viewport is not an exact multiple of the line height, then
     * there will be space for one more partial line. */
    int spare_space = list_text_vp->height - linedes.height * nb_lines;
    if(nb_lines < list->nb_items && spare_space > 0 && end < list->nb_items)
        if(end < list->nb_items)
            end++;
#ifdef HAVE_TOUCH_FLING
    if (screen == SCREEN_MAIN)
        draw_offset += edge_over(list);
#endif
#else
    #define draw_offset 0
#endif

#ifdef HAVE_LCD_VSCROLL
    moved.sb_width = 0;
#endif
    /* draw the scrollbar if its needed */
    if (list->scrollbar != SCROLLBAR_OFF)
    {
        /* if the scrollbar is shown the text viewport needs to shrink */
        if (nb_lines < list->nb_items)
        {
            struct viewport vp = *list_text_vp;
            vp.width = SCROLLBAR_WIDTH;
#ifndef HAVE_TOUCHSCREEN
            /* touchscreens must use full viewport height
             * due to pixelwise rendering */
            vp.height = linedes.height * nb_lines;
#endif
            list_text_vp->width -= SCROLLBAR_WIDTH;
            if (scrollbar_in_right)
                vp.x += list_text_vp->width;
            else /* left */
                list_text_vp->x += SCROLLBAR_WIDTH;
            struct viewport *last = display->set_viewport(&vp);
#ifdef HAVE_LCD_VSCROLL
            moved.sb_x = vp.x;
            moved.sb_width = vp.width;
#endif

#ifndef HAVE_TOUCHSCREEN
            /* button targets go itemwise */
            int scrollbar_items = list->nb_items;
            int scrollbar_min = list_start_item;
            int scrollbar_max = list_start_item + nb_lines;
#else
            /* touchscreens use pixelwise scrolling */
            int scrollbar_items = list->nb_items * linedes.height;
            int scrollbar_min = list->y_pos;
            int scrollbar_max = list->y_pos + list_text_vp->height;
#endif
#ifdef HAVE_LCD_VSCROLL
            int knob, knob_size;
            gui_scrollbar_knob(vp.height, scrollbar_items, scrollbar_min,
                               scrollbar_max, VERTICAL, &knob, &knob_size);
            if (band)
                band_scrollbar(display, &vp, scrollbar_in_left ? 0 : 1,
                               scrollbar_items, scrollbar_min, scrollbar_max,
                               knob, knob_size);
            else
#endif
            gui_scrollbar_draw(display,
                    (scrollbar_in_left? 0: 1), 0, SCROLLBAR_WIDTH-1, vp.height,
                    scrollbar_items, scrollbar_min, scrollbar_max, VERTICAL);
#ifdef HAVE_LCD_VSCROLL
            moved.knob = knob;
            moved.knob_size = knob_size;
#endif
            display->set_viewport(last);
        }
        /* shift everything a bit in relation to the title */
        else if (!VP_IS_RTL(list_text_vp) && scrollbar_in_left)
            indent += SCROLLBAR_WIDTH;
        else if (VP_IS_RTL(list_text_vp) && scrollbar_in_right)
            indent += SCROLLBAR_WIDTH;
    }

#ifdef HAVE_LCD_ROUNDED_CORNERS
    if (screen == SCREEN_MAIN)
    {
        /* The rows run the viewport's full width: the selector, the
         * scrollbar and the text's far end go into the panel's curved
         * corners, which clip them. Only the rows' starts keep to one
         * column, 2 px clear of the curve at the middle of the first and
         * last rows. */
        int h = linedes.height, left, right;
        viewport_corner_insets(list_text_vp->y + h / 2,
                               MAX(nb_lines - 1, 0) * h + 1, &left, &right);
        if (VP_IS_RTL(list_text_vp))
            left = right - (LCD_WIDTH - (list_text_vp->x + list_text_vp->width));
        else
            left -= list_text_vp->x;
        indent = MAX(indent, left + 2);
    }
#endif
    display->set_viewport(list_text_vp);
    int icon_w = list_icon_width(screen);
    int character_width = display->getcharwidth();

    struct list_putlineinfo_t list_info =
    {
        .x = 0, .y = 0, .vp = list_text_vp, .list = list,
        .icon_width = icon_w, .is_title = false, .show_cursor = show_cursor,
        .have_icons = have_icons, .linedes = &linedes, .display = display
    };
#ifdef HAVE_LCD_VSCROLL
    /* static: a line drawn in it could keep it (the scroll engine) */
    static struct viewport band_vp[NB_SCREENS];
    if (band)
    {
        band_vp[screen] = *list_text_vp;
        band_vp[screen].y += band_top;
        band_vp[screen].height = band_height;
        display->set_viewport(&band_vp[screen]);
        display->clear_viewport();
        list_info.vp = &band_vp[screen];
    }
#endif

    for (i=start; i<end && i<list->nb_items; i++)
    {
#ifdef HAVE_LCD_VSCROLL
        if (band)
        {
            const int y = (i - start) * linedes.height + draw_offset;
            if (y + linedes.height <= band_top || y >= band_top + band_height)
                continue;
        }
#endif
        /* do the text */
        enum themable_icons icon;
        unsigned const char *s;
        extern char simplelist_buffer[SIMPLELIST_MAX_LINES * SIMPLELIST_MAX_LINELENGTH];
        /*char entry_buffer[MAX_PATH]; use the buffer from gui/list.c instead */
        unsigned char *entry_name;
        int line = i - start;
        int line_indent = 0;
        int style = STYLE_DEFAULT;
        bool is_selected = false;
        s = list->callback_get_item_name(i, list->data, simplelist_buffer,
                                         sizeof(simplelist_buffer));
        if (P2ID((unsigned char *)s) > VOICEONLY_DELIMITER)
            entry_name = "";
        else
            entry_name = P2STR(s);

        while (*entry_name == '\t')
        {
            line_indent++;
            entry_name++;
        }
        if (line_indent)
        {
            if (list->show_icons)
                line_indent *= icon_w;
            else
                line_indent *= character_width;
        }
        line_indent += indent;

        /* position the string at the correct offset place */
        int item_width,h;
        display->getstringsize(entry_name, &item_width, &h);
        item_offset = gui_list_get_item_offset(list, item_width, indent + (list->show_icons ? icon_w : 0),
                display, list_text_vp);

        /* draw the selected line */
        if(
#ifdef HAVE_TOUCHSCREEN
            /* don't draw it during scrolling */
            list->scroll_mode == SCROLL_NONE &&
#endif
                i >= list->selected_item
                && i <  list->selected_item + list->selected_size)
        {/* The selected item must be displayed scrolling */
#ifdef HAVE_LCD_COLOR
            if (list->selection_color)
            {
                /* Display gradient line selector */
                style = STYLE_GRADIENT;
                linedes.text_color = list->selection_color->text_color;
                linedes.line_color = list->selection_color->line_color;
                linedes.line_end_color = list->selection_color->line_end_color;
            }
            else
#endif
            if (list->cursor_style == SYNCLIST_CURSOR_INVERT
#ifdef HAVE_REMOTE_LCD
                    /* the global_settings.cursor_style check is here to make
                    * sure if they want the cursor instead of bar it will work
                    */
                    || (display->depth < 16 && list->cursor_style)
#endif
            )
            {
                /* Display inverted-line-style */
                style = STYLE_INVERT;
            }
#ifdef HAVE_LCD_COLOR
            else if (list->cursor_style == SYNCLIST_CURSOR_COLOR)
            {
                /* Display colour line selector */
                style = STYLE_COLORBAR;
                linedes.text_color = global_settings.lst_color;
                linedes.line_color = global_settings.lss_color;
            }
            else if (list->cursor_style == SYNCLIST_CURSOR_GRADIENT)
            {
                /* Display gradient line selector */
                style = STYLE_GRADIENT;
                linedes.text_color = global_settings.lst_color;
                linedes.line_color = global_settings.lss_color;
                linedes.line_end_color = global_settings.lse_color;
            }
#endif
            is_selected = true;
        }
        
#ifdef HAVE_LCD_COLOR
        /* if the list has a color callback */
        if (list->callback_get_item_color)
        {
            int c = list->callback_get_item_color(i, list->data);
            if (c >= 0)
            {   /* if color selected */
                linedes.text_color = c;
                style |= STYLE_COLORED;
            }
        }
#endif
        linedes.style = style;
        linedes.scroll = is_selected ? true : list->scroll_all;
        linedes.line = i % list->selected_size;
        icon = list->callback_get_item_icon ?
                    list->callback_get_item_icon(i, list->data) : Icon_NOICON;


        list_info.y = line * linedes.height + draw_offset;
#ifdef HAVE_LCD_VSCROLL
        if (band)
        {
            list_info.y -= band_top;
            linedes.scroll = false;
        }
#endif
        list_info.is_selected = is_selected;
        list_info.item_indent = line_indent;
        list_info.line = i;
        list_info.icon = icon;
        list_info.dsp_text = entry_name;
        list_info.item_offset = item_offset;

        callback_draw_item(&list_info);
#ifdef HAVE_PLUGIN_INFO
        if (i + 1 == list->divider)
            list_draw_divider(display, list_info.y + linedes.height);
#endif
    }
    display->set_viewport(last_vp);
#ifdef HAVE_LCD_VSCROLL
    if (!band && screen == SCREEN_MAIN)
    {
#ifdef LCD_VSCROLL_PLAIN_BACKDROP
        /* looked at once a movement (a few ms) */
        if (!list_moving(list))
            moved.looked = false;
        else if (!moved.looked || moved.vp.y != list_text_vp->y ||
                 moved.vp.height != list_text_vp->height)
        {
            moved.plain = backdrop_plain(list_text_vp->y, list_text_vp->height);
            moved.looked = true;
        }
#endif
#ifdef LCD_VSCROLL_PACED
        moved.sent = false;
        moved.waits = true;
#endif
        moved.list = list_moving(list) ? list : NULL;
        moved.pos = list->y_pos - edge_over(list);
        moved.parent = *parent;
        moved.vp = *list_text_vp;
        moved.title = show_title;
        moved.tick = current_tick;
    }
#endif
}

#ifdef HAVE_LCD_VSCROLL
/* A frame of a list that moves under the finger, its scrollbar's or
 * coasting: the rows already drawn move with the panel's own scroll
 * (lcd_vscroll()), and only the rows that come in and the scrollbar are
 * drawn and sent. A whole frame took ~24 ms to draw (code from flash) and
 * ~19 to send. Not over a backdrop or with other viewports beside it (the
 * panel moves whole rows), nor where the last frame is not the one before
 * this (something else may have drawn since). False: draw it whole. */
bool list_draw_moved(struct screen *display, struct gui_synclist *list,
                     bool whole)
{
    struct gui_synclist *last = moved.list;
    moved.list = NULL;                  /* list_draw() notes it again */
    const struct viewport *parent = list->parent[SCREEN_MAIN];
    const struct viewport *vp = &moved.vp;
    if (whole || display->screen_type != SCREEN_MAIN || last != list ||
#ifdef LCD_VSCROLL_PACED
        moved.waits ||
#endif
        !list_moving(list) || TIME_AFTER(current_tick, moved.tick + HZ / 10) ||
        parent->x != 0 || parent->width != LCD_WIDTH ||
        parent->y != moved.parent.y || parent->height != moved.parent.height ||
#ifdef HAVE_LCD_VSCROLL_SWITCH
        !lcd_vscroll_way ||
#endif
#ifdef LCD_VSCROLL_PLAIN_BACKDROP
        !moved.plain)
#else
        lcd_get_backdrop())
#endif
        return false;
    /* list_draw()'s bound */
    const int max_y_pos = list->nb_items * list->line_height[SCREEN_MAIN] -
                          vp->height;
    if (max_y_pos > 0 && list->y_pos > max_y_pos)
        list->y_pos = max_y_pos;
    const int pos = list->y_pos - edge_over(list);
    const int dy = pos - moved.pos;
    if (abs(dy) >= vp->height / 2)
        return false;
    if (dy)
    {
        /* a line that scrolls would be drawn where it was */
        display->scroll_stop_viewport(&list_text[SCREEN_MAIN]);
        lcd_vscroll(vp->y, vp->height, dy);
        band_top = dy > 0 ? vp->height - dy : 0;
        band_height = abs(dy);
        band_dy = dy;
        moved.sb_runs = 0;
        list_draw(display, list);
        band_height = 0;
        display->update_rect(0, vp->y + band_top, LCD_WIDTH, abs(dy));
        for (int i = 0; moved.sb_width && i < moved.sb_runs; i++)
        {
            const int r0 = moved.sb_run[i][0], r1 = moved.sb_run[i][1];
            if (r0 < band_top || r1 > band_top + band_height)
                display->update_rect(moved.sb_x, vp->y + r0, moved.sb_width,
                                     r1 - r0);
        }
    }
#ifdef LCD_VSCROLL_PACED
    else
        lcd_vscroll(vp->y, vp->height, 0);      /* waits for the next refresh */
    moved.sent = true;
#endif
#ifdef HAVE_LCD_VSCROLL_SWITCH
    lcd_dev_moved++;
#endif
    moved.list = list;
    moved.pos = pos;
    moved.tick = current_tick;
    return true;
}

#ifdef SB_WAITS_FOR_LIST
/* A list moves under the finger or coasts, its last frame just drawn (the
 * list itself may be gone by now) */
bool list_in_motion(const struct screen *display)
{
    return display->screen_type == SCREEN_MAIN && moved.list &&
           !TIME_AFTER(current_tick, moved.tick + HZ / 10);
}
#endif

#ifdef LCD_VSCROLL_PACED
/* The screen without the rows of a list that moves with the panel's scroll:
 * list_draw_moved() has sent those. False: no such list, all is to be sent */
bool list_update_around(struct screen *display)
{
    moved.waits = false;                /* the caller sends the rest */
    if (display->screen_type != SCREEN_MAIN || !moved.list || !moved.sent ||
        TIME_AFTER(current_tick, moved.tick + HZ / 10))
        return false;
    const int bottom = moved.vp.y + moved.vp.height;
    display->update_rect(0, 0, LCD_WIDTH, moved.vp.y);
    display->update_rect(0, bottom, LCD_WIDTH, LCD_HEIGHT - bottom);
    return true;
}
#endif
#endif

#if defined(HAVE_TOUCHSCREEN)
/* This needs to be fixed if we ever get more than 1 touchscreen on a target. */

static void do_touch_scroll(struct gui_synclist *gui_list, int new_y_pos)
{
    if (new_y_pos < 0)
        new_y_pos = 0;

    int line_height = gui_list->line_height[SCREEN_MAIN];
    int new_start = new_y_pos / line_height;
    int nb_lines = list_get_nb_lines(gui_list, SCREEN_MAIN);
    if (new_start > gui_list->nb_items - nb_lines)
    {
        new_start = gui_list->nb_items - nb_lines;
        new_y_pos = new_start * line_height;
    }

    int new_item = new_start + nb_lines/2;
    if (gui_list->selected_size > 1)
        new_item -= new_item % gui_list->selected_size;

    gui_list->selected_item = new_item;
    gui_list->start_item[SCREEN_MAIN] = new_start;
    gui_list->y_pos = new_y_pos;
}

/* Handle touch scrolling using the scrollbar. Pass the screen y-coordinate
 * of the current touch position. */
static int scrollbar_scroll(struct gui_synclist *gui_list, int y)
{
    const enum screen_type screen = SCREEN_MAIN;
    const int nb_lines = list_get_nb_lines(gui_list, screen);

    if (nb_lines < gui_list->nb_items)
    {
        const int line_height = gui_list->line_height[screen];
        int bar_height = list_text[screen].height;
        int bar_y = y - list_text[screen].y;

        if (bar_y < 0)
            bar_y = 0;
        else if(bar_y >= bar_height)
            bar_y = bar_height - 1;

        int new_y_pos = (bar_y * gui_list->nb_items * line_height) / bar_height;
        new_y_pos -= (nb_lines * line_height) / 2;

        do_touch_scroll(gui_list, new_y_pos);

        return ACTION_REDRAW;
    }

    return ACTION_NONE;
}

#ifndef HAVE_TOUCH_FLING
/* Handle swipe scrolling on a list. 'delta' is the distance to scroll
 * relative to gui_list->scroll_base_y, which should be set up at the
 * beginning of scrolling. */
static int swipe_scroll(struct gui_synclist *gui_list, int delta)
{
    /* nothing to do if the list does not scroll */
    const int nb_lines = list_get_nb_lines(gui_list, SCREEN_MAIN);
    if (nb_lines >= gui_list->nb_items)
        return ACTION_NONE;

    do_touch_scroll(gui_list, gui_list->scroll_base_y - delta);

    return ACTION_REDRAW;
}

/* kinetic scrolling, based on
 *
 * v = a*t + v0 and ds = v*dt
 *
 * In each (fixed interval) timeout, the list is advanced by ds, then
 * the v is reduced by a.
 * This way we get a linear and smooth deceleration of the scrolling
 *
 * As v is the difference of distance per time unit, v is passed (as
 * pixels moved since the last call) to the scrolling function which takes
 * care of the pixel accurate drawing
 *
 * v0 is dertermined by averaging the last 4 movements of the list
 * (the pixel and time difference is used to compute each v)
 *
 * influenced by http://stechz.com/tag/kinetic/
 * We take the easy and smooth first approach (until section "Drawbacks"),
 * since its drawbacks don't apply for us since our timers seem to be
 * relatively accurate
 */

#define SIGN(a) ((a) < 0 ? -1 : 1)
#define RELOAD_INTERVAL (HZ/25)
#define RELOAD_INTERVAL_FP ((RELOAD_INTERVAL << LIST_KINETIC_FRACBITS) / HZ)

struct kinetic_cb_data {
    struct gui_synclist *list;
    long velocity;
    long distance;
    long scroll_duration;
    long press_duration;
};

struct kinetic {
    /* callback for performing the scroll animation */
    struct kinetic_cb_data cb_data;
    struct timeout tmo;
};

static struct kinetic kinetic;
static struct gesture_vel list_gvel;
#endif /* !HAVE_TOUCH_FLING */

/*
 * NOTE: defaults were chosen for the Shanling Q1, and may need
 *       tuning for other devices
 */

const struct list_kinetic_scroll_settings list_kinetic_scroll_accel_default = {
    .a0 = 200 << LIST_KINETIC_FRACBITS,         /* 200.0 */
    .a1 = (6 << LIST_KINETIC_FRACBITS) / 5,     /* 1.2 */
};

const struct list_kinetic_scroll_settings list_kinetic_scroll_brake_default = {
    .a0 = 200 << LIST_KINETIC_FRACBITS,         /* 200.0 */
    .a1 = (1 << LIST_KINETIC_FRACBITS) / 2,     /* 0.5 */
};

const struct list_kinetic_scroll_settings list_kinetic_scroll_decel_default = {
    .a0 = 2000 << LIST_KINETIC_FRACBITS,        /* 2000.0 */
    .a1 = (1 << LIST_KINETIC_FRACBITS) / 2,     /* 0.5 */
    .delay = 125 * HZ / 1000,                   /* 125 ms */
};

const struct list_kinetic_scroll_settings list_kinetic_scroll_press_default = {
    .a0 = 35000 << LIST_KINETIC_FRACBITS,       /* 35000.0 */
    .a1 = 4 << LIST_KINETIC_FRACBITS,           /* 4.0 */
    .delay = 250 * HZ / 1000,                   /* 250 ms */
};

#ifndef HAVE_TOUCH_FLING
static void kinetic_stop_scrolling(struct kinetic *k, struct gui_synclist *list)
{
    if (k->cb_data.list == list)
    {
        k->cb_data.list = NULL;
        k->cb_data.velocity = 0;
        k->cb_data.distance = 0;
        timeout_cancel(&k->tmo);
    }
}

/* helper for gui/list.c to cancel scrolling if a normal button event comes */
void _gui_synclist_stop_kinetic_scrolling(struct gui_synclist *list)
{
    if (list->scroll_mode == SCROLL_KINETIC)
    {
        kinetic_stop_scrolling(&kinetic, list);
        list->scroll_mode = SCROLL_NONE;
    }
}

static long kinetic_calc_accel(long input, long duration,
                               const struct list_kinetic_scroll_settings *param)
{
    if (duration < param->delay)
        return 0;

    long x1 = input < 0 ? -input : input;
    long r = fp_mul(param->a1, x1, LIST_KINETIC_FRACBITS) +
             param->a0 + (1 << (LIST_KINETIC_FRACBITS - 1));

    return SIGN(input) * r;
}

static int kinetic_callback(struct timeout *tmo)
{
    struct kinetic_cb_data *data = (struct kinetic_cb_data*)tmo->data;
    struct gui_synclist *list = data->list;
    int pixel_diff, action;

    /* deal with cancellation */
    if (!list || list->scroll_mode != SCROLL_KINETIC)
        return 0;

    long abs_vel = data->velocity < 0 ? -data->velocity : data->velocity;
    long vel_sgn = SIGN(data->velocity);

    data->distance += fp_mul(abs_vel, RELOAD_INTERVAL_FP, LIST_KINETIC_FRACBITS);
    data->scroll_duration += RELOAD_INTERVAL;

    pixel_diff = data->distance >> LIST_KINETIC_FRACBITS;
    data->distance -= pixel_diff << LIST_KINETIC_FRACBITS;

    action = swipe_scroll(list, pixel_diff * vel_sgn);
    if (action == ACTION_REDRAW)
    {
        /* force the list to redraw */
        button_queue_post(BUTTON_REDRAW, 0);
    }

    /* calculate and apply deceleration */
    long abs_decel = 0;
    abs_decel += kinetic_calc_accel(abs_vel, data->scroll_duration,
                                    &global_settings.kinetic_scroll_decel);
    abs_decel += kinetic_calc_accel(abs_vel, data->press_duration,
                                    &global_settings.kinetic_scroll_press);
    abs_decel = fp_mul(abs_decel, RELOAD_INTERVAL_FP, LIST_KINETIC_FRACBITS);

    /*
     * Ensure velocity is smoothly reduced to zero to avoid jerky
     * scrolling near the end of scrolling.
     */
    if (abs_vel < (3 << LIST_KINETIC_FRACBITS))
        data->velocity = 0;
    else if (abs_vel < abs_decel)
        data->velocity /= 3;
    else
        data->velocity -= SIGN(data->velocity) * abs_decel;

    /* stop scrolling if we didn't move, it means we hit the end */
    if (list->y_pos == list->scroll_base_y && pixel_diff != 0)
        data->velocity = 0;
    else
        /* update base y since our scroll distance doesn't accumulate. */
        list->scroll_base_y = list->y_pos;

    if (data->velocity == 0)
    {
        list->scroll_mode = SCROLL_NONE;
        return 0;
    }

    return RELOAD_INTERVAL;
}

/* Computes the initial velocity v0 and sets up the timer */
static bool kinetic_start_scrolling(struct kinetic *k, struct gui_synclist *list)
{
    int xvel, yvel;
    gesture_vel_get(&list_gvel, &xvel, &yvel);
    if (yvel == 0)
        return false;

    long yvel_fp = yvel << LIST_KINETIC_FRACBITS;
    int vel_sgn = SIGN(k->cb_data.velocity);

    if (list->scroll_mode == SCROLL_KINETIC)
    {
        long accel;
        if (SIGN(yvel) == vel_sgn)
            accel = kinetic_calc_accel(k->cb_data.velocity, LONG_MAX,
                                       &global_settings.kinetic_scroll_accel);
        else
            accel = -kinetic_calc_accel(k->cb_data.velocity, LONG_MAX,
                                        &global_settings.kinetic_scroll_brake);

        yvel_fp += accel;
    }

    k->cb_data.list = list;
    k->cb_data.velocity += yvel_fp;
    /* also reset distance & scroll duration after a direction change */
    if (list->scroll_mode != SCROLL_KINETIC ||
        vel_sgn != SIGN(k->cb_data.velocity))
    {
        k->cb_data.distance = 0;
        k->cb_data.scroll_duration = 0;
    }

    list->scroll_mode = SCROLL_KINETIC;
    list->scroll_base_y = list->y_pos;
    timeout_register(&k->tmo, kinetic_callback, RELOAD_INTERVAL,
                     (intptr_t)&k->cb_data);
    return true;
}
#else /* HAVE_TOUCH_FLING */
/* Lists that move like a phone's. A drag moves the list from where it
 * passed the touch slop, without a jump, and takes up the slop over the
 * next DRAG_CATCH slops of the drag, so that the list ends under the
 * finger (it lagged by the slop, 2.5 mm: hard to get going, the TS28's
 * hands session). A flick's velocity comes from the
 * touch driver's timed reports (touchscreen_fling()); the list then coasts
 * as Android's do (below), placed by the time at each frame: each frame
 * asks for the next, and the LCD paces them to its refresh. A touch on a coasting
 * list stops it and selects nothing, but a flick from it adds the coast's
 * speed, so that repeated flicks speed through a long list. A touch lights
 * its row only once held still a moment, so that a scroll flashes none,
 * and after a touch scroll no row shows selected until a tap or a key
 * picks one (gui/list.c). */
/* The coast is Android's fling: its OverScroller's spline (a deceleration
 * of gravity at the panel's pixels per inch, inflexion 0.35), in the
 * closed form of Flutter's ClampingScrollSimulation, with D = ln 0.78 /
 * ln 0.9 = 2.3582, but friction 0.0095, not Android's 0.015: its coasts
 * stopped short by hand (the TS28's hands session), these go 1.4x as far
 * and long. fC = 3.0802 px/s^2 per dpi:
 *   T = 0.35 D (0.35 |v| / fC)^(1 / (D - 1)) s,  S = v T / D,
 *   y(t) = y0 + S (1 - (1 - t/T)^D),  v(t) = v (1 - t/T)^(D - 1)
 * At 160 dpi 1000 px/s goes 272 px in 642 ms, 4000 px/s 3020 px in 1.78 s
 * (Android's 194 and 2157 px; iOS's decay, here before, 500 and 2000
 * px). Flings below 50 dp/s
 * stop, above 8000 dp/s are held to it (ViewConfiguration). From AOSP's
 * OverScroller and ViewConfiguration (Apache-2.0) and Flutter's
 * scroll_simulation.dart (BSD-3-Clause), described in the port's notes;
 * the code is this port's own. */
#ifdef LCD_DPI
#define FLING_DPI       LCD_DPI
#else
#define FLING_DPI       lcd_get_dpi()
#endif
#define COAST_MIN       (50 * FLING_DPI / 160)      /* px/s: a slower release just stops */
#define COAST_MAX       (8000 * FLING_DPI / 160)    /* px/s */
#define FLING_D         154548      /* D, Q16 */
#define FLING_D1        89012       /* D - 1, Q16 */
#define FLING_INV_D1    48252       /* 1 / (D - 1), Q16 */
#define FLING_T_US      825375      /* 0.35 D, in us a second */
#define FLING_R         7447        /* 0.35 / fC per dpi, Q16 */
#define COAST_BOOST     (HZ / 3)    /* a flick this soon after a catch adds its speed */
/* The ends give, as a phone's do. A drag past one moves the list less the
 * further it goes: x past the end draws it d x c / (d + x c) past (the
 * rubber band commonly fitted to iOS's, c = 0.55, d the list's height), and
 * letting go springs it back. A coast that reaches an end goes on past it
 * at its speed there and springs back, a bounce as in Flutter's
 * BouncingScrollSimulation. The spring (gui/spring.h) is critically damped
 * at about Flutter's stiffness over mass there (100 / 0.5: w = 14.1 /s),
 *   x(t) = (x0 + (v0 + w x0) t) e^(-w t),
 * so a coast at v0 goes v0 / (w e) past (1000 px/s: 26 px) in 1 / w (71 ms)
 * and is back in about half a second. From Flutter's scroll_simulation.dart
 * and scroll_physics.dart (BSD-3-Clause; there the spring's damping ratio
 * is 1.1); the code is this port's own. */
#define RUBBER_C        55          /* c, % */
#define SPRING_OMEGA    14          /* w, /s */
#define SPRING_OUT_US   (1000000 / SPRING_OMEGA)    /* 1 / w: a bounce's farthest */
#define SPRING_US       1500000     /* the longest a spring runs */
#define SPRING_VMAX     10          /* px/s per px of list: past by at most about a quarter */
#define PRESS_SHOW      (HZ / 10)   /* a touch held still this long lights its row */
#define DRAG_CATCH      2           /* slops of drag that take up the slop */

static struct {
    struct gui_synclist *list;      /* coasting, or NULL */
    bool spring;                    /* springing back to an end (edge.over) */
    unsigned long start;            /* lcd_usec() at the release */
    int from;                       /* y_pos then; the spring's edge.over */
    int velocity;                   /* y_pos's, px/s; the spring's edge.over's */
    unsigned long length;           /* T, us */
    int distance;                   /* S, px */
#ifdef HAVE_DEVLOG
    int frames;
    int far;                        /* the spring's farthest edge.over */
#endif
} coast;

static struct {
    int caught;                     /* the speed of the coast it stopped, or 0 */
    long caught_tick;
    int drag_from;                  /* y where the drag passed the slop */
    bool spent;                     /* it stopped a coast: it selects nothing */
    bool shown;                     /* its row is lit */
} touch;

/* (1 - t/T)^POWER (POWER Q16) at NOW, Q16; 0 at the coast's end */
static int32_t coast_left(unsigned long now, int32_t power)
{
    const unsigned long t = now - coast.start;
    if (t >= coast.length)
        return 0;
    const int32_t w = 65536 - (int32_t)((uint64_t)t * 65536 / coast.length);
    return fp16_exp((int64_t)power * fp16_log(w) >> 16);
}

#ifdef HAVE_DEVLOG
/* How evenly a list moves: the times between two places drawn, in bins of
 * 2 ms, logged at the end of a drag and of a coast. Left out: the first, one
 * in which the finger (or the coast) stayed on its pixel, and of the late
 * ones those a single pixel on, where it may have; a coast counts until it
 * creeps by single pixels */
static struct {
    int mode, at, gaps, longest;
    unsigned long last, start;
    bool still, creeps;
    uint8_t bin[64], creep[64];         /* (a single pixel on) */
} pace;

static void pace_end(void)
{
    int median = 0, late = 0;
    for (int n = 0; median < 63 && (n += pace.bin[median] + pace.creep[median]) * 2 < pace.gaps; )
        median++;
    for (int i = 0; i < 64; i++)
        if (i * 2 > median * 3)
            late += pace.bin[i];
    if (pace.gaps >= 5)
        dev_log("scroll %s: %d gaps, median %d ms, %d late, longest %d ms, %lu ms",
                pace.mode == SCROLL_KINETIC ? "coast" : "drag", pace.gaps,
                median * 2 + 1, late, pace.longest, (pace.last - pace.start) / 1000);
}

void dev_list_pace(const struct gui_synclist *list)
{
    const int mode = list_moving(list) ? list->scroll_mode : SCROLL_NONE;
    const int at = list->y_pos - edge_over(list);
    const unsigned long now = lcd_usec();
    if (mode != pace.mode) {
        if (pace.mode != SCROLL_NONE)
            pace_end();
        memset(&pace, 0, sizeof pace);
        pace.mode = mode;
        pace.at = at;
        pace.still = true;
        pace.last = pace.start = now;
        return;
    }
    if (mode == SCROLL_NONE)
        return;
    if (at == pace.at) {
        pace.still = true;
        return;
    }
    const int ms = (now - pace.last) / 1000;
    if (mode == SCROLL_KINETIC && abs(at - pace.at) <= 1 && pace.gaps)
        pace.creeps = true;
    if (pace.creeps)
        return;
    if (!pace.still && pace.gaps < 250) {
        const bool creep = abs(at - pace.at) <= 1;
        (creep ? pace.creep : pace.bin)[MIN(ms / 2, 63)]++;
        pace.gaps++;
        if (!creep)
            pace.longest = MAX(pace.longest, ms);
    }
    pace.still = false;
    pace.at = at;
    pace.last = now;
}
#endif

/* The CPU boosted while a list moves: at 96 MHz its draw took ~12.5 ms,
 * which with a frame's 14.4 ms send missed every other refresh */
static void sync_boost(const struct gui_synclist *list)
{
    static bool boosted;
    const bool moving = list_moving(list);
    if (moving != boosted) {
        boosted = moving;
        cpu_boost(moving);
    }
}

static void coast_end(struct gui_synclist *list, int mode)
{
    if (coast.list == list)
        coast.list = NULL;
    if (mode == SCROLL_NONE && edge.list == list)
        edge.over = 0;
    list->scroll_mode = mode;
    sync_boost(list);
}

/* The rows' height on screen: as list_draw() last laid them out, or a
 * skinned list's lines (skinlist_draw() doesn't set list_text) */
static int rows_height(struct gui_synclist *list)
{
    if (skinlist_get_line_count(SCREEN_MAIN, list) >= 0)
        return list_get_nb_lines(list, SCREEN_MAIN) * list->line_height[SCREEN_MAIN];
    return list_text[SCREEN_MAIN].height;
}

static int list_max_y(struct gui_synclist *list)
{
    return MAX(list->nb_items * list->line_height[SCREEN_MAIN] - rows_height(list), 0);
}

#ifdef HAVE_TOUCH_GESTURES
/* Scroll no further than it takes to show all of the selected row: it stays
 * under the finger that tapped it, for the next tap when the list is back */
static void show_selected_row(struct gui_synclist *list)
{
    const int line_height = list->line_height[SCREEN_MAIN];
    const int top = list->selected_item * line_height;

    list->y_pos = MAX(list->y_pos, top + line_height - rows_height(list));
    list->y_pos = MIN(list->y_pos, top);
    list->start_item[SCREEN_MAIN] = list->y_pos / line_height;
}
#endif

/* How far past an end the list is drawn for a drag X past it */
static int rubber_band(struct gui_synclist *list, int x)
{
    const int d = rows_height(list);
    if (d <= 0)
        return 0;
    const int ax = abs(x);
    const int o = (int64_t)d * ax * RUBBER_C / ((int64_t)ax * RUBBER_C + d * 100);
    return x < 0 ? -o : o;
}

/* The drag past an end that draws the list O past it */
static int rubber_band_inverse(struct gui_synclist *list, int o)
{
    const int d = rows_height(list);
    if (d <= 1)
        return 0;
    const int ao = MIN(abs(o), d - 1);
    const int x = (int64_t)ao * d * 100 / ((int64_t)RUBBER_C * (d - ao));
    return o < 0 ? -x : x;
}

/* Back to the end from X0 past it, moving out at V0 px/s */
static void spring_start(struct gui_synclist *list, unsigned long now, int x0, int v0)
{
    const int vmax = rows_height(list) * SPRING_VMAX;
    coast.list = list;
    coast.spring = true;
    coast.start = now;
    coast.from = x0;
    coast.velocity = MIN(MAX(v0, -vmax), vmax);
#ifdef HAVE_DEVLOG
    coast.frames = 0;
    coast.far = x0;
#endif
    edge.list = list;
    edge.over = x0;
    list->scroll_mode = SCROLL_KINETIC;
    sync_boost(list);
    button_queue_try_post(BUTTON_REDRAW, 0);
}

/* A caught spring let go: back to the end from where it was held */
static void edge_let_go(struct gui_synclist *list)
{
    if (list->scroll_mode == SCROLL_RESTING && edge_over(list))
        spring_start(list, lcd_usec(), edge.over, 0);
}

static void spring_frame(struct gui_synclist *list, unsigned long now)
{
    const unsigned long t = now - coast.start;
    const int x = t >= SPRING_US ? 0 :
        spring(coast.from * 65536, coast.velocity * 65536, SPRING_OMEGA, t) / 65536;
#ifdef HAVE_DEVLOG
    coast.frames++;
    if (abs(x) > abs(coast.far))
        coast.far = x;
#endif
    if ((x == 0 && t >= SPRING_OUT_US) || t >= SPRING_US) {
#ifdef HAVE_DEVLOG
        dev_log("spring %d px, %d px/s: %d px out, back in %lu ms, %d frames", coast.from,
                coast.velocity, coast.far, t / 1000, coast.frames);
#endif
        edge.over = 0;
        coast_end(list, SCROLL_RESTING);
    } else {
        if (x == edge.over)     /* the LCD paces only what it is sent */
            sleep(1);
        edge.over = x;
        button_queue_try_post(BUTTON_REDRAW, 0);
    }
}

void gui_synclist_coast(struct gui_synclist *list)
{
    /* caught past an end by a touch that something else took (a swipe
     * from an edge: no release came here), now up: back to the end */
    if (list->scroll_mode == SCROLL_RESTING && edge_over(list) &&
        !(button_status() & BUTTON_TOUCHSCREEN)) {
        edge_let_go(list);
        return;
    }
    if (list->scroll_mode != SCROLL_KINETIC || coast.list != list)
        return;
    const unsigned long now = lcd_usec();
    if (coast.spring) {
        spring_frame(list, now);
        return;
    }
    const int32_t left = coast_left(now, FLING_D);
    const int y = coast.from + ((int64_t)coast.distance * (65536 - left) >> 16);
    const int at = MIN(MAX(y, 0), list_max_y(list));
    if (at == list->y_pos)      /* the LCD paces only what it is sent */
        sleep(1);
    do_touch_scroll(list, at);
#ifdef HAVE_LCD_VSCROLL_SWITCH
    /* the places shown in a coast's first 0.4 s, while each refresh has one */
    static int first;
    lcd_dev_place = at;
    if (!coast.frames)
        first = lcd_dev_places;
    if (now - coast.start >= 400000 && first >= 0) {
        dev_log("coast: %ld places shown in %lu ms",
                (long)(lcd_dev_places - first), (now - coast.start) / 1000);
        first = -1;
    }
#endif
#ifdef HAVE_DEVLOG
    coast.frames++;
#endif
    const bool end = at != y;
    if (end || now - coast.start >= coast.length) {
#ifdef HAVE_DEVLOG
        dev_log("coast %d px/s: %d px in %lu ms, %d frames%s", coast.velocity,
                list->y_pos - coast.from, (now - coast.start) / 1000, coast.frames,
                end ? ", at the end" : "");
#endif
        if (end)        /* on past the end at its speed there, and back */
            spring_start(list, now, 0,
                         -((int64_t)coast.velocity * coast_left(now, FLING_D1) >> 16));
        else
            coast_end(list, SCROLL_RESTING);
    } else {
        /* the next frame as soon as this one is sent: a tick's wait
         * missed every other refresh. A list no longer drawn asks no more */
        button_queue_try_post(BUTTON_REDRAW, 0);
    }
}

/* At a drag's release: a coast if it was a flick */
static bool coast_start(struct gui_synclist *list)
{
    const unsigned long now = lcd_usec();
    int xv, yv;
    touchscreen_fling(now, &xv, &yv);
    int v = -yv;                            /* y_pos runs against the finger */
    const bool boost = abs(v) >= COAST_MIN && touch.caught && (v ^ touch.caught) >= 0 &&
                       TIME_BEFORE(current_tick, touch.caught_tick + COAST_BOOST);
    if (boost)
        v += touch.caught;
    touch.caught = 0;
#ifdef HAVE_DEVLOG
    dev_log("fling %d px/s%s", v, boost ? " (boosted)" : "");
#endif
    if (edge_over(list)) {
        /* let go past an end: back, further out first if flung that way */
        const int over = edge.over;
        spring_start(list, now, over, (-v ^ over) >= 0 ? -v : 0);
        return true;
    }
    if (abs(v) < COAST_MIN || list_get_nb_lines(list, SCREEN_MAIN) >= list->nb_items)
        return false;
    coast.list = list;
    coast.spring = false;
    coast.start = now;
    coast.from = list->y_pos;
    coast.velocity = MIN(MAX(v, -COAST_MAX), COAST_MAX);
    const int32_t r = (int64_t)abs(coast.velocity) * FLING_R / FLING_DPI;
    coast.length = (int64_t)fp16_exp((int64_t)fp16_log(r) * FLING_INV_D1 >> 16) *
                   FLING_T_US >> 16;
    coast.distance = (int64_t)coast.velocity * (int64_t)coast.length * 65536 /
                     (1000000LL * FLING_D);
#ifdef HAVE_DEVLOG
    coast.frames = 0;
#endif
    list->scroll_mode = SCROLL_KINETIC;
    sync_boost(list);
    return true;
}

#ifdef TOUCH_TRACK_SHORT
/* Where reports come seldom, a quick flick can be over with two of them, not a
 * touch slop apart: a tap, but for its speed (a resting thumb's roll is slower) */
#define TAP_FLICK       (300 * FLING_DPI / 160)     /* px/s */
static bool tap_flicked(void)
{
    int xv, yv;
    touchscreen_fling(lcd_usec(), &xv, &yv);
    return abs(yv) >= TAP_FLICK && abs(yv) > abs(xv);
}
#endif

/* A touch on a coasting list: it stops, and the touch is spent */
static void coast_catch(struct gui_synclist *list)
{
    touch.spent = list->scroll_mode == SCROLL_KINETIC;
    touch.shown = false;
    if (!touch.spent)
        return;
    const bool spring = coast.list == list && coast.spring;
    touch.caught = coast.list != list || spring ? 0 :
                   (int64_t)coast.velocity * coast_left(lcd_usec(), FLING_D1) >> 16;
    touch.caught_tick = current_tick;
#ifdef HAVE_DEVLOG
    if (spring)
        dev_log("spring %d px: caught at %d px", coast.from, edge.over);
    else
        dev_log("coast %d px/s: caught at %d px/s, %d px on", coast.velocity,
                touch.caught, list->y_pos - coast.from);
#endif
    coast_end(list, SCROLL_RESTING);
}

/* A drag: the list under the finger, giving past its ends */
/* The drag's offset from where it passed the slop at Y: 0 there, then the
 * slop taken up in proportion, the finger's whole travel from DRAG_CATCH
 * slops on */
static int drag_offset(int y, int oy)
{
    const int d = y - touch.drag_from, slop = touch.drag_from - oy;
    const int over = touchscreen_get_scroll_threshold() * DRAG_CATCH;
    return d + slop * MIN(abs(d), over) / over;
}

static int drag_scroll(struct gui_synclist *list, int delta)
{
    if (list_get_nb_lines(list, SCREEN_MAIN) >= list->nb_items)
        return ACTION_NONE;
    const int y = list->scroll_base_y - delta;
    const int at = MIN(MAX(y, 0), list_max_y(list));
    do_touch_scroll(list, at);
    edge.list = list;
    edge.over = rubber_band(list, at - y);
    return ACTION_REDRAW;
}

/* A key: the selection shows, and a drag in hand settles too */
void _gui_synclist_stop_kinetic_scrolling(struct gui_synclist *list)
{
    if (list->scroll_mode != SCROLL_NONE)
        coast_end(list, SCROLL_NONE);
}

bool _gui_synclist_selection_hidden(struct gui_synclist *list)
{
    return list->scroll_mode != SCROLL_NONE;    /* as list_draw()'s */
}

#ifdef HAVE_TOUCH_GESTURES
void _gui_synclist_rest(struct gui_synclist *list)
{
    if (list->scroll_mode != SCROLL_NONE)
        coast_end(list, SCROLL_RESTING);
}
#endif
#endif /* HAVE_TOUCH_FLING */

#define OUTSIDE    0
#define TITLE_TEXT (1<<0)
#define TITLE_ICON (1<<1)
#define SCROLLBAR  (1<<2)
#define LIST_TEXT  (1<<3)
#define LIST_ICON  (1<<4)

#define TITLE      (TITLE_TEXT|TITLE_ICON)
#define LIST       (LIST_TEXT|LIST_ICON)

static int get_click_location(struct gui_synclist *list, int x, int y)
{
    const enum screen_type screen = SCREEN_MAIN;
    int retval = OUTSIDE;

    struct viewport *parent = list->parent[screen];
    struct viewport *text = &list_text[screen];
    struct viewport *title = &title_text[screen];

#ifdef HAVE_TOUCH_FLING
    /* A skinned list draws no title or scrollbar of its own and leaves
     * these viewports as the last plain list did (zero after a boot into
     * it: every touch hit the scrollbar, which divided by its height) */
    if (skinlist_get_line_count(screen, list) >= 0)
        return viewport_point_within_vp(parent, x, y) ? LIST_TEXT : OUTSIDE;
#endif
    if (viewport_point_within_vp(parent, x, y))
    {
        /* see if the title was clicked */
        if (viewport_point_within_vp(title, x, y))
            retval = TITLE_TEXT;

        /* check the title icon */
        if (list->title_icon != Icon_NOICON && list->show_icons)
        {
            int width = list_icon_width(screen);
            struct viewport vp = *title;
            if (VP_IS_RTL(&vp))
                vp.x += vp.width;
            else
                vp.x -= width;
            vp.width = width;
            if (viewport_point_within_vp(&vp, x, y))
                retval = TITLE_ICON;
        }

        /* check scrollbar if shown */
        if (retval == OUTSIDE)
        {
            bool on_scrollbar_clicked;
            int adj_x = x - text->x;
            switch (list->scrollbar)
            {
                case SCROLLBAR_OFF:
                    /*fall-through*/
                default:
                    on_scrollbar_clicked = false;
                    break;
                case SCROLLBAR_LEFT:
                    on_scrollbar_clicked = adj_x <= SCROLLBAR_WIDTH;
                    break;
                case SCROLLBAR_RIGHT:
                    on_scrollbar_clicked = adj_x > (text->x + text->width - SCROLLBAR_WIDTH);
                    break;
            }
            if (on_scrollbar_clicked)
                retval = SCROLLBAR;
        }

        /* check the text area */
        if (retval == OUTSIDE)
        {
            text = &list_text[screen];
            if (viewport_point_within_vp(text, x, y))
                retval = LIST_TEXT;
            else /* if all fails, it must be on the list icons */
                retval = LIST_ICON;
        }
    }
    return retval;
}


static int list_do_flick(const struct gesture_event *gevent)
{
#ifdef HAVE_TOUCH_GESTURES
    /* The edges' swipes are the gestures' (transition_edge_swipe()):
     * these took a fast scroll starting near the top for the quick screen */
    (void)gevent;
    return ACTION_NONE;
#endif
    if (!global_settings.touch_enable_flick_shortcuts)
        return ACTION_NONE;

    switch (gesture_flick_get(gevent))
    {
    case GESTURE_FLICK_TOP:
        return ACTION_STD_QUICKSCREEN;
    case GESTURE_FLICK_LEFT:
        return ACTION_STD_CANCEL;
    case GESTURE_FLICK_RIGHT:
        return ACTION_TREE_WPS;
    default:
        return ACTION_NONE;
    }
}

unsigned gui_synclist_do_touchscreen(struct gui_synclist *list)
{
    struct touchevent tevent;
    struct gesture_event gevent;

#ifdef HAVE_TOUCH_GESTURES
    const int swiped = transition_swipe_back();
    if (swiped != ACTION_TOUCHSCREEN) {
#ifdef HAVE_TOUCH_FLING
        /* the touch is the swipe's: a list it caught past an end goes back
         * there if the swipe leaves it here, else settles as it goes */
        if (swiped == ACTION_NONE)
            edge_let_go(list);
        else if (edge_over(list))
            coast_end(list, SCROLL_NONE);
#endif
        return swiped;
    }
#endif
    action_get_touch_event(&tevent);
    if (!action_gesture_get_event(&gevent))
        return ACTION_NONE;

    const enum screen_type screen = SCREEN_MAIN;
    struct viewport *list_vp = list->parent[screen];
    int adj_x = gevent.x - list_vp->x;
    int adj_y = gevent.y - list_vp->y;
    int line_height = list->line_height[screen];
    int start_item = list->start_item[screen];
    int start_y = start_item * line_height;
    int action = ACTION_NONE;
    int click_loc;

#ifndef HAVE_TOUCH_FLING
    if (action_gesture_is_pressed())
        kinetic.cb_data.press_duration = gevent.last_tick - gevent.start_tick;
    else
        kinetic.cb_data.press_duration = -1;
#endif

    switch (gevent.id)
    {
    case GESTURE_NONE:
        if (!action_gesture_is_pressed())
            break;
#ifdef HAVE_TOUCH_FLING
        if (tevent.type == TOUCHEVENT_PRESS)
            coast_catch(list);
        if (touch.spent || touch.shown ||
            TIME_BEFORE(gevent.last_tick, gevent.start_tick + PRESS_SHOW))
            break;
        touch.shown = true;
#endif
        /* fallthrough */

    case GESTURE_TAP:
    case GESTURE_LONG_PRESS:
#ifdef HAVE_TOUCH_FLING
        if (touch.spent)
        {
            if (gevent.id != GESTURE_NONE) {
                action_gesture_reset();
#ifdef TOUCH_TRACK_SHORT
                if (gevent.id == GESTURE_TAP && tap_flicked() && coast_start(list)) {
                    action = ACTION_REDRAW;
                    break;
                }
#endif
                edge_let_go(list);
            }
            break;
        }
#else
        /* In kinetic mode taps and presses only decelerate scrolling.
         * User needs to wait until scrolling stops to select an item. */
        if (list->scroll_mode == SCROLL_KINETIC)
        {
            if (gevent.id != GESTURE_NONE)
                gesture_vel_reset(&list_gvel);
            break;
        }
#endif

        click_loc = get_click_location(list, gevent.x, gevent.y);
        if (click_loc & LIST)
        {
            int line;
            if(!skinlist_get_item(&screens[screen], list, adj_x, adj_y, &line))
            {
                line = (adj_y - (start_y - list->y_pos)) / line_height;
                if (list_display_title(list, screen))
                    line -= 1;
            }

            int new_item = start_item + line;
            if (new_item < list->nb_items)
            {
                if (list->selected_size > 1)
                    new_item -= new_item % list->selected_size;

                list->selected_item = new_item;
#ifdef HAVE_TOUCH_FLING
                list->scroll_mode = SCROLL_NONE;    /* shown again */
#endif
                gui_synclist_speak_item(list);

                if (gevent.id == GESTURE_TAP)
                    action = ACTION_STD_OK;
                else if (gevent.id == GESTURE_LONG_PRESS)
                    action = ACTION_STD_CONTEXT;
                else
                    action = ACTION_REDRAW;
            }
        }
        else if ((click_loc & TITLE) && gevent.id == GESTURE_TAP)
        {
            if (click_loc & TITLE_TEXT)
                action = ACTION_STD_CANCEL;
            else if (click_loc & TITLE_ICON)
                action = ACTION_STD_MENU;
        }
        else if (gevent.id != GESTURE_NONE && (click_loc & SCROLLBAR))
        {
            action = scrollbar_scroll(list, gevent.y);

            /* allow long press to become a motion event */
            if (gevent.id != GESTURE_TAP)
                break;
        }

        if (action != ACTION_REDRAW)
#ifdef HAVE_TOUCH_GESTURES
            show_selected_row(list);
#else
            gui_synclist_select_item(list, list->selected_item);
#endif
#ifdef HAVE_TOUCH_FLING
        /* A quick tap's row lights now: the screen it leaves shows it */
        if ((action == ACTION_STD_OK || action == ACTION_STD_CONTEXT) && !touch.shown)
            gui_synclist_draw(list);
#endif
        if (gevent.id != GESTURE_NONE)
            action_gesture_reset();
        break;

    case GESTURE_DRAGSTART:
#ifdef HAVE_TOUCH_FLING
        touch.drag_from = gevent.y;
#else
        gesture_vel_reset(&list_gvel);
#endif
        /* fallthrough */

    case GESTURE_DRAG:
#ifndef HAVE_TOUCH_FLING
        gesture_vel_process(&list_gvel, &tevent);
#endif

        action = list_do_flick(&gevent);
        if (action != ACTION_NONE)
        {
            action_gesture_reset();
            break;
        }

        if (list->scroll_mode == SCROLL_NONE
#ifdef HAVE_TOUCH_FLING
            || list->scroll_mode == SCROLL_RESTING
#endif
           )
        {
            list->scroll_base_y = list->y_pos;
#ifdef HAVE_TOUCH_FLING
            /* from where a caught spring held it, past the end; the drag
             * draws it there again (an offset left from an earlier touch
             * of this list, or a list set up again in its place, goes) */
            list->scroll_base_y -= rubber_band_inverse(list, edge_over(list));
            if (edge.list == list)
                edge.over = 0;
#endif
            click_loc = get_click_location(list, gevent.ox, gevent.oy);

            if (click_loc & SCROLLBAR)
                list->scroll_mode = SCROLL_BAR;
            else if (click_loc & LIST)
                list->scroll_mode = SCROLL_SWIPE;
        }

        if (list->scroll_mode == SCROLL_BAR)
            action = scrollbar_scroll(list, gevent.y);
        else if (list->scroll_mode == SCROLL_SWIPE)
        {
#ifdef HAVE_TOUCH_FLING
            const int was = list->y_pos, was_over = edge_over(list);
            action = drag_scroll(list, drag_offset(gevent.y, gevent.oy));
            /* still: no frame, but the first hides the selection */
            if (list->y_pos == was && edge_over(list) == was_over &&
                gevent.id == GESTURE_DRAG)
            {
                action = ACTION_NONE;
#ifdef HAVE_DEVLOG
                pace.still = true;
#endif
            }
#else
            action = swipe_scroll(list, gevent.y - gevent.oy);
#endif
        }
        break;

    case GESTURE_RELEASE:
        if (list->scroll_mode == SCROLL_BAR)
            list->scroll_mode = SCROLL_NONE;
#ifdef HAVE_TOUCH_FLING
        else if (list->scroll_mode == SCROLL_SWIPE && !coast_start(list))
            list->scroll_mode = SCROLL_RESTING;
        else if (list->scroll_mode == SCROLL_RESTING)
            edge_let_go(list);
#else
        else if(!kinetic_start_scrolling(&kinetic, list) &&
                list->scroll_mode != SCROLL_KINETIC)
            list->scroll_mode = SCROLL_NONE;
#endif

        action_gesture_reset();
        action = ACTION_REDRAW;
        break;

    default:
        break;
    }

#ifdef HAVE_TOUCH_FLING
    sync_boost(list);
#endif
    return action;
}

#endif
