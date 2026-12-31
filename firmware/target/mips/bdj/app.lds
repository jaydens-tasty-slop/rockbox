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
#include "cpu.h"

OUTPUT_FORMAT(elf32-littlemips)
OUTPUT_ARCH(mips)
ENTRY(_start)
STARTUP(target/mips/bdj/crt0.o)

SECTIONS
{
    .text BDJ_CORE_BASE :
    {
        loadaddress = .;
        _loadaddress = .;
        KEEP(*(.init.text));
        *(.text*);
        *(.init*);
        *(.icode*);
    }

    .rodata ALIGN(16) :
    {
        *(.rodata*);
        *(.irodata*);
    }

    .data ALIGN(16) :
    {
        *(.data*);
        *(.idata*);
    }

    .bss ALIGN(16) (NOLOAD) :
    {
        _bssbegin = .;
        *(.sbss*);
        *(.bss*);
        *(.ibss*);
        *(.scommon);
        *(COMMON);
        . = ALIGN(16);
        _bssend = .;
    }

    .stack (NOLOAD) :
    {
        stackbegin = .;
        . += BDJ_STACKSIZE;
        stackend = .;
    }
    _end = .;

    codecbuf = BDJ_CODEC_BASE;
    pluginbuf = BDJ_PLUGIN_BASE;
    audiobuffer = BDJ_AUDIOBUF_BASE;

    /DISCARD/ :
    {
        *(.eh_frame);
        *(.comment);
        *(.MIPS.abiflags);
        *(.reginfo);
        *(.gnu.attributes);
        *(.pdr);
        *(.rel.dyn);
    }
}

ASSERT(_end <= BDJ_CODEC_BASE, "core reaches into the codec buffer: raise BDJ_CODEC_BASE")
