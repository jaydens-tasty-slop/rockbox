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

#define RB_FILESYSTEM_OS
#include "config.h"
#include "system.h"
#include <errno.h>
#include <string.h>
#include "file.h"
#include "dir.h"
#include "disk.h"
#include "fat.h"
#include "ramdisk.h"
#include "storage.h"
#include "string-extra.h"
#include "timefuncs.h"
#include "syscall-bdj.h"

/* The file API of Rockbox as system calls. This replaces everything from
 * file.c and dir.c down to the disk driver, so the few questions the rest of
 * Rockbox asks about disks are answered here too. */

struct bdj_stat
{
    uint32_t size;
    uint32_t mtime;     /* seconds since 1970, UTC as in the prebuilt database */
    uint32_t is_dir;
};

/* Turn a negative result into errno and -1 */
static int check(int result)
{
    if (result >= 0)
        return result;
    errno = -result;
    return -1;
}

static int get_stat(const char *path, struct bdj_stat *st)
{
    return check(bdj_syscall(BDJ_STAT, BDJ_PTR(path), BDJ_PTR(st), 0));
}

static int path_call(enum bdj_syscall number, const char *path)
{
    return check(bdj_syscall(number, BDJ_PTR(path), 0, 0));
}

/** Files **/

int rbfs_open(const char *name, int oflag)
{
    return check(bdj_syscall(BDJ_OPEN, BDJ_PTR(name), oflag, 0));
}

int rbfs_creat(const char *name)
{
    return rbfs_open(name, O_WRONLY | O_CREAT | O_TRUNC);
}

int rbfs_close(int fildes)
{
    return check(bdj_syscall(BDJ_CLOSE, fildes, 0, 0));
}

int rbfs_ftruncate(int fildes, off_t length)
{
    return check(bdj_syscall(BDJ_FTRUNCATE, fildes, length, 0));
}

int rbfs_fsync(int fildes)
{
    return check(bdj_syscall(BDJ_FSYNC, fildes, 0, 0));
}

off_t rbfs_lseek(int fildes, off_t offset, int whence)
{
    return check(bdj_syscall(BDJ_LSEEK, fildes, offset, whence));
}

ssize_t rbfs_read(int fildes, void *buf, size_t nbyte)
{
    return check(bdj_syscall(BDJ_READ, fildes, BDJ_PTR(buf), nbyte));
}

ssize_t rbfs_write(int fildes, const void *buf, size_t nbyte)
{
    return check(bdj_syscall(BDJ_WRITE, fildes, BDJ_PTR(buf), nbyte));
}

int rbfs_remove(const char *path)
{
    return path_call(BDJ_UNLINK, path);
}

int rbfs_rename(const char *old, const char *new)
{
    return check(bdj_syscall(BDJ_RENAME, BDJ_PTR(old), BDJ_PTR(new), 0));
}

/* Discs keep their times and persistent storage has no call for it */
int rbfs_modtime(const char *path, time_t modtime)
{
    struct bdj_stat st;
    (void)modtime;
    return get_stat(path, &st);
}

off_t rbfs_ffilesize(int fildes)
{
    return check(bdj_syscall(BDJ_FSIZE, fildes, 0, 0));
}

int rbfs_fsamefile(int fildes1, int fildes2)
{
    return fildes1 == fildes2;
}

/* Is path1 the same as path2, or a directory above it? */
int rbfs_relate(const char *path1, const char *path2)
{
    size_t len = strlen(path1);
    while (len > 0 && path1[len - 1] == '/')
        len--;

    if (strncasecmp(path1, path2, len) != 0)
        return RELATE_DIFFERENT;

    const char *rest = path2 + len;
    if (*rest != '\0' && *rest != '/')
        return RELATE_DIFFERENT;
    while (*rest == '/')
        rest++;
    return *rest == '\0' ? RELATE_SAME : RELATE_PREFIX;
}

bool rbfs_file_exists(const char *path)
{
    struct bdj_stat st;
    return get_stat(path, &st) == 0;
}

/* unicode.c opens code page tables with this before conversion works */
int open_noiso_internal(const char *path, int oflag)
{
    return rbfs_open(path, oflag);
}

/** Directories **/

struct open_dir
{
    bool used;
    int handle;
    char path[MAX_PATH];        /* for rewinddir() and samedir() */
    struct dirent entry;
};

static struct open_dir open_dirs[MAX_OPEN_DIRS];

static struct open_dir *get_dir(DIR *dirp)
{
    struct open_dir *dir = (struct open_dir *)dirp;
    if (dir < open_dirs || dir >= open_dirs + MAX_OPEN_DIRS || !dir->used)
    {
        errno = EBADF;
        return NULL;
    }
    return dir;
}

DIR *rbfs_opendir(const char *dirname)
{
    struct open_dir *dir = open_dirs;
    while (dir < open_dirs + MAX_OPEN_DIRS && dir->used)
        dir++;

    if (dir == open_dirs + MAX_OPEN_DIRS)
    {
        errno = EMFILE;
        return NULL;
    }

    dir->handle = path_call(BDJ_OPENDIR, dirname);
    if (dir->handle < 0)
        return NULL;

    dir->used = true;
    strmemccpy(dir->path, dirname, sizeof(dir->path));
    return (DIR *)dir;
}

