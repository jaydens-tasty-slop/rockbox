/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "dsp_core.h"
#include "tlsf.h"
#include "lib/configfile.h"

#define MOST_FILES 8
#define CHUNK 1024              /* frames, as the app's player asks for */

const struct format *format;
static void *memory;

/* ---- files ---- */

static struct file { char path[80]; const uint8_t *data; size_t size; }
files[MOST_FILES];
static int file_count;

/* What is open: the numbers begin with 3 */
#define FIRST_NUMBER 3
static struct { const struct file *file; off_t at; } opened[MOST_FILES];

static const struct file *find_file(const char *path)
{
    for (int i = 0; i < file_count; i++)
        if (!strcmp(files[i].path, path))
            return &files[i];
    return NULL;
}

void app_put_file(const char *path, const void *data, size_t size)
{
    struct file *file = (struct file *)find_file(path);

    if (!file)
        file = &files[file_count++];
    snprintf(file->path, sizeof(file->path), "%s", path);
    file->data = data;
    file->size = size;
}

void app_remove_files(void)
{
    file_count = 0;
}

int app_open_files(void)
{
    int count = 0;

    for (int i = 0; i < MOST_FILES; i++)
        count += opened[i].file != NULL;
    return count;
}

static int open_file(const char *path, int flags, ...)
{
    const struct file *file = find_file(path);

    (void)flags;
    for (int i = 0; file && i < MOST_FILES; i++)
        if (!opened[i].file) {
            opened[i].file = file;
            opened[i].at = 0;
            return i + FIRST_NUMBER;
        }
    return -1;
}

static int close_file(int number)
{
    opened[number - FIRST_NUMBER].file = NULL;
    return 0;
}

static ssize_t read_file(int number, void *data, size_t size)
{
    const struct file *file = opened[number - FIRST_NUMBER].file;
    off_t *at = &opened[number - FIRST_NUMBER].at;
    size_t left = *at < (off_t)file->size ? file->size - *at : 0;

    size = MIN(size, left);
    if (size)
        memcpy(data, file->data + *at, size);
    *at += size;
    return size;
}

static off_t file_size(int number)
{
    return opened[number - FIRST_NUMBER].file->size;
}

/* As the player's: not before the start and not beyond the end */
static off_t seek_file(int number, off_t offset, int whence)
{
    off_t *at = &opened[number - FIRST_NUMBER].at;

    off_t from = whence == SEEK_CUR ? *at :
                 whence == SEEK_END ? file_size(number) : 0;

    if (__builtin_add_overflow(offset, from, &offset) || offset < 0 ||
        offset > file_size(number))
        return -1;
    return *at = offset;
}

static int read_line(int number, char *line, int size)
{
    int length = 0;
    char byte;

    if (read_file(number, &byte, 1) != 1)
        return 0;
    do {
        if (byte == '\n')
            break;
        if (length < size - 1)
            line[length++] = byte;
    } while (read_file(number, &byte, 1) == 1);
    line[length] = '\0';
    return length + 1;
}

static bool file_exists(const char *path)
{
    return find_file(path) != NULL;
}

/* ---- the library's memory ---- */

static size_t pool_size, pool_used;

size_t init_memory_pool(size_t size, void *pool)
{
    (void)pool;
    pool_size = size;
    pool_used = 0;
    return size;
}

void destroy_memory_pool(void *pool)
{
    (void)pool;
}

size_t app_memory_in_use(void)
{
    return pool_used;
}

void app_limit_memory(size_t bytes)
{
    pool_size = bytes;
}

/* Before each piece is how large it is */
#define HEAD 16

void *tlsf_malloc(size_t size)
{
    char *piece;

    if (!size || size > pool_size || size + HEAD + pool_used > pool_size)
        return NULL;
    piece = malloc(size + HEAD);
    memset(piece + HEAD, 0xa5, size);   /* never what it hoped for */
    *(size_t *)piece = size;
    pool_used += size + HEAD;
    return piece + HEAD;
}

void tlsf_free(void *piece)
{
    if (!piece)
        return;
    pool_used -= *(size_t *)((char *)piece - HEAD) + HEAD;
    free((char *)piece - HEAD);
}

void *tlsf_calloc(size_t count, size_t size)
{
    void *piece;

    if (size && count > SIZE_MAX / size)
        return NULL;
    piece = tlsf_malloc(count * size);
    return piece ? memset(piece, 0, count * size) : NULL;
}

void *tlsf_realloc(void *piece, size_t size)
{
    void *other = tlsf_malloc(size);

    if (piece && other)
        memcpy(other, piece, MIN(size, *(size_t *)((char *)piece - HEAD)));
    if (other || !size)
        tlsf_free(piece);
    return other;
}

/* ---- the rest of the player ---- */

static size_t copy_text(char *to, const char *from, size_t size)
{
    return snprintf(to, size, "%s", from);
}

static char *find_last(const char *text, int c)
{
    return (char *)strrchr(text, c);
}

static char *find_text(const char *text, const char *wanted)
{
    return (char *)strstr(text, wanted);
}

