/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "plugin.h"
#include "mp_saved.h"
#include "lib/ui/ui_saved.h"

static struct ui_saved file;

static const char *path_of(const char *game)
{
    static char path[64];               /* a game's id is short */

    rb->snprintf(path, sizeof(path), PLUGIN_DATA_DIR "/%s.match", game);
    return path;
}

static void use_file(const char *game, const struct mp_saved_match *match,
                     const void *data, int size)
{
    file.path = path_of(game);
    file.parts[0].data = (void *)match;
    file.parts[0].size = sizeof(*match);
    file.parts[1].data = (void *)data;
    file.parts[1].size = size;
}

bool mp_saved_is_unread(void)
{
    return file.is_unread;
}

bool mp_saved_exists(const char *game)
{
    const char *path = path_of(game);

    return !ui_file_recover(path) || !ui_file_is_missing(path);
}

void mp_saved_forget(const char *game)
{
    if (!file.is_unread && mp_saved_exists(game))
        rb->remove(path_of(game));
    file.on_card = UI_FILE_EMPTY;
}

bool mp_saved_write(const char *game, const struct mp_saved_match *match,
                    const void *data, int size)
{
    use_file(game, match, data, size);
    return ui_saved_store(&file) == UI_FILE_SAVED;
}

bool mp_saved_read(const char *game, struct mp_saved_match *match, void *data,
                   int size)
{
    use_file(game, match, data, size);
    return ui_saved_load(&file);
}
