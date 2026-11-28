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

#include "cpu.h"
#include <stdint.h>

/* Interrupts are owned by the firmware: its timer interrupt is what drives
 * the Rockbox tick (as an event notification at TPL_CALLBACK), so masking
 * interrupts with cli is enough to keep the tick out of critical sections. */
#define HIGHEST_IRQ_LEVEL   0
#define X86_EFLAGS_IF       0x200

static inline unsigned long __read_flags(void)
{
    unsigned long flags;
    asm volatile ("pushfq; popq %0" : "=r" (flags) : : "memory");
    return flags;
}

static inline void enable_irq(void)
{
    asm volatile ("sti" : : : "memory");
}

static inline void disable_irq(void)
{
    asm volatile ("cli" : : : "memory");
}

static inline int set_irq_level(int level)
{
    int oldlevel = (__read_flags() & X86_EFLAGS_IF) ? X86_EFLAGS_IF : 0;
    if (level)
        enable_irq();
    else
        disable_irq();
    return oldlevel;
}

static inline int disable_irq_save(void)
{
    int oldlevel = (__read_flags() & X86_EFLAGS_IF) ? X86_EFLAGS_IF : 0;
    disable_irq();
    return oldlevel;
}

static inline void restore_irq(int level)
{
    if (level)
        enable_irq();
}

/* Called with interrupts disabled. sti only takes effect after the next
 * instruction, so no interrupt can slip in before the hlt. */
static inline void core_sleep(void)
{
    asm volatile ("sti; hlt" : : : "memory");
}

/* DMA is cache coherent on x86 */
static inline void commit_dcache(void) {}
static inline void commit_discard_dcache(void) {}
static inline void commit_discard_idcache(void) {}

/* Delays use the TSC, calibrated against the firmware's Stall() at boot */
extern uint64_t uefi_tsc_per_us;

static inline uint64_t rdtsc(void)
{
    uint32_t lo, hi;
    asm volatile ("rdtsc" : "=a" (lo), "=d" (hi));
    return ((uint64_t)hi << 32) | lo;
}

static inline void udelay(unsigned int us)
{
    uint64_t end = rdtsc() + us * uefi_tsc_per_us;
    while ((int64_t)(rdtsc() - end) < 0)
        asm volatile ("pause");
}

static inline void mdelay(unsigned int ms)
{
    udelay(ms * 1000);
}

static inline uint32_t swap32_hw(uint32_t value)
{
    return __builtin_bswap32(value);
}

static inline uint16_t swap16_hw(uint16_t value)
{
    return __builtin_bswap16(value);
}

/* Write a debug string to the first serial port */
void uefi_serial_puts(const char *s);
void uefi_serial_printf(const char *fmt, ...)
    __attribute__((format(printf, 1, 2)));

#endif /* __SYSTEM_TARGET_H__ */
