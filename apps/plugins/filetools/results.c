/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "results.h"

#define RESULTS_FILE  PLUGIN_DATA_DIR "/findfiles.dat"
#define RESULTS_MAGIC 0x31444E46        /* "FND1": count it up for another
                                         * layout */
/* One more than a screen shows, and some */
#define CACHE_SIZE    16
#define PENDING_SIZE  8

struct header {
    uint32_t magic;
    int32_t count;
    struct search search;
    uint8_t complete;
};

static struct header header;
static int file = -1;

/* Found and not yet written */
static struct result pending[PENDING_SIZE];
static int pending_count;

/* Read lately: result i is in slot i % CACHE_SIZE */
static struct result cache[CACHE_SIZE];
static int cached_index[CACHE_SIZE];

static void forget_cache(void)
{
    for (int i = 0; i < CACHE_SIZE; i++)
        cached_index[i] = -1;
}

static int written_count(void)
{
    return header.count - pending_count;
}

/* ---- the file ---- */

static bool seek_result(int index)
{
    off_t position = sizeof(header) + (off_t)index * sizeof(struct result);

    return rb->lseek(file, position, SEEK_SET) == position;
}

static bool write_header(void)
{
    return rb->lseek(file, 0, SEEK_SET) == 0 &&
           rb->write(file, &header, sizeof(header)) == sizeof(header);
}

static bool write_pending(void)
{
    ssize_t size = pending_count * sizeof(pending[0]);
    bool written = pending_count == 0 ||
                   (seek_result(written_count()) &&
                    rb->write(file, pending, size) == size);

    if (!written)
        header.count = written_count();
    pending_count = 0;
    return written;
}

static bool header_is_usable(void)
{
    off_t size = sizeof(header) + (off_t)header.count * sizeof(struct result);

    return header.magic == RESULTS_MAGIC && header.count >= 0 &&
           header.search.filter < FILTER_COUNT &&
           header.search.place[0] == '/' && rb->ffilesize(file) >= size;
}

void results_close(void)
{
    if (file >= 0)
        rb->close(file);
    file = -1;
    header.count = pending_count = 0;
}

bool results_open_last(struct search *search)
{
    results_close();
    forget_cache();
    file = rb->open(RESULTS_FILE, O_RDONLY);
    if (file < 0)
        return false;
    if (rb->read(file, &header, sizeof(header)) != sizeof(header) ||
        !header_is_usable()) {
        results_close();
        return false;
    }
    header.search.typed[TYPED_SIZE - 1] = '\0';
    header.search.place[MAX_PATH - 1] = '\0';
    *search = header.search;
    return true;
}

/* ---- adding ---- */

bool results_new(const struct search *search)
{
    results_close();
    forget_cache();
    rb->memset(&header, 0, sizeof(header));
    header.magic = RESULTS_MAGIC;
    header.search = *search;
    file = rb->open(RESULTS_FILE, O_RDWR | O_CREAT | O_TRUNC, 0666);
    return file >= 0 && write_header();
}

bool results_add(const char *path, enum file_kind kind)
{
    if (file < 0 || (pending_count == PENDING_SIZE && !write_pending()))
        return false;

    struct result *result = &pending[pending_count++];
    rb->memset(result, 0, sizeof(*result));
    rb->strlcpy(result->path, path, sizeof(result->path));
    result->kind = kind;
    header.count++;
    return true;
}

void results_end(bool complete)
{
    if (file < 0)
        return;
    header.complete = write_pending() && complete;
    write_header();
}

/* ---- reading ---- */

int results_count(void)
{
    return header.count;
}

bool results_are_complete(void)
{
    return header.complete;
}

static bool read_result(struct result *result, int index)
{
    bool read = seek_result(index) &&
                rb->read(file, result, sizeof(*result)) == sizeof(*result);

    /* the file was on a card that other computers write to */
    result->path[MAX_PATH - 1] = '\0';
    return read && result->path[0] == '/' && result->kind < KIND_COUNT;
}

const struct result *results_get(int index)
{
    int slot = index % CACHE_SIZE;

    if (index < 0 || index >= header.count)
        return NULL;
    if (index >= written_count())
        return &pending[index - written_count()];
    if (cached_index[slot] != index) {
        cached_index[slot] = -1;
        if (!read_result(&cache[slot], index))
            return NULL;
        cached_index[slot] = index;
    }
    return &cache[slot];
}
