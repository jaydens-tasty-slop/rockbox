/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Making the album list. One pass over the database's songs gives a record
 * for each stretch of songs with the same album and artist; sorted, the
 * records of one album are neighbours. The names in the database's files are
 * in alphabetical order, so where a name is says how it sorts. */
#include "album_file.h"
#include "card_sort.h"
#include "db_files.h"
#include "mark_label.h"
#include "lib/ui/ui_utf8.h"

#define SORT_FILE     PLUGIN_DATA_DIR "/covers.tmp"
#define SONGS_AT_ONCE 8
#define SORTS_LAST    INT32_MAX

/* The songs' records: key[] is album, artist, first song */
enum { LAST_SONG, SONG_COUNT, ALBUM_YEAR };
/* The orders' records: key[] is what they are sorted by */
enum { NUMBER, LABEL };

/* At the start of the memory lent for this; the sort has the rest */
static struct {
    struct card_sort sort;
    struct index_entry songs[SONGS_AT_ONCE];
    struct album album;
    char text[DB_TEXT_SIZE], artist[DB_TEXT_SIZE];
} *lent;
static void *sort_memory;
static size_t sort_size;
static bool (*may_go_on)(void);

static int file = -1;
static bool write_failed;
static struct album_file_header header;
static int progress;

int album_list_progress(void)
{
    return progress;
}

int album_list_albums_found(void)
{
    return header.count;
}

static bool go_on(void)
{
    rb->yield();
    return !write_failed && !lent->sort.failed && may_go_on();
}

static void write_at(int32_t offset, const void *data, int size)
{
    if (rb->lseek(file, offset, SEEK_SET) != offset ||
        rb->write(file, data, size) != size)
        write_failed = true;
}

/* ---- the songs ---- */

static bool is_same_album(const struct sort_record *stretch,
                          const struct index_entry *song)
{
    return stretch->key[0] == song->tag_seek[tag_album] &&
           stretch->key[1] == song->tag_seek[tag_virt_canonicalartist];
}

static void add_song(struct sort_record *stretch,
                     const struct index_entry *song, int number)
{
    if (stretch->data[SONG_COUNT] == 0 || !is_same_album(stretch, song)) {
        if (stretch->data[SONG_COUNT] > 0)
            sort_add(&lent->sort, stretch);
        *stretch = (struct sort_record){
            .key = { song->tag_seek[tag_album],
                     song->tag_seek[tag_virt_canonicalartist], number },
        };
    }
    stretch->data[LAST_SONG] = number;
    stretch->data[SONG_COUNT]++;
    if (stretch->data[ALBUM_YEAR] <= 0)
        stretch->data[ALBUM_YEAR] = song->tag_seek[tag_year];
}

static void collect_songs(void)
{
    struct index_entry *songs = lent->songs;
    struct sort_record stretch = { .data = { 0 } };
    int first = 0, count, total = MAX(db_song_count(), 1);

    while (go_on() && (count = db_read_songs(songs, first, SONGS_AT_ONCE))) {
        for (int i = 0; i < count; i++)
            if (!(songs[i].flag & FLAG_DELETED))
                add_song(&stretch, &songs[i], first + i);
        first += count;
        progress = (int64_t)first * 400 / total;
    }
    if (stretch.data[SONG_COUNT] > 0)
        sort_add(&lent->sort, &stretch);
}

/* ---- the albums ---- */

static int32_t folder_of(int song_number)
{
    struct index_entry song;
    char *text = lent->text;

    if (db_read_songs(&song, song_number, 1) != 1 ||
        !db_read_text(tag_filename, song.tag_seek[tag_filename], text,
                      DB_TEXT_SIZE))
        return song_number;
    const char *slash = rb->strrchr(text, '/');
    return rb->crc_32(text, slash ? slash - text : 0, 0);
}

static bool has_no_album(int32_t album_seek)
{
    char *text = lent->text;

    return !db_read_text(tag_album, album_seek, text, DB_TEXT_SIZE) ||
           rb->strcmp(text, UNTAGGED) == 0;
}

/* Songs of an album of this name by another artist: are they part of it? */
static bool belongs_to(const struct album *album,
                       const struct sort_record *songs)
{
    if (album->song_count == 0 || album->album_seek != songs->key[0])
        return false;
    if (album->artist_seek == songs->key[1] ||
        album->artist_seek == ANY_ARTIST)
        return true;
    return folder_of(album->first_song) == folder_of(songs->key[2]);
}

