/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A folder: how much is in it, counted while you watch, and what takes the
 * most room. Opening one of those goes down into it. */
#include "properties.h"
#include "folder_count.h"
#include "tag_summary.h"
#include "work.h"

/* The counts of the folder that shows and of those above it, so that going
 * back shows them at once. What is further up is counted again. */
#define MAX_LEVELS 3
#define FIND_FILES PLUGIN_APPS_DIR "/search.rock"

enum { ID_ROWS = 1 };

static char path[MAX_PATH];
static struct folder_count counts[MAX_LEVELS];
static int level;
static int forgotten;                   /* levels above counts[0] */

static const struct folder_count *shown(void)
{
    return &counts[level];
}

/* ---- the rows ---- */

/* The rows after the largest things, those that have something to say */
enum more { MORE_SONGS, MORE_KINDS, MORE_PLACE, MORE_FIND, MORE_CHECKSUMS,
            MORE_COUNT };
static uint8_t more[MORE_COUNT];
static int more_count;

/* "12 songs, 3 pictures, 1 text" */
static char *describe_kinds(char *text, size_t size)
{
    static const struct { enum file_kind kind; ui_text_id amount; } names[] = {
        { KIND_MUSIC, FILES_SONGS },
        { KIND_PLAYLIST, FILES_PLAYLISTS },
        { KIND_PICTURE, FILES_PICTURES },
        { KIND_VIDEO, FILES_VIDEOS }, { KIND_TEXT, FILES_TEXTS },
        { KIND_OTHER, FILES_OTHERS },
    };
    static char joined[192];
    char amount[48];

    text[0] = '\0';
    for (unsigned i = 0; i < ARRAYLEN(names); i++) {
        uint32_t files = shown()->kinds[names[i].kind];

        if (files == 0)
            continue;
        format_amount(amount, sizeof(amount), files, names[i].amount);
        if (*text)
            ui_format(joined, sizeof(joined), ui_tr(FILES_TWO_PARTS), text,
                      amount);
        else
            rb->strlcpy(joined, amount, sizeof(joined));
        rb->strlcpy(text, joined, size);
    }
    return text;
}

static void list_more(void)
{
    more_count = 0;
    if (shown()->kinds[KIND_MUSIC] > 0)
        more[more_count++] = MORE_SONGS;
    if (shown()->files > 0)
        more[more_count++] = MORE_KINDS;
    more[more_count++] = MORE_PLACE;
    if (shown()->files > 0) {
        more[more_count++] = MORE_FIND;
        more[more_count++] = MORE_CHECKSUMS;
    }
}

static void draw_more(struct rect r, enum more row)
{
    char text[MAX_PATH];

    switch (row) {
    case MORE_SONGS:
        draw_fact_row(r, ui_tr(FILES_SONGS_TOGETHER),
                      ui_tr(FILES_HOW_LONG_AND_TAGS), true);
        break;
    case MORE_KINDS:
        draw_fact_row(r, ui_tr(FILES_FILES),
                      describe_kinds(text, sizeof(text)), false);
        break;
    case MORE_PLACE:
        draw_fact_row(r, ui_tr(FILES_WHERE_IT_IS), path, false);
        break;
    case MORE_FIND:
        draw_fact_row(r, ui_tr(FILES_FIND_FILES), ui_tr(FILES_LOOK_FOR_NAME),
                      true);
        break;
    default:
        draw_fact_row(r, ui_tr(FILES_CHECKSUMS), ui_tr(FILES_WRITE_A_LIST),
                      true);
        break;
    }
}

static void draw_row(struct rect r, int index, bool focused)
{
    const struct largest *largest = &shown()->largest;
    char bytes[16];

    (void)focused;
    if (index >= largest->count) {
        draw_more(r, more[index - largest->count]);
        return;
    }
    const struct largest_item *item = &largest->items[index];
    draw_amount_row(r, icon_of_kind(item->kind), largest_name(largest, index),
                    ui_format_bytes(bytes, sizeof(bytes), item->bytes),
                    shown()->bytes ? item->bytes * 1000 / shown()->bytes : 0);
}

static struct ui_list list = { .draw_row = draw_row, .first_id = ID_ROWS };

/* ---- the screen ---- */

static void draw_hero(struct rect r)
{
    char digits[12], files[48], folders[48], text[128];
    const char *unit = ui_format_bytes_split(digits, sizeof(digits),
                                             shown()->bytes);

    struct rect strip = rect_cut_bottom(&r, busy_strip_height());

    if (!shown()->complete)
        draw_busy_strip(strip, -1);
    rect_cut_bottom(&r, ui_metrics.gap);
    ui_format(text, sizeof(text), ui_tr(FILES_FILES_IN_FOLDERS),
              format_amount(files, sizeof(files), shown()->files,
                            FILES_FILE_COUNT),
              format_amount(folders, sizeof(folders), shown()->folders,
                            FILES_FOLDER_COUNT));
    if (shown()->folders == 0)
        rb->strlcpy(text, files, sizeof(text));
    if (!ui_has_few_lines()) {
        ui_text(rect_cut_bottom(&r, ui_metrics.text), text,
                ui_colors.text_dim, UI_LEFT);
        rect_cut_bottom(&r, ui_metrics.gap);
    }
    draw_large_amount(r, digits, unit);
}

