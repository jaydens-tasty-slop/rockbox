/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The part of the plugin API that the models use, for a PC: the card is a
 * folder there. */
#ifndef FILETOOLS_TEST_PLUGIN_H
#define FILETOOLS_TEST_PLUGIN_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <fcntl.h>
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#undef strchr
#undef strrchr
#undef strstr

#define MAX_PATH 260
#define HZ 100
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define ARRAYLEN(a) (sizeof(a) / sizeof((a)[0]))
#define ROCKBOX_DIR "/.rockbox"
#define PLUGIN_DATA_DIR "/.rockbox/rocks"
#define CONFIG_RTC 1

#define ATTR_DIRECTORY 0x10
#define ATTR_VOLUME    0x40
#define ATTR_LINK      0x80
#define FILE_ATTR_M3U   0x0200
#define FILE_ATTR_AUDIO 0x0300
#define FILE_ATTR_MASK  0xFF00

enum { SHOW_ALL, SHOW_SUPPORTED };
enum {
    SINGLE_MODE_OFF, SINGLE_MODE_TRACK, SINGLE_MODE_ALBUM,
    SINGLE_MODE_ALBUM_ARTIST, SINGLE_MODE_ARTIST, SINGLE_MODE_COMPOSER,
    SINGLE_MODE_GROUPING, SINGLE_MODE_GENRE,
};
#define AUDIO_STATUS_PLAY 1

typedef unsigned short ucschar_t;
typedef struct card_dir DIR;
struct dirent { char d_name[MAX_PATH]; };
struct dirinfo { unsigned attribute; off_t size; time_t mtime; };
struct mp3entry {
    char path[MAX_PATH];
    char *title, *artist, *album, *genre_string, *composer, *albumartist,
         *grouping;
    unsigned long filesize, length, elapsed, offset;
};
struct playlist_info;
struct playlist_track_info { char filename[MAX_PATH]; int attr, index; };
struct user_settings { int dirfilter, single_mode, timeformat; };
struct system_status { uint32_t resume_elapsed, resume_offset; };

struct plugin_api {
    size_t (*strlen)(const char *);
    char *(*strcpy)(char *, const char *);
    char *(*strrchr)(const char *, int);
    char *(*strchr)(const char *, int);
    char *(*strstr)(const char *, const char *);
    int (*strcmp)(const char *, const char *);
    int (*strncmp)(const char *, const char *, size_t);
    int (*strcasecmp)(const char *, const char *);
    int (*strncasecmp)(const char *, const char *, size_t);
    size_t (*strlcpy)(char *, const char *, size_t);
    size_t (*strlcat)(char *, const char *, size_t);
    void *(*memcpy)(void *, const void *, size_t);
    void *(*memset)(void *, int, size_t);
    void *(*memmove)(void *, const void *, size_t);
    void (*qsort)(void *, size_t, size_t,
                  int (*)(const void *, const void *));
    int (*snprintf)(char *, size_t, const char *, ...);
    int (*atoi)(const char *);
    struct tm *(*gmtime_r)(const time_t *, struct tm *);
    struct tm *(*get_time)(void);
    const unsigned char *(*utf8decode)(const unsigned char *, ucschar_t *);
    unsigned char *(*utf8encode)(unsigned long, unsigned char *);
    unsigned char *(*iso_decode)(const unsigned char *, unsigned char *, int,
                                 int);
    DIR *(*opendir)(const char *);
    int (*closedir)(DIR *);
    struct dirent *(*readdir)(DIR *);
    struct dirinfo (*dir_get_info)(DIR *, struct dirent *);
    int (*open)(const char *, int, ...);
    int (*open_utf8)(const char *, int);
    int (*close)(int);
    ssize_t (*read)(int, void *, size_t);
    ssize_t (*write)(int, const void *, size_t);
    off_t (*lseek)(int, off_t, int);
    off_t (*ffilesize)(int);
    int (*read_line)(int, char *, int);
    int (*fdprintf)(int, const char *, ...);
    int (*remove)(const char *);
    bool (*file_exists)(const char *);
    void (*yield)(void);
    int (*filetype_get_attr)(const char *);
    bool (*get_metadata)(struct mp3entry *, int, const char *);
    int (*audio_status)(void);
    struct mp3entry *(*audio_current_track)(void);
    int (*playlist_amount)(void);
    int (*playlist_get_resume_info)(int *);
    int (*playlist_get_display_index)(void);
    int (*playlist_get_track_info)(struct playlist_info *, int,
                                   struct playlist_track_info *);
    struct user_settings *global_settings;
    struct system_status *global_status;
};
extern const struct plugin_api *rb;

#endif
