/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2005 by Kevin Ferrare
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
#include "config.h"
#include "yesno.h"
#include "string-extra.h"
#include "system.h"
#include "kernel.h"
#include "misc.h"
#include "lang.h"
#include "action.h"
#include "talk.h"
#include "settings.h"
#include "viewport.h"
#include "appevents.h"
#include "splash.h"
#include "backlight.h"
#include "statusbar-skinned.h"
#ifdef HAVE_DEVLOG
#include "dev_shell.h"
#endif
#if defined(HAVE_SKIN_FX) && defined(HAVE_TOUCHSCREEN)
#include "rounded.h"
#define YESNO_ALERT
#endif
#ifdef HAVE_UI_TRANSITIONS
#include "transition.h"
#endif

struct gui_yesno
{
    struct viewport vp;
    const struct text_message * main_message;
    struct screen * display;
    int vp_lines;
    /* timeout data */
    long end_tick;
    enum yesno_res tmo_default_res;
#ifdef YESNO_ALERT
    /* the alert card's buttons, viewport relative, for the hit test */
    bool drawn;
    int btn_y, btn_h, btn_w, no_x, yes_x;
#endif
};

static void talk_text_message(const struct text_message * message, bool enqueue)
{
    int line;
    for(line=0; line < message->nb_lines; line++)
    {
        long id = P2ID((unsigned char *)message->message_lines[line]);
        if(id>=0)
        {
            talk_id(id, enqueue);
            enqueue = true;
        }
    }
}

static int put_message(struct screen *display,
                        const struct text_message * message,
                        int start, int max_y)
{
    int i;
    int ct = MIN(message->nb_lines, max_y - start);
    for(i=0; i < ct; i++)
    {
        display->puts_scroll(0, i+start,
                             P2STR((unsigned char *)message->message_lines[i]));
    }
    return i;
}

#ifdef YESNO_ALERT
#define BUTTON_MIN_H 44     /* a pill or text button: a finger's height */

/* wrap s at spaces to maxw; returns the number of lines added (none once
 * the buffer is full: plugins can ask with any number of long lines) */
static int wrap_lines(struct screen *display, const char *s, int maxw,
                      char **bufp, char *end, const char **lines, int max)
{
    int n = 0;
    char *p = *bufp;
    if (end - p < 2)
        return 0;
    strlcpy(p, s, end - p);
    *bufp = p + strlen(p) + 1;
    while (*p && n < max)
    {
        char *fit = NULL, *q;
        lines[n++] = p;
        for (q = p;; q++)
        {
            if (*q != ' ' && *q != '\0')
                continue;
            char c = *q;
            int w;
            *q = '\0';
            display->getstringsize(p, &w, NULL);
            *q = c;
            if (w > maxw && fit)
                break;
            fit = q;
            if (!c)
                break;
        }
        if (*fit)
            *fit++ = '\0';
        p = fit;
    }
    return n;
}

/* an outlined rounded rectangle (Breeze's frames): line, then fill 1 px in */
static void framed_rect(struct viewport *vp, int x, int y, int w, int h,
                        int r, unsigned line, unsigned fill)
{
    fill_rounded_rect(vp, x, y, w, h, r, line, false);
    fill_rounded_rect(vp, x + 1, y + 1, w - 2, h - 2, MAX(0, r - 1), fill, false);
}

/* one button: fill its box with the card first, so a redraw (the
 * countdown) doesn't build up a pill's anti-aliased ends */
static void alert_button(struct gui_yesno *yn, int x, const char *label,
                         bool countdown, unsigned card, unsigned fill,
                         unsigned text, unsigned line)
{
    struct screen *display = yn->display;
    struct viewport *vp = &yn->vp;
    char buf[32];
    int w, h;
    if (countdown)
        snprintf(buf, sizeof(buf), "%s (%d)", label,
                 MAX(0, (int)(yn->end_tick - current_tick) / HZ));
    else
        strlcpy(buf, label, sizeof(buf));
    vp->fg_pattern = card;
    vp->drawmode = DRMODE_SOLID;
    display->fillrect(x, yn->btn_y, yn->btn_w, yn->btn_h);
    if (global_settings.alert_style == ALERT_STYLE_PILL)
        fill_rounded_rect(vp, x, yn->btn_y, yn->btn_w, yn->btn_h, yn->btn_h / 2, fill, false);
    else if (global_settings.alert_style >= ALERT_STYLE_FRAME)
        framed_rect(vp, x, yn->btn_y, yn->btn_w, yn->btn_h,
                    global_settings.alert_style == ALERT_STYLE_BLOCK ? 0 : 5, line, fill);
    else
        text = fill;    /* a text button: the label in the button's colour */
    display->getstringsize(buf, &w, &h);
    vp->fg_pattern = text;
    vp->drawmode = DRMODE_FG;
    display->putsxy(x + (yn->btn_w - w) / 2, yn->btn_y + (yn->btn_h - h) / 2, buf);
}

