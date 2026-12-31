/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What was found, while the search goes on and after it. */
#include "find_app.h"
#include "open_file.h"
#include "save_results.h"
#include "work.h"

enum { ID_STOP = 1, ID_ROWS = 10 };

/* What can be done with a result */
enum action {
    ACTION_OPEN, ACTION_SHOW, ACTION_SEARCH_HERE, ACTION_PROPERTIES,
};
#define MAX_ACTIONS 4

static struct rect progress;            /* the parts that change */
static int shown_count;                 /* results in the list drawn last */

/* ---- drawing ---- */

static void draw_result(struct rect r, int index, bool focused)
{
    const struct result *result = results_get(index);
    char folder[MAX_PATH];

    (void)focused;
    if (!result) {
        draw_name_row(r, UI_ICON_FILE, ui_tr(FILES_RESULT_UNREADABLE), "");
        return;
    }
    draw_name_row(r, icon_of_kind(result->kind), path_name(result->path),
                  path_folder_name(folder, result->path));
}

static struct ui_list list;

static void draw_progress(struct rect r)
{
    char text[64], folder[MAX_PATH];

#if UI_TOUCH
    ui_icon_button(rect_cut_right(&r, ui_metrics.button), UI_ICON_STOP,
                   UI_SECONDARY, ID_STOP);
    rect_cut_right(&r, ui_metrics.gap);
#endif
    r = rect_centered(r, r.w, ui_metrics.text + ui_metrics.gap +
                              busy_strip_height());
    struct rect line = rect_cut_top(&r, ui_metrics.text);
    format_amount(text, sizeof(text), finder_seen(), FILES_SEEN);
    ui_text(rect_cut_right(&line, ui_text_width(text)), text,
            ui_colors.text_dim, UI_RIGHT);
    rect_cut_right(&line, ui_metrics.gap);
    ui_text(line, path_folder_name(folder, finder_place()),
            ui_colors.text_dim, UI_LEFT);
    draw_busy_strip(rect_cut_bottom(&r, busy_strip_height()), -1);
}

static void write_title(char *title, size_t size)
{
    if (results_count() == 0)
        rb->strlcpy(title, ui_tr(finder_is_running() ? FILES_SEARCHING
                                                     : FILES_NOT_FOUND),
                    size);
    else
        format_amount(title, size, results_count(), FILES_FOUND);
}

static void draw_title(struct rect *area)
{
    char title[64];

    write_title(title, sizeof(title));
    ui_header(area, title, true);
}

static void draw_nothing(struct rect area)
{
    char quoted[TYPED_SIZE + 2], detail[TYPED_SIZE + 128];

    if (finder_is_running())
        return;
    rb->snprintf(quoted, sizeof(quoted), "\"%s\"", search.typed);
    ui_format(detail, sizeof(detail),
              ui_tr(results_are_complete() ? FILES_NO_MATCH
                                           : FILES_NO_MATCH_STOPPED), quoted);
    ui_message(area, UI_ICON_SEARCH, ui_tr(FILES_NOTHING_FOUND), detail);
}

static void results_draw(void)
{
    struct rect area = ui_screen_area();

    draw_title(&area);
    ui_key_hint_if_room(&area, results_count() ? ui_tr(FILES_CHOOSE) : NULL);
    if (finder_is_running()) {
        progress = rect_cut_top(&area, ui_metrics.button);
        draw_progress(progress);
        rect_cut_top(&area, ui_metrics.gap);
    }
    list.count = shown_count = results_count();
    list.row_height = two_line_row_height();
    if (list.count > 0)
        ui_list(area, &list);
    else
        draw_nothing(area);
}

/* ---- the search ---- */

static void say_how_it_ended(void)
{
    char text[96];

    if (ui_speaks()) {
        write_title(text, sizeof(text));
        ui_say(text);
    }
    if (finder_was_cut_short())
        ui_toast(ui_tr(FILES_MAY_BE_MORE));
    else if (!search.in_playlist && finder_not_seen() > 0) {
        format_amount(text, sizeof(text), finder_not_seen(), FILES_NOT_SEEN);
        ui_toast(text);
    }
}

static void stop(void)
{
    finder_stop();
    ui_set_tick_rate(0);
    ui_redraw();
}

