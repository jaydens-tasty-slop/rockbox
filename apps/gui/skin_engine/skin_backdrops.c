/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2010 Jonathan Gordon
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
#include <stdio.h>
#include <stdlib.h>
#include "core_alloc.h"
#include "string-extra.h"
#include "settings.h"
#include "wps_internals.h"
#include "skin_engine.h"
#ifdef HAVE_DEVLOG
#include "devlog.h"
#endif

#if !defined(__PCTOOL__) && defined(HAVE_BACKDROP_IMAGE)

#define NB_BDROPS SKINNABLE_SCREENS_COUNT*NB_SCREENS
#ifdef HAVE_NO_BACKDROP_FILES
#define BDROP_NAME_SIZE 24      /* BACKDROP_BUFFERNAME, "-" or a file's name cut
                                 * short: files are not loaded */
#else
#define BDROP_NAME_SIZE MAX_PATH
#endif
static struct skin_backdrop {
    char name[BDROP_NAME_SIZE];
    char *buffer;
    int buflib_handle;
    int ref_count;
    bool initialized;
    bool loaded;
    bool UNUSED_;
    uint8_t screen;
} backdrops[NB_BDROPS];

static int current_lcd_backdrop[NB_SCREENS];
#ifdef HAVE_BACKDROP_YIELD
static bool backdrop_moving;    /* no reload from inside buflib's move */
#endif

bool skin_backdrop_get_debug(int index, char **path, int *ref_count, size_t *size)
{

    if (index + 1 >= NB_BDROPS)
        return false;

    *path = backdrops[index].name;
    *ref_count = backdrops[index].ref_count;

#if defined(HAVE_REMOTE_LCD) && (LCD_REMOTE_DEPTH > 1) /* HAVE_REMOTE_LCD */
    enum screen_type screen = backdrops[index].screen;
    if (screen == SCREEN_REMOTE)
        *size = REMOTE_LCD_BACKDROP_BYTES;
    else
#endif
        *size = LCD_BACKDROP_BYTES;
    return true;
}

static int buflib_move_callback(int handle, void* current, void* new)
{
    (void)handle;

    for (int i=0; i<NB_BDROPS; i++)
    {
        if (backdrops[i].buffer == current)
        {
            backdrops[i].buffer = new;
            break;
        }
    }
#ifdef HAVE_BACKDROP_YIELD
    backdrop_moving = true;
#endif
    FOR_NB_SCREENS(n)
        skin_backdrop_show(current_lcd_backdrop[n]);
#ifdef HAVE_BACKDROP_YIELD
    backdrop_moving = false;
#endif
    return BUFLIB_CB_OK;
}
#ifdef HAVE_BACKDROP_YIELD
/* An image backdrop gives its memory back to an allocation that cannot fit
 * beside it (the playback block of a codec that borrows a block,
 * apps/playback.c, or a plugin's audio buffer), and loads again in
 * skin_backdrop_show() once the heap has room. The %VB buffer is drawn into
 * and stays. */
#define BACKDROP_RELOAD_HEADROOM (16 * 1024)
static int backdrop_loading = -1;       /* pinned while it loads: stays */
static unsigned backdrops_yielded;      /* a bit per backdrop */
static bool backdrops_changed;          /* the screen wants a repaint */

static bool backdrop_yields(int i)
{
    return backdrops[i].buffer && backdrops[i].loaded &&
           i != backdrop_loading &&
           strcmp(backdrops[i].name, BACKDROP_BUFFERNAME);
}

static void backdrop_give_back(int i)
{
    FOR_NB_SCREENS(n)
    {
        if (current_lcd_backdrop[n] == i)
        {
            screens[n].backdrop_show(NULL);
            current_lcd_backdrop[n] = -1;
        }
    }
    core_free(backdrops[i].buflib_handle);
    backdrops[i].buflib_handle = -1;
    backdrops[i].buffer = NULL;
    backdrops[i].loaded = false;
    backdrops_yielded |= 1u << i;
#ifdef HAVE_DEVLOG
    dev_log("backdrop %d: given back", i);
#endif
    backdrops_changed = true;
    skin_request_full_update(CUSTOM_STATUSBAR);
    skin_request_full_update(WPS);
}

static int buflib_shrink_callback(int handle, unsigned hints, void *start,
                                  size_t size)
{
    (void)hints;
    (void)start;
    (void)size;
    for (int i = 0; i < NB_BDROPS; i++)
    {
        if (backdrops[i].buflib_handle != handle || !backdrop_yields(i))
            continue;
        backdrop_give_back(i);
        return BUFLIB_CB_OK;
    }
    return BUFLIB_CB_CANNOT_SHRINK;
}