/* an alert: the list dimmed, a rounded card with the message left-aligned.
 * "alert style" pill (iOS 26): two 48 px pills across the card, No
 * (cancel) left, Yes right in the theme's accent colour. text (Material
 * 3): text buttons in the accent colour at the bottom right. frame (KDE
 * Breeze): an outlined card, outlined buttons at the bottom right in KDE's
 * order (Yes, then No), Yes the default button (accent outline, tinted).
 * block: the same layout, square: a hairline card, No outlined, Yes a solid
 * block in the accent. */
static void gui_yesno_draw_alert(struct gui_yesno *yn)
{
    struct screen *display = yn->display;
    struct viewport *vp = &yn->vp;
    const struct text_message *msg = yn->main_message;
    unsigned fg = vp->fg_pattern, bg = vp->bg_pattern;
    unsigned card = mix_native(bg, fg, 28);
    unsigned second = mix_native(bg, fg, 54);
    unsigned accent = global_settings.accent_color;
    int fh = display->getcharheight();
    int margin = vp->width / 10, cw = vp->width - 2 * margin;
    bool pills = global_settings.alert_style == ALERT_STYLE_PILL;
    bool block = global_settings.alert_style == ALERT_STYLE_BLOCK;
    bool frame = global_settings.alert_style == ALERT_STYLE_FRAME || block;
    int pad = MAX(14, fh * 3 / 4), inset = frame ? pad / 2 + 4 : 14;
    static char buf[256];
    char *bp = buf;
    const char *lines[8];
    int n = 0;

    for (int i = 0; i < msg->nb_lines && n < (int)ARRAYLEN(lines); i++)
        n += wrap_lines(display, P2STR((unsigned char *)msg->message_lines[i]),
                        cw - 2 * pad, &bp, buf + sizeof(buf), lines + n,
                        ARRAYLEN(lines) - n);
    n = MIN(n, MAX(1, (vp->height - 3 * pad - BUTTON_MIN_H) / fh));

    unsigned line = mix_native(bg, fg, 64);
    yn->btn_h = frame ? MAX(36, fh + 16) : MAX(BUTTON_MIN_H, fh * 2 + 6);
    if (pills)
        yn->btn_w = (cw - 2 * inset - 8) / 2;
    else
    {
        int wy, wn;
        display->getstringsize(str(LANG_SET_BOOL_YES), &wy, NULL);
        display->getstringsize(str(LANG_SET_BOOL_NO), &wn, NULL);
        yn->btn_w = MAX(frame ? 64 : 48, MAX(wy, wn) + 24);
    }
    int ch = pad + n * fh + (pills ? pad : pad / 2) + yn->btn_h + inset;
    int cx = margin, cy = MAX(0, (vp->height - ch) / 2);
    yn->btn_y = cy + ch - inset - yn->btn_h;
    if (frame)
    {
        card = mix_native(bg, fg, 20);
        yn->no_x = cx + cw - inset - yn->btn_w;
        yn->yes_x = yn->no_x - 8 - yn->btn_w;
    }
    else
    {
        yn->yes_x = cx + cw - inset - yn->btn_w;
        yn->no_x = pills ? cx + inset : yn->yes_x - 8 - yn->btn_w;
    }

    if (!yn->drawn)
    {
        /* iOS dims what is behind, less on a light page (a heavy dim
         * there is a grey wash); Material's scrim covers the whole
         * screen, which the list's viewport can't, so text has none */
        if (pills || frame)
            dim_viewport(vp, text_on_native(bg) == LCD_BLACK ? 4 : 9);
        if (frame)
            framed_rect(vp, cx, cy, cw, ch, block ? 0 : 8, block ? mix_native(bg, fg, 90) : line, card);
        else
            fill_rounded_rect(vp, cx, cy, cw, ch, pills ? MIN(32, cw / 10) : MIN(28, cw / 7),
                              card, false);
        vp->fg_pattern = fg;
        vp->drawmode = DRMODE_FG;
        for (int i = 0; i < n; i++)
            display->putsxy(cx + pad, cy + pad + i * fh, lines[i]);
    }
    if (!yn->drawn || yn->tmo_default_res != YESNO_TMO)
    {
        if (frame)
        {
            /* Breeze's button face: a step lighter than the card; the
             * default button tinted with the accent and outlined in it */
            unsigned face = block ? card : mix_native(card, fg, 14);
            alert_button(yn, yn->no_x, str(LANG_SET_BOOL_NO),
                         yn->tmo_default_res == YESNO_NO, card, face, fg,
                         block ? mix_native(bg, fg, 90) : line);
            if (block)
                alert_button(yn, yn->yes_x, str(LANG_SET_BOOL_YES),
                             yn->tmo_default_res == YESNO_YES, card,
                             accent, text_on_native(accent), accent);
            else
                alert_button(yn, yn->yes_x, str(LANG_SET_BOOL_YES),
                             yn->tmo_default_res == YESNO_YES, card,
                             mix_native(face, accent, 64), fg, accent);
        }
        else
        {
            alert_button(yn, yn->no_x, str(LANG_SET_BOOL_NO),
                         yn->tmo_default_res == YESNO_NO, card,
                         pills ? second : accent, fg, 0);
            alert_button(yn, yn->yes_x, str(LANG_SET_BOOL_YES),
                         yn->tmo_default_res == YESNO_YES, card, accent,
                         text_on_native(accent), 0);
        }
    }
    yn->drawn = true;
    vp->fg_pattern = fg;
    vp->drawmode = DRMODE_SOLID;
}
#endif