static void begin_album(struct album *album, const struct sort_record *songs)
{
    *album = (struct album){
        .first_song = songs->key[2], .last_song = songs->data[LAST_SONG],
        .album_seek = songs->key[0],
        .artist_seek = has_no_album(songs->key[0]) ? ANY_ARTIST
                                                   : songs->key[1],
    };
}

static void add_songs(struct album *album, const struct sort_record *songs)
{
    if (album->artist_seek >= 0 && album->artist_seek != songs->key[1])
        album->artist_seek = VARIOUS_ARTISTS;
    album->first_song = MIN(album->first_song, songs->key[2]);
    album->last_song = MAX(album->last_song, songs->data[LAST_SONG]);
    album->song_count = MIN(album->song_count + songs->data[SONG_COUNT],
                            UINT16_MAX);
    if (album->year == 0 && songs->data[ALBUM_YEAR] > 0 && songs->data[ALBUM_YEAR] < 10000)
        album->year = songs->data[ALBUM_YEAR];
}

static void name_album(struct album *album)
{
    char *text = lent->text, *artist = lent->artist;

    if (album->artist_seek == ANY_ARTIST) {
        rb->strcpy(text, no_album_name);
        artist[0] = '\0';
    } else {
        db_read_text(tag_album, album->album_seek, text, DB_TEXT_SIZE);
        if (album->artist_seek == VARIOUS_ARTISTS)
            rb->strcpy(artist, various_artists_name);
        else
            db_read_text(tag_virt_canonicalartist, album->artist_seek, artist,
                         DB_TEXT_SIZE);
        if (rb->strcmp(artist, UNTAGGED) == 0)
            artist[0] = '\0';
    }
    album->key = album_key(text, artist);
    ui_utf8_copy(album->title, text, sizeof(album->title));
    ui_utf8_copy(album->artist, artist, sizeof(album->artist));
}

static void finish_album(struct album *album)
{
    if (album->song_count == 0 || header.count == UINT16_MAX)
        return;
    name_album(album);
    write_at(album_offset(header.count), album, sizeof(*album));
    header.count++;
}

/* The keys' names once more, side by side: album_find() goes through them */
static void write_names(void)
{
    uint32_t names[32];
    int filled = 0;

    for (int number = 0; number < header.count && go_on(); number++) {
        rb->lseek(file, album_offset(number), SEEK_SET);
        if (rb->read(file, &names[filled++], sizeof(names[0])) < 0)
            write_failed = true;
        if (filled < (int)ARRAYLEN(names) && number + 1 < header.count)
            continue;
        write_at(names_offset(header.count) +
                 (number + 1 - filled) * sizeof(names[0]),
                 names, filled * sizeof(names[0]));
        filled = 0;
    }
}

/* The orders and the marks are written side by side, and there is no seeking
 * beyond a file's end: fill the file up to its whole length before */
static void make_room_for_orders(void)
{
    static const char nothing[256];
    int32_t end = marks_offset(header.count, ORDER_COUNT);

    for (int32_t at = order_offset(header.count, 0); at < end && go_on();
         at += sizeof(nothing))
        write_at(at, nothing, MIN(end - at, (int32_t)sizeof(nothing)));
}

static void collect_albums(void)
{
    struct album *album = &lent->album;
    struct sort_record songs;

    album->song_count = 0;
    while (go_on() && sort_next(&lent->sort, &songs)) {
        if (!belongs_to(album, &songs)) {
            finish_album(album);
            begin_album(album, &songs);
        }
        add_songs(album, &songs);
        progress = MIN(progress + 1, 700);
    }
    finish_album(album);
}

/* ---- the orders ---- */

static int32_t artist_key(const struct album *album)
{
    return album->artist_seek >= 0 ? album->artist_seek
                                   : SORTS_LAST + album->artist_seek;
}

