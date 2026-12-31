/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2006 by Linus Nielsen Feltzing
 * Copyright (C) 2026 Jayden Milne
 *
 * From firmware/target/arm/imx31/gigabeat-s/button-target.h.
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

#ifndef _BUTTON_TARGET_H_
#define _BUTTON_TARGET_H_

#include "config.h"

/* Same codes as the Gigabeat S, whose keypad and keymaps this target
 * borrows; see button-uefi.c for the keyboard layout. */
#define BUTTON_LEFT         (1 << 0)
#define BUTTON_UP           (1 << 1)
#define BUTTON_DOWN         (1 << 2)
#define BUTTON_RIGHT        (1 << 3)
#define BUTTON_SELECT       (1 << 4)
#define BUTTON_BACK         (1 << 5)
#define BUTTON_MENU         (1 << 6)
#define BUTTON_VOL_UP       (1 << 7)
#define BUTTON_VOL_DOWN     (1 << 8)
#define BUTTON_PREV         (1 << 9)
#define BUTTON_PLAY         (1 << 10)
#define BUTTON_NEXT         (1 << 11)
#define BUTTON_POWER        (1 << 12)

#define BUTTON_MAIN         (0x00001fff)

/* Remote control buttons (unused, but referenced by the keymaps) */
#define BUTTON_RC_VOL_UP    (1 << 13)
#define BUTTON_RC_VOL_DOWN  (1 << 14)
#define BUTTON_RC_FF        (1 << 15)
#define BUTTON_RC_REW       (1 << 16)
#define BUTTON_RC_PLAY      (1 << 17)
#define BUTTON_RC_DSP       (1 << 18)

#define BUTTON_REMOTE       (0x0007e000)

#define POWEROFF_BUTTON     BUTTON_POWER
#define POWEROFF_COUNT      10

/* Input diagnostics for the debug menu (see debug-uefi.c). */
const char *uefi_input_mode_name(void); /* the selected backend: USB HID, PS/2
                                           make/break, or EFI console fallback */
int  uefi_input_last_scancode(void);    /* last raw key code seen, 0 if none */

/* USB HID scan results: one entry per USB interface the init scan examined. */
int  uefi_usb_scan_count(void);
bool uefi_usb_scan_get(int i, int *cls, int *sub, int *pro, int *res);

#endif /* _BUTTON_TARGET_H_ */
