/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What came of a text file with accounts. */
#include "authenticator.h"
#include "import.h"
#include "view_state.h"

enum { ID_DONE = 1, ID_DELETE_FILE };

static struct import_report report;
static char file_path[MAX_PATH];

/* ---- what was here already, and the lines that gave nothing ---- */

static void draw_problem(struct rect r, int index)
{
    static const ui_text_id reasons[IMPORT_PROBLEMS] = {
        [OTPAUTH_NOT_ONE] = LANG_UNKNOWN,
        [OTPAUTH_UNKNOWN_TYPE] = AUTHENTICATOR_UNKNOWN_TYPE,
        [OTPAUTH_NO_NAME] = AUTHENTICATOR_NO_NAME,
        [OTPAUTH_BAD_SECRET] = AUTHENTICATOR_BAD_KEY,
        [OTPAUTH_BAD_NUMBER] = AUTHENTICATOR_BAD_NUMBER,
        [OTPAUTH_TWO_ON_LINE] = AUTHENTICATOR_TWO_IN_LINE,
        [OTPAUTH_OTHER_ALGORITHM] = AUTHENTICATOR_NOT_SHA1,
        [IMPORT_LINE_TOO_LONG] = AUTHENTICATOR_TOO_LONG,
        [IMPORT_NOT_TEXT] = AUTHENTICATOR_NOT_TEXT,
        [IMPORT_NO_ROOM] = AUTHENTICATOR_NO_ROOM,
        [IMPORT_OTHER_TYPE] = AUTHENTICATOR_OTHER_TYPE,
        [IMPORT_OTHER_DIGITS] = AUTHENTICATOR_OTHER_DIGITS,
        [IMPORT_OTHER_PERIOD] = AUTHENTICATOR_OTHER_PERIOD,
        [IMPORT_HIGHER_COUNTER] = AUTHENTICATOR_HIGHER_COUNTER,
    };
    static const ui_text_id long_reasons[IMPORT_PROBLEMS] = {
        [IMPORT_OTHER_TYPE] = AUTHENTICATOR_HERE_OTHER_TYPE,
        [IMPORT_OTHER_DIGITS] = AUTHENTICATOR_HERE_OTHER_DIGITS,
        [IMPORT_OTHER_PERIOD] = AUTHENTICATOR_HERE_OTHER_PERIOD,
        [IMPORT_HIGHER_COUNTER] = AUTHENTICATOR_HERE_LOWER_COUNTER,
    };
    int problem = report.problems[index].problem;
    int number = report.problems[index].line;
    const char *reason = ui_tr(reasons[problem]);
    char line[32], line_short[8];

    rb->snprintf(line, sizeof(line), ui_tr(AUTHENTICATOR_LINE), number);
    rb->snprintf(line_short, sizeof(line_short), "%d", number);
    if (long_reasons[problem])
        reason = text_that_fits(r.w - ui_text_width(line) -
                                2 * ui_metrics.gap,
                                ui_tr(long_reasons[problem]), reason);
    ui_list_row(r, UI_ICON_NONE,
                text_that_fits(r.w - ui_text_width(reason) -
                               2 * ui_metrics.gap, line, line_short),
                reason);
}

static void draw_row(struct rect r, int index, bool focused)
{
    char count[12];

    (void)focused;
    if (report.here_already && index == 0) {
        rb->snprintf(count, sizeof(count), "%d", report.here_already);
        ui_list_row(r, UI_ICON_NONE, ui_tr(AUTHENTICATOR_HERE), count);
    } else
        draw_problem(r, index - (report.here_already > 0));
}

static struct ui_list list = { .draw_row = draw_row };

/* ---- drawing ---- */

static const char *headline(char *text, size_t size)
{
    if (!report.is_read)
        return ui_tr(AUTHENTICATOR_FILE_UNREADABLE);
    if (report.saving == ACCOUNTS_HALF_SAVED)
        return ui_tr(AUTHENTICATOR_IMPORT_HALF_SAVED);
    if (report.saving != ACCOUNTS_SAVED)
        return ui_tr(AUTHENTICATOR_IMPORT_NOT_SAVED);
    if (report.added == 0)
        return ui_tr(AUTHENTICATOR_IMPORT_NOTHING);
    rb->snprintf(text, size, ui_plural(AUTHENTICATOR_ADDED, report.added),
                 report.added);
    return text;
}

