/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Find Files: files by their names, and songs in a playlist. This file is
 * the first screen, which asks what to look for. */
#include "find_app.h"
#include "lib/ui/ui_job.h"

enum { ID_TYPE = 1, ID_FILTER, ID_PLACE, ID_LAST, ID_SEARCH };

struct search search;
static bool has_last;           /* there is a list of the last search */

static const ui_text_id filter_names[FILTER_COUNT] = {
    [FILTER_ALL] = FILES_EVERYTHING, [FILTER_MUSIC] = FILES_MUSIC,
    [FILTER_PLAYLISTS] = LANG_PLAYLISTS,
    [FILTER_PICTURES] = FILES_FILTER_PICTURES,
    [FILTER_TEXT] = FILES_FILTER_TEXT,
};

/* ---- the menu ---- */

int find_menu(const char *const *entries, int count)
{
    const struct ui_app_menu menu = {
        .title = ui_tr(FILES_FIND_FILES), .entries = entries, .count = count,
        .help = ui_tr(FILES_FIND_HELP), .about = ui_tr(FILES_FIND_ABOUT),
    };

    return ui_app_menu(&menu);
}

bool app_menu_event(const struct ui_event *event)
{
    if (event->type != UI_KEY_MENU)
        return false;
    find_menu(NULL, 0);
    return true;
}

/* ---- starting ---- */

void find_start(void)
{
    switch (finder_start(&search)) {
    case FINDER_STARTED:
        has_last = true;
        ui_push(&results_screen);
        break;
    case FINDER_NO_WORDS:
        ui_toast(ui_tr(FILES_TYPE_A_NAME));
        break;
    case FINDER_NO_PLACE:
        ui_toast(ui_tr(search.in_playlist ? FILES_PLAYLIST_UNREADABLE
                                          : FILES_FOLDER_GONE));
        break;
    case FINDER_CARD_FULL:
        has_last = false;
        ui_toast(ui_tr(FILES_CARD_NOT_WRITTEN));
        break;
    }
}

void find_show_last(void)
{
    struct search last;

    if (!results_open_last(&last)) {
        has_last = false;
        ui_toast(ui_tr(FILES_LIST_UNREADABLE));
        return;
    }
    search = last;
    ui_push(&results_screen);
}

/* ---- the screen ---- */

/* The field to type in: the one thing this screen is about */
static void draw_typed(struct rect r)
{
    bool is_empty = search.typed[0] == '\0';

    ui_card(r, ID_TYPE);
    r = rect_inset(r, ui_metrics.gap, 0);
    ui_icon(rect_centered(rect_cut_left(&r, ui_metrics.icon),
                          ui_metrics.icon, ui_metrics.icon),
            UI_ICON_SEARCH, ui_colors.accent);
    rect_cut_left(&r, ui_metrics.gap);
    ui_text(r, is_empty ? ui_tr(FILES_PART_OF_NAME) : search.typed,
            is_empty ? ui_colors.text_dim : ui_colors.text, UI_LEFT);
}

static void draw_choice(struct rect r, enum ui_icon icon, const char *label,
                        const char *value, int id)
{
    ui_card(r, id);
    ui_list_row(rect_inset(r, ui_metrics.gap, 0), icon, label, value);
}

static const char *place_name(void)
{
    return search.place[1] ? path_name(search.place) : ui_tr(FILES_THE_CARD);
}

/* Where there is little room "Last list" is a button beside Search */
static bool is_short_of_rows(void)
{
    return ui_has_few_lines() || UI_TIGHT_TOUCH;
}

static int row_gap(void)
{
    return UI_TIGHT_TOUCH ? ui_metrics.gap / 2 : ui_metrics.gap;
}

static void draw_choices(struct rect area)
{
    int gap = row_gap(), rows = is_short_of_rows() ? 2 : 3;
    int height = MIN(ui_metrics.row, (area.h - (rows - 1) * gap) / rows);

    if (!search.in_playlist) {
        draw_choice(rect_cut_top(&area, height), UI_ICON_FILE,
                    ui_tr(FILES_WHAT), ui_tr(filter_names[search.filter]),
                    ID_FILTER);
        rect_cut_top(&area, gap);
    }
    draw_choice(rect_cut_top(&area, height),
                search.in_playlist ? UI_ICON_PLAY : UI_ICON_FOLDER,
                ui_tr(FILES_IN), place_name(), ID_PLACE);
    rect_cut_top(&area, gap);
    if (has_last && !is_short_of_rows())
        draw_choice(rect_cut_top(&area, height), UI_ICON_UNDO,
                    ui_tr(FILES_LAST_LIST), "", ID_LAST);
}

