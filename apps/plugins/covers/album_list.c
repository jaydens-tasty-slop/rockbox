/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "album_list.h"
#include "album_file.h"
#include "font_letters.h"

#define NUMBERS_IN_MEMORY 64

static struct mutex in_use;     /* both threads read */
static int file = -1;
static struct album_file_header header;

static uint16_t numbers[NUMBERS_IN_MEMORY];
static enum album_order numbers_order;
static int numbers_first = -1;

static struct album_mark marks[MAX_MARKS];
static int marks_order = -1, mark_count;

const char various_artists_name[] = "Various artists";
const char no_album_name[] = "No album";

struct album_key album_key(const char *title, const char *artist)
{
    struct album_key key = {
        .name = rb->crc_32(title, rb->strlen(title) + 1, 0xffffffff),
        .check = rb->crc_32(artist, rb->strlen(artist) + 1, 0x5a5a5a5a),
    };

    key.name = rb->crc_32(artist, rb->strlen(artist), key.name);
    key.check = rb->crc_32(title, rb->strlen(title), key.check);
    return key;
}

void album_list_init(void)
{
    rb->mutex_init(&in_use);
}

static bool read_at(int32_t offset, void *data, int size)
{
    rb->mutex_lock(&in_use);
    bool whole = file >= 0 && rb->lseek(file, offset, SEEK_SET) == offset &&
                 rb->read(file, data, size) == size;
    rb->mutex_unlock(&in_use);
    return whole;
}

bool album_list_open(void)
{
    numbers_first = marks_order = -1;
    file = rb->open(ALBUM_FILE, O_RDONLY);
    if (read_at(0, &header, sizeof(header)) &&
        header.magic == ALBUM_FILE_MAGIC &&
        header.sum == album_header_sum(&header))
        return true;
    album_list_close();
    return false;
}

void album_list_close(void)
{
    if (file >= 0)
        rb->close(file);
    file = -1;
    header.count = 0;
}

int album_count(void)
{
    return header.count;
}

static void read_numbers(enum album_order order, int first)
{
    int count = MIN(header.count - first, NUMBERS_IN_MEMORY);

    numbers_order = order;
    numbers_first = first;
    if (!read_at(order_offset(header.count, order) + first * sizeof(numbers[0]),
                 numbers, count * sizeof(numbers[0])))
        rb->memset(numbers, 0, sizeof(numbers));
}

int album_number_at(enum album_order order, int position)
{
    int first = position - position % NUMBERS_IN_MEMORY;

    if (numbers_first != first || numbers_order != order)
        read_numbers(order, first);
    return MIN(numbers[position - first], header.count - 1);
}

int album_position_of(enum album_order order, int number)
{
    for (int position = 0; position < header.count; position++)
        if (album_number_at(order, position) == number)
            return position;
    return 0;
}

bool album_read(int number, struct album *album)
{
    if (number >= 0 && number < header.count &&
        read_at(album_offset(number), album, sizeof(*album))) {
        album->title[ALBUM_TITLE_SIZE - 1] = '\0';
        album->artist[ALBUM_ARTIST_SIZE - 1] = '\0';
        return true;
    }
    rb->memset(album, 0, sizeof(*album));
    return false;
}

int album_find(struct album_key key)
{
    uint32_t names[32];
    struct album_key found;

    for (int number = 0; number < header.count; number++) {
        int place = number % ARRAYLEN(names);

        if (place == 0 &&
            !read_at(names_offset(header.count) + number * sizeof(names[0]),
                     names, MIN(header.count - number, (int)ARRAYLEN(names)) *
                            sizeof(names[0])))
            return -1;
        if (names[place] == key.name &&
            read_at(album_offset(number), &found, sizeof(found)) &&
            found.check == key.check)
            return number;
    }
    return -1;
}

/* ---- marks ---- */

static bool can_be_shown(const char *label)
{
    ucschar_t letter;

    rb->utf8decode((const unsigned char *)label, &letter);
    return font_has(letter);
}

/* Neighbours whose letters the font lacks become one */
static void join_missing_letters(void)
{
    static const char other[MARK_LABEL_SIZE] = OTHER_MARK;
    int count = 0;

    for (int i = 0; i < mark_count; i++) {
        if (!can_be_shown(marks[i].label))
            rb->memcpy(marks[i].label, other, sizeof(other));
        if (count == 0 || rb->strcmp(marks[i].label, marks[count - 1].label))
            marks[count++] = marks[i];
    }
    mark_count = count;
}

static void load_marks(enum album_order order)
{
    if (marks_order == (int)order)
        return;
    marks_order = order;
    mark_count = MIN(header.mark_count[order], MAX_MARKS);
    if (!read_at(marks_offset(header.count, order), marks, sizeof(marks)))
        rb->memset(marks, 0, sizeof(marks));
    join_missing_letters();
}

int album_mark_count(enum album_order order)
{
    load_marks(order);
    return mark_count;
}

const struct album_mark *album_marks(enum album_order order)
{
    load_marks(order);
    return marks;
}

int album_mark_at(enum album_order order, int position)
{
    const struct album_mark *all = album_marks(order);
    int index = album_mark_count(order) - 1;

    while (index > 0 && all[index].position > position)
        index--;
    return MAX(index, 0);
}