/* One backdrop gives its memory back, for an allocation that takes what is
 * free and so never fails. False: none can. */
bool skin_backdrops_yield_one(void)
{
    for (int i = 0; i < NB_BDROPS; i++)
    {
        if (backdrop_yields(i))
        {
            backdrop_give_back(i);
            return true;
        }
    }
    return false;
}

/* A backdrop loading (pinned) cannot give its memory back: wait for the
 * load to end. True if one was loading, so a failed allocation may retry
 * (the UI thread loads one again as soon as playback releases its block,
 * and the next track's block can come before the load ends) */
bool skin_backdrops_wait_loaded(void)
{
    if (backdrop_loading < 0)
        return false;
    while (backdrop_loading >= 0)
        sleep(HZ/50);
    return true;
}

/* What the backdrops would give back */
size_t skin_backdrops_yieldable(void)
{
    size_t bytes = 0;
    for (int i = 0; i < NB_BDROPS; i++)
        if (backdrop_yields(i))
            bytes += LCD_BACKDROP_BYTES;
    return bytes;
}

/* Load the backdrops that gave their memory back, once it fits with
 * headroom (no other allocation is asked to shrink for them) */
static void skin_backdrops_reload(void)
{
    if (!backdrops_yielded || backdrop_moving ||
        core_allocatable() < __builtin_popcount(backdrops_yielded) *
                             LCD_BACKDROP_BYTES + BACKDROP_RELOAD_HEADROOM)
        return;
#ifdef HAVE_DEVLOG
    dev_log("backdrops %x: loading again", backdrops_yielded);
#endif
    backdrops_yielded = 0;
    skin_backdrops_preload();
    backdrops_changed = true;
    skin_request_full_update(CUSTOM_STATUSBAR);
    skin_request_full_update(WPS);
}

/* True once after a backdrop gave its memory back or loaded again: a full
 * update repaints a skin's viewports only, and the space outside them
 * keeps the old pixels until the whole screen is repainted (viewport.c for
 * the menus, wps.c for Now Playing) */
bool skin_backdrops_take_change(void)
{
    bool changed = backdrops_changed;
    backdrops_changed = false;
    return changed;
}

static struct buflib_callbacks buflib_ops = {buflib_move_callback,
                                             buflib_shrink_callback, NULL};
#else
static struct buflib_callbacks buflib_ops = {buflib_move_callback, NULL, NULL};
#endif

bool skin_backdrop_init(void)
{
    bool go_status = !backdrops[0].initialized;
    if (go_status)
    {
        for (int i=0; i<NB_BDROPS; i++)
        {
            backdrops[i].buflib_handle = -1;
            backdrops[i].name[0] = '\0';
            backdrops[i].buffer = NULL;
            backdrops[i].initialized = true;
            backdrops[i].loaded = false;
            backdrops[i].ref_count = 0;
        }
        FOR_NB_SCREENS(i)
            current_lcd_backdrop[i] = -1;
    }
    return go_status;
}

int skin_backdrop_assign(char* backdrop, char *bmpdir,
                         enum screen_type screen)
{
    char filename[BDROP_NAME_SIZE];
    int i, free = -1;
    if (!backdrop)
        return -1;
    if (backdrop[0] == '-')
    {
        filename[0] = '-';
        filename[1] = '\0';
        filename[2] = '\0'; /* we check this later to see if we actually have an
                               image to load. != '\0' means display the image */
    }
    else if (!strcmp(backdrop, BACKDROP_BUFFERNAME))
    {
        strcpy(filename, backdrop);
    }
    else
    {
        get_image_filename(backdrop, bmpdir, filename, sizeof(filename));
    }
    for (i=0; i<NB_BDROPS; i++)
    {
        if (!backdrops[i].name[0] && free < 0)
        {
            free = i;
            break;
        }
#if !defined(HAVE_REMOTE_LCD)
        else if (!strcmp(backdrops[i].name, filename))
#else /* HAVE_REMOTE_LCD */
        else if (!strcmp(backdrops[i].name, filename) && backdrops[i].screen == screen)
#endif
        {
            backdrops[i].ref_count++;
            break;
        }
    }
    if (free >= 0)
    {
        strmemccpy(backdrops[free].name, filename, BDROP_NAME_SIZE);
        backdrops[free].buffer = NULL;
#if defined(HAVE_REMOTE_LCD)
        backdrops[free].screen = screen;
#else /* HAVE_REMOTE_LCD */
        (void) screen;
#endif
        backdrops[free].ref_count = 1;
        return free;
    }
    else if (i < NB_BDROPS)
        return i;
    return -1;
}

