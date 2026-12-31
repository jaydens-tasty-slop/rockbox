/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "file_kind.h"
#include "lang.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/filetools.h"

#define LONGEST_EXTENSION 8

/* The player's own table knows music and playlists; these it has no kind
 * for. */
static const struct { char extension[LONGEST_EXTENSION]; enum file_kind kind; }
extensions[] = {
    { "jpg", KIND_PICTURE }, { "jpeg", KIND_PICTURE }, { "jpe", KIND_PICTURE },
    { "png", KIND_PICTURE }, { "bmp", KIND_PICTURE },  { "gif", KIND_PICTURE },
    { "ppm", KIND_PICTURE }, { "webp", KIND_PICTURE },
    { "txt", KIND_TEXT },    { "md", KIND_TEXT },      { "nfo", KIND_TEXT },
    { "log", KIND_TEXT },    { "lrc", KIND_TEXT },     { "cue", KIND_TEXT },
    { "ini", KIND_TEXT },    { "csv", KIND_TEXT },     { "htm", KIND_TEXT },
    { "html", KIND_TEXT },   { "ics", KIND_TEXT },     { "cfg", KIND_TEXT },
    { "mpg", KIND_VIDEO },   { "mpeg", KIND_VIDEO },   { "avi", KIND_VIDEO },
    { "mkv", KIND_VIDEO },   { "mov", KIND_VIDEO },    { "m4v", KIND_VIDEO },
    { "webm", KIND_VIDEO },  { "m2v", KIND_VIDEO },
    { "md5", KIND_CHECKSUMS }, { "md5sum", KIND_CHECKSUMS },
};


static const char *extension_of(const char *name)
{
    const char *dot = rb->strrchr(name, '.');

    return dot && dot > name ? dot + 1 : "";
}

enum file_kind kind_of_file(const char *name)
{
    const char *extension = extension_of(name);

    /* what a Mac leaves beside a file has the file's extension */
    if (name[0] == '.')
        return KIND_OTHER;
    for (unsigned i = 0; i < ARRAYLEN(extensions); i++)
        if (rb->strcasecmp(extension, extensions[i].extension) == 0)
            return extensions[i].kind;
    switch (rb->filetype_get_attr(name) & FILE_ATTR_MASK) {
    case FILE_ATTR_AUDIO:
        return KIND_MUSIC;
    case FILE_ATTR_M3U:
        return KIND_PLAYLIST;
    default:
        return KIND_OTHER;
    }
}

const char *kind_name(const char *name)
{
    static const ui_text_id names[KIND_COUNT] = {
        [KIND_FOLDER] = FILES_FOLDER, [KIND_MUSIC] = FILES_MUSIC,
        [KIND_PLAYLIST] = LANG_PLAYLIST, [KIND_PICTURE] = FILES_PICTURE,
        [KIND_TEXT] = FILES_KIND_TEXT, [KIND_VIDEO] = FILES_VIDEO,
        [KIND_CHECKSUMS] = FILES_CHECKSUMS, [KIND_OTHER] = FILES_KIND_FILE,
    };

    return ui_tr(names[kind_of_file(name)]);
}

char *kind_describe(char *text, size_t size, const char *name)
{
    const char *extension = extension_of(name);
    const char *kind = kind_name(name);

    if (*extension && rb->strlen(extension) < LONGEST_EXTENSION)
        ui_format(text, size, ui_tr(FILES_KIND_AND_EXTENSION), kind,
                  extension);
    else
        rb->strlcpy(text, kind, size);
    return text;
}