static void results_tick(void)
{
    if (!work_do_some(finder_step)) {
        ui_set_tick_rate(0);
        say_how_it_ended();
        ui_redraw();
    } else if (work_shows_now()) {
        /* more rows, and how many in the title */
        if (results_count() != shown_count)
            ui_redraw();
        else
            ui_redraw_rect(progress);
    }
}

static void results_enter(void)
{
    if (ui_focus() == 0)
        list = (struct ui_list){ .draw_row = draw_result,
                                 .first_id = ID_ROWS };
    if (finder_is_running())
        ui_set_tick_rate(WORK_TICKS_A_SECOND);
}

/* ---- one result ---- */

/* Files, at this file or folder; what is chosen there is opened */
static void show_in_files(const char *path, bool is_folder)
{
    char place[MAX_PATH], chosen[MAX_PATH];
    struct search shown = search;

    /* a path that ends in a slash is the folder itself */
    rb->strlcpy(place, path, sizeof(place));
    if (is_folder && rb->strlcat(place, "/", sizeof(place)) >= MAX_PATH)
        return;
    /* the card may go to USB meanwhile */
    results_close();
    if (core_browse(place, chosen) && open_file(chosen))
        return;
    if (!results_open_last(&shown))
        ui_pop();
}

static void search_here(const char *path)
{
    rb->strlcpy(search.place, path, sizeof(search.place));
    results_close();
    ui_pop();
}

static int list_actions(const struct result *result, enum action *actions)
{
    int count = 0;

    if (result->kind != KIND_FOLDER)
        actions[count++] = ACTION_OPEN;
    actions[count++] = ACTION_SHOW;
    if (result->kind == KIND_FOLDER)
        actions[count++] = ACTION_SEARCH_HERE;
    actions[count++] = ACTION_PROPERTIES;
    return count;
}

static const char *action_name(enum action action, enum file_kind kind)
{
    switch (action) {
    case ACTION_OPEN:
        return open_file_verb(kind);
    case ACTION_SHOW:
        return ui_tr(kind == KIND_FOLDER ? UI_OPEN : FILES_SHOW_IN_FOLDER);
    case ACTION_SEARCH_HERE:
        return ui_tr(FILES_LOOK_IN_HERE);
    default:
        return ui_tr(LANG_PROPERTIES);
    }
}

static void do_action(enum action action, const struct result *result)
{
    switch (action) {
    case ACTION_OPEN:
        open_file(result->path);
        break;
    case ACTION_SHOW:
        show_in_files(result->path, result->kind == KIND_FOLDER);
        break;
    case ACTION_SEARCH_HERE:
        search_here(result->path);
        break;
    case ACTION_PROPERTIES:
        open_in_plugin(VIEWERS_DIR "/properties.rock", result->path);
        break;
    }
}

static void choose_action(int index)
{
    static struct result result;        /* results_get()'s doesn't stay */
    const struct result *found = results_get(index);
    enum action actions[MAX_ACTIONS];
    const char *names[MAX_ACTIONS];

    if (!found)
        return;
    result = *found;
    stop();
    int count = list_actions(&result, actions);
    for (int i = 0; i < count; i++)
        names[i] = action_name(actions[i], result.kind);

    int chosen = ui_choose(path_name(result.path), names, count, 0);
    if (chosen >= 0)
        do_action(actions[chosen], &result);
}

/* ---- */

static void open_menu(void)
{
    const char *const entries[] = { ui_tr(FILES_SAVE_AS_PLAYLIST) };

    if (find_menu(entries, ARRAYLEN(entries)) == 0) {
        stop();
        save_results();
    }
}

static bool results_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE) {
        if (event->target == ID_STOP)
            stop();
        else
            choose_action(event->target - ID_ROWS);
        return true;
    }
    if (event->type == UI_KEY_MENU && results_count() > 0) {
        open_menu();
        return true;
    }
    if (event->type == UI_KEY_BACK) {
        finder_stop();
        results_close();
        return false;                   /* and leave the screen */
    }
    return app_menu_event(event) || ui_list_event(&list, event);
}

const struct ui_screen results_screen = {
    .name = "results", .enter = results_enter, .draw = results_draw,
    .event = results_event, .tick = results_tick,
};
