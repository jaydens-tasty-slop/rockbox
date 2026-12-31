/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2009 Johannes Schwarz
 * based on Will Robertson code in superdom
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
#include "display_text.h"
#ifdef HAVE_TOUCH_GESTURES
#include "touch_edges.h"
#endif

#define MARGIN 5

#ifdef HAVE_LCD_ROUNDED_CORNERS
/* where a line of text on the whole screen is clear of the corners */
#define CORNER_MARGIN_X (LCD_CORNER_RADIUS / 5)
#define CORNER_MARGIN_Y (LCD_CORNER_RADIUS * 3 / 8)
#endif

#ifdef HAVE_MODERN_PLUGINS
static bool is_left;            /* by Back: no more pages */

#ifdef HAVE_TOUCH_GESTURES
static struct touch_edges edges;

/* true: a finger that landed on the text lifted. An edge's swipe leaves,
 * anything else goes on. */
static bool finger_lifted(long button)
{
    struct gesture_event gesture;
    bool landed;
    bool was_down = edges.down;

    if (touch_edges_feed(&edges, button, &gesture, &landed)) {
        if (gesture.id == GESTURE_DRAGSTART)
            touch_edges_drag_start(&edges, &gesture);
        else if (gesture.id == GESTURE_RELEASE)
            is_left = touch_edges_release(&edges, &gesture) != TOUCH_EDGE_NONE;
    }
    return was_down && !edges.down;
}
#endif

bool display_text_answered(long button)
{
    if (button == BUTTON_NONE || IS_SYSEVENT(button))
        return false;
#ifdef HAVE_TOUCH_GESTURES
    if (button & BUTTON_TOUCHSCREEN)
        return finger_lifted(button);
#endif
#ifdef BUTTON_BACK
    if (button == BUTTON_BACK)
        is_left = true;
#endif
    return !(button & (BUTTON_REL | BUTTON_REPEAT));
}
#endif

/* Until a key is pressed. true: USB */
#ifdef HAVE_MODERN_PLUGINS
__attribute__((weak)) bool display_text_wait(void)
{
    long button;

    do {
        button = rb->button_get(true);
        if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
            return true;
    } while (!display_text_answered(button));
    return false;
}
#else
static bool display_text_wait(void)
{
    int button;
    do {
        button = rb->button_get(true);
        if ( rb->default_event_handler( button ) == SYS_USB_CONNECTED )
            return true;
    } while(IS_SYSEVENT(button) || ( button == BUTTON_NONE )
            || ( button & (BUTTON_REL|BUTTON_REPEAT) ) );
    return false;
}
#endif

bool display_text(unsigned short words, char** text, struct style_text* style,
                  struct viewport* vp_text, bool wait_key)
{
    bool ret = false;
    int prev_drawmode;
#ifdef HAVE_LCD_COLOR
    int standard_fgcolor;
#endif
    int space_w, width, height;
    unsigned short x , y;
    unsigned short vp_width = LCD_WIDTH;
    unsigned short vp_height = LCD_HEIGHT;
    unsigned short i = 0, style_index = 0;
    int margin_x = MARGIN, margin_y = MARGIN;
    if (vp_text != NULL) {
        vp_width = vp_text->width;
        vp_height = vp_text->height;
    }
#ifdef HAVE_LCD_ROUNDED_CORNERS
    else {
        margin_x = CORNER_MARGIN_X;
        margin_y = CORNER_MARGIN_Y;
    }
#endif
    struct viewport *last_vp = rb->screens[SCREEN_MAIN]->set_viewport(vp_text);
    prev_drawmode = rb->lcd_get_drawmode();
    rb->lcd_set_drawmode(DRMODE_SOLID);
#ifdef HAVE_LCD_COLOR
    standard_fgcolor = rb->lcd_get_foreground();
#endif
    rb->screens[SCREEN_MAIN]->clear_viewport();
    x = margin_x;
    y = margin_y;
    rb->button_clear_queue();
#ifdef HAVE_MODERN_PLUGINS
    is_left = false;
#ifdef HAVE_TOUCH_GESTURES
    touch_edges_reset(&edges);
    /* the grid of nine buttons has gaps, where a tap did nothing */
    const enum touchscreen_mode mode = rb->touchscreen_get_mode();
    if (mode == TOUCHSCREEN_BUTTON)
        rb->touchscreen_set_mode(TOUCHSCREEN_POINT);
#endif
#endif
    rb->lcd_getstringsize(" ", &space_w, &height);
    for (i = 0; i < words; i++) {
        rb->lcd_getstringsize(text[i], &width, NULL);
        /* skip to next line if the word is an empty string */
        if (rb->strcmp(text[i], "")==0) {
            x = margin_x;
            y = y + height;
            continue;
        /* .. or if the current one can't fit the word */
        } else if (x + width > vp_width - margin_x) {
            x = margin_x;
            y = y + height;
        }
        /* display the remaining text by button click or exit */
        if (y + height > vp_height - margin_y) {
            y = margin_y;
            rb->screens[SCREEN_MAIN]->update_viewport();
            if (display_text_wait())
            {
                ret = true;
                goto cleanup;
            }
#ifdef HAVE_MODERN_PLUGINS
            if (is_left)
                goto cleanup;
#endif
            rb->screens[SCREEN_MAIN]->clear_viewport();
        }
        /* no text formatting available */
        if (style==NULL || style[style_index].index != i) {
            rb->lcd_putsxy(x, y, text[i]);
        } else {
            /* set align */
            if (style[style_index].flags&TEXT_CENTER
#ifdef HAVE_MODERN_PLUGINS
                && width < vp_width     /* else at the left, where x is */
#endif
               ) {
                x = (vp_width-width)/2;
            }
#ifdef HAVE_MODERN_PLUGINS
            if (style[style_index].flags & TEXT_RIGHT)
                x = vp_width - margin_x - width;
#endif
            /* set font color */
#ifdef HAVE_LCD_COLOR
            switch (style[style_index].flags&TEXT_COLOR_MASK) {
                case C_RED:
                    rb->lcd_set_foreground(LCD_RGBPACK(255,0,0));
                    break;
                case C_YELLOW:
                    rb->lcd_set_foreground(LCD_RGBPACK(255,255,0));
                    break;
                case C_GREEN:
                    rb->lcd_set_foreground(LCD_RGBPACK(0,192,0));
                    break;
                case C_BLUE:
                    rb->lcd_set_foreground(LCD_RGBPACK(0,0,255));
                    break;
                case C_ORANGE:
                    rb->lcd_set_foreground(LCD_RGBPACK(255,192,0));
                    break;
                case STANDARD:
                default:
                    rb->lcd_set_foreground(standard_fgcolor);
                    break;
            }
#endif
            rb->lcd_putsxy(x, y, text[i]);
            /* underline the word */
            if (style[style_index].flags&TEXT_UNDERLINE) {
                rb->lcd_hline(x, x+width, y+height-1);
            }
#ifdef HAVE_LCD_COLOR
            rb->lcd_set_foreground(standard_fgcolor);
#endif
            style_index++;
        }
        x += width + space_w;
    }
    rb->screens[SCREEN_MAIN]->update_viewport();
    rb->lcd_set_drawmode(prev_drawmode);
    if (wait_key)
    {
        if (display_text_wait())
            ret = true;
    }

cleanup:
#if defined(HAVE_MODERN_PLUGINS) && defined(HAVE_TOUCH_GESTURES)
    if (mode == TOUCHSCREEN_BUTTON)
        rb->touchscreen_set_mode(mode);
#endif
    rb->screens[SCREEN_MAIN]->set_viewport(last_vp);
    return ret;
}
