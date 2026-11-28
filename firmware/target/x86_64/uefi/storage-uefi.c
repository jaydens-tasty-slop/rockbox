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
#include "system.h"
#include "kernel.h"
#include "storage.h"
#include "fs_defines.h"
#include "panic.h"
#include "efi.h"
#include <string.h>

/* Storage is the volume Rockbox was booted from, accessed sector by sector
 * through EFI_BLOCK_IO_PROTOCOL. That handle is a partition, which Rockbox
 * mounts in "superfloppy" mode, so any partitioning scheme works. It plugs
 * into the storage layer through the RAM disk driver interface. */

static efi_block_io_t *bio;
static long last_disk_activity = -1;

/* Bounce buffer for transfers that don't meet the device's alignment */
#define BOUNCE_SECTORS 128
static uint8_t bounce[BOUNCE_SECTORS * SECTOR_SIZE] __attribute__((aligned(4096)));

static bool needs_bounce(const void *buf)
{
    uint32_t align = bio->media->io_align;
    return align > 1 && ((uintptr_t)buf & (align - 1)) != 0;
}

static int transfer(sector_t start, int count, void *buf, bool write)
{
    efi_block_io_media_t *media = bio->media;
    efi_status_t status = EFI_SUCCESS;

    if (start + count > media->last_block + 1)
        return -1;

    last_disk_activity = current_tick;

    if (!needs_bounce(buf))
    {
        if (write)
            status = bio->write_blocks(bio, media->media_id, start,
                                       count * SECTOR_SIZE, buf);
        else
            status = bio->read_blocks(bio, media->media_id, start,
                                      count * SECTOR_SIZE, buf);
        return EFI_ERROR(status) ? -2 : 0;
    }

    uint8_t *p = buf;
    while (count > 0 && !EFI_ERROR(status))
    {
        int n = MIN(count, BOUNCE_SECTORS);
        if (write)
        {
            memcpy(bounce, p, n * SECTOR_SIZE);
            status = bio->write_blocks(bio, media->media_id, start,
                                       n * SECTOR_SIZE, bounce);
        }
        else
        {
            status = bio->read_blocks(bio, media->media_id, start,
                                      n * SECTOR_SIZE, bounce);
            memcpy(p, bounce, n * SECTOR_SIZE);
        }
        start += n;
        count -= n;
        p += n * SECTOR_SIZE;
    }

    return EFI_ERROR(status) ? -2 : 0;
}

int ramdisk_read_sectors(IF_MD(int drive,) sector_t start, int count,
                         void* buf)
{
    IF_MD((void)drive;)
    return transfer(start, count, buf, false);
}

int ramdisk_write_sectors(IF_MD(int drive,) sector_t start, int count,
                          const void* buf)
{
    IF_MD((void)drive;)
    int rc = transfer(start, count, (void *)buf, true);
    if (rc == 0 && bio->media->write_caching)
        bio->flush_blocks(bio);
    return rc;
}

int ramdisk_init(void)
{
    static const efi_guid_t li_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    static const efi_guid_t bio_guid = EFI_BLOCK_IO_PROTOCOL_GUID;
    efi_loaded_image_t *image;

    if (EFI_ERROR(efi_bs->handle_protocol(efi_image_handle, &li_guid,
                                          (void **)&image)))
        panicf("storage: no loaded image");

    if (EFI_ERROR(efi_bs->handle_protocol(image->device_handle, &bio_guid,
                                          (void **)&bio)))
        panicf("storage: boot volume has no block I/O");

    if (bio->media->block_size != SECTOR_SIZE)
        panicf("storage: %u byte sectors unsupported",
               (unsigned)bio->media->block_size);

    return 0;
}

long ramdisk_last_disk_activity(void)
{
    return last_disk_activity;
}

void ramdisk_spin(void)
{
}

void ramdisk_sleepnow(void)
{
}

void ramdisk_enable(bool on)
{
    (void)on;
}

bool ramdisk_disk_is_active(void)
{
    return false;
}

int ramdisk_soft_reset(void)
{
    return 0;
}

int ramdisk_spinup_time(void)
{
    return 0;
}

void ramdisk_spindown(int seconds)
{
    (void)seconds;
}

#ifdef STORAGE_GET_INFO
void ramdisk_get_info(IF_MD(int drive,) struct storage_info *info)
{
    IF_MD((void)drive;)
    info->revision = "1.0";
    info->vendor = "UEFI";
    info->product = "Boot volume";
    info->num_sectors = bio->media->last_block + 1;
    info->sector_size = SECTOR_SIZE;
}
#endif

#ifdef CONFIG_STORAGE_MULTI
int ramdisk_num_drives(int first_drive)
{
    (void)first_drive;
    return 1;
}
#endif

int ramdisk_event(long id, intptr_t data)
{
    return storage_event_default_handler(id, data, last_disk_activity,
                                         STORAGE_RAMDISK);
}
