/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "picture_file.h"

#define FILE_NAME     PLUGIN_DATA_DIR "/covers.pic"
#define FILE_MAGIC    0x43565031        /* "CVP1" */
#define SECTOR        512
/* Leave this much of the card to others, in KiB */
#define KEEP_FREE     (16 * 1024)
/* FAT files end at 4 GiB, and offsets here at 2 */
#define MAX_PICTURES  (0x7fff0000 / (int)sizeof(struct picture))

struct file_header {
    uint32_t magic;
    int32_t large_side;         /* another player's screen may want others */
    int32_t sectors;            /* of the table */
    uint32_t sum;
};

/* An entry is in the sector that its key says, or in the next one that has
 * room. An empty entry has state PICTURE_UNKNOWN. */
struct table_entry {
    struct album_key key;
    uint32_t stamp;
    uint32_t place_and_state;   /* the picture's number * 4 + state */
    uint32_t sum;
};
#define ENTRIES (SECTOR / (int)sizeof(struct table_entry))

struct picture {
    uint32_t small_sum, large_sum;
    struct block small[SMALL_BYTES / sizeof(struct block)];
    struct block large[LARGE_BYTES / sizeof(struct block)];
};

static struct mutex in_use;
static int file = -1;
static struct file_header header;
static bool is_full;
static int next_place;

/* One sector of the table */
static union {
    struct table_entry entries[ENTRIES];
    char bytes[SECTOR];
} table;
static int entries_sector = -1;

static uint32_t sum_of(const void *data, int size)
{
    return rb->crc_32(data, size, 0xffffffff);
}

static bool read_at(int32_t offset, void *data, int size)
{
    return file >= 0 && rb->lseek(file, offset, SEEK_SET) == offset &&
           rb->read(file, data, size) == size;
}

static bool write_at(int32_t offset, const void *data, int size)
{
    if (file >= 0 && rb->lseek(file, offset, SEEK_SET) == offset &&
        rb->write(file, data, size) == size)
        return true;
    is_full = true;
    return false;
}

static int32_t place_offset(int place)
{
    return (1 + header.sectors) * SECTOR + place * (int)sizeof(struct picture);
}

/* ---- opening ---- */

static bool card_has_room(void)
{
    unsigned long total = 0, free = 0;

    rb->card_space(&total, &free);
    return total == 0 || free > KEEP_FREE;
}

static bool open_file(int flags)
{
    file = rb->open(FILE_NAME, flags, 0666);
    entries_sector = -1;
    return file >= 0;
}

static bool header_is_good(void)
{
    return read_at(0, &header, sizeof(header)) &&
           header.magic == FILE_MAGIC && header.large_side == LARGE_SIDE &&
           header.sum == sum_of(&header, offsetof(struct file_header, sum));
}

static bool begin_new_file(int albums)
{
    rb->memset(&table, 0, sizeof(table));
    header = (struct file_header){
        .magic = FILE_MAGIC, .large_side = LARGE_SIDE,
        /* half full at most, with twice as many albums */
        .sectors = MAX(albums, 500) * 4 / ENTRIES,
    };
    header.sum = sum_of(&header, offsetof(struct file_header, sum));
    if (!card_has_room() || !open_file(O_RDWR | O_CREAT | O_TRUNC))
        return false;
    for (int sector = 0; sector <= header.sectors; sector++) {
        if (!write_at(sector * SECTOR, &table, sizeof(table)))
            return false;
        rb->yield();
    }
    return write_at(0, &header, sizeof(header));
}

/* The table is still at most three quarters full with this many */
static bool has_room_for(int albums)
{
    return albums <= header.sectors * ENTRIES * 3 / 4;
}

bool picture_file_open(int albums)
{
    rb->mutex_init(&in_use);
    is_full = false;
    if (open_file(O_RDWR) && (!header_is_good() || !has_room_for(albums)))
        picture_file_close();
    if (file < 0 && !begin_new_file(albums)) {
        picture_file_close();
        is_full = true;
        return false;
    }
    /* behind what is there, also what no entry speaks of */
    int32_t used = rb->lseek(file, 0, SEEK_END) - place_offset(0);
    next_place = (MAX(used, 0) + sizeof(struct picture) - 1) /
                 sizeof(struct picture);
    return true;
}

