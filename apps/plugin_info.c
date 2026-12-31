/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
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
#include <string.h>
#include "system.h"
#include "file.h"
#include "plugin_info.h"

bool plugin_info_read(int fd, struct plugin_info *info)
{
    return lseek(fd, -(off_t)sizeof(*info), SEEK_END) >= 0 &&
           read(fd, info, sizeof(*info)) == (ssize_t)sizeof(*info) &&
           !memcmp(info->magic, "RBPI", 4) &&
           memchr(info->name, '\0', sizeof(info->name));
}

unsigned plugin_info_read_icon(const char *path, int px,
                               struct plugin_icon *icon)
{
    static const uint8_t sizes[] = PLUGIN_ICON_SIZES;
    struct plugin_info info;
    bool found = false;
    int fd = open(path, O_RDONLY);

    if (fd < 0)
        return 0;
    if (plugin_info_read(fd, &info))
    {
        off_t at = -(off_t)info.size;
        for (unsigned i = 0; i < ARRAYLEN(sizes); i++)
        {
            if (!(info.icons & (1 << i)))
                continue;
            const ssize_t bytes = PLUGIN_ICON_BYTES(sizes[i]);
            if (sizes[i] == px)
            {
                found = lseek(fd, at, SEEK_END) >= 0 &&
                        read(fd, icon, bytes) == bytes;
                break;
            }
            at += bytes;
        }
    }
    close(fd);
    return found ? info.icons : 0;
}
