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
#ifndef __X86_64_UEFI_H__
#define __X86_64_UEFI_H__

#include "config.h"

/* Memory map
 *
 * UEFI firmware identity-maps all of memory, and the PE image produced by
 * tools/mkuefi.sh has no relocations, so firmware places it at its link
 * address. The image spans all of "DRAM": code, data, bss, then the audio,
 * codec and plugin buffers. The first page holds the PE headers. */
#define DRAM_BASE           UEFI_IMAGE_BASE
#define DRAM_SIZE           (MEMORYSIZE * 1024 * 1024)
#define DRAM_END            (DRAM_BASE + DRAM_SIZE)

#define UEFI_STACKSIZE      0x10000
#define UEFI_IRQSTACKSIZE   0x4000

#endif /* __X86_64_UEFI_H__ */
