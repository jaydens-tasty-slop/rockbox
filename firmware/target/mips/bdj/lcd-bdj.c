/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox Project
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
#include "system.h"
#include "lcd.h"
#include "syscall-bdj.h"

extern struct frame_buffer_t lcd_framebuffer_default;

static bool lcd_on;

static void send_rect(int x, int y, int width, int height)
{
    bdj_syscall(BDJ_LCD_UPDATE, BDJ_PTR(lcd_framebuffer_default.fb_ptr),
                x | y << 16, width | height << 16);
}

void lcd_init_device(void)
{
    lcd_on = true;
}

void lcd_update_rect(int x, int y, int width, int height)
{
    if (!lcd_on)
        return;

    if (x < 0)
    {
        width += x;
        x = 0;
    }
    if (y < 0)
    {
        height += y;
        y = 0;
    }
    width = MIN(width, LCD_WIDTH - x);
    height = MIN(height, LCD_HEIGHT - y);

    if (width > 0 && height > 0)
        send_rect(x, y, width, height);
}

void lcd_update(void)
{
    lcd_update_rect(0, 0, LCD_WIDTH, LCD_HEIGHT);
}

bool lcd_active(void)
{
    return lcd_on;
}

/* A frame address of 0 means black to the Java side */
static void send_black(void)
{
    bdj_syscall(BDJ_LCD_UPDATE, 0, 0, LCD_WIDTH | LCD_HEIGHT << 16);
}

void lcd_enable(bool on)
{
    if (on == lcd_on)
        return;

    lcd_on = on;
    if (on)
    {
        lcd_update();
        send_event(LCD_EVENT_ACTIVATION, NULL);
    }
    else
        send_black();
}
