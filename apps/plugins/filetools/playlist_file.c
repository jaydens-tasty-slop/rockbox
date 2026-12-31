/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "playlist_file.h"

struct playlist_file shared_playlist;

#define TITLE_MARK "#EXTINF:"

/* A line of at most MAX_PATH bytes, and what the codepage makes of it */
static char line[MAX_PATH + 1];
static char decoded[3 * MAX_PATH + 4];

bool playlist_file_open(struct playlist_file *playlist, const char *path)
{
    path_folder(playlist->folder, path);
    playlist->path[0] = playlist->title[0] = '\0';
    playlist->line_was_cut = false;
    playlist->is_utf8 = path_ends_with(path, ".m3u8");
    playlist->position = 0;
    playlist->file = rb->open_utf8(path, O_RDONLY);
    if (playlist->file < 0)
        return false;
    playlist->size = rb->ffilesize(playlist->file);
    /* it starts behind the mark that says it is UTF-8 */
    if (rb->lseek(playlist->file, 0, SEEK_CUR) > 0)
        playlist->is_utf8 = true;
    return true;
}

void playlist_file_close(struct playlist_file *playlist)
{
    if (playlist->file >= 0)
        rb->close(playlist->file);
    playlist->file = -1;
}

static void trim_end(char *text)
{
    int length = rb->strlen(text);

    while (length > 0 && (unsigned char)text[length - 1] <= ' ')
        length--;
    text[length] = '\0';
}

/* The line as UTF-8 */
static const char *line_text(const struct playlist_file *playlist)
{
    if (playlist->is_utf8)
        return line;
    *rb->iso_decode((unsigned char *)line, (unsigned char *)decoded, -1,
                    rb->strlen(line)) = '\0';
    return decoded;
}

/* "#EXTINF:215,Artist - Title" */
static void read_title(struct playlist_file *playlist)
{
    if (rb->strncmp(line, TITLE_MARK, sizeof(TITLE_MARK) - 1) != 0)
        return;

    const char *text = line_text(playlist);
    const char *comma = rb->strchr(text, ',');
    rb->strlcpy(playlist->title, comma ? comma + 1 : "",
                sizeof(playlist->title));
}

/* false: the end. A line too long for a path is empty, with all of its rest. */
static bool next_line(struct playlist_file *playlist)
{
    bool is_rest = playlist->line_was_cut;

    if (rb->read_line(playlist->file, line, sizeof(line)) <= 0)
        return false;
    playlist->position = rb->lseek(playlist->file, 0, SEEK_CUR);
    playlist->line_was_cut = rb->strlen(line) == sizeof(line) - 1;
    if (is_rest || (playlist->line_was_cut && line[0] != '#'))
        line[0] = '\0';
    trim_end(line);
    return true;
}

enum playlist_found playlist_file_next(struct playlist_file *playlist)
{
    if (playlist->path[0])              /* the title was of the last song */
        playlist->title[0] = '\0';
    playlist->path[0] = '\0';
    if (!next_line(playlist))
        return PLAYLIST_DONE;
    if (line[0] == '#')
        read_title(playlist);
    else if (line[0] && path_resolve(playlist->path, playlist->folder,
                                     line_text(playlist)))
        return PLAYLIST_SONG;
    playlist->path[0] = '\0';
    return PLAYLIST_NOTHING;
}
