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

#ifndef __SYSTEM_TARGET_H__
#define __SYSTEM_TARGET_H__

#include <stdbool.h>
#include <stdint.h>
#include "cpu.h"

/* Nothing interrupts the guest. Its only "interrupt" is the kernel tick, which
 * is delivered at the points where the kernel turns interrupts on or sleeps:
 * every yield goes through one of them. */
#define HIGHEST_IRQ_LEVEL   0
#define BDJ_IRQ_ON          1

extern int bdj_irq_state;

/* Run the ticks that are due, if any */
void bdj_poll_tick(void);
/* Sleep until the next tick or a host event, then run the ticks due */
void bdj_wait_tick(void);

static inline void enable_irq(void)
{
    bdj_irq_state = BDJ_IRQ_ON;
    bdj_poll_tick();
}

static inline void disable_irq(void)
{
    bdj_irq_state = 0;
}

static inline int set_irq_level(int level)
{
    int oldlevel = bdj_irq_state;
    bdj_irq_state = level;
    return oldlevel;
}

static inline int disable_irq_save(void)
{
    return set_irq_level(0);
}

static inline void restore_irq(int level)
{
    bdj_irq_state = level;
}

/* Called with interrupts disabled, returns with them enabled */
static inline void core_sleep(void)
{
    bdj_wait_tick();
}

static inline void commit_dcache(void) {}
static inline void commit_discard_dcache(void) {}
static inline void commit_discard_idcache(void) {}

void udelay(unsigned int us);
void mdelay(unsigned int ms);

static inline uint32_t swap32_hw(uint32_t value)
{
    return __builtin_bswap32(value);
}

static inline uint16_t swap16_hw(uint16_t value)
{
    return __builtin_bswap16(value);
}

#endif /* __SYSTEM_TARGET_H__ */