void picture_file_close(void)
{
    if (file >= 0)
        rb->close(file);
    file = -1;
    entries_sector = -1;
}

bool picture_file_is_full(void)
{
    return is_full;
}

/* ---- the table ---- */

static bool load_sector(int sector)
{
    if (sector == entries_sector)
        return true;
    entries_sector = read_at((1 + sector) * SECTOR, &table, sizeof(table))
                     ? sector : -1;
    return entries_sector == sector;
}

static bool is_good(const struct table_entry *entry)
{
    return entry->place_and_state != 0 &&
           entry->sum == sum_of(entry, offsetof(struct table_entry, sum));
}

/* The key's entry, or else the first place for it */
static struct table_entry *find_in_sector(struct album_key key)
{
    for (int i = 0; i < ENTRIES; i++) {
        struct table_entry *entry = &table.entries[i];

        if (!is_good(entry) || (entry->key.name == key.name &&
                                entry->key.check == key.check))
            return entry;
    }
    return NULL;
}

static struct table_entry *find_entry(struct album_key key)
{
    int sector = key.name % header.sectors;

    for (int tries = 0; tries < header.sectors; tries++) {
        if (!load_sector(sector))
            return NULL;
        struct table_entry *entry = find_in_sector(key);
        if (entry)
            return entry;
        sector = (sector + 1) % header.sectors;
    }
    return NULL;
}

/* The key's entry, or NULL */
static const struct table_entry *known_entry(struct album_key key)
{
    const struct table_entry *entry = file >= 0 ? find_entry(key) : NULL;

    return entry && is_good(entry) ? entry : NULL;
}

enum picture_state picture_file_state(struct album_key key, uint32_t *stamp)
{
    enum picture_state state = PICTURE_UNKNOWN;

    rb->mutex_lock(&in_use);
    const struct table_entry *entry = known_entry(key);
    if (entry) {
        state = entry->place_and_state & 3;
        if (stamp)
            *stamp = entry->stamp;
    }
    rb->mutex_unlock(&in_use);
    return state;
}

static bool write_entry(struct album_key key, uint32_t stamp, int place,
                        enum picture_state state)
{
    struct table_entry *entry = file >= 0 ? find_entry(key) : NULL;

    if (!entry)
        return false;
    *entry = (struct table_entry){
        .key = key, .stamp = stamp, .place_and_state = place * 4 + state,
    };
    entry->sum = sum_of(entry, offsetof(struct table_entry, sum));
    return write_at((1 + entries_sector) * SECTOR, &table, sizeof(table));
}

/* ---- reading a picture ---- */

static bool read_picture(int place, int side, struct block *blocks)
{
    bool is_large = side == LARGE_SIDE;
    int32_t offset = place_offset(place);
    uint32_t sums[2];

    return read_at(offset, sums, sizeof(sums)) &&
           read_at(offset + (is_large ? offsetof(struct picture, large)
                                      : offsetof(struct picture, small)),
                   blocks, PICTURE_BYTES(side)) &&
           sum_of(blocks, PICTURE_BYTES(side)) == sums[is_large];
}

bool picture_file_read(struct album_key key, int side, struct block *blocks)
{
    bool good = false;

    rb->mutex_lock(&in_use);
    const struct table_entry *entry = known_entry(key);
    if (entry && (entry->place_and_state & 3) == PICTURE_MADE)
        good = read_picture(entry->place_and_state / 4, side, blocks);
    rb->mutex_unlock(&in_use);
    return good;
}

/* ---- writing one ---- */

/* Rows wait here until four of them make blocks */
struct row_group {
    int side;
    int first;                  /* the first row's number, -1: none yet */
    int filled;
    rgb565 *rows;
    int offset;                 /* in struct picture */
};

static rgb565 large_rows[BLOCK_SIDE * LARGE_SIDE];
static rgb565 small_rows[BLOCK_SIDE * SMALL_SIDE];
static struct row_group large_group = {
    .side = LARGE_SIDE, .rows = large_rows,
    .offset = offsetof(struct picture, large),
};
static struct row_group small_group = {
    .side = SMALL_SIDE, .rows = small_rows,
    .offset = offsetof(struct picture, small),
};
/* Blocks on their way to the card, for one thread at a time */
static struct block row_blocks[LARGE_SIDE / BLOCK_SIDE];

static bool failed;

