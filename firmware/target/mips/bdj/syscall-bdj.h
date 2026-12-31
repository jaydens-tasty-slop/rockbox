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

#ifndef __SYSCALL_BDJ_H__
#define __SYSCALL_BDJ_H__

#include <stdint.h>

/* The numbers and meanings are docs/abi.md of the RockDisc repository. */
enum bdj_syscall
{
    BDJ_EXIT = 1,
    BDJ_TIME_MS,
    BDJ_IDLE,
    BDJ_LOG,
    BDJ_LCD_UPDATE,
    BDJ_BUTTON_POLL,
    BDJ_PCM_WRITE,
    BDJ_PCM_SPACE,
    BDJ_PCM_CTL,
    BDJ_PCM_PENDING,
    BDJ_TIME_RTC,
    BDJ_MODULE_LOAD,
    BDJ_HOST_INFO,

    BDJ_OPEN = 20,
    BDJ_CLOSE,
    BDJ_READ,
    BDJ_WRITE,
    BDJ_LSEEK,
    BDJ_FSIZE,
    BDJ_FTRUNCATE,
    BDJ_STAT,
    BDJ_OPENDIR,
    BDJ_READDIR,
    BDJ_CLOSEDIR,
    BDJ_MKDIR,
    BDJ_RMDIR,
    BDJ_UNLINK,
    BDJ_RENAME,
    BDJ_STATFS,
    BDJ_FSYNC,
};

enum bdj_pcm_ctl
{
    BDJ_PCM_STOP,
    BDJ_PCM_START,
    BDJ_PCM_PAUSE,
    BDJ_PCM_RESUME,
};

static inline int bdj_syscall(enum bdj_syscall number, uint32_t arg0,
                              uint32_t arg1, uint32_t arg2)
{
    register uint32_t v0 asm("$2") = number;
    register uint32_t a0 asm("$4") = arg0;
    register uint32_t a1 asm("$5") = arg1;
    register uint32_t a2 asm("$6") = arg2;
    asm volatile ("syscall" : "+r" (v0) : "r" (a0), "r" (a1), "r" (a2)
                  : "memory");
    return v0;
}

#define BDJ_PTR(p) ((uint32_t)(uintptr_t)(p))

void bdj_log(const char *text);

#endif /* __SYSCALL_BDJ_H__ */
