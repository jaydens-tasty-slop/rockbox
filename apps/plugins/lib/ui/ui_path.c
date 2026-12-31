/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_path.h"
#include "ui_utf8.h"

const char *path_name(const char *path)
{
    const char *slash = rb->strrchr(path, '/');

    return slash ? slash + 1 : path;
}

char *path_title(char *title, size_t size, const char *path)
{
    char *dot;

    ui_utf8_copy(title, path_name(path), size);
    dot = rb->strrchr(title, '.');
    if (dot && dot != title)
        *dot = '\0';
    return title;
}

bool path_ends_with(const char *path, const char *ending)
{
    const char *dot = rb->strrchr(path, '.');

    return dot && rb->strcasecmp(dot, ending) == 0;
}
