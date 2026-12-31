/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "picture_source.h"
#include "db_files.h"
#include "file_facts.h"
#include "lib/feature_wrappers.h"
#include "lib/ui/ui_path.h"

#ifndef HAVE_ALBUMART
#include "tag_picture.h"
bool search_albumart_files(const struct mp3entry *id3, const char *size_string,
                           char *buf, int buflen);
#endif

static struct mp3entry *song;
static char song_path[MAX_PATH];

/* ---- in the song's file ---- */

#ifdef HAVE_ALBUMART

static bool prefers_embedded(void)
{
    return rb->global_settings->album_art != AA_PREFER_IMAGE_FILE;
}

static bool read_song(void)
{
    return rb->get_metadata(song, -1, song_path);
}

static bool find_embedded(struct picture_source *source)
{
    if (!song->has_embedded_albumart ||
        (song->albumart.type & AA_CLEAR_FLAGS_MASK) != AA_TYPE_JPG)
        return false;
    source->offset = song->albumart.pos;
    source->size = song->albumart.size;
    source->flags = song->albumart.type & ~AA_CLEAR_FLAGS_MASK;
    return true;
}

#else

static bool prefers_embedded(void)
{
    return true;
}

#define NAME_SIZE 128
/* The names for the search beside the song come from the database */
static char album_name[NAME_SIZE], artist_name[NAME_SIZE];

static bool read_song(void)
{
    rb->memset(song, 0, sizeof(*song));
    rb->strlcpy(song->path, song_path, sizeof(song->path));
    song->album = album_name;
    song->artist = artist_name;
    return rb->file_exists(song_path);
}

static bool find_embedded(struct picture_source *source)
{
    source->flags = 0;
    return tag_picture_find(song_path, &source->offset, &source->size);
}

#endif

static bool use_embedded(struct picture_source *source)
{
    if (!find_embedded(source))
        return false;
    source->kind = PICTURE_JPEG;
    rb->strcpy(source->path, song_path);
    return true;
}

/* ---- beside it ---- */

static bool use_file(struct picture_source *source)
{
    if (!search_albumart_files(song, ":", source->path, sizeof(source->path)))
        return false;
    source->kind = path_ends_with(source->path, ".bmp") ? PICTURE_BMP
                                                        : PICTURE_JPEG;
    source->offset = source->size = source->flags = 0;
    return true;
}

/* ---- */

static bool find_for_song(struct picture_source *source)
{
    if (!read_song())
        return false;
    return prefers_embedded() ? use_embedded(source) || use_file(source)
                              : use_file(source) || use_embedded(source);
}

static bool find_song_path(const struct album *album, int number)
{
    struct index_entry entry;
    bool found;

    if (!db_open())
        return false;
    found = db_read_songs(&entry, number, 1) == 1 &&
            entry.tag_seek[tag_album] == album->album_seek &&
            db_read_text(tag_filename, entry.tag_seek[tag_filename],
                         song_path, sizeof(song_path));
#ifndef HAVE_ALBUMART
    db_read_text(tag_album, entry.tag_seek[tag_album], album_name,
                 sizeof(album_name));
    db_read_text(tag_virt_canonicalartist,
                 entry.tag_seek[tag_virt_canonicalartist], artist_name,
                 sizeof(artist_name));
#endif
    db_close();
    return found;
}

const char *picture_source_song(const struct album *album, bool last)
{
    /* songs of no album have no common picture */
    if (album->artist_seek == ANY_ARTIST ||
        !find_song_path(album, last ? album->last_song : album->first_song))
        return NULL;
    return song_path;
}

static uint32_t stamp_of(const struct picture_source *source)
{
    struct file_facts facts;

    if (source->kind == PICTURE_NONE || !file_facts(source->path, &facts))
        return 0;
    return rb->crc_32(source->path, rb->strlen(source->path),
                      rb->crc_32(&facts, sizeof(facts), source->offset));
}

bool picture_source_find(const struct album *album,
                         struct picture_source *source, void *work)
{
    song = work;
    source->kind = PICTURE_NONE;
    /* songs of no album have no common picture */
    if (album->artist_seek != ANY_ARTIST) {
        if (!find_song_path(album, album->first_song))
            return false;
        if (!find_for_song(source) && album->last_song != album->first_song &&
            find_song_path(album, album->last_song))
            find_for_song(source);
    }
    source->stamp = stamp_of(source);
    return true;
}
