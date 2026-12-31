/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "songs.h"
#include "between_frames.h"
#include "lib/ui/ui_path.h"

#define SONGS_A_STEP  64
/* As many as show at once: rows for a finger are high */
#ifdef HAVE_TOUCHSCREEN
#define ROWS_KEPT     8
#else
#define ROWS_KEPT     12
#endif

struct song_place {
    uint32_t order;
    int32_t number;             /* the database's */
};

static struct album album;
static struct song_place *places;
static int count, max_count;
static int next_number;         /* of the database, to look at next */

static struct song kept[ROWS_KEPT];
static int kept_rows[ROWS_KEPT];
static long next_try;           /* tick: for those without a title */

void songs_begin(const struct album *the_album, void *memory, size_t size)
{
    album = *the_album;
    places = memory;
    max_count = size / sizeof(places[0]);
    count = 0;
    next_number = album.first_song;
    rb->memset(kept_rows, -1, sizeof(kept_rows));
}

int song_count(void)
{
    return count;
}

/* ---- finding them ---- */

static bool is_of_album(const struct index_entry *entry)
{
    return !(entry->flag & FLAG_DELETED) &&
           entry->tag_seek[tag_album] == album.album_seek &&
           (album.artist_seek < 0 ||
            entry->tag_seek[tag_virt_canonicalartist] == album.artist_seek);
}

static int compare(const void *first, const void *second)
{
    const struct song_place *a = first, *b = second;

    if (a->order != b->order)
        return a->order < b->order ? -1 : 1;
    return a->number - b->number;
}

static void add_song(const struct index_entry *entry, int number)
{
    int disc = MAX(entry->tag_seek[tag_discnumber], 0);
    int track = MAX(entry->tag_seek[tag_tracknumber], 0);

    if (count == max_count)
        return;
    places[count++] = (struct song_place){
        .order = disc << 16 | MIN(track, 0xffff), .number = number,
    };
}

static void look_at_some(void)
{
    struct index_entry *entries = between_frames->songs;
    int end = MIN(next_number + SONGS_A_STEP, album.last_song + 1);

    while (next_number < end) {
        int found = db_read_songs(entries, next_number,
                                  MIN(SONGS_AT_ONCE, end - next_number));
        if (found == 0) {
            next_number = album.last_song + 1;
            return;
        }
        for (int i = 0; i < found; i++)
            if (is_of_album(&entries[i]))
                add_song(&entries[i], next_number + i);
        next_number += found;
    }
}

bool songs_read_more(void)
{
    if (next_number > album.last_song)
        return false;
    if (!db_open())
        next_number = album.last_song + 1;
    else {
        look_at_some();
        db_close();
    }
    if (next_number <= album.last_song)
        return true;
    rb->qsort(places, count, sizeof(places[0]), compare);
    return false;
}

/* ---- one of them ---- */

static bool read_entry(int row, struct index_entry *entry)
{
    return db_read_songs(entry, places[row].number, 1) == 1 &&
           is_of_album(entry);
}

/* A song without a title is called as its file */
static void read_title(const struct index_entry *entry, char *title)
{
    char *text = between_frames->text;
    bool found = db_read_text(tag_title, entry->tag_seek[tag_title], text,
                              DB_TEXT_SIZE);

    if (found && rb->strcmp(text, UNTAGGED)) {
        rb->strlcpy(title, text, SONG_TITLE_SIZE);
        return;
    }
    db_read_text(tag_filename, entry->tag_seek[tag_filename], text,
                 DB_TEXT_SIZE);
    rb->strlcpy(title, path_name(text), SONG_TITLE_SIZE);
}

static void read_song(int row)
{
    struct song *song = &kept[row % ROWS_KEPT];
    struct index_entry entry;

    rb->memset(song, 0, sizeof(*song));
    kept_rows[row % ROWS_KEPT] = row;
    if (!db_open())
        return;
    if (read_entry(row, &entry)) {
        read_title(&entry, song->title);
        song->track = MAX(entry.tag_seek[tag_tracknumber], 0);
        song->seconds = entry.tag_seek[tag_length] / 1000;
    }
    db_close();
}

/* A row not read yet, or for the lack of a free file without its title: every
 * song has at least a file name */
static bool is_missing(int row)
{
    const struct song *song = song_at(row);

    return !song ||
           (!song->title[0] && TIME_AFTER(*rb->current_tick, next_try));
}

bool songs_load(int first_row, int row_count)
{
    int end = MIN(first_row + MIN(row_count, ROWS_KEPT), count);

    for (int row = MAX(first_row, 0); row < end; row++) {
        if (is_missing(row)) {
            read_song(row);
            if (!song_at(row)->title[0])
                next_try = *rb->current_tick + HZ;
            return true;
        }
    }
    return false;
}

const struct song *song_at(int row)
{
    return row >= 0 && kept_rows[row % ROWS_KEPT] == row
           ? &kept[row % ROWS_KEPT] : NULL;
}

const char *song_path(int row)
{
    static char path[MAX_PATH];
    struct index_entry entry;
    bool found;

    if (!db_open())
        return NULL;
    found = read_entry(row, &entry) &&
            db_read_text(tag_filename, entry.tag_seek[tag_filename], path,
                         sizeof(path));
    db_close();
    return found ? path : NULL;
}

int song_find(const char *path)
{
    for (int row = 0; row < count; row++) {
        const char *other = song_path(row);

        if (other && rb->strcasecmp(path, other) == 0)
            return row;
    }
    return -1;
}