/* Latin 1 is all that the formats ask for */
static unsigned char *encode(unsigned long character, unsigned char *text)
{
    if (character >= 0x80) {
        *text++ = 0xc0 | character >> 6;
        character = 0x80 | (character & 0x3f);
    }
    *text++ = character;
    return text;
}

static ssize_t write_nothing(int number, const void *data, size_t size)
{
    (void)number, (void)data;
    return size;
}

static int print_nothing(int number, const char *format_text, ...)
{
    (void)number, (void)format_text;
    return 0;
}

static void splash(int ticks, const char *text)
{
    (void)ticks, (void)text;
}

static struct dsp_config *get_dsp(int index)
{
    (void)index;
    return NULL;
}

static intptr_t configure_dsp(struct dsp_config *dsp, unsigned setting,
                              intptr_t value)
{
    (void)dsp, (void)setting, (void)value;
    return 0;
}

/* From the synthesizer's 22 bits to 16 */
static void pass_sound(struct dsp_config *dsp, struct dsp_buffer *from,
                       struct dsp_buffer *to, bool yield)
{
    const int32_t *sound = from->pin[0];
    int count = MIN(from->remcount, to->bufcount);

    (void)dsp, (void)yield;
    for (int i = 0; i < 2 * count; i++)
        to->p16out[i] = MAX(MIN(sound[i] >> 7, INT16_MAX), INT16_MIN);
    to->remcount = count;
}

static const struct plugin_api api = {
    open_file, close_file, read_file, write_nothing, seek_file, file_size,
    read_line, file_exists,
    snprintf, vsnprintf, print_nothing, strlen, copy_text, strcpy, strncpy,
    strcat, find_last, find_text, strcmp, strncmp, strcasecmp, atoi, memset,
    encode, rand, srand, qsort, splash,
    get_dsp, configure_dsp, pass_sound,
};
const struct plugin_api *rb = &api;

int configfile_load(const char *filename, const struct configdata *cfg,
                    int num_items, int min_version)
{
    (void)filename, (void)cfg, (void)num_items, (void)min_version;
    return -1;
}

/* ---- the app ---- */

enum plugin_status tunes_run(const struct format *the_format,
                             const struct ui_text_table *texts,
                             const char *path)
{
    (void)texts;
    (void)path;
    format = the_format;
    return PLUGIN_OK;
}

void app_start(size_t size)
{
    plugin_start(NULL);
    format->apply_options(format->option_defaults);
    memory = malloc(size);
    format->start(memory, size, TEST_RATE);
}

void app_stop(void)
{
    format->close();
    format->stop();
    free(memory);
}

ui_text_id app_open_song(const void *data, size_t size, struct song *song)
{
    format->close();
    app_put_file("/song", data, size);
    memset(song, 0, sizeof(*song));
    return format->open("/song", song);
}

struct moment app_moment(void)
{
    struct moment moment;

    memset(&moment, 0, sizeof(moment));
    format->observe(&moment);
    return moment;
}

int16_t app_sound[60 * TEST_RATE];
static int kept;                /* frames in it */

static void forget_sound(void)
{
    memset(app_sound, 0, kept * sizeof(app_sound[0]));
    kept = 0;
}

static void keep_sound(const int16_t *sound, int frames)
{
    for (int i = 0; i < frames && kept < (int)ARRAYLEN(app_sound); i++)
        app_sound[kept++] = sound[2 * i];
}

long app_play(long most)
{
    static int16_t sound[2 * CHUNK];
    int64_t frames = 0;
    int made;

    forget_sound();
    do {
        app_moment();
        made = format->render(sound, CHUNK);
        keep_sound(sound, made);
        frames += made;
    } while (made == CHUNK && frames * 1000 / TEST_RATE < most);
    return frames * 1000 / TEST_RATE;
}

static int frame_at(double milliseconds)
{
    int frame = milliseconds * TEST_RATE / 1000;

    return MAX(MIN(frame, (int)ARRAYLEN(app_sound) - 1), 0);
}

int app_loudest(int from, int to)
{
    int loudest = 0;

    for (int i = frame_at(from); i < frame_at(to); i++)
        loudest = MAX(loudest, abs(app_sound[i]));
    return loudest;
}

double app_next_sound(double after)
{
    for (int i = frame_at(after); i < (int)ARRAYLEN(app_sound); i++)
        if (abs(app_sound[i]) > 100)
            return i * 1000.0 / TEST_RATE;
    return -1;
}

/* How alike the sound is to itself `lag` frames later */
static double likeness(const int16_t *sound, int lag)
{
    double sum = 0;

    for (int i = 0; i < TEST_RATE / 10; i++)
        sum += (double)sound[i] * sound[i + lag];
    return sum;
}

double app_pitch(int from)
{
    const int16_t *sound = app_sound + frame_at(from);
    double most = 0;
    int best = 1;

    for (int lag = TEST_RATE / 2000; lag < TEST_RATE / 50; lag++) {
        double found = likeness(sound, lag);
        /* two periods are as good as one, or a little better */
        if (found > most * (lag > best * 3 / 2 ? 1.1 : 1)) {
            most = found;
            best = lag;
        }
    }
    return (double)TEST_RATE / best;
}