/*
 * Draws the yesno
 *  - yn : the yesno structure
 */
static void gui_yesno_draw(struct gui_yesno * yn)
{
    struct screen * display=yn->display;
    struct viewport *vp = &yn->vp;
    int vp_lines = yn->vp_lines;
    enum yesno_res def_res = yn->tmo_default_res;
    const struct text_message *main_message = yn->main_message;
    int line_shift = 0;
    struct viewport *last_vp = display->set_viewport_ex(vp, VP_FLAG_VP_SET_CLEAN);

#ifdef YESNO_ALERT
    if (display->screen_type == SCREEN_MAIN && display->depth >= 16)
    {
        gui_yesno_draw_alert(yn);
        display->update_viewport();
        display->set_viewport(last_vp);
        return;
    }
#endif
    /* do our own clear to avoid stopping scrolling */
    int oldmode = vp->drawmode;
    vp->drawmode ^= DRMODE_INVERSEVID;
    vp->drawmode |= DRMODE_SOLID;
    display->fillrect(0, 0, vp->width, vp->height);
    vp->drawmode = oldmode;

    if(main_message->nb_lines + 3 < vp_lines)
        line_shift = 1;

    line_shift += put_message(display, main_message, line_shift, vp_lines);

#ifdef HAVE_TOUCHSCREEN
    if (display->screen_type == SCREEN_MAIN)
    {
        int w,h,tmo_w;
        int tm_rem = 0;
        const char *btn_fmt;
        int rect_w = vp->width/2, rect_h = vp->height/2;
        int old_pattern = vp->fg_pattern;
        vp->fg_pattern = LCD_RGBPACK(0,255,0);
        display->drawrect(0, rect_h, rect_w, rect_h);
        display->getstringsize(str(LANG_SET_BOOL_YES), &w, &h);

        if (def_res == YESNO_YES)
        {
            display->getstringsize(" (00)", &tmo_w, NULL);
            tm_rem = ((yn->end_tick - current_tick) / 100);
            btn_fmt = "%s (%02d)";
        }
        else
        {
            btn_fmt = "%s\0%d";
            tmo_w = 0;
        }

        display->putsxyf((rect_w-(w+tmo_w))/2, rect_h+(rect_h-h)/2,
                         btn_fmt, str(LANG_SET_BOOL_YES), tm_rem);

        vp->fg_pattern = LCD_RGBPACK(255,0,0);
        display->drawrect(rect_w, rect_h, rect_w, rect_h);
        display->getstringsize(str(LANG_SET_BOOL_NO), &w, &h);

        if (def_res == YESNO_NO)
        {
            display->getstringsize(" (00)", &tmo_w, NULL);
            tm_rem = ((yn->end_tick - current_tick) / 100);
            btn_fmt = "%s (%02d)";
        }
        else
        {
            btn_fmt = "%s\0%d";
            tmo_w = 0;
        }

        display->putsxyf(rect_w + (rect_w-(w+tmo_w))/2, rect_h+(rect_h-h)/2,
                         btn_fmt, str(LANG_SET_BOOL_NO), tm_rem);

        vp->fg_pattern = old_pattern;
    }
#else
    /* Space remaining for yes / no text ? */
    if(line_shift + 2 <= vp_lines)
    {
        if(line_shift + 3 <= vp_lines)
            line_shift++;
        display->puts(0, line_shift, str(LANG_CONFIRM_WITH_BUTTON));
        display->puts(0, line_shift+1, str(LANG_CANCEL_WITH_ANY));

        if (def_res == YESNO_YES || def_res == YESNO_NO)
        {
            int tm_rem = ((yn->end_tick - current_tick) / 100);
            if (def_res == YESNO_YES)
                display->putsf(0, line_shift, "%s (%02d)",
                               str(LANG_CONFIRM_WITH_BUTTON), tm_rem);
            else
                display->putsf(0, line_shift+1, "%s (%02d)",
                               str(LANG_CANCEL_WITH_ANY), tm_rem);
        }
    }
#endif
    display->update_viewport();
    display->set_viewport(last_vp);
}

