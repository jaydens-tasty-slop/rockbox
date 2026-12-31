/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "support.h"
#include <assert.h>
#include <errno.h>
#include <libgen.h>
#include <limits.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

/* The system's readdir() clashes with the player's names, so this reads
 * folders with its own call. */
struct card_dir {
    int fd, length, position;
    struct dirent entry;
    char data[32768];
};
struct system_entry {
    uint64_t inode;
    int64_t offset;
    unsigned short length;
    unsigned char type;
    char name[];
};

static char root[PATH_MAX];
static int root_fd = -1;
static int open_files, open_folders, most_folders, room = -1;
struct user_settings settings;
struct system_status status;

void card_use(const char *folder)
{
    assert(realpath(folder, root));
    root_fd = open(root, O_RDONLY);
}

/* Relative to the root's descriptor: the card's paths can be too long for the
 * system once its own folders are before them */
static const char *on_pc(const char *path)
{
    assert(path[0] == '/' && strlen(path) < MAX_PATH);
    return path[1] ? path + 1 : ".";
}

static void make_folders(const char *path)
{
    char part[PATH_MAX];

    for (const char *slash = strchr(path + 1, '/'); slash;
         slash = strchr(slash + 1, '/')) {
        snprintf(part, sizeof(part), "%.*s", (int)(slash - path - 1),
                 path + 1);
        mkdirat(root_fd, part, 0777);
    }
}

void card_folder(const char *path)
{
    make_folders(path);
    mkdirat(root_fd, path + 1, 0777);
}

