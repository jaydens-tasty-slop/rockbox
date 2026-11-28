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
#include "panic.h"
#include "efi.h"

/* The firmware owns the timer interrupt. A periodic timer event is
 * delivered to us as a notification at TPL_CALLBACK, preempting whatever
 * thread is running just like a hardware tick interrupt would. */
static efi_event_t tick_event;

static void EFIAPI tick_notify(efi_event_t event, void *context)
{
    (void)event;
    (void)context;
    call_tick_tasks();
}

void tick_start(unsigned int interval_in_ms)
{
    efi_status_t status;

    status = efi_bs->create_event(EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK,
                                  tick_notify, NULL, &tick_event);
    if (EFI_ERROR(status))
        panicf("tick: CreateEvent failed");

    /* Timer period is in units of 100ns */
    status = efi_bs->set_timer(tick_event, TimerPeriodic,
                               interval_in_ms * 10000ull);
    if (EFI_ERROR(status))
        panicf("tick: SetTimer failed");
}
