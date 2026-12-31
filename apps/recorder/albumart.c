/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2007 Nicolas Pennequin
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

#include <stdio.h>
#include "string-extra.h"
#include "system.h"
#include "albumart.h"
#ifdef ALBUMART_CACHE_PACED
#include <ctype.h>
#include <errno.h>
#include "albumart_cache.h"
#include "crc32.h"
#include "dir.h"
#endif
#include "metadata.h"
#include "buffering.h"
#include "dircache.h"
#include "misc.h"
#include "pathfuncs.h"
#include "settings.h"
#include "wps.h"

/* Define LOGF_ENABLE to enable logf output in this file */
/*#define LOGF_ENABLE*/
#include "logf.h"

#if defined(HAVE_JPEG) || defined(PLUGIN)
#define USE_JPEG_COVER
#endif

#ifdef PLUGIN
    #define strmemccpy strlcpy
    /* Note we don't use the return value so this works */
    /* FIXME if strmemccpy gets added to the rb->plugin struct */
#endif

/* Strip filename from a full path
 *
 * buf      - buffer to extract directory to.
 * buf_size - size of buffer.
 * fullpath - fullpath to extract from.
 *
 * Split the directory part of the given fullpath and store it in buf
 *   (including last '/').
 * The function return parameter is a pointer to the filename
 *   inside the given fullpath.
 */
static const char* strip_filename(char* buf, int buf_size, const char* fullpath)
{
    const char* sep;
    int   len;

    if (!buf || buf_size <= 0 || !fullpath)
        return NULL;

    /* if 'fullpath' is only a filename return immediately */
    sep = strrchr(fullpath, '/');
    if (sep == NULL)
    {
        buf[0] = 0;
        return (char*)fullpath;
    }

    len = MIN(sep - fullpath + 1, buf_size - 1);
    strmemccpy(buf, fullpath, len + 1);
    return (sep + 1);
}

#if defined(ALBUMART_CACHE_PACED) && !defined(PLUGIN)
/* A search asks for up to 37 files, and for each file_exists() reads through
 * the folder with the file system locked. Beside a stream each folder is read
 * once, entry by entry, and only files with a picture's name in it are asked
 * for. */
#define PICTURES_MAX    16
static struct folder_pictures {
    uint32_t folder;                /* CRC of its path; 0: none read */
    int count;                      /* > PICTURES_MAX: names[] isn't all */
    uint32_t names[PICTURES_MAX];
} folders[3];                       /* the song's, .rockbox/albumart, above */
static unsigned next_folder;

/* Equal for names that the file system takes for the same: letters outside
 * ASCII, whose case it knows, are left out */
static uint32_t name_crc(const char *name)
{
    uint32_t crc = 0xffffffff;
    for (; *name; name++)
    {
        unsigned char c = tolower((unsigned char)*name);
        if (c < 0x80)
            crc = crc_32(&c, 1, crc);
    }
    return crc;
}

/* PATH's folder, LEN long with its last slash; NULL: the search has to stop */
static struct folder_pictures *read_folder(const char *path, int len,
                                           uint32_t key)
{
    char folder[MAX_PATH];
    struct dirent *entry;
    struct folder_pictures *f = &folders[next_folder++ % ARRAYLEN(folders)];

    f->folder = 0;
    f->count = 0;
    strmemccpy(folder, path, MIN(MAX(len, 2), (int)sizeof(folder)));
    errno = 0;
    DIR *dir = opendir(folder);
    if (dir)
    {
        while ((entry = readdir(dir)) != NULL &&
               f->count <= PICTURES_MAX)
        {
            const char *ext = strrchr(entry->d_name, '.');
            if (!albumart_cache_step())
            {
                closedir(dir);
                return NULL;
            }
            if (!ext || (strcasecmp(ext, ".jpg") && strcasecmp(ext, ".jpeg") &&
                         strcasecmp(ext, ".bmp")))
                continue;
            if (f->count < PICTURES_MAX)
                f->names[f->count] = name_crc(entry->d_name);
            f->count++;
        }
        closedir(dir);
    }
    if (errno != 0 && errno != ENOENT)
        f->count = PICTURES_MAX + 1;
    f->folder = key;
    return f;
}

static bool picture_exists(const char *path)
{
    if (!albumart_cache_paced())
        return file_exists(path);
    if (!albumart_cache_step())
        return false;

    const char *name = strrchr(path, '/');
    if (!name++)
        return false;
    const uint32_t key = crc_32(path, name - path, 0xffffffff);
    const struct folder_pictures *f = NULL;
    for (unsigned i = 0; i < ARRAYLEN(folders); i++)
    {
        if (folders[i].folder == key)
            f = &folders[i];
    }
    if (!f && !(f = read_folder(path, name - path, key)))
        return false;
    if (f->count > PICTURES_MAX)
        return file_exists(path);
    const uint32_t crc = name_crc(name);
    for (int i = 0; i < f->count; i++)
    {
        if (f->names[i] == crc)
            return file_exists(path);
    }
    return false;
}
#else
#define picture_exists(path) file_exists(path)
#endif

#ifdef USE_JPEG_COVER
static const char * const extensions[] = { "jpeg", "jpg", "bmp" };
static const unsigned char extension_lens[] = { 4, 3, 3 };
/* Try checking for several file extensions, return true if a file is found and
 * leaving the path modified to include the matching extension.
 */
static bool try_exts(char *path, int len)
{
    int i;
    for (i = 0; i < 3; i++)
    {
        if (extension_lens[i] + len > MAX_PATH)
            continue;
        strcpy(path + len, extensions[i]);
        if (picture_exists(path))
            return true;
    }
    return false;
}
#define EXT
#else
#define EXT "bmp"
#define try_exts(path, len) picture_exists(path)
#endif