/* What Select does with the row that has the focus */
static const char *hint(void)
{
    int row = ui_focus() - ID_ROWS - shown()->largest.count;

    return row >= 0 && row < more_count &&
           (more[row] == MORE_KINDS || more[row] == MORE_PLACE)
           ? ui_tr(FILES_SHOW_ALL) : ui_tr(UI_OPEN);
}

static int hero_lines(void)
{
    return ui_has_few_lines() ? 1 : UI_SMALL ? 3 : 4;
}

static void folder_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, path[1] ? path_name(path) : ui_tr(FILES_THE_CARD),
              true);
    list_more();
    ui_key_hint_if_room(&area, hint());
    draw_hero(rect_cut_top(&area, ui_metrics.text * hero_lines() +
                                  2 * ui_metrics.gap));
    rect_cut_top(&area, ui_metrics.gap);
    list.count = shown()->largest.count + more_count;
    list.row_height = two_line_row_height();
    ui_list(area, &list);
}

/* ---- counting ---- */

static void say_what_was_missed(void)
{
    char text[96];

    if (shown()->not_counted == 0)
        return;
    rb->snprintf(text, sizeof(text),
                 ui_plural(FILES_NOT_COUNTED, shown()->not_counted),
                 shown()->not_counted);
    ui_toast(text);
}

static void folder_tick(void)
{
    if (!work_do_some(folder_count_step)) {
        ui_set_tick_rate(0);
        say_what_was_missed();
        ui_redraw();
    } else if (work_shows_now())
        ui_redraw();
}

static void folder_enter(void)
{
    if (shown()->complete)
        return;
    if (!folder_count_is_running() &&
        !folder_count_start(&counts[level], path))
        ui_toast(ui_tr(FILES_FOLDER_UNREADABLE));
    else
        ui_set_tick_rate(WORK_TICKS_A_SECOND);
}

static void show_level(void)
{
    list = (struct ui_list){ .draw_row = draw_row, .first_id = ID_ROWS };
    ui_set_focus(ID_ROWS);
    folder_enter();
}

/* ---- events ---- */

static void go_down(const char *folder)
{
    folder_count_stop();
    if (level + 1 == MAX_LEVELS) {
        rb->memmove(counts, counts + 1, (MAX_LEVELS - 1) * sizeof(*counts));
        level--;
        forgotten++;
    }
    rb->strlcpy(path, folder, sizeof(path));
    counts[++level].complete = false;
    show_level();
}

/* false: this is the folder that Properties was opened for */
static bool go_up(void)
{
    folder_count_stop();
    if (level > 0)
        level--;
    else if (forgotten > 0) {
        forgotten--;
        counts[0].complete = false;
    } else
        return false;
    path_folder(path, path);
    show_level();
    return true;
}

static void open_item(int index)
{
    const struct largest *largest = &shown()->largest;
    char item[MAX_PATH];

    rb->strcpy(item, path);
    if (!path_add(item, largest_name(largest, index)))
        return;
    if (largest->items[index].kind == KIND_FOLDER)
        go_down(item);
    else if (file_prepare(item)) {
        folder_count_stop();
        ui_push(&file_screen);
    } else
        ui_toast(ui_tr(FILES_GONE));
}

static void open_more(enum more row)
{
    char text[MAX_PATH];

    switch (row) {
    case MORE_SONGS:
        folder_count_stop();
        tag_summary_of_folder(path, shown()->kinds[KIND_MUSIC]);
        break;
    case MORE_FIND:
        open_in_plugin(FIND_FILES, path);
        break;
    case MORE_CHECKSUMS:
        folder_count_stop();
        write_list_show(path);
        break;
    default:
        facts_clear();
        facts_add(ui_tr(FILES_WHERE_IT_IS), path);
        facts_add(ui_tr(FILES_FILES), describe_kinds(text, sizeof(text)));
        facts_show_value(row == MORE_KINDS ? 1 : 0);
        break;
    }
}

static bool folder_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        int index = event->target - ID_ROWS;
        int items = shown()->largest.count;

        if (index < items)
            open_item(index);
        else if (index - items < more_count)
            open_more(more[index - items]);
        return true;
    }
    if (event->type == UI_KEY_BACK)
        return go_up();
    return app_menu_event(event) || ui_list_event(&list, event);
}

const struct ui_screen folder_screen = {
    .name = "folder", .enter = folder_enter, .draw = folder_draw,
    .event = folder_event, .tick = folder_tick,
};

void folder_prepare(const char *of)
{
    int length = rb->strlcpy(path, of, sizeof(path));

    /* "/Music/" is "/Music" */
    if (length > 1 && length < MAX_PATH && path[length - 1] == '/')
        path[length - 1] = '\0';
    level = forgotten = 0;
    counts[0].complete = false;
}
