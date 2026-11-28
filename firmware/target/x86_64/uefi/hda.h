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

#ifndef __HDA_H__
#define __HDA_H__

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

/* Polled Intel High Definition Audio driver: one output stream playing a
 * cyclic buffer, with the codec routed to every output pin it can reach. */

/* Find and initialise a controller and codec. Returns false if there is no
 * usable HDA device. */
bool hda_init(void);

/* Program the stream for 16-bit stereo at the given rate (44100 or 48000)
 * and start playing the cyclic buffer, which must have been filled. */
void hda_start(void *buf, size_t size, unsigned nsegs, unsigned rate);
void hda_stop(void);

/* Byte offset of the DMA engine within the cyclic buffer */
uint32_t hda_position(void);

/* Human readable description for the debug menu / serial log */
const char *hda_describe(void);

#endif /* __HDA_H__ */