/*
 * Draws the yesno result
 *  - yn : the yesno structure
 *  - result : the result to be displayed :
 *    YESNO_NO if no
 *    YESNO_YES if yes
 */
static void gui_yesno_draw_result(struct gui_yesno * yn, const struct text_message * message)
{
    struct viewport *vp = &yn->vp;
    struct screen * display=yn->display;
    struct viewport *last_vp = display->set_viewport_ex(vp, VP_FLAG_VP_SET_CLEAN);

    display->clear_viewport();
#ifdef YESNO_ALERT
    if (display->screen_type == SCREEN_MAIN && display->depth >= 16)
    {
        /* the alert goes; the result is a splash card, like the progress or
         * "Cancelled" after it */
        char buf[160] = "";
        for (int i = 0; i < message->nb_lines; i++)
        {
            if (i)
                strlcat(buf, " ", sizeof(buf));
            strlcat(buf, P2STR((const unsigned char *)message->message_lines[i]), sizeof(buf));
        }
        display->update_viewport();
        display->set_viewport(last_vp);
        splashf(0, "%s", buf);
        return;
    }
#endif
    put_message(display, message, 0, yn->vp_lines);
    display->update_viewport();
    display->set_viewport(last_vp);
}
#if 0
static void gui_yesno_ui_update(unsigned short id, void *event_data, void *user_data)
{
    (void)id;
    (void)event_data;

    struct gui_yesno* yn = (struct gui_yesno*)user_data;
    FOR_NB_SCREENS(i)
    {
        gui_yesno_draw(&yn[i]);
    }
}
#endif
/* Display a YES_NO prompt to the user
 *
 * ticks < HZ will be ignored and the prompt will be blocking
 * tmo_default_res is the answer that is returned when the timeout expires
 * a default result of YESNO_TMO will also make the prompt blocking
 * if tmo_default_res is YESNO_YES or YESNO_NO a seconds countdown will
 * be present next to the default option
 *
 *        ticks - timeout if (>=HZ) otherwise ignored
 *  default_res - result returned on timeout YESNO_TMO creates a blocking prompt
 * main_message - prompt to the user
 *  yes_message - displayed when YESNO_YES is choosen
 *   no_message - displayed when YESNO_NO is choosen
*/
enum yesno_res gui_syncyesno_run_w_tmo(int ticks, enum yesno_res tmo_default_res,
                                       const char * title,
                                       const struct text_message * main_message,
                                       const struct text_message * yes_message,
                                       const struct text_message * no_message)
{
    #define YESNO_NONE (-1)
    int action;
    bool backlight_on;
    bool talk_menu = global_settings.talk_menu;
    int result = YESNO_NONE;
    struct gui_yesno yn[NB_SCREENS];
    long talked_tick = current_tick - 1;
    long end_tick = current_tick + ticks;

    if (ticks < HZ) /* Display a prompt with NO timeout to the user */
    {
        tmo_default_res = YESNO_TMO;
    }
#ifdef HAVE_DEVLOG
    dev_yesno(main_message->message_lines, main_message->nb_lines);
#endif
#ifdef HAVE_UI_TRANSITIONS
    /* over the screen as it was before the action that asked: no slide */
    transition_prepare(TRANSITION_OVERLAY, -1, -1);
#endif

    FOR_NB_SCREENS(i)
    {
        yn[i].end_tick = end_tick;
        yn[i].tmo_default_res = tmo_default_res;
        yn[i].main_message=main_message;
        yn[i].display=&screens[i];
#ifdef YESNO_ALERT
        yn[i].drawn = false;
#endif
        screens[i].scroll_stop();
        sb_set_persistent_title(title, Icon_NOICON, i);
        viewportmanager_theme_enable(i, true, &(yn[i].vp));

        yn[i].vp_lines = viewport_get_nb_lines(&(yn[i].vp));
    }

#ifdef HAVE_TOUCHSCREEN
    /* switch to point mode because that's more intuitive */
    enum touchscreen_mode old_mode = touchscreen_get_mode();
    touchscreen_set_mode(TOUCHSCREEN_POINT);
    action_gesture_reset();
#endif

    /* make sure to eat any extranous keypresses */
    action_wait_for_release();

    /* hook into UI update events to avoid the dialog disappearing
     * in case the skin decides to do a full refresh */
    /*add_event_ex(GUI_EVENT_NEED_UI_UPDATE, false, gui_yesno_ui_update, &yn[0]);*/
    /* probably no longer needed --Bilgus 2023*/

    while (result==YESNO_NONE)
    {

        FOR_NB_SCREENS(i)
            gui_yesno_draw(&yn[i]);

        /* Repeat the question every 5secs (more or less) */
        if (talk_menu && TIME_AFTER(current_tick, talked_tick))
        {
            talked_tick = current_tick + (HZ*5);
            talk_text_message(main_message, false);
        }
        backlight_on = is_backlight_on(false);
        action = get_action(CONTEXT_YESNOSCREEN, HZ / 2); /* for statubar and tmo */
        switch (action)
        {
#ifdef HAVE_TOUCHSCREEN
            case ACTION_TOUCHSCREEN:
            {
                struct gesture_event gevent;
                if (action_gesture_get_event_in_vp(&gevent, &yn[0].vp) &&
                    gevent.id == GESTURE_TAP)
                {
#ifdef YESNO_ALERT
                    if (yn[0].drawn)
                    {
                        if (gevent.y >= yn[0].btn_y &&
                            gevent.y < yn[0].btn_y + yn[0].btn_h)
                        {
                            if (gevent.x >= yn[0].no_x &&
                                gevent.x < yn[0].no_x + yn[0].btn_w)
                                result = YESNO_NO;
                            else if (gevent.x >= yn[0].yes_x &&
                                     gevent.x < yn[0].yes_x + yn[0].btn_w)
                                result = YESNO_YES;
                        }
                    }
                    else
#endif
                    if (gevent.y > yn[0].vp.height/2)
                    {
                        if (gevent.x <= yn[0].vp.width/2)
                            result = YESNO_YES;
                        else
                            result = YESNO_NO;
                    }
                }
            } break;
#endif
            case ACTION_YESNO_ACCEPT:
                result = YESNO_YES;
                break;
            case ACTION_NONE:
                if(tmo_default_res != YESNO_TMO && TIME_AFTER(current_tick, end_tick))
                {
                    splash(HZ/2, ID2P(LANG_TIMEOUT));
                    result = tmo_default_res;
                    goto exit;
                }
            /*fall-through*/
            case ACTION_UNKNOWN:
            case ACTION_REDRAW:
                continue;
            default:
                if(default_event_handler(action) == SYS_USB_CONNECTED) {
                    result = YESNO_USB;
                    goto exit;
                }
                if (!IS_SYSEVENT(action)) /* ignore SYS events that can happen */
                    result = YESNO_NO;
        }

        if (!backlight_on)
            result = YESNO_NONE; /* don't allow results if the screen is off */
    }

exit:

    /*remove_event_ex(GUI_EVENT_NEED_UI_UPDATE, gui_yesno_ui_update, &yn[0]);*/

    if (result == YESNO_YES || result == YESNO_NO)
    {
        const struct text_message * resmsg;
        if (result == YESNO_YES)
            resmsg = yes_message;
        else
            resmsg = no_message;

        if (resmsg != NULL)
        {
#ifdef HAVE_UI_TRANSITIONS
            /* the alert fades into its result, which fades out as it goes */
            transition_prepare(TRANSITION_OVERLAY, -1, -1);
#endif
            FOR_NB_SCREENS(i)
                gui_yesno_draw_result(&(yn[i]), resmsg);
#ifdef HAVE_UI_TRANSITIONS
            transition_commit();
#endif

            if (talk_menu)
            {
                talk_text_message(resmsg, false);
                talk_force_enqueue_next();
            }

            sleep(HZ);
        }
    }

#ifdef HAVE_UI_TRANSITIONS
    transition_overlay_gone();
#endif
    FOR_NB_SCREENS(i)
    {
        screens[i].scroll_stop_viewport(&(yn[i].vp));
        sb_set_persistent_title(title, Icon_NOICON, i);
        viewportmanager_theme_undo(i, false);
    }

#ifdef HAVE_TOUCHSCREEN
    touchscreen_set_mode(old_mode);
#endif
    return result;
}

