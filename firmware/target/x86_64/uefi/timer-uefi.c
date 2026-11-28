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
#include "timer.h"
#include "efi.h"

/* The user timer is a second firmware timer event. TIMER_FREQ matches the
 * 100ns unit of SetTimer(), though the real resolution is bounded by the
 * firmware's own timer interrupt. */

static efi_event_t timer_event;
static uint64_t timer_period;

static void EFIAPI timer_notify(efi_event_t event, void *context)
{
    (void)event;
    (void)context;
    if (pfn_timer)
        pfn_timer();
}

bool timer_set(long cycles, bool start)
{
    if (cycles <= 0)
        return false;

    if (!timer_event &&
        EFI_ERROR(efi_bs->create_event(EVT_TIMER | EVT_NOTIFY_SIGNAL,
                                       TPL_CALLBACK, timer_notify, NULL,
                                       &timer_event)))
        return false;

    if (start && pfn_unregister)
    {
        pfn_unregister();
        pfn_unregister = NULL;
    }

    timer_period = cycles;

    if (start)
        return timer_start();
    return true;
}

bool timer_start(void)
{
    return !EFI_ERROR(efi_bs->set_timer(timer_event, TimerPeriodic,
                                        timer_period));
}

void timer_stop(void)
{
    if (timer_event)
        efi_bs->set_timer(timer_event, TimerCancel, 0);
}
