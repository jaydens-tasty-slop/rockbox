/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "folder_count.h"
#include "paths.h"

static struct folder_count *count;      /* NULL: none runs */
static uint64_t inner_bytes;            /* the folder in it that we are in */

bool folder_count_start(struct folder_count *the_count, const char *path)
{
    folder_count_stop();
    rb->memset(the_count, 0, sizeof(*the_count));
    if (!walk_start(&shared_walk, path))
        return false;
    count = the_count;
    return true;
}

void folder_count_stop(void)
{
    if (count)
        walk_stop(&shared_walk);
    count = NULL;
}

static void count_file(void)
{
    enum file_kind kind = kind_of_file(shared_walk.name);

    count->files++;
    count->bytes += shared_walk.bytes;
    count->kinds[kind]++;
    if (shared_walk.depth == 0)
        largest_add(&count->largest, shared_walk.name, kind,
                    shared_walk.bytes);
    else
        inner_bytes += shared_walk.bytes;
}

bool folder_count_is_running(void)
{
    return count != NULL;
}

static void finish(void)
{
    count->not_counted = shared_walk.unreadable + shared_walk.too_long;
    count->complete = true;
    folder_count_stop();
}

bool folder_count_step(void)
{
    if (!count)
        return false;
    switch (walk_next(&shared_walk)) {
    case WALK_FILE:
        count_file();
        break;
    case WALK_ENTER:
        count->folders++;
        if (shared_walk.depth == 1)
            inner_bytes = 0;
        break;
    case WALK_LEAVE:
        if (shared_walk.depth == 1)
            largest_add(&count->largest, shared_walk.name, KIND_FOLDER,
                        inner_bytes);
        break;
    case WALK_DONE:
        finish();
        return false;
    default:
        break;
    }
    return true;
}
