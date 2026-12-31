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
#include "debug.h"
#include <stddef.h>
#include "load_code.h"
#include "syscall-bdj.h"

/* The Java side loads modules: it places the data and connects the code */
void *lc_open(const char *filename, unsigned char *buf, size_t buf_size)
{
    int address = bdj_syscall(BDJ_MODULE_LOAD, BDJ_PTR(filename), 0, 0);
    if (address <= 0)
    {
        DEBUGF("module_load(%s): %d", filename, address);
        return NULL;
    }

    struct lc_header *hdr = (struct lc_header *)address;
    if (hdr->load_addr < buf || hdr->end_addr > buf + buf_size)
    {
        DEBUGF("module doesn't fit in its buffer");
        return NULL;
    }
    return hdr;
}