bool skin_backdrops_preload(void)
{
    bool retval = true;
    int i;
    char *filename;
    for (i=0; i<NB_BDROPS; i++)
    {
        if (backdrops[i].name[0] && !backdrops[i].buffer)
        {
            size_t buf_size;

            enum screen_type screen = SCREEN_MAIN;
#if defined(HAVE_REMOTE_LCD) && (LCD_REMOTE_DEPTH > 1) /* HAVE_REMOTE_LCD */
            screen = backdrops[i].screen;
            if (screen == SCREEN_REMOTE)
                buf_size = REMOTE_LCD_BACKDROP_BYTES;
            else
#endif
                buf_size = LCD_BACKDROP_BYTES;

            filename = backdrops[i].name;
            if (screen == SCREEN_MAIN && global_settings.backdrop_file[0] &&
                global_settings.backdrop_file[0] != '-' && filename[0] == '-')
            {
                filename = global_settings.backdrop_file;
            }
#ifdef HAVE_NO_BACKDROP_FILES
            /* image backdrops are not loaded (target RAM); the %VB
               draw-on-backdrop buffer still is */
            if (strcmp(filename, BACKDROP_BUFFERNAME))
                filename = "-";
#endif
            if (*filename && *filename != '-')
            {
                backdrops[i].buflib_handle = core_alloc_ex(buf_size, &buflib_ops);
                if (backdrops[i].buflib_handle > 0)
                {
                    backdrops[i].buffer = core_get_data(backdrops[i].buflib_handle);
                    if (strcmp(filename, BACKDROP_BUFFERNAME))
                    {
                        core_pin(backdrops[i].buflib_handle);
#ifdef HAVE_BACKDROP_YIELD
                        backdrop_loading = i;
#endif
                        backdrops[i].loaded =
                                screens[screen].backdrop_load(filename, backdrops[i].buffer);
#ifdef HAVE_BACKDROP_YIELD
                        backdrop_loading = -1;
#endif
                        core_unpin(backdrops[i].buflib_handle);
                        if (!backdrops[i].loaded)
                        {
                            core_free(backdrops[i].buflib_handle);
                            backdrops[i].buflib_handle = -1;
                            retval = false;
                        }
                    }
                    else
                    {
                        backdrops[i].loaded = true;
                        /* Bugfix themes which don't use %VB properly */
                        extern struct frame_buffer_t lcd_framebuffer_default;
#if defined(HAVE_REMOTE_LCD) /* HAVE_REMOTE_LCD */
                        extern struct frame_buffer_t lcd_remote_framebuffer_default;
                        if (screen == SCREEN_REMOTE)
                        {
                            memcpy(backdrops[i].buffer,
                                    lcd_remote_framebuffer_default.data, REMOTE_LCD_BACKDROP_BYTES);
                        }
                        else
#endif
                        {
                            memcpy(backdrops[i].buffer,
                                    lcd_framebuffer_default.data, LCD_BACKDROP_BYTES);
                        }
                    }
                }
                else
                    retval = false;
            }
            if (backdrops[i].name[0] == '-' && backdrops[i].loaded)
                backdrops[i].name[2] = '.';
        }
    }
    return retval;
}

void skin_backdrop_set_buffer(int backdrop_id, struct skin_viewport *svp)
{
    if (UNLIKELY(!svp))
        return;
    else if (backdrop_id < 0)
    {
#if 1
        /* ensure the current vp has been removed so it has to be reselected */
        screens[SCREEN_MAIN].set_viewport_ex(NULL, 0);
#   if defined(HAVE_REMOTE_LCD)
        screens[SCREEN_REMOTE].set_viewport_ex(NULL, 0);
#   endif
#endif
        /* WARNING: vp-> buffer is invaid till viewport is set to a screen */
        svp->vp.buffer = NULL; /*Default*/
        return;
    }

    enum screen_type screen = SCREEN_MAIN;
#if defined(HAVE_REMOTE_LCD) /* HAVE_REMOTE_LCD */
    screen = backdrops[backdrop_id].screen;
    if (screen == SCREEN_REMOTE)
        svp->framebuf.elems = REMOTE_LCD_BACKDROP_BYTES / sizeof(fb_remote_data);
    else
#endif
    {
        svp->framebuf.elems = LCD_BACKDROP_BYTES / sizeof(fb_data);
    }
    svp->framebuf.ch_ptr = backdrops[backdrop_id].buffer;
    svp->framebuf.stride = 0; /* default stride */
    svp->framebuf.get_address_fn = NULL; /*Default iterator*/
    screens[screen].viewport_set_buffer(&svp->vp, &svp->framebuf);
}

