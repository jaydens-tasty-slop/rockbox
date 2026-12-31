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
#include "timer.h"
#include "power.h"
#include "syscall-bdj.h"
#include <string.h>

#define TICK_MS (1000 / HZ)

/* After a long stall (a slow disc read, the player's own menu) only this many
 * ticks are made up for; the rest of the time is dropped. */
#define MAX_CATCH_UP_TICKS (HZ / 2)

int bdj_irq_state;

static uint32_t last_tick_ms;
static bool tick_started;
static bool in_tick;

static inline uint32_t time_ms(void)
{
    return bdj_syscall(BDJ_TIME_MS, 0, 0, 0);
}

void tick_start(unsigned int interval_in_ms)
{
    (void)interval_in_ms;
    last_tick_ms = time_ms();
    tick_started = true;
}

void bdj_poll_tick(void)
{
    if (!tick_started || in_tick)
        return;

    uint32_t due = (time_ms() - last_tick_ms) / TICK_MS;
    if (due == 0)
        return;

    last_tick_ms += due * TICK_MS;
    if (due > MAX_CATCH_UP_TICKS)
        due = MAX_CATCH_UP_TICKS;

    /* Tick tasks see what an interrupt handler would: interrupts off, and no
     * nested tick when one of them restores the level. */
    int oldlevel = disable_irq_save();
    in_tick = true;
    while (due-- > 0)
        call_tick_tasks();
    in_tick = false;
    restore_irq(oldlevel);
}

void bdj_wait_tick(void)
{
    uint32_t since_tick = time_ms() - last_tick_ms;
    if (since_tick < TICK_MS)
        bdj_syscall(BDJ_IDLE, TICK_MS - since_tick, 0, 0);
    enable_irq();
}

void udelay(unsigned int us)
{
    mdelay((us + 999) / 1000);
}

void mdelay(unsigned int ms)
{
    uint32_t start = time_ms();
    uint32_t elapsed;
    while ((elapsed = time_ms() - start) < ms)
        bdj_syscall(BDJ_IDLE, ms - elapsed, 0, 0);
}

void bdj_log(const char *text)
{
    bdj_syscall(BDJ_LOG, BDJ_PTR(text), strlen(text), 0);
}

void system_init(void)
{
    bdj_log("Rockbox starting");
}

void system_reboot(void)
{
    while (1)
        bdj_syscall(BDJ_EXIT, 1, 0, 0);
}

/* After a panic: any key leaves the application */
void system_exception_wait(void)
{
    while (bdj_syscall(BDJ_BUTTON_POLL, 0, 0, 0))
        mdelay(20);
    while (!bdj_syscall(BDJ_BUTTON_POLL, 0, 0, 0))
        mdelay(20);
}

void power_init(void)
{
}

void power_off(void)
{
    while (1)
        bdj_syscall(BDJ_EXIT, 0, 0, 0);
}

/* Called unconditionally by main() on native targets */
void i2c_init(void)
{
}

void adc_init(void)
{
}

int system_memory_guard(int newmode)
{
    (void)newmode;
    return 0;
}

/* The user timer runs from the tick, so it can't be faster than that */
static long timer_period_ticks;
static long timer_next_tick;

static void timer_tick(void)
{
    if (TIME_BEFORE(current_tick, timer_next_tick))
        return;
    timer_next_tick = current_tick + timer_period_ticks;
    if (pfn_timer)
        pfn_timer();
}

bool timer_set(long cycles, bool start)
{
    if (cycles <= 0)
        return false;

    if (start && pfn_unregister)
    {
        pfn_unregister();
        pfn_unregister = NULL;
    }

    timer_period_ticks = MAX(cycles * HZ / TIMER_FREQ, 1);
    return start ? timer_start() : true;
}

bool timer_start(void)
{
    timer_stop();
    timer_next_tick = current_tick + timer_period_ticks;
    return tick_add_task(timer_tick) == 0;
}

void timer_stop(void)
{
    tick_remove_task(timer_tick);
}
