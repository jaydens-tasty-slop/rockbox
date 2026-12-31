/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A new event, or one of the user's to change. Nothing is saved before
 * Save. */
#include "calendar.h"
#include "event_row.h"
#include "picker.h"
#include "store.h"
#include "texts.h"
#include "lang.h"
#include "plugintexts/calendarapp.h"

enum { ID_TITLE = 1, ID_DATE, ID_TIME, ID_REPEAT, ID_YEAR, ID_SAVE };

static struct item draft;
static int edited_event;                /* -1: a new one */
static bool has_changed;

/* What the user can choose; the last is every year too, and has an age */
enum { CHOICE_BIRTHDAY = REPEAT_CHOICES, CHOICES };
static const ui_text_id choice_names[CHOICES] = {
    [REPEAT_ONCE] = CALENDAR_ONCE, [REPEAT_DAILY] = CALENDAR_EVERY_DAY,
    [REPEAT_WEEKLY] = CALENDAR_EVERY_WEEK,
    [REPEAT_TWO_WEEKS] = CALENDAR_EVERY_TWO_WEEKS,
    [REPEAT_MONTHLY] = CALENDAR_EVERY_MONTH,
    [REPEAT_YEARLY] = CALENDAR_EVERY_YEAR,
    [CHOICE_BIRTHDAY] = CALENDAR_BIRTHDAY,
};
static int choice;

/* A year for dates that have none: a leap year, for 29 February */
#define YEAR_WHEN_UNKNOWN 1904

/* ---- the draft ---- */

/* Only birthdays have an age, and may leave out the year */
static void apply_choice(void)
{
    struct date date = date_from_day(draft.start.day);

    draft.is_birthday = choice == CHOICE_BIRTHDAY;
    if (draft.is_birthday)
        draft.start.minute = ALL_DAY;
    else if (draft.year_is_unknown) {
        draft.year_is_unknown = false;
        date.year = date_from_day(chosen_day).year;
    }
    if (draft.year_is_unknown)
        date.year = YEAR_WHEN_UNKNOWN;
    if (choice == REPEAT_ONCE)
        date.year = MAX(date.year, FIRST_YEAR);
    date.day = MIN(date.day, ui_days_in_month(date.year, date.month));
    draft.start.day = day_from_date(date);
    draft.repeat = repeat_from_choice(draft.is_birthday ? REPEAT_YEARLY
                                      : (enum repeat_choice)choice, date);
    draft.counts_years = draft.repeat.frequency == YEARLY &&
                         !draft.year_is_unknown;
}

static void change_draft(void)
{
    has_changed = true;
    apply_choice();
}

/* ---- the fields ---- */

static void edit_title(void)
{
    char text[TITLE_SIZE];

    rb->strcpy(text, draft.title);
    if (ui_edit_text(text, sizeof(text))) {
        copy_text(draft.title, TITLE_SIZE, text, rb->strlen(text));
        change_draft();
    }
}

static void date_done(int day)
{
    draft.start.day = day;
    change_draft();
}

static void edit_date(void)
{
    bool may_be_long_ago = draft.repeat.frequency == YEARLY;

    pick_date(ui_tr(LANG_DATE), draft.start.day,
              may_be_long_ago ? FIRST_EVENT_YEAR : FIRST_YEAR, date_done);
}

enum { WHEEL_HOUR, WHEEL_MINUTE, WHEEL_HALF };

static void time_done(void)
{
    int hour = picker.wheels[WHEEL_HOUR].value;

    if (picker.count > WHEEL_HALF)
        hour = hour % 12 + 12 * picker.wheels[WHEEL_HALF].value;
    draft.start.minute = picker.is_without ? ALL_DAY
                       : hour * 60 + picker.wheels[WHEEL_MINUTE].value;
    change_draft();
}

static void edit_time(void)
{
    static const char *halves[2];
    int minute = draft.start.minute == ALL_DAY ? 9 * 60 : draft.start.minute;
    int hour = minute / 60;

    picker_clear();
    picker.title = ui_tr(CALENDAR_TIME);
    picker.without = ui_tr(CALENDAR_ALL_DAY);
    picker.is_without = draft.start.minute == ALL_DAY && edited_event >= 0;
    picker.note = ui_tr(UI_SMALL ? CALENDAR_NOTHING_RINGS_SHORT
                                 : CALENDAR_NOTHING_RINGS);
    picker.done = time_done;
    if (rb->global_settings->timeformat) {
        picker_add_wheel(1, 12, (hour + 11) % 12 + 1, true);
        picker_add_wheel(0, 59, minute % 60, true);
        picker_add_wheel(0, 1, hour / 12, false);
        halves[0] = ui_tr(UI_AM);
        halves[1] = ui_tr(UI_PM);
        picker.wheels[WHEEL_HALF].names = halves;
    } else {
        picker_add_wheel(0, 23, hour, true);
        picker.wheels[WHEEL_HOUR].digits = 2;
        picker_add_wheel(0, 59, minute % 60, true);
    }
    picker.wheels[WHEEL_MINUTE].digits = 2;
    picker_open();
}

static void edit_repeat(void)
{
    const char *names[CHOICES];
    int chosen;

    ui_tr_all(names, choice_names, CHOICES);
    chosen = ui_choose(ui_tr(LANG_REPEAT), names, CHOICES, choice);

    if (chosen < 0 || chosen == choice)
        return;
    choice = chosen;
    change_draft();
}

static void toggle_year(void)
{
    struct date date = date_from_day(draft.start.day);

    draft.year_is_unknown = !draft.year_is_unknown;
    if (!draft.year_is_unknown) {
        date.year = date_from_day(chosen_day).year;
        date.day = MIN(date.day, ui_days_in_month(date.year, date.month));
        draft.start.day = day_from_date(date);
    }
    change_draft();
    if (!draft.year_is_unknown)
        edit_date();
}

