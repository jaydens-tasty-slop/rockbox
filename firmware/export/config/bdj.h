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
/*
 * Rockbox as a Blu-ray Disc Java application. The core runs on a small MIPS
 * virtual machine inside the player's Java runtime; everything a driver would
 * do is a system call to the Java side.
 */

#define MODEL_NAME      "Blu-ray player"
#define MODEL_NUMBER    135

#define BOOTDIR "/.rockbox"

/* CPU defines */
#define CONFIG_CPU      BDJ_VM
#define CPU_FREQ        100000000 /* nominal: the player decides */
#define TIMER_FREQ      1000

/* Kernel defines */
#define INCLUDE_TIMEOUT_API
#define HAVE_SEMAPHORE_OBJECTS

/* Buffers for plugins and codecs: data only, see bdj.h */
#define PLUGIN_BUFFER_SIZE  0x180000
#define CODEC_SIZE          0x100000

/* LCD defines: scaled up by the Java side */
#define CONFIG_LCD          LCD_BDJ
#ifndef LCD_WIDTH
#define LCD_WIDTH           320
#define LCD_HEIGHT          240
#endif
#define LCD_DEPTH           16
#define LCD_PIXELFORMAT     RGB565
#define LCD_DPI             96
#define HAVE_LCD_COLOR
#define HAVE_LCD_BITMAP
#define HAVE_LCD_ENABLE

/* No backlight; turning it off blanks the picture, like a screen saver */
#define HAVE_BACKLIGHT
#define DEFAULT_BACKLIGHT_TIMEOUT 120 /* s: a TV is watched from afar */

/* Audio: BD-J sound clips are 48 kHz */
#define HW_SAMPR_CAPS       (SAMPR_CAP_48)
#define HAVE_DUMMY_CODEC
#define HAVE_SW_TONE_CONTROLS
#define HAVE_SW_VOLUME_CONTROL

/* The remote's keys are mapped onto the Gigabeat S keypad, whose keymaps and
 * plugin buttons are reused unchanged. */
#define CONFIG_KEYPAD       GIGABEAT_S_PAD

/* Files are system calls: there are no sectors and no FAT driver */
#define CONFIG_STORAGE      STORAGE_RAMDISK
#define HAVE_SYSCALL_FILESYSTEM

#define CONFIG_RTC          RTC_BDJ

/* Powering off leaves the disc application */
#define HAVE_SW_POWEROFF

#define USB_NONE

/* Rockbox capabilities */
#define HAVE_ALBUMART
#define HAVE_BMP_SCALING
#define HAVE_JPEG
#define HAVE_TAGCACHE
#define HAVE_QUICKSCREEN
#define HAVE_HOTKEY
#define HAVE_VOLUME_IN_LIST
#define AB_REPEAT_ENABLE