/* The rows may be written from the last to the first, and there is no seeking
 * beyond a file's end: make the file long enough before */
static void make_room(void)
{
    int32_t end = place_offset(next_place + 1);
    int32_t length = rb->lseek(file, 0, SEEK_END);

    while (length < end && !failed) {
        int bytes = MIN(end - length, (int)sizeof(row_blocks));

        failed = !write_at(length, row_blocks, bytes);
        length += bytes;
    }
}

bool picture_file_begin(void)
{
    large_group.filled = small_group.filled = 0;
    failed = is_full || file < 0 || next_place >= MAX_PICTURES;
    if (failed)
        return false;
    rb->mutex_lock(&in_use);
    if (card_has_room())
        make_room();
    else
        failed = is_full = true;
    rb->mutex_unlock(&in_use);
    return !failed;
}

/* Rows come in order, from either end. true: the group is whole. */
static bool add_row(struct row_group *group, int y, const rgb565 *pixels)
{
    rb->memcpy(group->rows + y % BLOCK_SIDE * group->side, pixels,
               group->side * sizeof(*pixels));
    group->first = y - y % BLOCK_SIDE;
    if (++group->filled < BLOCK_SIDE)
        return false;
    group->filled = 0;
    return true;
}

static rgb565 average(rgb565 a, rgb565 b)
{
    return (a & b) + (((a ^ b) & 0xf7de) >> 1);
}

static void write_rows(const struct row_group *group)
{
    int bytes = PICTURE_BYTES(group->side) / (group->side / BLOCK_SIDE);

    blocks_encode(row_blocks, group->rows, group->side);
    rb->mutex_lock(&in_use);
    if (!write_at(place_offset(next_place) + group->offset +
                  group->first / BLOCK_SIDE * bytes, row_blocks, bytes))
        failed = true;
    rb->mutex_unlock(&in_use);
}

static void add_small_row(int y, const rgb565 *upper, const rgb565 *lower)
{
    rgb565 pixels[SMALL_SIDE];

    for (int x = 0; x < SMALL_SIDE; x++)
        pixels[x] = average(average(upper[2 * x], upper[2 * x + 1]),
                            average(lower[2 * x], lower[2 * x + 1]));
    if (add_row(&small_group, y, pixels))
        write_rows(&small_group);
}

void picture_file_row(int y, const rgb565 *pixels)
{
    if (failed || !add_row(&large_group, y, pixels))
        return;
    for (int i = 0; i < BLOCK_SIDE; i += 2)
        add_small_row((large_group.first + i) / 2,
                      large_rows + i * LARGE_SIDE,
                      large_rows + (i + 1) * LARGE_SIDE);
    write_rows(&large_group);
}

/* The sum of a picture just written, read again: its rows may have come from
 * the bottom up */
static uint32_t sum_in_file(const struct row_group *group)
{
    int32_t offset = place_offset(next_place) + group->offset;
    int end = PICTURE_BYTES(group->side);
    uint32_t sum = 0xffffffff;

    for (int i = 0; i < end; i += sizeof(row_blocks)) {
        if (!read_at(offset + i, row_blocks, sizeof(row_blocks)))
            failed = true;
        sum = rb->crc_32(row_blocks, sizeof(row_blocks), sum);
    }
    return sum;
}

/* Closing is what makes the card's directory know the file's new length */
static void close_and_open(void)
{
    picture_file_close();
    if (!open_file(O_RDWR))
        failed = true;
}

bool picture_file_finish(struct album_key key, uint32_t stamp)
{
    if (failed)
        return false;
    rb->mutex_lock(&in_use);
    uint32_t sums[2] = { sum_in_file(&small_group),
                         sum_in_file(&large_group) };
    if (!write_at(place_offset(next_place), sums, sizeof(sums)))
        failed = true;
    close_and_open();
    if (!failed && write_entry(key, stamp, next_place, PICTURE_MADE)) {
        next_place++;
        close_and_open();
    } else
        failed = true;
    rb->mutex_unlock(&in_use);
    return !failed;
}

bool picture_file_mark_missing(struct album_key key, uint32_t stamp)
{
    rb->mutex_lock(&in_use);
    bool written = write_entry(key, stamp, 0, PICTURE_MISSING);
    rb->mutex_unlock(&in_use);
    return written;
}
