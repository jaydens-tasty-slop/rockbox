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

struct regs
{
    uint64_t r[6];  /*  0-40 - Registers rbx, rbp, r12-r15 */
    uint64_t sp;    /*    48 - Stack pointer */
    uint64_t start; /*    56 - Thread start address, or NULL when started */
};

/* UEFI firmware calls and the timer callback run on the current thread's
 * stack, so leave them plenty of room. */
#define DEFAULT_STACK_SIZE 0x4000 /* Bytes */
