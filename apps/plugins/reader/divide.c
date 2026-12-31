/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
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
#include "divide.h"

uint32_t divide(uint64_t number, uint32_t by)
{
    uint32_t rest = 0, result = 0;

    for (int bit = 63; bit >= 0; bit--)
    {
        uint32_t carry = rest >> 31;
        rest = rest << 1 | (uint32_t)(number >> bit & 1);
        result <<= 1;
        if (carry || rest >= by)
        {
            rest -= by;
            result |= 1;
        }
    }
    return result;
}
