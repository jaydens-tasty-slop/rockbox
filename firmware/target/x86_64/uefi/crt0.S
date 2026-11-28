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

    .section .startup.text,"ax",%progbits
    .global _start
    .global efi_image_handle
    .global efi_system_table
    .extern main

    /* UEFI entry point, MS calling convention:
     *   rcx = image handle, rdx = system table */
_start:
    movq    %rcx, efi_image_handle(%rip)
    movq    %rdx, efi_system_table(%rip)

    /* Clear the BSS segment */
    cld
    leaq    _bssbegin(%rip), %rdi
    leaq    _bssend(%rip), %rcx
    subq    %rdi, %rcx
    xorl    %eax, %eax
    rep stosb

    /* Fill the main stack with the overflow marker and switch to it */
    leaq    stackbegin(%rip), %rdi
    leaq    stackend(%rip), %rcx
    subq    %rdi, %rcx
    shrq    $2, %rcx
    movl    $0xdeadbeef, %eax
    rep stosl
    leaq    stackend(%rip), %rsp

    call    main

1:  hlt
    jmp     1b

    .section .data
    .balign 8
efi_image_handle:
    .quad   0
efi_system_table:
    .quad   0

    .section .note.GNU-stack,"",%progbits
