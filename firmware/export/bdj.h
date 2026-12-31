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

#ifndef __BDJ_H__
#define __BDJ_H__

#include "config.h"

/* Guest memory map. RAM is one block from address 0 whose size is only known
 * at boot, so the audio buffer comes last and grows to the end of it. The
 * text of codecs and plugins has no RAM behind it: the VM runs it from the
 * translated classes (or decodes it from the ELF), so it lives in address
 * ranges of its own. See docs/abi.md of the RockDisc repository. */
#define BDJ_CORE_BASE           0x00001000
#define BDJ_CODEC_TEXT_BASE     0x10000000
#define BDJ_PLUGIN_TEXT_BASE    0x20000000
#define BDJ_OVERLAY_TEXT_BASE   0x30000000

/* The codec and plugin buffers sit at a fixed address so that modules don't
 * depend on the size of the core; app.lds checks that the core fits. */
#define BDJ_CODEC_BASE          0x00300000
#define BDJ_PLUGIN_BASE         (BDJ_CODEC_BASE + CODEC_SIZE)
#define BDJ_AUDIOBUF_BASE       (BDJ_PLUGIN_BASE + PLUGIN_BUFFER_SIZE)

#define BDJ_STACKSIZE           0x8000

#define CACHEALIGN_BITS         4
#define CACHEALIGN_SIZE         16

#endif /* __BDJ_H__ */
