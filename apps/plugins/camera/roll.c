/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "roll.h"

#define PARENT_FOLDER   "/DCIM"
#define FOLDER          PARENT_FOLDER "/Camera"
#define NAME_START      "CAM_"
#define FIRST_GOOD_YEAR 2025            /* before it, the clock isn't set */

static struct shot newest;

/* ---- names ---- */

/* Up to 9 digits at *text, which moves on behind them */
static uint32_t take_number(const char **text)
{
    uint32_t number = 0;

    for (int i = 0; i < 9 && **text >= '0' && **text <= '9'; i++)
        number = number * 10 + *(*text)++ - '0';
    return number;
}

void roll_path(const struct shot *shot, char *path)
{
    const char *ending = shot->is_video ? "avi" : "jpg";

    if (shot->date)
        rb->snprintf(path, MAX_PATH, FOLDER "/" NAME_START
                     "%04u_%08u_%06u.%s", (unsigned)shot->number,
                     (unsigned)shot->date, (unsigned)shot->time, ending);
    else
        rb->snprintf(path, MAX_PATH, FOLDER "/" NAME_START "%04u.%s",
                     (unsigned)shot->number, ending);
}

/* false: the file isn't one of ours. The name made from what was read has to
 * be the same, or the file couldn't be opened again. */
static bool read_name(const char *name, struct shot *shot)
{
    const char *rest = name + sizeof(NAME_START) - 1;
    char path[MAX_PATH];

    if (rb->strncmp(name, NAME_START, sizeof(NAME_START) - 1))
        return false;
    memset(shot, 0, sizeof(*shot));
    shot->number = take_number(&rest);
    if (*rest == '_') {
        rest++;
        shot->date = take_number(&rest);
        if (*rest++ != '_')
            return false;
        shot->time = take_number(&rest);
    }
    shot->is_video = rb->strcasecmp(rest, ".avi") == 0;
    roll_path(shot, path);
    return shot->number &&
           rb->strcasecmp(path + sizeof(FOLDER "/") - 1, name) == 0;
}

const struct tm *roll_time_now(void)
{
#if CONFIG_RTC
    static struct tm now;

    now = *rb->get_time();
    if (now.tm_year + 1900 >= FIRST_GOOD_YEAR)
        return &now;
#endif
    return NULL;
}

bool roll_new_shot(struct shot *shot, bool is_video, char *path)
{
    const struct tm *now = roll_time_now();

    memset(shot, 0, sizeof(*shot));
    shot->number = newest.number + 1;
    shot->is_video = is_video;
    if (now) {
        shot->date = (now->tm_year + 1900) * 10000 +
                     (now->tm_mon + 1) * 100 + now->tm_mday;
        shot->time = now->tm_hour * 10000 + now->tm_min * 100 + now->tm_sec;
    }
    if (!rb->dir_exists(FOLDER)) {
        rb->mkdir(PARENT_FOLDER);
        rb->mkdir(FOLDER);
    }
    roll_path(shot, path);
    return rb->dir_exists(FOLDER) && !rb->file_exists(path);
}

/* ---- the folder ---- */

/* Calls visit() for each of ours, in no order */
static void walk_folder(void (*visit)(const struct shot *shot, void *context),
                        void *context)
{
    DIR *folder = rb->opendir(FOLDER);
    struct dirent *entry;
    struct shot shot;

    if (!folder)
        return;
    while ((entry = rb->readdir(folder)))
        if (read_name(entry->d_name, &shot))
            visit(&shot, context);
    rb->closedir(folder);
}

static void keep_newest(const struct shot *shot, void *context)
{
    (void)context;
    if (shot->number > newest.number)
        newest = *shot;
}

void roll_init(void)
{
    newest.number = 0;
    walk_folder(keep_newest, NULL);
}

struct shot roll_newest(void)
{
    return newest;
}

void roll_add(const struct shot *shot)
{
    newest = *shot;
}

bool roll_delete(const struct shot *shot)
{
    char path[MAX_PATH];

    roll_path(shot, path);
    if (rb->remove(path) < 0)
        return false;
    if (shot->number == newest.number)
        roll_init();
    return true;
}

/* ---- the list ---- */

struct list { struct shot *shots; int count, most; };

/* The files mostly come in the order they were made in, so a new one goes
 * in near the start */
static void insert(const struct shot *shot, void *context)
{
    struct list *list = context;
    int place = 0;

    while (place < list->count && list->shots[place].number > shot->number)
        place++;
    if (place == list->most)
        return;
    list->count = MIN(list->count + 1, list->most);
    memmove(list->shots + place + 1, list->shots + place,
            (list->count - 1 - place) * sizeof(*shot));
    list->shots[place] = *shot;
}

int roll_list(struct shot *shots, int most)
{
    struct list list = { shots, 0, most };

    walk_folder(insert, &list);
    return list.count;
}