static struct sort_record order_record(enum album_order order, int number,
                                       const struct album *album)
{
    bool is_loose = album->artist_seek == ANY_ARTIST;
    int32_t year = album->year ? album->year : SORTS_LAST;
    struct sort_record record = { .data = { [NUMBER] = number } };

    switch (order) {
    case BY_ALBUM:
        record.key[0] = is_loose ? SORTS_LAST : album->album_seek;
        record.key[1] = artist_key(album);
        record.data[LABEL] = is_loose ? 0 : mark_letter(album->title);
        break;
    case BY_YEAR:
        record.key[0] = year;
        record.key[1] = artist_key(album);
        record.data[LABEL] = album->year;
        break;
    default:
        record.key[0] = artist_key(album);
        record.key[1] = year;
        /* these two are the last, after every letter */
        record.data[LABEL] = is_loose || album->artist_seek == VARIOUS_ARTISTS
                                 ? 0 : mark_letter(album->artist);
        break;
    }
    record.key[2] = number;     /* the album list is in the albums' order */
    return record;
}

static void write_label(char *label, enum album_order order, int32_t value)
{
    if (value == 0)
        rb->strcpy(label, "?");
    else if (order == BY_YEAR)
        rb->snprintf(label, MARK_LABEL_SIZE, "%d", (int)value);
    else
        *rb->utf8encode(value, (unsigned char *)label) = '\0';
}

static void add_mark(enum album_order order, int position, int32_t label)
{
    struct album_mark mark = { .position = position };
    int count = header.mark_count[order];

    if (count == MAX_MARKS)
        return;                 /* the last one has all the rest */
    write_label(mark.label, order, label);
    write_at(marks_offset(header.count, order) + count * sizeof(mark), &mark,
             sizeof(mark));
    header.mark_count[order]++;
}

static void write_order(enum album_order order)
{
    struct sort_record record;
    int32_t label = -1;
    int position = 0;

    while (go_on() && sort_next(&lent->sort, &record)) {
        uint16_t number = record.data[NUMBER];

        write_at(order_offset(header.count, order) + position * sizeof(number),
                 &number, sizeof(number));
        if (record.data[LABEL] != label)
            add_mark(order, position, record.data[LABEL]);
        label = record.data[LABEL];
        position++;
    }
}

static void make_order(enum album_order order)
{
    struct album *album = &lent->album;

    sort_begin(&lent->sort, sort_memory, sort_size, SORT_FILE);
    for (int number = 0; number < header.count && go_on(); number++) {
        rb->lseek(file, album_offset(number), SEEK_SET);
        if (rb->read(file, album, sizeof(*album)) != sizeof(*album))
            write_failed = true;
        struct sort_record record = order_record(order, number, album);
        sort_add(&lent->sort, &record);
    }
    write_order(order);
    sort_end(&lent->sort);
    progress = 700 + 100 * (order + 1);
}

/* ---- */

static void write_whole_list(void)
{
    struct album_file_header none = { .magic = 0 };

    write_at(0, &none, sizeof(none));
    sort_begin(&lent->sort, sort_memory, sort_size, SORT_FILE);
    collect_songs();
    collect_albums();
    sort_end(&lent->sort);
    write_names();
    make_room_for_orders();
    for (int order = 0; order < ORDER_COUNT && go_on(); order++)
        make_order(order);
    if (!go_on())
        return;
    header.sum = album_header_sum(&header);
    write_at(0, &header, sizeof(header));
}

bool album_list_build(void *the_memory, size_t size, bool (*keep_going)(void))
{
    lent = the_memory;
    sort_memory = lent + 1;
    sort_size = size - sizeof(*lent);
    rb->memset(lent, 0, sizeof(*lent));
    may_go_on = keep_going;
    progress = 0;
    write_failed = false;
    header = (struct album_file_header){ .magic = ALBUM_FILE_MAGIC };

    if (!db_open())
        return false;
    header.stamp = db_stamp();
    file = rb->open(ALBUM_FILE, O_RDWR | O_CREAT | O_TRUNC, 0666);
    if (file >= 0) {
        write_whole_list();
        rb->close(file);
    }
    db_close();
    return file >= 0 && header.sum != 0 && !write_failed;
}

bool album_list_is_current(void)
{
    struct album_file_header found = { .magic = 0 };

    if (!db_open())
        return false;
    int list = rb->open(ALBUM_FILE, O_RDONLY);
    if (list >= 0) {
        rb->read(list, &found, sizeof(found));
        rb->close(list);
    }
    bool current = found.magic == ALBUM_FILE_MAGIC &&
                   found.sum == album_header_sum(&found) &&
                   found.stamp == db_stamp();
    db_close();
    return current;
}
