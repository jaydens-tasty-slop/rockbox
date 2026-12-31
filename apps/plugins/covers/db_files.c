/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "db_files.h"
#include "file_facts.h"

#define MASTER_FILE "database_idx.tcd"
#define TAG_FILE    "database_%d.tcd"

static struct mutex in_use;
static struct tagcache_search hold;     /* open: the database stays as it is */
static int index_file = -1;
/* the last two text files read stay open: names are read in pairs */
static struct text_file { int file, tag; } texts[2] = { { -1, 0 }, { -1, 0 } };
static struct master_header header;
static char path[MAX_PATH];

enum db_state db_state(void)
{
    const struct tagcache_stat *stat = rb->tagcache_get_stat();

    if (stat->commit_step > 0)
        return DB_BUSY;
    if (stat->ready)
        return DB_READY;
    return stat->processed_entries > 0 ? DB_BUSY : DB_NONE;
}

int db_songs_found(void)
{
    return rb->tagcache_get_stat()->processed_entries;
}

void db_init(void)
{
    rb->mutex_init(&in_use);
}

static const char *path_of(const char *name)
{
    rb->snprintf(path, sizeof(path), "%s/%s",
                 rb->tagcache_get_stat()->db_path, name);
    return path;
}

static void close_file(int *file)
{
    if (*file >= 0)
        rb->close(*file);
    *file = -1;
}

/* Some players allow 8 open files in all, so this uses the search's own, which
 * is only missing where the database is in memory */
static bool open_index(void)
{
    index_file = hold.masterfd >= 0 ? hold.masterfd
                 : rb->open(path_of(MASTER_FILE), O_RDONLY);
    rb->lseek(index_file, 0, SEEK_SET);
    return index_file >= 0 &&
           rb->read(index_file, &header, sizeof(header)) == sizeof(header) &&
           header.tch.magic == TAGCACHE_MAGIC;
}

static void close_index(void)
{
    if (index_file != hold.masterfd)
        close_file(&index_file);
    index_file = -1;
}

bool db_open(void)
{
    rb->mutex_lock(&in_use);
    /* by a number: for a text it opens one more file */
    if (rb->tagcache_search(&hold, tag_year)) {
        if (open_index())
            return true;
        close_index();
        rb->tagcache_search_finish(&hold);
    }
    rb->mutex_unlock(&in_use);
    return false;
}

void db_close(void)
{
    close_index();
    close_file(&texts[0].file);
    close_file(&texts[1].file);
    rb->tagcache_search_finish(&hold);
    rb->mutex_unlock(&in_use);
}

static const char *path_of_texts(int tag)
{
    char name[24];

    rb->snprintf(name, sizeof(name), TAG_FILE, tag);
    return path_of(name);
}

/* The file with a tag's texts, or -1 */
static int open_texts(int tag)
{
    if (texts[0].file < 0 || texts[0].tag != tag) {
        struct text_file last = texts[0];
        texts[0] = texts[1];
        texts[1] = last;
    }
    if (texts[0].file >= 0 && texts[0].tag == tag)
        return texts[0].file;
    close_file(&texts[0].file);
    texts[0].file = rb->open(path_of_texts(tag), O_RDONLY);
    texts[0].tag = tag;
    return texts[0].file;
}

uint32_t db_stamp(void)
{
    static const unsigned char tags[] = {
        tag_album, tag_virt_canonicalartist, tag_title, tag_filename,
    };
    struct tagcache_header in_file;
    struct file_facts facts;
    /* not the serial number: that changes with every song played */
    uint32_t stamp = rb->crc_32(&header.tch, sizeof(header.tch),
                                header.commitid);

    for (unsigned i = 0; i < ARRAYLEN(tags); i++) {
        int file = open_texts(tags[i]);

        if (file < 0)
            continue;
        rb->lseek(file, 0, SEEK_SET);
        if (rb->read(file, &in_file, sizeof(in_file)) == sizeof(in_file))
            stamp = rb->crc_32(&in_file, sizeof(in_file), stamp);
    }
    if (file_facts(path_of_texts(tag_album), &facts))
        stamp = rb->crc_32(&facts, sizeof(facts), stamp);
    return stamp;
}

int db_song_count(void)
{
    return header.tch.entry_count;
}

int db_read_songs(struct index_entry *songs, int first, int count)
{
    count = MIN(count, header.tch.entry_count - first);
    if (count <= 0)
        return 0;
    rb->lseek(index_file, sizeof(header) + first * sizeof(songs[0]), SEEK_SET);
    ssize_t bytes = rb->read(index_file, songs, count * sizeof(songs[0]));
    return bytes > 0 ? bytes / (int)sizeof(songs[0]) : 0;
}

bool db_read_text(int tag, int32_t seek, char *text, size_t size)
{
    struct tagfile_entry entry;

    int file = seek >= 0 ? open_texts(tag) : -1;

    text[0] = '\0';
    if (file < 0)
        return false;
    rb->lseek(file, seek, SEEK_SET);
    if (rb->read(file, &entry, sizeof(entry)) != sizeof(entry) ||
        entry.tag_length <= 0)
        return false;

    int length = MIN(entry.tag_length, (int)size - 1);
    if (rb->read(file, text, length) != length)
        length = 0;
    text[length] = '\0';
    return length > 0;
}
