/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "finder.h"
#include "options.h"
#include "lib/ui/ui_path.h"

const char *const file_endings[FILE_TYPES] = {
    [FILE_LRC] = ".lrc", [FILE_LRC8] = ".lrc8", [FILE_SNC] = ".snc",
    [FILE_TXT] = ".txt",
};

static struct finder {
    char folder[MAX_PATH];      /* the song's, then each above it: "" is / */
    char names[2][MAX_PATH / 2];        /* the file's and the title, or "" */
    bool below_lyrics_folder;           /* the second round */
    bool in_subfolder;                  /* `folder`/Lyrics comes next */
    bool is_done;
    char file[MAX_PATH];
} *finder;

enum file_type file_type_of(const char *path)
{
    const char *ending = rb->strrchr(path, '.');
    int type = 0;

    while (type < FILE_TYPES &&
           (!ending || rb->strcasecmp(ending, file_endings[type])))
        type++;
    return type;
}

/* ---- */

/* The setting is a path; anything else turns it off */
static bool has_lyrics_folder(void)
{
    return options.folder[0] == '/' && options.folder[1];
}

static void start_round(const char *song_path)
{
    rb->strlcpy(finder->folder, song_path, sizeof(finder->folder));
    char *slash = rb->strrchr(finder->folder, '/');
    if (slash)
        *slash = '\0';
    finder->in_subfolder = false;
}

void finder_start(void *memory, const char *song_path, const char *song_title)
{
    const char *slash = rb->strrchr(song_path, '/');

    _Static_assert(sizeof(*finder) <= FINDER_MEMORY, "finder's memory");
    finder = memory;
    rb->memset(finder, 0, sizeof(*finder));
    finder->is_done = !slash;
    if (!slash)
        return;
    path_title(finder->names[0], sizeof(finder->names[0]), song_path);
    rb->strlcpy(finder->names[1], song_title, sizeof(finder->names[1]));
    rb->fix_path_part(finder->names[1], 0, sizeof(finder->names[1]) - 1);
    if (!rb->strcmp(finder->names[0], finder->names[1]))
        finder->names[1][0] = '\0';
    /* the second round needs the song's folder again */
    rb->strlcpy(finder->file, song_path, sizeof(finder->file));
    start_round(song_path);
}

/* Where to look now, without a / at its end. false: too long a path. */
static bool present_folder(char *path, int size)
{
    const char *before = finder->below_lyrics_folder ? options.folder : "";
    const char *after = finder->in_subfolder ? options.folder : "";

    return rb->snprintf(path, size, "%s%s%s", before, finder->folder,
                        after) < size;
}

static bool look_in(const char *folder)
{
    char path[MAX_PATH];

    if (folder[0] && !rb->dir_exists(folder))
        return false;
    for (int i = 0; i < 2 * FILE_TYPES; i++) {
        const char *name = finder->names[i % 2];
        if (!name[0] ||
            rb->snprintf(path, sizeof(path), "%s/%s%s", folder, name,
                         file_endings[i / 2]) >= (int)sizeof(path))
            continue;
        if (rb->file_exists(path)) {
            rb->strcpy(finder->file, path);
            return true;
        }
    }
    return false;
}

/* The next folder to look in: the subfolder, then the one above, then the
 * second round */
static void move_on(void)
{
    char *slash = rb->strrchr(finder->folder, '/');

    if (!finder->in_subfolder && !finder->below_lyrics_folder &&
        has_lyrics_folder()) {
        finder->in_subfolder = true;
        return;
    }
    finder->in_subfolder = false;
    if (slash)
        *slash = '\0';
    else if (!finder->below_lyrics_folder && has_lyrics_folder() &&
             rb->dir_exists(options.folder)) {
        finder->below_lyrics_folder = true;
        start_round(finder->file);
    } else
        finder->is_done = true;
}

enum finding finder_step(void)
{
    char folder[MAX_PATH];

    if (finder->is_done)
        return FINDING_NOTHING;
    if (present_folder(folder, sizeof(folder)) && look_in(folder)) {
        finder->is_done = true;
        return FINDING_FOUND;
    }
    move_on();
    return finder->is_done ? FINDING_NOTHING : FINDING_ON;
}

const char *finder_file(void)
{
    return finder->file;
}
