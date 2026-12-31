/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The largest folders in a folder. Opening one counts what is in it; the
 * ones it is in stay counted, so going back is at once. */
#include "pages.h"
#include "lib/folder_walk.h"

enum { ID_ROWS = 1 };

/* The levels below the root, in the rest of the plugin buffer. Tidy up uses
 * that too, but never while this screen is open. */
static struct folder_usage *inner;
static int max_levels;
static int level;               /* 0: the root, which `saved` has */
static char path[MAX_PATH];

static const struct folder_usage *shown_folder(void)
{
    return level == 0 ? &saved.usage.root : &inner[level - 1];
}

static void go_up(void)
{
    char *slash = rb->strrchr(path, '/');

    level--;
    slash[slash == path ? 1 : 0] = '\0';
}

/* ---- counting a folder ---- */

static void count_status(struct ui_job_status *status)
{
    status->count = inner[level - 1].all.files;
    status->unit = ui_plural(PLAYERINFO_UNIT_FILES, status->count);
    status->place = usage_place();
}

static void count_finish(bool complete)
{
    usage_stop();
    if (!complete)
        go_up();
}

static void open_folder(const char *name)
{
    static struct ui_job job = {
        .step = usage_step, .status = count_status, .finish = count_finish,
    };

    job.title = ui_tr(PLAYERINFO_COUNTING);
    if (level == max_levels) {
        ui_toast(ui_tr(PLAYERINFO_TOO_DEEP));
        return;
    }
    if (!path_add(path, name))
        return;
    level++;
    if (usage_start(path, &inner[level - 1], NULL))
        ui_job_run(&job);
    else {
        go_up();
        ui_toast(ui_tr(PLAYERINFO_GONE));
    }
}

/* ---- the list ---- */

/* After the folders comes what is in none of them */
static bool is_files_row(int index)
{
    return index == shown_folder()->largest.count;
}

static void folder_row(struct rect r, int index, bool focused)
{
    const struct folder_usage *folder = shown_folder();
    const struct largest *largest = &folder->largest;
    bool files = is_files_row(index);
    const struct usage_amount *amount =
        files ? &folder->here : &largest->folders[index].amount;
    char bytes[16];
    struct bar_row row = {
        .label = files ? ui_tr(PLAYERINFO_LOOSE_FILES)
                       : largest_name(largest, index),
        .value_text = ui_format_bytes(bytes, sizeof(bytes), amount->bytes),
        .value = amount->bytes, .max = folder->all.bytes,
        .color = files ? ui_colors.text_dim : ui_colors.accent,
    };

    (void)focused;
    draw_bar_row(r, &row);
}

static struct ui_list folder_list = {
    .draw_row = folder_row, .first_id = ID_ROWS,
};

static void show_from_the_top(void)
{
    folder_list = (struct ui_list){
        .draw_row = folder_row, .first_id = ID_ROWS,
        .row_height = bar_row_height(),
    };
    ui_set_focus(ID_ROWS);
}

static void folders_draw(void)
{
    const struct folder_usage *folder = shown_folder();
    struct rect area = ui_screen_area();

    ui_header(&area,
              level == 0 ? ui_tr(PLAYERINFO_LARGEST) : path_name(path), true);
    ui_key_hint_if_room(&area, ui_tr(UI_OPEN));
    folder_list.count = folder->largest.count + (folder->here.files > 0);
    if (folder_list.count == 0)
        ui_message(area, UI_ICON_FOLDER, ui_tr(PLAYERINFO_EMPTY), NULL);
    else
        ui_list(area, &folder_list);
}

static bool folders_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        int index = event->target - ID_ROWS;

        if (is_files_row(index))
            ui_toast(ui_tr(PLAYERINFO_NOT_A_FOLDER));
        else
            open_folder(largest_name(&shown_folder()->largest, index));
        return true;
    }
    if (event->type == UI_KEY_BACK && level > 0) {
        go_up();
        show_from_the_top();
        return true;
    }
    return menu_event(event) || ui_list_event(&folder_list, event);
}

static const struct ui_screen folders_screen = {
    .name = "folders", .enter = show_from_the_top, .draw = folders_draw,
    .event = folders_event,
};

static void prepare_levels(void)
{
    const uintptr_t alignment = __alignof__(struct folder_usage);
    size_t size;
    uintptr_t buffer = (uintptr_t)ui_plugin_memory(&size);
    uintptr_t start = (buffer + alignment - 1) & ~(alignment - 1);

    inner = (struct folder_usage *)start;
    max_levels = 0;
    if (buffer && size > start - buffer)
        max_levels = (size - (start - buffer)) / sizeof(*inner);
}

void folders_open(void)
{
    prepare_levels();
    level = 0;
    rb->strcpy(path, "/");
    ui_push(&folders_screen);
}