enum yesno_res gui_syncyesno_run(const struct text_message * main_message,
                                 const struct text_message * yes_message,
                                 const struct text_message * no_message)
{
    return gui_syncyesno_run_w_tmo(TIMEOUT_BLOCK, YESNO_TMO, NULL,
                                   main_message, yes_message, no_message);
}

extern enum yesno_res gui_syncyesno_run_w_title(
                                 const char * title,
                                 const struct text_message * main_message,
                                 const struct text_message * yes_message,
                                 const struct text_message * no_message)
{
    return gui_syncyesno_run_w_tmo(TIMEOUT_BLOCK, YESNO_TMO, title,
                                   main_message, yes_message, no_message);
}

static bool yesno_pop_lines(const char *lines[], int line_cnt)
{
    const struct text_message message={lines, line_cnt};
    bool ret = (gui_syncyesno_run(&message,NULL,NULL)== YESNO_YES);
    FOR_NB_SCREENS(i)
        screens[i].clear_viewport();
    return ret;
}

/* YES/NO dialog, uses text parameter as prompt */
bool yesno_pop(const char* text)
{
#ifdef HAVE_YESNO_WORDWRAP
    /* Narrow screen: wrap the prompt at spaces instead of scrolling it. */
    static char buf[200];
    const char *lines[8];
    int n = 0, maxw = screens[SCREEN_MAIN].getwidth() - 4;
    char *p = buf;
    strlcpy(buf, P2STR((const unsigned char *)text), sizeof(buf));
    while (*p && n < (int)ARRAYLEN(lines))
    {
        char *fit = NULL, *q;
        lines[n++] = p;
        for (q = p;; q++)
        {
            if (*q != ' ' && *q != '\0')
                continue;
            char c = *q;
            int w;
            *q = '\0';
            screens[SCREEN_MAIN].getstringsize(p, &w, NULL);
            *q = c;
            if (w > maxw && fit)
                break;
            fit = q;
            if (!c)
                break;
        }
        if (*fit)
            *fit++ = '\0';
        p = fit;
    }
    return yesno_pop_lines(lines, n);
#else
    const char *lines[]= {text};
    return yesno_pop_lines(lines, 1);
#endif
}

/* YES/NO dialog, asks "Are you sure?", displays
   text parameter on second line.

   Says "Cancelled" if answered negatively.
*/
bool yesno_pop_confirm(const char* text)
{
    bool confirmed;
    const char *lines[] = {ID2P(LANG_ARE_YOU_SURE), text};
    confirmed = yesno_pop_lines(lines, 2);

    if (!confirmed)
        splash(HZ, ID2P(LANG_CANCEL));

    return confirmed;
}
