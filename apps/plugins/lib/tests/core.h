/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What the core's FAT code needs of config.h, system.h, kernel.h and others,
 * for a PC and one thread. It comes before everything else (-include), and
 * then those headers are empty: */
#ifndef CORE_H
#define CORE_H
#define __CONFIG_H__
#define KERNEL_H
#define MUTEX_H
#define MRSW_LOCK_H
#define THREAD_H
#define DEBUG_H
#define LOGF_H
#define DEVLOG_H
#define __PANIC_H__
#define __STORAGE_H__
#define _DISK_H_
#define __PATHS_H__

#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

/* config.h */
#define PLATFORM_NATIVE 1
#define PLATFORM_HOSTED 2
#define CONFIG_PLATFORM PLATFORM_NATIVE
#define MEMORYSIZE 2
#define NUM_DRIVES 1
#define NUM_VOLUMES 1
#define NUM_VOLUMES_PER_DRIVE 1
#define CONFIG_RTC 1
#define CONFIG_STORAGE 0
#define ROCKBOX_LITTLE_ENDIAN 1
#define ROCKBOX_DIR "/.rockbox"
#define HZ 100
#define ICODE_ATTR
#define IBSS_ATTR
#define SHAREDBSS_ATTR
#define STATICIRAM
#define INIT_ATTR
#define ucschar_t unsigned short

/* the core's own: a copy of its macros could differ */
#define __PCTOOL__ 1                    /* no player's CPU */
#undef htole16
#undef htole32
#undef htole64
#undef htobe16
#undef htobe32
#undef htobe64
#include "system.h"
#undef __PCTOOL__
#define find_first_set_bit(x) ((x) ? __builtin_ctz(x) : 32)

/* kernel.h: nobody else runs */
struct mutex { int unused; };
struct mrsw_lock { int unused; };
#define mutex_init(lock) ((void)(lock))
#define mutex_lock(lock) ((void)(lock))
#define mutex_unlock(lock) ((void)(lock))
#define mrsw_init(lock) ((void)(lock))
#define mrsw_read_acquire(lock) ((void)(lock))
#define mrsw_read_release(lock) ((void)(lock))
#define mrsw_write_acquire(lock) ((void)(lock))
#define mrsw_write_release(lock) ((void)(lock))
#define yield() ((void)0)
#define current_tick 0

/* messages */
#define CARD_PANIC 78
#define DEBUGF(...) ((void)0)
#define logf(...) ((void)0)
#define dev_log(...) ((void)0)
#define dev_msg(...) ((void)0)
#define panicf(...) _exit(CARD_PANIC)    /* the player stops */

/* storage.h: card.c */
#include "mv.h"
int storage_read_sectors(sector_t start, int count, void *data);
int storage_write_sectors(sector_t start, int count, const void *data);

#endif
