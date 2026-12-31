/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: where each video goes on, as "MS PATH" lines, the latest
 * first.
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
#include "player.h"
#include "lib/ui/ui_files.h"

#define RESUME_FILE     PLUGIN_DATA_DIR "/videoplayer.resume"
#define RESUME_ENTRIES  8

uint32_t resume_get(const char *path)
{
    char line[MAX_PATH + 16];
    uint32_t ms = 0;
    int fd = rb->open(RESUME_FILE, O_RDONLY);

    if (fd < 0)
        return 0;
    while (rb->read_line(fd, line, sizeof(line)) > 0)
    {
        char *name = rb->strchr(line, ' ');
        if (name && !rb->strcmp(name + 1, path))
        {
            ms = rb->atoi(line);
            break;
        }
    }
    rb->close(fd);
    return ms;
}

void resume_set(const char *path, uint32_t ms, char *buf, size_t size)
{
    char line[MAX_PATH + 16];
    size_t used = 0;
    int kept = 0, length = 0;
    int fd = rb->open(RESUME_FILE, O_RDONLY);

    if (fd >= 0)
    {
        while (kept < RESUME_ENTRIES - 1 &&
               (length = rb->read_line(fd, line, sizeof(line))) > 0)
        {
            char *name = rb->strchr(line, ' ');
            size_t len = rb->strlen(line) + 1;
            if (!name || !rb->strcmp(name + 1, path) || used + len > size)
                continue;
            rb->memcpy(buf + used, line, len);
            used += len;
            kept++;
        }
        rb->close(fd);
    }
    /* not over points that couldn't be read */
    else if (ms == 0 || !ui_file_is_missing(RESUME_FILE))
        return;
    if (length < 0)
        return;
    fd = rb->open(RESUME_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0)
        return;
    if (ms)
        rb->fdprintf(fd, "%lu %s\n", (unsigned long)ms, path);
    for (size_t i = 0; i < used; i += rb->strlen(buf + i) + 1)
        rb->fdprintf(fd, "%s\n", buf + i);
    rb->close(fd);
}
