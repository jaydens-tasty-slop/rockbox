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
#include "rtc.h"
#include "timefuncs.h"
#include "efi.h"
#include <string.h>

void rtc_init(void)
{
}

int rtc_read_datetime(struct tm *tm)
{
    efi_time_t t;

    if (EFI_ERROR(efi_rt->get_time(&t, NULL)))
        return -1;

    memset(tm, 0, sizeof(*tm));
    tm->tm_year = t.year - 1900;
    tm->tm_mon  = t.month - 1;
    tm->tm_mday = t.day;
    tm->tm_hour = t.hour;
    tm->tm_min  = t.minute;
    tm->tm_sec  = t.second;
    set_day_of_week(tm);
    set_day_of_year(tm);
    return 0;
}

int rtc_write_datetime(const struct tm *tm)
{
    efi_time_t t;

    if (EFI_ERROR(efi_rt->get_time(&t, NULL)))
        memset(&t, 0, sizeof(t));

    t.year   = tm->tm_year + 1900;
    t.month  = tm->tm_mon + 1;
    t.day    = tm->tm_mday;
    t.hour   = tm->tm_hour;
    t.minute = tm->tm_min;
    t.second = tm->tm_sec;
    t.nanosecond = 0;

    return EFI_ERROR(efi_rt->set_time(&t)) ? -1 : 0;
}
