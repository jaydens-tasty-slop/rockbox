/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "cover.h"
#include "paths.h"
#include "song.h"
#include "lib/ui/ui_format.h"
#include "plugintexts/filetools.h"

static const fb_data *pixels;           /* in the plugin buffer */
static int width, height;               /* 0: there is none */
/* What cover_describe() tells */
static enum { NO_PICTURE, IN_THE_SONG, IN_THE_FOLDER, CAN_NOT_TELL } where;
static unsigned song_picture_type;      /* of one in the song's file... */
static uint32_t song_picture_size;      /* ...and its bytes */
static char description[MAX_PATH];      /* the folder's file, or the text */

void cover_forget(void)
{
    width = height = 0;
    where = NO_PICTURE;
}

#ifdef HAVE_ALBUMART
static const char *describe_picture_in_song(void)
{
    static const char *const formats[] = {
        [AA_TYPE_BMP] = "BMP", [AA_TYPE_PNG] = "PNG", [AA_TYPE_JPG] = "JPEG",
    };
    unsigned type = song_picture_type;
    const char *format = type < ARRAYLEN(formats) && formats[type]
                         ? formats[type] : ui_tr(FILES_UNKNOWN_PICTURE);
    char size[24];

    ui_format(description, sizeof(description), ui_tr(FILES_IN_THE_FILE),
              format,
              ui_format_bytes(size, sizeof(size), song_picture_size));
    return description;
}
#endif

const char *cover_describe(void)
{
    switch (where) {
    case NO_PICTURE:
        return ui_tr(FILES_NONE);
#ifdef HAVE_ALBUMART
    case IN_THE_SONG:
        return describe_picture_in_song();
#endif
    case IN_THE_FOLDER:
        return description;
    default:
        return "";
    }
}

bool cover_draw(struct rect r)
{
    if (width == 0)
        return false;
    ui_image(rect_centered(r, width, height), pixels, width);
    return true;
}

#ifdef HAVE_ALBUMART

/* The decoder works in the rest of the plugin buffer and leaves the picture
 * at its start. A small player may not have enough of it, and then there is
 * none. */
static struct bitmap work;
static int work_size;

static void prepare(int side)
{
    size_t size;

    work = (struct bitmap){ .width = side, .height = side,
                            .data = ui_plugin_memory(&size) };
    work_size = work.data ? size : 0;
}

#define COVER_FORMAT (FORMAT_NATIVE | FORMAT_RESIZE | FORMAT_KEEP_ASPECT)

static void keep(int result)
{
    if (result <= 0)
        return;
    width = work.width;
    height = work.height;
    pixels = (const fb_data *)work.data;
}

static void load_from_song(void)
{
    unsigned type = song.albumart.type & AA_CLEAR_FLAGS_MASK;

    where = IN_THE_SONG;
    song_picture_type = type;
    song_picture_size = song.albumart.size;
    if (type != AA_TYPE_JPG)
        return;                         /* the core can't show these either */

    int file = rb->open(song.path, O_RDONLY);
    if (file < 0)
        return;
    rb->lseek(file, song.albumart.pos, SEEK_SET);
    keep(rb->clip_jpeg_fd(file, song.albumart.type & ~AA_CLEAR_FLAGS_MASK,
                          song.albumart.size, &work, work_size, COVER_FORMAT,
                          NULL));
    rb->close(file);
}

static void load_from_folder(void)
{
    static char path[MAX_PATH];

    if (!rb->search_albumart_files(&song, "", path, sizeof(path)))
        return;
    where = IN_THE_FOLDER;
    rb->strlcpy(description, path_name(path), sizeof(description));
    keep(path_ends_with(path, ".bmp")
         ? rb->read_bmp_file(path, &work, work_size, COVER_FORMAT, NULL)
         : rb->read_jpeg_file(path, &work, work_size, COVER_FORMAT, NULL));
}

void cover_load(int side)
{
    cover_forget();
    prepare(side);
    if (song.has_embedded_albumart)
        load_from_song();
    else
        load_from_folder();
}

#else

void cover_load(int side)
{
    (void)side;
    cover_forget();
    where = CAN_NOT_TELL;       /* the core doesn't look for pictures */
}

#endif
