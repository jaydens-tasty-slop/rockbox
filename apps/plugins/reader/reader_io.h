/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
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
/* File access for the reader's engine. The engine also builds on a PC for its
 * tests (reader/tests), where there is no plugin API. */
#ifndef READER_IO_H
#define READER_IO_H

#ifdef READER_HOST_TEST
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#define io_open(path)            open(path, O_RDONLY)
#define io_create(path)          open(path, O_RDWR | O_CREAT | O_TRUNC, 0666)
#define io_close(file)           close(file)
#define io_read(file, to, size)  read(file, to, size)
#define io_write(file, from, size) write(file, from, size)
#define io_seek(file, offset)    lseek(file, offset, SEEK_SET)
#define io_size(file)            lseek(file, 0, SEEK_END)
#define io_go_on(done, total)    ((void)(done), (void)(total), true)
#define io_breathe()             ((void)0)
#define io_crc(data, size, crc)  crc_32r(data, size, crc)
/* Accents and vowel points: they go on the letter before them. */
#define io_is_mark(character) \
    (((character) >= 0x300 && (character) < 0x370) || ((character) >= 0x591 && (character) < 0x5bd))
/* In reader_test.c. */
char *io_decode(int codepage, const uint8_t *from, char *to, int count);
uint32_t crc_32r(const void *data, uint32_t size, uint32_t crc);
#else
#include "plugin.h"
#define io_open(path)            rb->open(path, O_RDONLY)
#define io_close(file)           rb->close(file)
#define io_read(file, to, size)  rb->read(file, to, size)
#define io_write(file, from, size) rb->write(file, from, size)
#define io_seek(file, offset)    rb->lseek(file, offset, SEEK_SET)
#define io_size(file)            rb->ffilesize(file)
#define io_crc(data, size, crc)  rb->crc_32r(data, size, crc)
#define io_is_mark(character)    rb->is_diacritic(character, NULL)
#define io_decode(codepage, from, to, count) \
    (char *)rb->iso_decode(from, (unsigned char *)(to), codepage, count)
#endif

#ifndef READER_HOST_TEST
/* Called often in long work: lets the rest of the player run about every 20 ms
 * (book.c). True if it did. */
bool io_breathe(void);
/* The same, and false when the reader doesn't want to wait any longer. */
bool io_go_on(uint32_t done, uint32_t total);
#endif

#ifndef READER_HOST_TEST
/* A new, empty file. The old one is removed and not emptied: a power cut while
 * a file is emptied can leave it with space that another file gets later. */
static inline int io_create(const char *path)
{
    rb->remove(path);
    return rb->open(path, O_RDWR | O_CREAT | O_TRUNC, 0666);
}
#endif

/* Reads exactly size bytes at offset. */
static inline bool io_read_at(int file, uint32_t offset, void *to, int size)
{
    return io_seek(file, offset) == (off_t)offset && io_read(file, to, size) == size;
}

#endif
