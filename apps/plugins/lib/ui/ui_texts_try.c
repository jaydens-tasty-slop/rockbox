/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Only in the simulator: does every language's text fit? With an empty file
 * /tryall on the card, each screen is drawn once more in each language that has
 * a .apps file there, and last in English. The log has "app: try espanol cut
 * ..." for a text without room. So one walk through an app's screens checks all
 * languages. */
#include "ui_internal.h"
#include "ui_texts_file.h"
#include "ui_texts_try.h"
#include "lang.h"

#define SWITCH_FILE     "/tryall"
#define LONGEST_NAME    40
#define MOST_LANGUAGES  60
#define PAUSE           (HZ * 2 / 5)    /* after a key, and between two tries */

static char names[MOST_LANGUAGES][LONGEST_NAME];
static int count = -1;                  /* not looked for yet */
static const char *trying;              /* its name, or NULL */

/* ---- Rockbox's own texts, from a .lng file ---- */

#define LNG_HEADER 10                   /* one part's: the core's comes first */

static unsigned char rockbox_file[128 * 1024];
static const char *rockbox_texts[LANG_LAST_INDEX_IN_ARRAY];

static void open_rockbox_texts(void)
{
    char path[MAX_PATH];
    const unsigned char *header = rockbox_file;

    rb->memset(rockbox_texts, 0, sizeof(rockbox_texts));
    rb->snprintf(path, sizeof(path), LANG_DIR "/%s.lng", trying);
    int file = rb->open(path, O_RDONLY);
    if (file < 0)
        return;
    int size = rb->read(file, rockbox_file, sizeof(rockbox_file) - 1);
    rb->close(file);
    if (size < LNG_HEADER)
        return;

    rockbox_file[size] = '\0';
    const unsigned char *entry = rockbox_file + (header[8] << 8 | header[9]);
    const unsigned char *end = MIN(entry + (header[6] << 8 | header[7]),
                                   rockbox_file + size);
    while (end - entry > 3) {
        int id = entry[0] << 8 | entry[1];
        const char *text = (const char *)entry + 2;

        if (id < LANG_LAST_INDEX_IN_ARRAY)
            rockbox_texts[id] = text;
        entry += 2 + rb->strlen(text) + 1;
    }
}

const char *ui_try_rockbox_text(int id)
{
    return trying ? rockbox_texts[id] : NULL;
}

/* ---- the languages ---- */

static void find_languages(void)
{
    struct dirent *entry;

    count = 0;
    if (!rb->file_exists(SWITCH_FILE))
        return;
    DIR *folder = rb->opendir(LANG_DIR);
    while (folder && (entry = rb->readdir(folder)) != NULL) {
        char *dot = rb->strrchr(entry->d_name, '.');

        if (!dot || rb->strcmp(dot, ".apps") || count == MOST_LANGUAGES)
            continue;
        *dot = '\0';
        rb->strlcpy(names[count++], entry->d_name, LONGEST_NAME);
    }
    if (folder)
        rb->closedir(folder);
    ui_log("try: %d languages", count);
}

static void open_language(const char *name)
{
    static uint32_t memory[64 * 1024 / sizeof(uint32_t)];
    char path[MAX_PATH];

    trying = name;
    open_rockbox_texts();
    rb->snprintf(path, sizeof(path), LANG_DIR "/%s.apps", name);
    int file = rb->open(path, O_RDONLY);
    ui_texts_borrow(file, (struct ui_texts_memory){ (char *)memory,
                                                    sizeof(memory) });
    rb->close(file);
}

const char *ui_trying(void)
{
    return trying;
}

static bool wanted;                     /* the screen may be another */
static long next_time;

void ui_try_later(void)
{
    wanted = true;
    next_time = *rb->current_tick + PAUSE;
}

int ui_try_wait(void)
{
    return wanted ? MAX(next_time - *rb->current_tick, 0) : -1;
}

void ui_try_languages(void)
{
    if (count < 0)
        find_languages();
    if (!wanted || TIME_BEFORE(*rb->current_tick, next_time))
        return;
    wanted = false;
    if (count == 0)
        return;

    for (int i = 0; i < count; i++) {
        open_language(names[i]);
        ui_redraw();
        ui_draw_now();
    }
    ui_texts_give_back();
    trying = "english";
    rb->memset(rockbox_texts, 0, sizeof(rockbox_texts));
    ui_redraw();
    ui_draw_now();
    trying = NULL;
}
