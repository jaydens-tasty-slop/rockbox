/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "ui_saved.h"

#define TRIES 2

static struct ui_file_print print_of(const struct ui_saved *saved)
{
    struct ui_file_print print = UI_FILE_EMPTY;

    for (unsigned i = 0; i < ARRAYLEN(saved->parts); i++)
        ui_file_add(&print, saved->parts[i].data, saved->parts[i].size);
    return print;
}

static bool read_parts(const struct ui_saved *saved)
{
    int file = rb->open(saved->path, O_RDONLY);
    bool is_read = file >= 0;

    for (unsigned i = 0; i < ARRAYLEN(saved->parts); i++)
        is_read = is_read &&
                  rb->read(file, saved->parts[i].data, saved->parts[i].size) ==
                  (ssize_t)saved->parts[i].size;
    if (file >= 0)
        rb->close(file);
    return is_read;
}

/* Read twice, as the core can read something else and say nothing */
static enum ui_file_state read_file(struct ui_saved *saved)
{
    struct ui_file_print found;
    enum ui_file_state state = ui_file_check(saved->path, &found);

    if (state != UI_FILE_READ)
        return state;
    if (found.size != print_of(saved).size)
        return UI_FILE_MISSING;
    if (!read_parts(saved) || !ui_file_is_same(print_of(saved), found))
        return UI_FILE_FAILS;
    saved->on_card = found;
    return UI_FILE_READ;
}

static bool load(struct ui_saved *saved, bool (*recover)(const char *path))
{
    enum ui_file_state state = UI_FILE_FAILS;

    saved->on_card = UI_FILE_EMPTY;
    for (int i = 0; i < TRIES && state == UI_FILE_FAILS; i++)
        if (!recover || recover(saved->path))
            state = read_file(saved);
    saved->is_unread = state == UI_FILE_FAILS;
    return state == UI_FILE_READ;
}

bool ui_saved_load(struct ui_saved *saved)
{
    return load(saved, ui_file_recover);
}

bool ui_saved_load_settings(struct ui_saved *saved)
{
    return load(saved, NULL);
}

enum ui_file_result ui_saved_store(struct ui_saved *saved)
{
    struct ui_file_print wanted = print_of(saved);
    enum ui_file_result result;

    if (saved->is_unread)
        return UI_FILE_NOT_SAVED;
    if (ui_file_is_same(wanted, saved->on_card))
        return UI_FILE_SAVED;
    if (!ui_file_recover(saved->path) || !ui_file_begin(saved->path))
        return UI_FILE_NOT_SAVED;
    for (unsigned i = 0; i < ARRAYLEN(saved->parts); i++)
        ui_file_write(saved->parts[i].data, saved->parts[i].size);
    result = ui_file_finish(true);
    if (result == UI_FILE_SAVED)
        saved->on_card = wanted;
    return result;
}

/* Over the old one, which mostly is one sector and has the same size */
void ui_saved_store_settings(struct ui_saved *saved)
{
    struct ui_file_print wanted = print_of(saved);
    bool is_written = true;
    int file;

    if (saved->is_unread || ui_file_is_same(wanted, saved->on_card))
        return;
    file = rb->open(saved->path, O_WRONLY | O_CREAT, 0666);
    if (file < 0)
        return;
    for (unsigned i = 0; i < ARRAYLEN(saved->parts); i++)
        is_written = is_written &&
                     rb->write(file, saved->parts[i].data,
                               saved->parts[i].size) ==
                     (ssize_t)saved->parts[i].size;
    if (rb->ffilesize(file) > (off_t)wanted.size)
        rb->ftruncate(file, wanted.size);
    if (rb->close(file) == 0 && is_written)
        saved->on_card = wanted;
}

void ui_saved_is_unchanged(struct ui_saved *saved)
{
    saved->on_card = print_of(saved);
}

void ui_saved_take_over(const char *path, const char *ending)
{
    char copy[MAX_PATH];

    if (rb->snprintf(copy, sizeof(copy), "%s%s", path, ending) >=
        (int)sizeof(copy) || !rb->file_exists(copy))
        return;
    if (rb->file_exists(path))
        rb->remove(copy);
    else if (ui_file_is_missing(path) && !ui_file_is_half_saved(path))
        rb->rename(copy, path);
}