void card_file(const char *path, int size)
{
    make_folders(path);
    int fd = openat(root_fd, path + 1, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    assert(fd >= 0 && ftruncate(fd, size) == 0);
    close(fd);
}

void card_text(const char *path, const char *text)
{
    card_file(path, 0);
    int fd = openat(root_fd, path + 1, O_WRONLY);
    assert(write(fd, text, strlen(text)) == (ssize_t)strlen(text));
    close(fd);
}

void card_remove(const char *path)
{
    unlinkat(root_fd, path + 1, 0);
}

int card_open_files(void)   { return open_files; }
int card_open_folders(void) { return open_folders; }
int card_most_folders(void) { return most_folders; }
void card_set_room(int bytes) { room = bytes; }

/* ---- folders ---- */

static DIR *fake_opendir(const char *path)
{
    int fd = openat(root_fd, on_pc(path), O_RDONLY | O_DIRECTORY);

    if (fd < 0)
        return NULL;
    DIR *dir = calloc(1, sizeof(*dir));
    dir->fd = fd;
    open_folders++;
    most_folders = MAX(most_folders, open_folders);
    return dir;
}

static int fake_closedir(DIR *dir)
{
    close(dir->fd);
    free(dir);
    open_folders--;
    return 0;
}

static struct dirent *fake_readdir(DIR *dir)
{
    if (dir->position >= dir->length) {
        dir->length = syscall(SYS_getdents64, dir->fd, dir->data,
                              sizeof(dir->data));
        dir->position = 0;
        if (dir->length <= 0)
            return NULL;
    }
    struct system_entry *entry =
        (struct system_entry *)(dir->data + dir->position);
    dir->position += entry->length;
    assert(strlen(entry->name) < MAX_PATH);
    strcpy(dir->entry.d_name, entry->name);
    return &dir->entry;
}

static struct dirinfo fake_info(DIR *dir, struct dirent *entry)
{
    struct dirinfo info = { 0, 0, 0 };
    struct stat stat;

    if (fstatat(dir->fd, entry->d_name, &stat, AT_SYMLINK_NOFOLLOW))
        return info;
    if (S_ISLNK(stat.st_mode))
        info.attribute = ATTR_LINK;
    if (S_ISDIR(stat.st_mode))
        info.attribute = ATTR_DIRECTORY;
    info.size = stat.st_size;
    return info;
}

/* ---- files ---- */

static int fake_open(const char *path, int flags, ...)
{
    int fd = openat(root_fd, on_pc(path), flags, 0666);
    struct stat stat;

    if (fd >= 0 && fstat(fd, &stat) == 0 && S_ISDIR(stat.st_mode)) {
        close(fd);
        return -1;
    }
    open_files += fd >= 0;
    return fd;
}

static int fake_open_utf8(const char *path, int flags)
{
    int fd = fake_open(path, flags);
    char mark[3];

    if (fd >= 0 && (read(fd, mark, 3) != 3 ||
                    memcmp(mark, "\xEF\xBB\xBF", 3) != 0))
        lseek(fd, 0, SEEK_SET);
    return fd;
}

static int fake_close(int fd)
{
    assert(fd >= 0 && close(fd) == 0);
    open_files--;
    return 0;
}

static ssize_t fake_write(int fd, const void *data, size_t size)
{
    if (room >= 0 && (int)size > room)
        return -1;
    if (room >= 0)
        room -= size;
    return write(fd, data, size);
}

static off_t fake_size(int fd)
{
    struct stat stat;

    return fstat(fd, &stat) ? -1 : stat.st_size;
}

/* As the core's: '\r' is dropped, and what is too long stays unread */
static int fake_read_line(int fd, char *line, int size)
{
    int length = 0, got = 0;
    char c;

    while (length < size - 1 && read(fd, &c, 1) == 1) {
        got++;
        if (c == '\n')
            break;
        if (c != '\r')
            line[length++] = c;
    }
    line[length] = '\0';
    return got;
}

static int fake_fdprintf(int fd, const char *format, ...)
{
    char text[1024];
    va_list arguments;

    va_start(arguments, format);
    int length = vsnprintf(text, sizeof(text), format, arguments);
    va_end(arguments);
    return fake_write(fd, text, length);
}

static int fake_remove(const char *path)
{
    return unlinkat(root_fd, on_pc(path), 0);
}

static bool fake_exists(const char *path)
{
    return faccessat(root_fd, on_pc(path), F_OK, 0) == 0;
}

/* ---- text ---- */

static size_t fake_strlcpy(char *to, const char *from, size_t size)
{
    size_t length = strlen(from);

    if (size) {
        size_t kept = MIN(length, size - 1);
        memcpy(to, from, kept);
        to[kept] = '\0';
    }
    return length;
}

static size_t fake_strlcat(char *to, const char *from, size_t size)
{
    size_t length = strlen(to);

    return length + fake_strlcpy(to + length, from, size - length);
}

/* As firmware/common/unicode.c: a letter cut short by the end of the text
 * leaves it behind the 0 */
static const unsigned char *fake_decode(const unsigned char *utf8,
                                        ucschar_t *ucs)
{
    unsigned char c = *utf8++;
    unsigned long code = 0xfffd;
    int tail = 0;

    if (c < 0x80)
        code = c;
    else if (c >= 0xc2 && c < 0xe0)
        tail = 1, code = c & 0x1f;
    else if (c >= 0xe0 && c < 0xf0)
        tail = 2, code = c & 0x0f;
    else if (c >= 0xf0 && c < 0xf5)
        tail = 3, code = c & 0x07;
    while (tail-- && ((c = *utf8++) != 0)) {
        if ((c & 0xc0) != 0x80) {
            code = 0xfffd;
            utf8--;
            break;
        }
        code = (code << 6) | (c & 0x3f);
    }
    *ucs = code > 0xffff ? 0xfffd : code;
    return utf8;
}

static unsigned char *fake_encode(unsigned long code, unsigned char *utf8)
{
    if (code < 0x80)
        *utf8++ = code;
    else if (code < 0x800) {
        *utf8++ = 0xc0 | (code >> 6);
        *utf8++ = 0x80 | (code & 0x3f);
    } else {
        *utf8++ = 0xe0 | (code >> 12);
        *utf8++ = 0x80 | ((code >> 6) & 0x3f);
        *utf8++ = 0x80 | (code & 0x3f);
    }
    return utf8;
}

static unsigned char *fake_iso_decode(const unsigned char *iso,
                                      unsigned char *utf8, int codepage,
                                      int count)
{
    (void)codepage;
    while (count-- > 0)
        utf8 = fake_encode(*iso++, utf8);
    return utf8;
}

static char *fake_strcpy(char *a, const char *b) { return strcpy(a, b); }
static char *fake_strchr(const char *s, int c) { return (char *)strchr(s, c); }
static char *fake_strrchr(const char *s, int c)
{
    return (char *)strrchr(s, c);
}
static char *fake_strstr(const char *s, const char *part)
{
    return (char *)strstr(s, part);
}

/* ---- the player ---- */

static const char *const *list;
static int list_amount, list_first, list_index, list_playing;
static struct mp3entry track;

static void fake_yield(void) { }

static struct tm *fake_get_time(void)
{
    static struct tm tm;
    return &tm;
}

static int fake_attr(const char *name)
{
    const char *dot = strrchr(name, '.');

    if (!dot)
        return 0;
    if (!strcasecmp(dot, ".mp3") || !strcasecmp(dot, ".flac"))
        return FILE_ATTR_AUDIO;
    return !strcasecmp(dot, ".m3u") || !strcasecmp(dot, ".m3u8")
           ? FILE_ATTR_M3U : 0;
}

static bool fake_metadata(struct mp3entry *entry, int fd, const char *path)
{
    static char album[MAX_PATH];
    struct stat stat;

    (void)fd;
    memset(entry, 0, sizeof(*entry));
    if (path[0] != '/' || fstatat(root_fd, on_pc(path), &stat, 0) ||
        stat.st_size == 0)
        return false;
    strcpy(entry->path, path);
    strcpy(album, path);
    entry->album = basename(dirname(album));
    entry->filesize = stat.st_size;
    entry->length = stat.st_size * 1000;
    return true;
}

void player_set_playlist(const char *const *songs, int amount, int first,
                         int index, bool playing, int elapsed)
{
    static char album[MAX_PATH];

    list = songs;
    list_amount = amount;
    list_first = first;
    list_index = index;
    list_playing = playing;
    status.resume_elapsed = elapsed;
    if (playing && fake_metadata(&track, -1, songs[index])) {
        strcpy(album, track.album);
        track.album = album;
        track.elapsed = elapsed;
        track.offset = elapsed / 1000;
    }
}

static int fake_status(void) { return list_playing; }
static struct mp3entry *fake_track(void) { return &track; }
static int fake_amount(void) { return list_amount; }
static int fake_resume(int *index) { return *index = list_index; }
static int fake_display_index(void)
{
    int index = list_index - list_first;

    return (index < 0 ? index + list_amount : index) + 1;
}
static int fake_track_info(struct playlist_info *playlist, int index,
                           struct playlist_track_info *info)
{
    (void)playlist;
    assert(index >= 0 && index < list_amount);
    strcpy(info->filename, list[index]);
    return 0;
}

static const struct plugin_api api = {
    .strlen = strlen, .strcpy = fake_strcpy, .strrchr = fake_strrchr,
    .strchr = fake_strchr, .strstr = fake_strstr, .strcmp = strcmp,
    .strncmp = strncmp, .strcasecmp = strcasecmp,
    .strncasecmp = strncasecmp, .strlcpy = fake_strlcpy,
    .strlcat = fake_strlcat, .memcpy = memcpy, .memset = memset,
    .memmove = memmove, .qsort = qsort,
    .snprintf = snprintf, .atoi = atoi, .gmtime_r = gmtime_r,
    .get_time = fake_get_time,
    .utf8decode = fake_decode, .utf8encode = fake_encode,
    .iso_decode = fake_iso_decode, .opendir = fake_opendir,
    .closedir = fake_closedir, .readdir = fake_readdir,
    .dir_get_info = fake_info, .open = fake_open,
    .open_utf8 = fake_open_utf8, .close = fake_close, .read = read,
    .write = fake_write, .lseek = lseek, .ffilesize = fake_size,
    .read_line = fake_read_line, .fdprintf = fake_fdprintf,
    .remove = fake_remove, .file_exists = fake_exists, .yield = fake_yield,
    .filetype_get_attr = fake_attr, .get_metadata = fake_metadata,
    .audio_status = fake_status, .audio_current_track = fake_track,
    .playlist_amount = fake_amount, .playlist_get_resume_info = fake_resume,
    .playlist_get_display_index = fake_display_index,
    .playlist_get_track_info = fake_track_info,
    .global_settings = &settings, .global_status = &status,
};
const struct plugin_api *rb = &api;
