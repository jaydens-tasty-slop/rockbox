/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "paths.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/filetools.h"

void path_folder(char *folder, const char *path)
{
    const char *slash = rb->strrchr(path, '/');
    int length = slash ? slash - path : 0;

    rb->memmove(folder, path, length);
    if (length == 0)
        folder[length++] = '/';
    folder[length] = '\0';
}

/* ---- written paths ---- */

static bool is_slash(char c)
{
    return c == '/' || c == '\\';
}

static int part_length(const char *written)
{
    int length = 0;

    while (written[length] && !is_slash(written[length]))
        length++;
    return length;
}

/* Take one part, `length` bytes long, on from `path` */
static bool add_part(char *path, const char *part, int length)
{
    char name[MAX_PATH];

    if (length == 0 || (length == 1 && part[0] == '.'))
        return true;
    if (length == 2 && part[0] == '.' && part[1] == '.') {
        path_folder(path, path);
        return true;
    }
    if (length >= MAX_PATH)
        return false;
    rb->memcpy(name, part, length);
    name[length] = '\0';
    return path_add(path, name);
}

static const char *skip_drive(const char *written)
{
    bool has_drive = written[0] && written[1] == ':' && is_slash(written[2]);

    return has_drive ? written + 2 : written;
}

bool path_resolve(char *path, const char *folder, const char *written)
{
    written = skip_drive(written);
    if (!*written)
        return false;
    rb->strlcpy(path, is_slash(*written) ? "/" : folder, MAX_PATH);
    while (*written) {
        int length = part_length(written);

        if (!add_part(path, written, length))
            return false;
        written += length;
        if (*written)
            written++;
    }
    return true;
}

/* ---- for people and for lists ---- */

const char *path_below(const char *path, const char *folder)
{
    int length = rb->strlen(folder);

    if (length > 0 && folder[length - 1] == '/')
        length--;
    if (rb->strncmp(path, folder, length) != 0 || path[length] != '/')
        return NULL;
    return path + length + 1;
}

const char *path_folder_name(char *text, const char *path)
{
    path_folder(text, path);
    return text[1] ? text + 1 : ui_tr(FILES_THE_CARD);
}