static void draw_search_button(struct rect r)
{
    if (has_last && is_short_of_rows())
        ui_buttons_in(r, (struct ui_choice){ ui_tr(FILES_LAST_LIST),
                                             UI_SECONDARY, ID_LAST },
                      (struct ui_choice){ ui_tr(FILES_SEARCH), UI_PRIMARY,
                                          ID_SEARCH });
    else
        ui_button(r, ui_tr(FILES_SEARCH), UI_PRIMARY, ID_SEARCH);
}

static void find_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(FILES_FIND_FILES), true);
    ui_key_hint_if_room(&area, ui_tr(FILES_CHOOSE));
    if (UI_TIGHT_TOUCH) {               /* four rows of one height */
        draw_typed(rect_row(area, 0, 4, row_gap()));
        draw_search_button(rect_row(area, 3, 4, row_gap()));
        area = rect_union(rect_row(area, 1, 4, row_gap()),
                          rect_row(area, 2, 4, row_gap()));
        draw_choices(area);
        return;
    }
    rect_cut_bottom(&area, ui_metrics.gap / 2);
    draw_typed(rect_cut_top(&area, ui_metrics.button));
    rect_cut_top(&area, ui_metrics.gap);
    draw_search_button(ui_cut_buttons(&area));
    rect_cut_bottom(&area, ui_metrics.gap);
    draw_choices(area);
}

static void find_enter(void)
{
    if (ui_focus() == 0)
        ui_set_focus(ID_TYPE);
}

static void type_and_search(void)
{
    char typed[TYPED_SIZE];             /* given up, the old one stays */

    rb->strcpy(typed, search.typed);
    if (!ui_edit_text(typed, sizeof(typed)))
        return;
    rb->strcpy(search.typed, typed);
    find_start();
}

static void choose_place(void)
{
    if (search.in_playlist)
        ui_toast(search.place);
    else
        ui_push(&pick_folder_screen);
}

static void choose_filter(void)
{
    const char *names[FILTER_COUNT];

    ui_tr_all(names, filter_names, FILTER_COUNT);
    int chosen = ui_choose(ui_tr(FILES_WHAT_TO_LOOK_FOR), names, FILTER_COUNT,
                           search.filter);

    if (chosen >= 0)
        search.filter = chosen;
}

static bool find_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return app_menu_event(event);
    switch (event->target) {
    case ID_TYPE:
        type_and_search();
        break;
    case ID_FILTER:
        choose_filter();
        break;
    case ID_PLACE:
        choose_place();
        break;
    case ID_LAST:
        find_show_last();
        break;
    case ID_SEARCH:
        find_start();
        break;
    }
    return true;
}

static const struct ui_screen find_screen = {
    .name = "find", .enter = find_enter, .draw = find_draw,
    .event = find_event,
};

/* ---- */

/* The folder that Files shows, or showed last */
static void use_files_folder(void)
{
    path_folder(search.place, rb->global_status->browse_last_folder);
    if (search.place[0] != '/' || !rb->dir_exists(search.place))
        rb->strcpy(search.place, "/");
}

/* From the last search, or else from where Files is */
static void choose_defaults(void)
{
    has_last = results_open_last(&search);
    results_close();
    if (!has_last) {
        rb->memset(&search, 0, sizeof(search));
        use_files_folder();
    } else if (search.in_playlist) {
        search.in_playlist = false;
        use_files_folder();
    }
}

/* A folder or a playlist to look in, when one was given */
static void use_parameter(const char *path)
{
    bool is_folder = rb->dir_exists(path);

    if (!is_folder && kind_of_file(path_name(path)) != KIND_PLAYLIST)
        return;
    rb->strlcpy(search.place, path, sizeof(search.place));
    search.in_playlist = !is_folder;
    search.typed[0] = '\0';
    if (search.in_playlist)
        search.filter = FILTER_ALL;
}

static void leave(enum plugin_status status)
{
    (void)status;
    ui_job_abandon();
    finder_stop();
    results_close();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app find_app = {
        .name = "find", .first = &find_screen, .leave = leave,
        .texts = &filetools_texts,
    };

    choose_defaults();
    if (parameter)
        use_parameter(parameter);
    return core_status(ui_run(&find_app));
}