static void draw_heading(struct rect *area)
{
    char text[96];
    const char *line = headline(text, sizeof(text));

    rect_cut_top(area, ui_metrics.gap);
    rect_cut_top(area, ui_metrics.gap + ui_text_wrapped(*area, line,
                                                        ui_colors.text,
                                                        UI_LEFT));
    if (report.problem_count) {
        rb->snprintf(text, sizeof(text), ui_tr(AUTHENTICATOR_LEFT_OUT),
                     report.problem_count);
        ui_text(rect_cut_top(area, ui_metrics.text + ui_metrics.gap), text,
                ui_colors.text_dim, UI_LEFT);
    }
}

/* The secrets are on the card twice, or only in the text file */
static void draw_file_note(struct rect *area)
{
    const char *note = ui_tr(import_is_complete(&report)
                             ? AUTHENTICATOR_FILE_HAS_KEYS
                             : AUTHENTICATOR_FILE_NEEDED);

    if (!report.is_read ||
        report.added + report.here_already + report.problem_count == 0)
        return;
    rect_cut_top(area, ui_metrics.gap + ui_text_wrapped(*area, note,
                                                        ui_colors.text,
                                                        UI_LEFT));
}

static void draw_buttons(struct rect r)
{
    if (!import_is_complete(&report)) {
        ui_button(r, ui_tr(UI_DONE), UI_PRIMARY, ID_DONE);
        return;
    }
    ui_button(rect_cut_left(&r, (r.w - ui_metrics.gap) / 2),
              ui_tr(AUTHENTICATOR_KEEP), UI_PRIMARY, ID_DONE);
    rect_cut_left(&r, ui_metrics.gap);
    ui_button(r, ui_tr(AUTHENTICATOR_DELETE_FILE), UI_SECONDARY,
              ID_DELETE_FILE);
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(AUTHENTICATOR_FROM_FILE), false);
    draw_buttons(ui_cut_button_row(&area));
    ui_say_changes(area);
    draw_heading(&area);
    draw_file_note(&area);
    list.count = (report.here_already > 0) +
                 MIN(report.problem_count, MOST_PROBLEMS);
    ui_list(area, &list);
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event))
        return true;
    if (event->type != UI_ACTIVATE && event->type != UI_KEY_BACK)
        return false;
    if (event->type == UI_ACTIVATE && event->target == ID_DELETE_FILE)
        ui_toast(ui_tr(rb->remove(file_path) < 0
                       ? AUTHENTICATOR_FILE_NOT_DELETED
                       : AUTHENTICATOR_FILE_DELETED));
    /* past the screen with the ways to add, if something was */
    ui_pop();
    if (report.added && report.saving == ACCOUNTS_SAVED) {
        view_state.account = accounts.count - report.added;
        ui_pop();
    }
    return true;
}

void import_open(const char *path)
{
    static const struct ui_screen import_screen = {
        .name = "import", .draw = draw, .event = event,
    };

    size_t size;
    void *work = ui_scratch(&size);

    ALIGN_BUFFER(work, size, _Alignof(struct import_work));
    if (size < sizeof(struct import_work))
        return;                         /* it is not so small anywhere */
    rb->strlcpy(file_path, path, sizeof(file_path));
    import_file(path, &report, work);
    ui_log("import: %d added, %d here, %d left out, saving %d", report.added,
           report.here_already, report.problem_count, (int)report.saving);
    if (report.saving == ACCOUNTS_CHANGED_OUTSIDE) {
        was_saved(report.saving);
        return;
    }
    list.area.h = 0;                    /* from its top */
    list.selected = 0;
    ui_push(&import_screen);
    ui_set_focus(ID_DONE);
}