static int read_entry(struct open_dir *dir, struct dirent *entry)
{
    struct bdj_stat st;
    char name[256];
    int found = check(bdj_syscall(BDJ_READDIR, dir->handle, BDJ_PTR(name),
                                  BDJ_PTR(&st)));
    if (found <= 0)
        return found;

    strcpy(entry->d_name, name);
    entry->info.attr = st.is_dir ? ATTR_DIRECTORY : ATTR_ARCHIVE;
    entry->info.size = st.size;
    dostime_localtime(st.mtime, &entry->info.wrtdate, &entry->info.wrttime);
    return 1;
}

struct dirent *rbfs_readdir(DIR *dirp)
{
    struct open_dir *dir = get_dir(dirp);
    if (!dir)
        return NULL;
    return read_entry(dir, &dir->entry) > 0 ? &dir->entry : NULL;
}

int rbfs_readdir_r(DIR *dirp, struct dirent *entry, struct dirent **result)
{
    struct open_dir *dir = get_dir(dirp);
    int found = dir ? read_entry(dir, entry) : -1;
    *result = found > 0 ? entry : NULL;
    return found < 0 ? -1 : 0;
}

void rbfs_rewinddir(DIR *dirp)
{
    struct open_dir *dir = get_dir(dirp);
    if (!dir)
        return;
    bdj_syscall(BDJ_CLOSEDIR, dir->handle, 0, 0);
    dir->handle = path_call(BDJ_OPENDIR, dir->path);
}

int rbfs_closedir(DIR *dirp)
{
    struct open_dir *dir = get_dir(dirp);
    if (!dir)
        return -1;
    dir->used = false;
    return check(bdj_syscall(BDJ_CLOSEDIR, dir->handle, 0, 0));
}

int rbfs_mkdir(const char *path)
{
    return path_call(BDJ_MKDIR, path);
}

int rbfs_rmdir(const char *path)
{
    return path_call(BDJ_RMDIR, path);
}

int rbfs_samedir(DIR *dirp1, DIR *dirp2)
{
    struct open_dir *dir1 = get_dir(dirp1);
    struct open_dir *dir2 = get_dir(dirp2);
    if (!dir1 || !dir2)
        return -1;
    return rbfs_relate(dir1->path, dir2->path) == RELATE_SAME;
}

bool rbfs_dir_exists(const char *dirname)
{
    struct bdj_stat st;
    return get_stat(dirname, &st) == 0 && st.is_dir;
}

struct dirinfo rbfs_dir_get_info(DIR *dirp, struct dirent *entry)
{
    (void)dirp;
    return (struct dirinfo)
    {
        .attribute = entry->info.attr,
        .size      = entry->info.size,
        .mtime     = dostime_mktime(entry->info.wrtdate, entry->info.wrttime),
    };
}

const char *rbfs_root_realpath(void)
{
    return "/";
}

/** What is left of the disk layer **/

void filesystem_init(void)
{
}

int disk_mount_all(void)
{
    return 1;
}

int disk_unmount_all(void)
{
    return 1;
}

bool disk_partinfo(int partition, struct partinfo *info)
{
    (void)partition;
    memset(info, 0, sizeof(*info));
    return false;
}

bool volume_ismounted(void)
{
    return true;
}

void volume_recalc_free(void)
{
}

unsigned int volume_get_cluster_size(void)
{
    return 0;
}

/* Sizes are in KB */
void volume_size(sector_t *size, sector_t *free)
{
    struct { uint32_t total_kb, free_kb; } fs = { 0, 0 };
    bdj_syscall(BDJ_STATFS, BDJ_PTR("/.rockbox"), BDJ_PTR(&fs), 0);
    if (size)
        *size = fs.total_kb;
    if (free)
        *free = fs.free_kb;
}

/** Storage driver: nothing spins that we know of **/

int ramdisk_init(void)
{
    return 0;
}

void ramdisk_enable(bool on)
{
    (void)on;
}

void ramdisk_spin(void)
{
}

void ramdisk_spindown(int seconds)
{
    (void)seconds;
}

void ramdisk_sleepnow(void)
{
}

bool ramdisk_disk_is_active(void)
{
    return true;
}

int ramdisk_soft_reset(void)
{
    return 0;
}

int ramdisk_spinup_time(void)
{
    return 0;
}

long ramdisk_last_disk_activity(void)
{
    return current_tick;
}

int ramdisk_event(long id, intptr_t data)
{
    return storage_event_default_handler(id, data, current_tick,
                                         STORAGE_RAMDISK);
}

int ramdisk_read_sectors(sector_t start, int count, void *buf)
{
    (void)start, (void)count, (void)buf;
    return -1;
}

int ramdisk_write_sectors(sector_t start, int count, const void *buf)
{
    (void)start, (void)count, (void)buf;
    return -1;
}

#ifdef STORAGE_GET_INFO
void ramdisk_get_info(struct storage_info *info)
{
    memset(info, 0, sizeof(*info));
    info->sector_size = SECTOR_SIZE;
    info->vendor = "Blu-ray";
    info->product = "Disc";
    info->revision = "";
}
#endif
