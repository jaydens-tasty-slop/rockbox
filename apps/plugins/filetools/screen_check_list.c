/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The files in a list of checksums: which are as the list says. And writing
 * such a list. */
#include "properties.h"
#include "hash_list.h"
#include "work.h"
#include "lib/ui/ui_job.h"

enum { ID_ROWS = 1 };

static struct list_check check;
static struct rect progress;            /* the part that changes */
static int shown_bad;                   /* files in the list drawn last */

/* ---- the bad ones ---- */

static void draw_problem(struct rect r, int index, bool focused)
{
    static const ui_text_id words[] = {
        [PROBLEM_DIFFERENT] = FILES_DIFFERENT,
        [PROBLEM_MISSING] = FILES_MISSING,
        [PROBLEM_UNREADABLE] = FILES_CANT_BE_READ,
    };
    char path[MAX_PATH];

    (void)focused;
    if (!list_check_problem(&check, index, path))
        path[0] = '\0';
    draw_name_row(r, UI_ICON_CLOSE, path_name(path),
                  ui_tr(words[check.problems[index].kind]));
}

static struct ui_list list;

/* ---- drawing ---- */

/* What it has come to, in one line under the large number */
static void describe(char *text, size_t size)
{
    if (check.bad > 0)
        format_amount(text, size, check.bad, FILES_NOT_AS_LISTED);
    else
        rb->strlcpy(text, ui_tr(check.complete ? FILES_ALL_THERE
                                               : FILES_SO_FAR_ALONE), size);
}

static void draw_hero(struct rect r)
{
    char digits[16], text[80];
    int permille = check.complete || check.size == 0
                   ? 1000 : (int64_t)check.position * 1000 / check.size;

    draw_busy_strip(rect_cut_bottom(&r, busy_strip_height()), permille);
    rect_cut_bottom(&r, ui_metrics.gap);
    describe(text, sizeof(text));
    ui_text(rect_cut_bottom(&r, ui_metrics.text), text,
            check.bad ? ui_colors.negative : ui_colors.text_dim, UI_LEFT);
    rect_cut_bottom(&r, ui_metrics.gap);
    rb->snprintf(digits, sizeof(digits), "%d", check.good);
    draw_large_amount(r, digits, ui_plural(FILES_INTACT_COUNT, check.good));
}

static void draw_no_problems(struct rect area)
{
    if (!check.complete)
        ui_text_wrapped(area, path_name(check.path), ui_colors.text_dim,
                        UI_LEFT);
    else if (check.good == 0)
        ui_message(area, UI_ICON_FILE, ui_tr(FILES_NO_CHECKSUMS),
                   ui_tr(FILES_NONE_IN_FILE));
    else
        draw_verdict(rect_centered(area, verdict_size(), verdict_size()),
                     UI_ICON_CHECK, ui_colors.positive);
}

static void check_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, path_name(check.list), true);
    progress = area;
    draw_hero(rect_cut_top(&area, ui_metrics.text * (UI_SMALL ? 3 : 4) +
                                  2 * ui_metrics.gap));
    rect_cut_top(&area, ui_metrics.gap);
    shown_bad = check.bad;
    list.count = MIN(check.bad, MAX_PROBLEMS);
    list.row_height = two_line_row_height();
    if (list.count > 0)
        ui_list(area, &list);
    else
        draw_no_problems(area);
}

/* ---- the work ---- */

static void check_tick(void)
{
    char text[80];

    if (!work_do_some(list_check_step)) {
        ui_set_tick_rate(0);
        if (ui_speaks()) {
            describe(text, sizeof(text));
            ui_say(text);
        }
        ui_redraw();
    } else if (work_shows_now()) {
        if (check.bad != shown_bad)
            ui_redraw();
        else
            ui_redraw_rect(progress);
    }
}

static void check_enter(void)
{
    if (!check.complete)
        ui_set_tick_rate(WORK_TICKS_A_SECOND);
}

static bool check_event(const struct ui_event *event)
{
    char path[MAX_PATH];

    if (event->type == UI_ACTIVATE) {
        if (list_check_problem(&check, event->target - ID_ROWS, path)) {
            facts_clear();
            facts_add(ui_tr(FILES_WHERE_IT_SHOULD_BE), path);
            facts_show_value(0);
        }
        return true;
    }
    if (event->type == UI_KEY_BACK) {
        list_check_stop();
        return false;                   /* and leave the screen */
    }
    return app_menu_event(event) || ui_list_event(&list, event);
}

static const struct ui_screen check_screen = {
    .name = "check list", .enter = check_enter, .draw = check_draw,
    .event = check_event, .tick = check_tick,
};

void check_list_show(const char *of)
{
    if (!list_check_start(&check, of)) {
        ui_toast(ui_tr(FILES_LIST_UNREADABLE));
        return;
    }
    list = (struct ui_list){ .draw_row = draw_problem, .first_id = ID_ROWS };
    ui_push(&check_screen);
}

/* ---- writing a list ---- */

static struct list_writer writer;

static void writer_status(struct ui_job_status *status)
{
    status->permille = -1;
    status->count = writer.files;
    status->unit = ui_plural(FILES_UNIT_FILES, writer.files);
    status->place = path_name(writer.list);
}

static void writer_finish(bool complete)
{
    static char text[MAX_PATH + 64];

    list_writer_stop(complete);
    if (!complete)
        return;
    if (writer.write_failed)
        ui_toast(ui_tr(FILES_CARD_NOT_WRITTEN));
    else if (writer.failed > 0) {
        rb->snprintf(text, sizeof(text),
                     ui_plural(FILES_NOT_IN_LIST, writer.failed),
                     writer.failed);
        ui_toast(text);
    } else {
        rb->snprintf(text, sizeof(text), ui_tr(FILES_SAVED),
                     path_name(writer.list));
        ui_toast(text);
    }
}

void write_list_show(const char *folder)
{
    static struct ui_job job = {
        .step = list_writer_step,
        .status = writer_status, .finish = writer_finish,
    };

    job.title = ui_tr(FILES_CHECKSUMS);
    switch (list_writer_start(&writer, folder)) {
    case LIST_STARTED:
        ui_job_run(&job);
        break;
    case LIST_EXISTS:
        if (ui_confirm(ui_tr(FILES_LIST_EXISTS)))
            check_list_show(writer.list);
        break;
    default:
        ui_toast(ui_tr(FILES_NO_LIST_HERE));
        break;
    }
}
