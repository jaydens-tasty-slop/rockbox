/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card.h"
#include "document.h"
#include "lib/ui/ui_utf8.h"

char card_buffer[512];

bool card_can_write(const char *path)
{
    return rb->strlen(path) + sizeof(UI_FILE_UNFINISHED) <= MAX_PATH;
}

/* ---- names ---- */

bool card_free_path(char path[MAX_PATH], const char *folder, const char *name)
{
    const int most_tries = 999;
    const char *dot = rb->strrchr(name, '.');
    int stem = dot ? dot - name : (int)rb->strlen(name);
    const char *ending = dot ? dot : "";
    int length = rb->snprintf(path, MAX_PATH, "%s/%s", folder, name);

    for (int i = 2; i <= most_tries && length < MAX_PATH; i++) {
        if (ui_file_is_missing(path) && card_can_write(path))
            return true;
        length = rb->snprintf(path, MAX_PATH, "%s/%.*s %d%s", folder, stem,
                              name, i, ending);
    }
    return false;
}

static bool is_allowed_in_name(char c)
{
    return (unsigned char)c >= ' ' && !rb->strchr("\\/:*?\"<>|", c);
}

void card_name_from_title(char *name, int size, const char *title)
{
    int length = 0;

    while (*title == ' ' || *title == '.')
        title++;
    for (; *title && length < size - 1; title++)
        if (is_allowed_in_name(*title))
            name[length++] = *title;
    /* a character that was cut in two goes, and so do dots at the end */
    if (*title)
        while (length > 0 && ui_utf8_is_inside(title))
            title--, length--;
    while (length > 0 && (name[length - 1] == ' ' || name[length - 1] == '.'))
        length--;
    name[length] = '\0';
}

/* To a new file. NOT_SAVED: nothing is there, as before */
static enum ui_file_result copy_file(const char *path, const char *target)
{
    int file = rb->open(path, O_RDONLY), length = -1;

    if (file < 0)
        return UI_FILE_NOT_SAVED;
    if (rb->ffilesize(file) > MOST_TEXT || !ui_file_begin(target)) {
        rb->close(file);
        return UI_FILE_NOT_SAVED;
    }
    while ((length = rb->read(file, card_buffer, sizeof(card_buffer))) > 0 &&
           ui_file_write(card_buffer, length))
        ;
    rb->close(file);
    return ui_file_finish(length == 0);
}

/* rename() changes two folders, and a cut in between can leave the file in
 * neither. So the new folder gets a file of its own first: after a cut the
 * note is there once or twice, and always whole. */
static bool move_file(const char *path, const char *target)
{
    switch (copy_file(path, target)) {
    case UI_FILE_SAVED:
        /* remove() can fail after the name is gone */
        if (rb->remove(path) >= 0 || ui_file_is_missing(path))
            return true;
        if (rb->file_exists(path))
            rb->remove(target);
        return false;
    case UI_FILE_NOT_SAVED:             /* no room, or it is long */
        return rb->rename(path, target) >= 0;
    default:
        return false;
    }
}

bool card_move_to(char path[MAX_PATH], const char *folder)
{
    char target[MAX_PATH];
    const char *slash = rb->strrchr(path, '/');

    /* a copy that waits would no longer find it */
    if (!ui_file_recover(path))
        return false;
    if (!rb->dir_exists(folder))
        rb->mkdir(folder);
    if (!slash || !card_free_path(target, folder, slash + 1) ||
        !move_file(path, target))
        return false;
    rb->strlcpy(path, target, MAX_PATH);
    return true;
}
