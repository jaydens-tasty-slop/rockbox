/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <errno.h>
#include <stdarg.h>
#include <strings.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "crc32.h"
#include "player.h"
#include "timefuncs.h"

long calls;
struct calls failing_calls, bad_writes;
int files_left = 100, open_files, most_open;

static bool fails(void)
{
    long call = calls++;

    if (call < failing_calls.from || call >= failing_calls.to)
        return false;
    errno = EIO;
    return true;
}

static int open_file(const char *path, int flags, ...)
{
    int file = fails() || open_files >= files_left ? -1 : open(path, flags);

    open_files += file >= 0;
    most_open = MAX(most_open, open_files);
    return file;
}

static int close_file(int file)
{
    bool failed = fails();

    open_files--;
    return close(file) != 0 || failed ? -1 : 0;
}

static ssize_t read_file(int file, void *data, size_t size)
{
    return fails() ? -1 : read(file, data, size);
}

static ssize_t write_file(int file, const void *data, size_t size)
{
    static char other[1 << 15];

    if (calls >= bad_writes.from && calls < bad_writes.to) {
        memcpy(other, data, size);
        other[size / 2] ^= 1;
        data = other;
    }
    return write(file, data, fails() ? size / 2 : size);
}

static int cut_file(int file, off_t size)
{
    return fails() ? -1 : ftruncate(file, size);
}

static int remove_file(const char *path)
{
    return fails() ? -1 : remove(path);
}

static int rename_file(const char *from, const char *to)
{
    return fails() ? -1 : rename(from, to);
}

static int make_folder(const char *path)
{
    return fails() ? -1 : rbfs_mkdir(path);
}

static bool is_folder(const char *path)
{
    return !fails() && rbfs_dir_exists(path);
}

static bool is_file(const char *path)
{
    return !fails() && file_exists(path);
}

/* As the core's: without its end, and without any \r */
static int read_line(int file, char *line, int size)
{
    int length = 0, got;
    char c;

    while ((got = read_file(file, &c, 1)) == 1 && c != '\n')
        if (length < size - 1 && c != '\r')
            line[length++] = c;
    line[length] = '\0';
    return got < 0 ? -1 : got == 0 ? length : length + 1;
}

static DIR *open_folder(const char *path)
{
    (void)path;
    return NULL;                        /* there are no folders */
}

static struct dirent *read_folder(DIR *folder)
{
    (void)folder;
    return NULL;
}

static int close_folder(DIR *folder)
{
    (void)folder;
    return 0;
}

static int make_file(const char *path)
{
    return open_file(path, O_WRONLY | O_CREAT | O_TRUNC);
}

static int print_to_file(int file, const char *format, ...)
{
    char text[256];
    va_list values;

    va_start(values, format);
    vsnprintf(text, sizeof(text), format, values);
    va_end(values);
    return write_file(file, text, strlen(text));
}

static bool parse_line(char *line, char **name, char **value)
{
    char *colon = strchr(line, ':');

    if (!colon || line[0] == '#')
        return false;
    *colon = '\0';
    *name = line;
    *value = colon + 1 + strspn(colon + 1, " ");
    return true;
}

static char *own_name(void)
{
    static char name[] = "/test.rock";

    return name;
}

static void say(int ticks, const char *text)
{
    (void)ticks, (void)text;
}

static const char *date_order(int id)
{
    (void)id;
    return "dmY";
}

static int return_0(int setting)
{
    (void)setting;
    return 0;
}

static const struct user_settings user_settings;
static long tick;

static const struct plugin_api api = {
    .open = open_file, .close = close_file, .read = read_file,
    .write = write_file, .lseek = lseek, .ffilesize = ffilesize,
    .ftruncate = cut_file, .remove = remove_file, .file_exists = is_file,
    .rename = rename_file, .mkdir = make_folder, .dir_exists = is_folder,
    .read_line = read_line, .opendir = open_folder, .readdir = read_folder,
    .closedir = close_folder, .snprintf = snprintf, .strlen = strlen,
    .strrchr = strrchr, .strchr = strchr,
    .strcpy = strcpy, .strlcpy = strlcpy, .strlcat = strlcat,
    .strcasecmp = strcasecmp, .strncasecmp = strncasecmp, .memcmp = memcmp,
    .crc_32 = crc_32, .rand = rand, .get_time = get_time,
    .current_tick = &tick, .creat = make_file,
    .fdprintf = print_to_file, .settings_parseline = parse_line,
    .plugin_get_current_filename = own_name, .splash = say, .atoi = atoi,
    .strcat = strcat, .strcmp = strcmp,
    .strncmp = strncmp, .memcpy = memcpy, .memset = memset, .memmove = memmove,
    .str = date_order,
    .global_settings = &user_settings, .sound_min = return_0,
    .sound_max = return_0,
};
const struct plugin_api *rb = &api;

/* ---- */

int in_child(int (*step)(void), long cut_at, long *writes)
{
    static long *shared;
    int status;
    pid_t child;

    if (!shared)
        shared = mmap(NULL, sizeof(*shared), PROT_READ | PROT_WRITE,
                      MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    fflush(stdout);
    child = fork();
    if (child == 0) {
        struct calls failing_reads = card_failing_reads;

        card_failing_reads = (struct calls){ 0, 0 };
        if (!card_mount())
            _exit(CHILD_NO_CARD);
        card_failing_reads = failing_reads;
        card_writes = card_reads = calls = 0;
        card_cut_at = cut_at;
        status = step();
        *shared = card_writes;
        _exit(status);
    }
    waitpid(child, &status, 0);
    if (writes)
        *writes = *shared;
    if (!WIFEXITED(status) || WEXITSTATUS(status) == SANITIZER_FAULT) {
        printf("FAILED: a step crashed\n");
        exit(1);
    }
    return WEXITSTATUS(status);
}