/* ---- saving ---- */

static void save(void)
{
    enum ui_file_result result;

    if (!draft.title[0]) {
        ui_toast(ui_tr(CALENDAR_NEEDS_TITLE));
        return;
    }
    result = edited_event < 0 ? store_add(&draft)
                              : store_change(edited_event, &draft);
    calendar_changed();
    if (!calendar_was_saved(result))
        return;
    if (draft.repeat.frequency == ONCE)
        choose_day(draft.start.day);
    ui_pop();
    if (edited_event >= 0)
        ui_pop();                       /* its screen shows what it was */
    ui_toast(ui_tr(CALENDAR_SAVED));
}

/* ---- drawing ---- */

static void format_start(char text[DATE_TEXT])
{
    struct date date = date_from_day(draft.start.day);

    if (draft.year_is_unknown)
        format_day_of_long_month(text, date);
    else
        format_full_day(text, draft.start.day);
}

#define ROWS 4

static void draw_rows(struct rect area)
{
    int height = UI_TOUCH ? MIN(ui_metrics.row, area.h / ROWS)
                          : ui_metrics.text + 4;
    char text[DATE_TEXT];

    value_row(rect_cut_top(&area, height),
              draft.title[0] ? draft.title : ui_tr(LANG_ID3_TITLE), NULL, ID_TITLE);
    format_start(text);
    value_row(rect_cut_top(&area, height),
              ui_tr(draft.is_birthday ? CALENDAR_BORN : LANG_DATE), text, ID_DATE);
    if (!draft.is_birthday) {
        rb->strlcpy(text, ui_tr(CALENDAR_ALL_DAY), sizeof(text));
        if (draft.start.minute != ALL_DAY)
            format_clock_time(text, draft.start.minute);
        value_row(rect_cut_top(&area, height), ui_tr(CALENDAR_TIME), text,
                  ID_TIME);
    }
    value_row(rect_cut_top(&area, height), ui_tr(LANG_REPEAT),
              ui_tr(choice_names[choice]), ID_REPEAT);
    if (draft.is_birthday)
        value_row(rect_cut_top(&area, height), ui_tr(CALENDAR_YEAR),
                  ui_tr(draft.year_is_unknown ? CALENDAR_YEAR_NOT_KNOWN
                                              : CALENDAR_YEAR_KNOWN), ID_YEAR);
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    /* where the rows need all the height Save is in the header */
    ui_header_action(&area, ui_tr(edited_event < 0 ? CALENDAR_NEW_EVENT
                                              : CALENDAR_EDIT_EVENT),
                     false, UI_TIGHT_TOUCH ? UI_ICON_CHECK : UI_ICON_NONE,
                     ID_SAVE);
    ui_name(ID_SAVE, ui_tr(LANG_SAVE));
    ui_key_hint(&area, ui_tr(UI_CHANGE), ui_tr(LANG_SAVE));
    if (UI_TOUCH && !UI_TIGHT_TOUCH)
        ui_button(ui_cut_buttons(&area), ui_tr(LANG_SAVE),
                  UI_PRIMARY, ID_SAVE);
    draw_rows(area);
}

/* ---- events ---- */

static bool event(const struct ui_event *event);

static const struct ui_screen edit_screen = {
    .name = "edit", .draw = draw, .event = event,
};

/* A value that is being picked is a change too: only a picker opens over the
 * editor */
static bool change_would_be_lost(void)
{
    if (!ui_is_open(&edit_screen))
        return false;
    return has_changed ||
           (ui_current() != &edit_screen && picker_has_changed());
}

bool edit_may_leave(void)
{
    return !change_would_be_lost() || ui_confirm(ui_tr(CALENDAR_LEAVE));
}

static bool event(const struct ui_event *event)
{
    static void (*const actions[])(void) = {
        [ID_TITLE] = edit_title, [ID_DATE] = edit_date, [ID_TIME] = edit_time,
        [ID_REPEAT] = edit_repeat, [ID_YEAR] = toggle_year, [ID_SAVE] = save,
    };

    if (ui_is_onward_press(event)) {
        save();
        return true;
    }
    switch (event->type) {
    case UI_ACTIVATE:
        actions[event->target]();
        return true;
    case UI_KEY_BACK:
        return !edit_may_leave();
    default:
        return false;
    }
}

static void open_screen(void)
{
    has_changed = false;
    ui_push(&edit_screen);
}

/* The title first: without one there is no event */
void edit_open_new(void)
{
    if (store_is_loading())
        return;
    item_clear(&draft);
    draft.start.day = chosen_day;
    choice = REPEAT_ONCE;
    edited_event = -1;
    edit_title();
    if (!draft.title[0])
        return;
    open_screen();
    has_changed = true;
    ui_set_focus(ID_DATE);
}

/* An event with more to it than this screen has would lose that */
static bool can_be_edited(const struct item *item)
{
    return !item->has_more && !item->title_was_cut && !item->problems &&
           repeat_choice_of(&item->repeat, date_from_day(item->start.day)) !=
           REPEAT_CHOICES;
}

void edit_open(int event_number)
{
    const struct item *item = store_read(event_number);

    if (!item || !can_be_edited(item)) {
        ui_toast(ui_tr(CALENDAR_CANT_EDIT));
        return;
    }
    draft = *item;
    choice = draft.is_birthday ? CHOICE_BIRTHDAY
           : (int)repeat_choice_of(&draft.repeat,
                                   date_from_day(draft.start.day));
    edited_event = event_number;
    open_screen();
}
