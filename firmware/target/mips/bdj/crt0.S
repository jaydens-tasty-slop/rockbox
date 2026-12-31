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

    .set    noreorder

    .section .init.text,"ax",%progbits
    .global _start
    .extern main

    /* Entry from the VM: $a0 = size of RAM in bytes */
_start:
    la      $29, stackend
    la      $8, _bssbegin
    la      $9, _bssend
1:  sw      $0, 0($8)
    addiu   $8, $8, 4
    bne     $8, $9, 1b
     nop

    la      $8, stackbegin
    li      $10, 0xdeadbeef
2:  sw      $10, 0($8)
    addiu   $8, $8, 4
    bne     $8, $29, 2b
     nop

    la      $8, audiobufend
    sw      $4, 0($8)
    addiu   $29, $29, -16           /* o32 home area for main's arguments */
    jal     main
     nop
3:  li      $2, 1                   /* BDJ_EXIT */
    syscall
    b       3b
     nop

    .section .data
    .align  2
    .global audiobufend
audiobufend:                        /* used by core_alloc.c */
    .word   0