/* Look for the first matching album art bitmap in the following list:
 *  ./<trackname><size>.{jpeg,jpg,bmp}
 *  ./<albumname><size>.{jpeg,jpg,bmp}
 *  ./cover<size>.bmp
 *  ../<albumname><size>.{jpeg,jpg,bmp}
 *  ../cover<size>.{jpeg,jpg,bmp}
 *  ROCKBOX_DIR/albumart/<artist>-<albumname><size>.{jpeg,jpg,bmp}
 * <size> is the value of the size_string parameter, <trackname> and
 * <albumname> are read from the ID3 metadata.
 * If a matching bitmap is found, its filename is stored in buf.
 * Return value is true if a bitmap was found, false otherwise.
 *
 * If the first symbol in size_string is a colon (e.g. ":100x100")
 * then the colon is skipped ("100x100" will be used) and the track
 * specific image (./<trackname><size>.bmp) is tried last instead of first.
 */
bool search_albumart_files(const struct mp3entry *id3, const char *size_string,
                           char *buf, int buflen)
{
    char path[MAX_PATH + 11]; /* need room for filename and null termination */
    char dir[MAX_PATH + 1];
    bool found = false;
    int track_first = 1;
    int pass;
    const char *trackname;
    const char *artist;
    int dirlen;
    int albumlen;
    int pathlen;

    if (!id3 || !buf)
        return false;

    trackname = id3->path;

    if (strcmp(trackname, "No file!") == 0)
        return false;

    if (*size_string == ':')
    {
        size_string++;
        track_first = 0;
    }

    strip_filename(dir, sizeof(dir), trackname);
    dirlen = strlen(dir);
    albumlen = id3->album ? strlen(id3->album) : 0;

    for(pass = 0; pass < 2 - track_first; pass++)
    {
        if (track_first || pass)
        {
            /* the first file we look for is one specific to the
               current track */
            strip_extension(path, sizeof(path) - strlen(size_string) - 4,
                            trackname);
            strcat(path, size_string);
            strcat(path, "." EXT);
#ifdef USE_JPEG_COVER
            pathlen = strlen(path);
#endif
            found = try_exts(path, pathlen);
        }
        if (pass)
            break;
        if (!found && albumlen > 0)
        {
            /* if it doesn't exist,
            * we look for a file specific to the track's album name */
            pathlen = snprintf(path, sizeof(path),
                            "%s%s%s." EXT, dir, id3->album, size_string);
            fix_path_part(path, dirlen, albumlen);
            found = try_exts(path, pathlen);
        }

        if (!found)
        {
            /* if it still doesn't exist, we look for a generic file */
            pathlen = snprintf(path, sizeof(path),
                            "%scover%s." EXT, dir, size_string);
            found = try_exts(path, pathlen);
        }

#ifdef USE_JPEG_COVER
        if (!found && !*size_string)
        {
            snprintf (path, sizeof(path), "%sfolder.jpg", dir);
            found = picture_exists(path);
        }
#endif

        artist = id3->albumartist != NULL ? id3->albumartist : id3->artist;

        if (!found && artist && id3->album)
        {
            /* look in the albumart subdir of .rockbox */
            pathlen = snprintf(path, sizeof(path),
                            ROCKBOX_DIR "/albumart/%s-%s%s." EXT,
                            artist,
                            id3->album,
                            size_string);
            fix_path_part(path, strlen(ROCKBOX_DIR "/albumart/"), MAX_PATH);
            found = try_exts(path, pathlen);
        }

        if (!found)
        {
            /* if it still doesn't exist,
            * we continue to search in the parent directory */
            strcpy(path, dir);
            path[dirlen - 1] = 0;
            strip_filename(dir, sizeof(dir), path);
            dirlen = strlen(dir);
        }

        /* only try parent if there is one */
        if (dirlen > 0)
        {
            if (!found && albumlen > 0)
            {
                /* we look in the parent directory
                * for a file specific to the track's album name */
                pathlen = snprintf(path, sizeof(path),
                                "%s%s%s." EXT, dir, id3->album, size_string);
                fix_path_part(path, dirlen, albumlen);
                found = try_exts(path, pathlen);
            }

            if (!found)
            {
                /* if it still doesn't exist, we look in the parent directory
                * for a generic file */
                pathlen = snprintf(path, sizeof(path),
                                "%scover%s." EXT, dir, size_string);
                found = try_exts(path, pathlen);
            }
        }
        if (found)
            break;
    }

    if (!found)
        return false;

    strmemccpy(buf, path, buflen);
    logf("Album art found: %s", path);
    return true;
}

#ifndef PLUGIN
/* Look for albumart bitmap in the same dir as the track and in its parent dir.
 * Stores the found filename in the buf parameter.
 * Returns true if a bitmap was found, false otherwise */
bool find_albumart(const struct mp3entry *id3, char *buf, int buflen,
                    const struct dim *dim)
{
    if (!id3 || !buf)
        return false;

    char size_string[15];/* .-32768x-32768\0 */
    logf("Looking for album art for %s", id3->path);
#ifdef ALBUMART_CACHE_PACED
    for (unsigned i = 0; i < ARRAYLEN(folders); i++)
        folders[i].folder = 0;      /* their files may have changed */
#endif

    /* Write the size string, e.g. ".100x100". */
    snprintf(size_string, sizeof(size_string), ".%dx%d",
              dim->width, dim->height);

    /* First we look for a bitmap of the right size */
    if (search_albumart_files(id3, size_string, buf, buflen))
        return true;

    /* Then we look for generic bitmaps */
    *size_string = 0;
    return search_albumart_files(id3, size_string, buf, buflen);
}

#endif /* PLUGIN */