void skin_backdrop_show(int backdrop_id)
{
#ifdef HAVE_BACKDROP_YIELD
    skin_backdrops_reload();
#endif
    if (backdrop_id < 0)
    {
        screens[0].backdrop_show(NULL);
        current_lcd_backdrop[0] = -1;
        return;
    }
#if !defined(HAVE_REMOTE_LCD)
    enum screen_type screen = SCREEN_MAIN;
#else /* HAVE_REMOTE_LCD */
    enum screen_type screen = backdrops[backdrop_id].screen;
#endif

    if ((backdrops[backdrop_id].loaded == false) ||
        (backdrops[backdrop_id].name[0] == '-' &&
        backdrops[backdrop_id].name[2] == '\0'))
    {
        screens[screen].backdrop_show(NULL);
        current_lcd_backdrop[screen] = -1;
    }
    else if (backdrops[backdrop_id].buffer)
    {
        screens[screen].backdrop_show(backdrops[backdrop_id].buffer);
        current_lcd_backdrop[screen] = backdrop_id;
    }
}

void skin_backdrop_unload(int backdrop_id)
{
    backdrops[backdrop_id].ref_count--;
    if (backdrops[backdrop_id].ref_count <= 0)
    {
        core_free(backdrops[backdrop_id].buflib_handle);
        backdrops[backdrop_id].buffer = NULL;
        backdrops[backdrop_id].buflib_handle = -1;
        backdrops[backdrop_id].loaded = false;
        backdrops[backdrop_id].name[0] = '\0';
        backdrops[backdrop_id].ref_count = 0;
    }
}

void skin_backdrop_load_setting(void)
{
#ifdef HAVE_NO_BACKDROP_FILES
    return;     /* image backdrops are not loaded (target RAM) */
#endif
    int i;
    for(i=0;i<SKINNABLE_SCREENS_COUNT*NB_SCREENS;i++)
    {
#if !defined(HAVE_REMOTE_LCD)
        if (backdrops[i].name[0] == '-')
#else /* HAVE_REMOTE_LCD */
        if (backdrops[i].name[0] == '-' && backdrops[i].screen == SCREEN_MAIN)
#endif
        {
            if (global_settings.backdrop_file[0] &&
                global_settings.backdrop_file[0] != '-')
            {
                if (backdrops[i].buflib_handle <= 0)
                {
                    backdrops[i].buflib_handle =
                            core_alloc_ex(LCD_BACKDROP_BYTES, &buflib_ops);
                    if (backdrops[i].buflib_handle <= 0)
                        return;
                }
                bool loaded;
                core_pin(backdrops[i].buflib_handle);
                backdrops[i].buffer = core_get_data(backdrops[i].buflib_handle);
#ifdef HAVE_BACKDROP_YIELD
                backdrop_loading = i;
#endif
                loaded = screens[SCREEN_MAIN].backdrop_load(
                                                   global_settings.backdrop_file,
                                                   backdrops[i].buffer);
#ifdef HAVE_BACKDROP_YIELD
                backdrop_loading = -1;
#endif
                core_unpin(backdrops[i].buflib_handle);
                backdrops[i].name[2] = loaded ? '.' : '\0';
                backdrops[i].loaded = loaded;
#ifdef HAVE_BACKDROP_YIELD
                if (!loaded) {  /* no such file, as the default setting's
                                 * where the theme has none: a screen of heap */
                    backdrops[i].buflib_handle =
                            core_free(backdrops[i].buflib_handle);
                    backdrops[i].buffer = NULL;
                }
#endif
                return;
            }
            else
                backdrops[i].name[2] = '\0';
        }
#if NB_SCREENS > 1
        else if (backdrops[i].name[0] == '-')
        {
            backdrops[i].name[2] = '\0';
            return;
        }
#endif
    }
}
#elif defined(__PCTOOL__)

int skin_backdrop_assign(char* backdrop, char *bmpdir,
                         enum screen_type screen)
{
    (void)backdrop;
    (void)bmpdir;
    (void)screen;
    return 0;
}
void skin_backdrop_unload(int backdrop_id)
{
    (void)backdrop_id;
}
#else
static bool first_go = true;
bool skin_backdrop_init(void)
{
    bool go_status = first_go;
    first_go = false;
    return go_status;
}

void skin_backdrop_load_setting(void)
{
}

void skin_backdrop_show(int backdrop_id)
{
    (void) backdrop_id;
}
#endif
