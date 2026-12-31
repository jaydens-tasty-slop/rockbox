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
#include "syscall-bdj.h"

void rtc_init(void)
{
}

int rtc_read_datetime(struct tm *tm)
{
    time_t now = bdj_syscall(BDJ_TIME_RTC, 0, 0, 0);
    gmtime_r(&now, tm);     /* the Java side already returns local time */
    return 0;
}

/* The player's clock is not ours to set */
int rtc_write_datetime(const struct tm *tm)
{
    (void)tm;
    return -1;
}
