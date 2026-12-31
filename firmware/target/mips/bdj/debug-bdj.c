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
#include "kernel.h"
#include "lcd.h"
#include "font.h"
#include "button.h"
#include "action.h"
#include "syscall-bdj.h"

bool dbg_hw_info(void)
{
    extern unsigned char *audiobufend;

    lcd_setfont(FONT_SYSFIXED);
    do
    {
        lcd_clear_display();
        lcd_puts(0, 0, "[Blu-ray player]");
        lcd_putsf(0, 2, "Guest RAM: %lu KB", (unsigned long)audiobufend / 1024);
        lcd_putsf(0, 3, "Java heap free: %d KB",
                  bdj_syscall(BDJ_HOST_INFO, 0, 0, 0));
        lcd_putsf(0, 4, "PCM queued: %d ms",
                  bdj_syscall(BDJ_PCM_PENDING, 0, 0, 0) / (48 * 4));
        lcd_putsf(0, 6, "Remote keys: %08x",
                  bdj_syscall(BDJ_BUTTON_POLL, 0, 0, 0));
        lcd_putsf(0, 7, "Buttons:     %08x", button_status());
        lcd_puts(0, 9, "press keys to test; back to exit");
        lcd_update();
    }
    while (get_action(CONTEXT_STD, HZ / 10) != ACTION_STD_CANCEL);

    lcd_setfont(FONT_UI);
    return false;
}

bool dbg_ports(void)
{
    return false;
}
