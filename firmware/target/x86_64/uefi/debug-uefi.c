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
#include "efi.h"

bool dbg_hw_info(void)
{
    efi_system_table_t *st = efi_system_table;
    char vendor[64];
    int i;

    for (i = 0; i < (int)sizeof(vendor) - 1 && st->firmware_vendor[i]; i++)
        vendor[i] = st->firmware_vendor[i] < 0x80 ? st->firmware_vendor[i] : '?';
    vendor[i] = '\0';

    lcd_setfont(FONT_SYSFIXED);
    do
    {
        lcd_clear_display();
        lcd_puts(0, 0, "[UEFI hardware info]");
        lcd_putsf(0, 2, "Firmware: %s", vendor);
        lcd_putsf(0, 3, "Revision: %u.%u", st->firmware_revision >> 16,
                  st->firmware_revision & 0xffff);
        lcd_putsf(0, 4, "UEFI: %u.%u", st->hdr.revision >> 16,
                  (st->hdr.revision & 0xffff) / 10);
        lcd_putsf(0, 5, "TSC: %lu MHz", (unsigned long)uefi_tsc_per_us);

        lcd_putsf(0, 7, "Input: %s", uefi_input_mode_name());
        lcd_putsf(0, 8, "Buttons:  %08x", button_status());
        lcd_putsf(0, 9, "Last key: %02x", uefi_input_last_scancode());

        int n = uefi_usb_scan_count();
        lcd_putsf(0, 11, "USB ifaces: %d  (cls/sub/pro res)", n);
        for (int k = 0; k < n && k < 6; k++)
        {
            int cls, sub, pro, r;
            if (uefi_usb_scan_get(k, &cls, &sub, &pro, &r))
                lcd_putsf(0, 12 + k, " %d: %02x/%02x/%02x %c",
                          k, cls, sub, pro, (char)r);
        }
        lcd_puts(0, 19, "press keys to test; back to exit");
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
