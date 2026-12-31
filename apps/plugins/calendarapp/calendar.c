/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Calendar: months, an agenda and events, the user's own and those of
 * calendar files. This file is what goes on whatever is on the screen. */
#include "calendar.h"
#include "picker.h"
#include "state.h"
#include "store.h"
#include "texts.h"
#include "lib/ui/ui_kept_widths.h"
#include "lang.h"
#include "plugintexts/calendarapp.h"
#include "plugintexts/calendarapp_english.h"

#define LOADING_POLL_HZ 20
#define IDLE_POLL_HZ    1
/* Of each poll while files are read: the rest is for keys and drawing */
#define LOADING_TICKS   (HZ / 30)

struct now now;
int chosen_day;
unsigned calendar_version = 1;

static bool leaves_for_clock;

/* ---- today ---- */

static void look_at_clock(void)
{
    const struct tm *time = rb->get_time();
    struct date date = { time->tm_year + 1900, time->tm_mon + 1,
                         time->tm_mday };
    /* a player that has lost the time begins again long ago */
    const int first_year = 2025;

    now.is_set = date_is_valid(date) && date.year >= first_year &&
                 date.year <= LAST_YEAR;
    now.day = now.is_set ? day_from_date(date) : NO_DAY;
    now.minute = time->tm_hour * 60 + time->tm_min;
}

/* Without a clock: where the user was last, or when this was made */
static int first_day_to_show(void)
{
    static const char build_date[] = __DATE__;      /* "Dec 17 2026" */

    if (now.is_set)
        return now.day;
    if (settings.last_day)
        return settings.last_day;
    return day_from_date((struct date){ rb->atoi(build_date + 7), 1, 1 });
}

void choose_day(int day)
{
    chosen_day = ui_clamp(day, FIRST_DAY, LAST_DAY);
}

void calendar_changed(void)
{
    calendar_version++;
    event_texts_forget();
}

static void show_again(void)
{
    calendar_changed();
    if (ui_current()->enter)
        ui_current()->enter();
    ui_redraw();
}

/* ---- the files ---- */

void calendar_reload(void)
{
    struct zone zone = settings_zone();

    store_start_loading(&zone);
    store_load(LOADING_TICKS * 4);      /* most users' files take less */
    calendar_changed();
    ui_set_poll_rate(store_is_loading() ? LOADING_POLL_HZ : IDLE_POLL_HZ);
}

bool calendar_was_saved(enum ui_file_result result)
{
    if (result == UI_FILE_SAVED)
        return true;
    if (result == UI_FILE_HALF_SAVED) {
        calendar_reload();
        while (ui_current() != &month_screen)
            ui_pop();
        ui_toast(ui_tr(UI_SMALL ? CALENDAR_HALF_SAVED_SHORT
                                : CALENDAR_HALF_SAVED));
    } else
        ui_toast(ui_tr(CALENDAR_NOT_SAVED));
    return false;
}

/* Say once that something is missing; the files' screen says what */
static void report_problems(void)
{
    int problems = store_skipped_files();

    for (int i = 0; i < store_source_count(); i++) {
        const struct source *source = store_source(i);
        problems += source->unread_rules + source->unread_dates +
                    source->unread_events + source->left_out +
                    (source->is_unreadable || source->has_card_fault);
    }
    ui_log("%d events, %d problems", store_event_count(), problems);
    if (problems)
        ui_toast(ui_tr(UI_SMALL ? CALENDAR_PROBLEMS_SHORT
                                : CALENDAR_PROBLEMS));
}

bool draw_loading(struct rect r)
{
    if (!store_is_loading())
        return false;
    r = rect_centered(r, r.w, MIN(r.h, 2 * ui_metrics.text));
    ui_text(rect_cut_top(&r, ui_metrics.text), ui_tr(CALENDAR_READING),
            ui_colors.text_dim, UI_CENTER);
    ui_progress(rect_centered(r, r.w * 3 / 4, UI_SMALL ? 3 : 6),
                store_load_permille(), ui_colors.accent);
    return true;
}

static void poll(void)
{
    struct now before = now;
    static bool was_loading = true;

    if (store_load(LOADING_TICKS)) {
        was_loading = true;
        ui_redraw();
        return;
    }
    if (was_loading) {
        was_loading = false;
        ui_set_poll_rate(IDLE_POLL_HZ);
        report_problems();
        show_again();
    }
    look_at_clock();
    if (now.day != before.day)
        show_again();
    else if (now.minute != before.minute)
        ui_redraw();                    /* another event may be over */
}

/* ---- the menu ---- */

static void go_to_date_done(int day)
{
    choose_day(day);
    show_again();
}

void go_to_date_open(void)
{
    pick_date(ui_tr(CALENDAR_GO_TO_DATE), chosen_day, FIRST_YEAR, go_to_date_done);
}

static void go_to_today(void)
{
    choose_day(first_day_to_show());
    show_again();
}

static void set_clock(void)
{
    leaves_for_clock = true;
    ui_quit();
}

void calendar_menu(void)
{
    static const struct { ui_text_id name; void (*run)(void); } entries[] = {
        { CALENDAR_TODAY, go_to_today },
        { CALENDAR_GO_TO_DATE, go_to_date_open },
        { CALENDAR_AGENDA, agenda_open },
        { CALENDAR_NEW_EVENT, edit_open_new },
        { LANG_SETTINGS, settings_open },
        { CALENDAR_FILES, files_open },
        { CALENDAR_SET_CLOCK, set_clock },      /* only if it isn't */
    };
    const char *names[ARRAYLEN(entries)];
    struct ui_app_menu menu = {
        .title = ui_tr(CALENDAR_NAME), .entries = names,
        .help = ui_tr(CALENDAR_HELP),
        .count = ARRAYLEN(entries) - (now.is_set ? 1 : 0),
    };
    int chosen;

    for (unsigned i = 0; i < ARRAYLEN(entries); i++)
        names[i] = ui_tr(entries[i].name);
    chosen = ui_app_menu(&menu);
    if (chosen >= 0)
        entries[chosen].run();
}

/* ---- */

static void leave(enum plugin_status status)
{
    (void)status;
    store_close();
    settings.last_day = chosen_day;
    state_save();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app calendar_app = {
        .name = "calendar", .first = &month_screen,
        .texts = &calendarapp_texts,
        .poll = poll, .poll_hz = LOADING_POLL_HZ, .leave = leave,
        .may_leave = edit_may_leave,
        .uses_plugin_buffer = true,
    };
    enum plugin_status status;
    size_t size = 0;
    void *memory;

    (void)parameter;
    ui_texts_load(calendar_app.texts);
    memory = ui_plugin_memory(&size);
    state_load();
    look_at_clock();
    choose_day(first_day_to_show());
    store_open(memory, memory ? size : 0, now.day);
    calendar_reload();
    ui_say_times_of_day(true);          /* there are no others here */
    status = ui_run(&calendar_app);
    if (leaves_for_clock)
        return rb->plugin_open(PLUGIN_APPS_DIR "/clock.rock", NULL);
    return status;
}
