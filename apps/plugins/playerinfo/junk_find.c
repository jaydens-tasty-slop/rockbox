/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "junk_find.h"
#include "junk_list.h"
#include "lib/folder_walk.h"
#include "lib/ui/ui_texts.h"

/* The rest of the plugin buffer: paths from its start, items from its end */
static char *store;
static int store_size, paths_used, item_count;
static bool cut_short;

static int junk_folder_depth;   /* of the junk folder we are in; 0: none */

/* ---- what was found ---- */

struct junk_item *junk_item(int index)
{
    return (struct junk_item *)(store + store_size) - 1 - index;
}

int junk_item_count(void)
{
    return item_count;
}

const char *junk_path(const struct junk_item *item)
{
    return store + item->path;
}

bool junk_find_was_cut_short(void)
{
    return cut_short;
}

void junk_forget(void)
{
    item_count = paths_used = 0;
    cut_short = false;
}

struct junk_total junk_chosen_total(void)
{
    struct junk_total total = { 0, 0, 0 };

    for (int i = 0; i < item_count; i++) {
        const struct junk_item *item = junk_item(i);

        if (!item->chosen)
            continue;
        total.items++;
        total.files += item->files;
        total.bytes += item->bytes;
    }
    return total;
}

static bool add_item(bool is_folder, uint64_t bytes)
{
    int length = rb->strlen(shared_walk.path) + 1;
    int items_size = (item_count + 1) * sizeof(struct junk_item);

    if (paths_used + length + items_size > store_size) {
        cut_short = true;
        return false;
    }
    rb->memcpy(store + paths_used, shared_walk.path, length);
    *junk_item(item_count) = (struct junk_item){
        .bytes = bytes, .files = is_folder ? 0 : 1, .path = paths_used,
        .is_folder = is_folder, .chosen = true,
    };
    paths_used += length;
    item_count++;
    return true;
}

/* ---- looking ---- */

static bool prepare_store(void)
{
    const uintptr_t alignment = __alignof__(struct junk_item);
    size_t size;
    char *buffer = ui_plugin_memory(&size);

    if (!buffer)
        return false;
    /* the end is where an item can end */
    store = buffer;
    store_size = (((uintptr_t)buffer + size) & ~(alignment - 1)) -
                 (uintptr_t)buffer;
    return store_size > MAX_PATH + (int)sizeof(struct junk_item);
}

bool junk_find_start(void)
{
    junk_forget();
    junk_folder_depth = 0;
    return prepare_store() && walk_start(&shared_walk, "/");
}

const char *junk_find_place(void)
{
    return shared_walk.path;
}

void junk_find_stop(void)
{
    walk_stop(&shared_walk);
}

static bool found_file(void)
{
    if (junk_folder_depth) {
        struct junk_item *folder = junk_item(item_count - 1);
        folder->files++;
        folder->bytes += shared_walk.bytes;
        return true;
    }
    if (shared_walk.path_fits && junk_list_matches(shared_walk.name, false))
        return add_item(false, shared_walk.bytes);
    return true;
}

static bool entered_folder(void)
{
    if (junk_folder_depth || !junk_list_matches(shared_walk.name, true) ||
        rb->strcasecmp(shared_walk.path, ROCKBOX_DIR) == 0)
        return true;
    junk_folder_depth = shared_walk.depth;
    return add_item(true, 0);
}

bool junk_find_step(void)
{
    switch (walk_next(&shared_walk)) {
    case WALK_FILE:
        return found_file();
    case WALK_ENTER:
        return entered_folder();
    case WALK_LEAVE:
        if (shared_walk.depth == junk_folder_depth)
            junk_folder_depth = 0;
        return true;
    case WALK_DONE:
        return false;
    default:
        return true;
    }
}
