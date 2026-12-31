/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What an account is made of. An account there is already is saved at each
 * change; a new one when it is added. */
#include "authenticator.h"
#include "code_view.h"
#include "otp_code.h"
#include "otpauth.h"
#include "view_state.h"

#define NEW_ACCOUNT (-1)
#define VALUE_TEXT  32
#define DIGITS_TEXT 24

enum { ID_ADD = 1, ID_ROWS = 100 };

static int edited;                      /* or NEW_ACCOUNT */
static struct account draft;

/* false: it wasn't saved, and `draft` is as before */
static bool keep_change(void)
{
    if (edited == NEW_ACCOUNT)
        return true;
    if (was_saved(accounts_replace(edited, &draft))) {
        code_forget_counted();
        return true;
    }
    if (edited < accounts.count)
        draft = accounts.of[edited];
    return false;
}

/* ---- the rows' values ---- */

static void name_value(char *text)
{
    rb->strlcpy(text, draft.name[0] ? draft.name
                                    : ui_tr(AUTHENTICATOR_NONE_YET),
                NAME_SIZE);
}

/* Never the key itself */
static void secret_value(char *text)
{
    rb->strlcpy(text, ui_tr(draft.secret_length > 0 ? AUTHENTICATOR_HIDDEN
                                                    : AUTHENTICATOR_NONE_YET),
                VALUE_TEXT);
}

static const ui_text_id type_names[] = { AUTHENTICATOR_TIMED,
                                         AUTHENTICATOR_COUNTED };

static void type_value(char *text)
{
    rb->strlcpy(text, ui_tr(type_names[!draft.is_timed]), VALUE_TEXT);
}

static void step_value(char *text)
{
    if (draft.is_timed)
        rb->snprintf(text, VALUE_TEXT, ui_tr(AUTHENTICATOR_SECONDS),
                     (unsigned)account_period(&draft));
    else
        write_number(text, draft.counter_or_period);
}

static void digits_value(char *text)
{
    rb->snprintf(text, VALUE_TEXT, "%d", (int)draft.digits);
}

/* ---- the rows' actions ---- */

static void change_name(void)
{
    char name[NAME_SIZE];
    int other;

    rb->strlcpy(name, draft.name, sizeof(name));
    if (!ui_edit_text(name, sizeof(name)) || ui_is_blank(name))
        return;
    other = accounts_find(name);
    if (other >= 0 && other != edited) {
        ui_toast(ui_tr(AUTHENTICATOR_NAME_TAKEN));
        return;
    }
    memset(draft.name, 0, sizeof(draft.name));
    rb->strlcpy(draft.name, name, sizeof(draft.name));
    keep_change();
}

static void change_secret(void)
{
    static char text[SECRET_SIZE * 2];
    bool is_done;

    memset(text, 0, sizeof(text));
    if (draft.secret_length > 0 && draft.secret_length <= SECRET_SIZE)
        base32_encode(draft.secret, draft.secret_length, (uint8_t *)text,
                      sizeof(text));
    is_done = ui_edit_text(text, sizeof(text));
    if (is_done && !account_set_secret(&draft, text))
        ui_toast(ui_tr(UI_SMALL ? AUTHENTICATOR_NOT_A_KEY_SHORT
                                : AUTHENTICATOR_NOT_A_KEY));
    else if (is_done)
        keep_change();
    memset(text, 0, sizeof(text));
}

static void change_type(void)
{
    const char *types[ARRAYLEN(type_names)];
    int chosen;
    bool is_timed;

    ui_tr_all(types, type_names, ARRAYLEN(types));
    chosen = ui_choose(ui_tr(AUTHENTICATOR_TYPE), types, ARRAYLEN(types),
                       !draft.is_timed);
    is_timed = chosen == 0;
    if (chosen < 0 || is_timed == draft.is_timed)
        return;
    if (!draft.is_timed && draft.counter_or_period > 0 &&
        !ui_confirm(ui_tr(AUTHENTICATOR_LOSE_COUNTER)))
        return;
    draft.is_timed = is_timed;
    draft.counter_or_period = is_timed ? USUAL_PERIOD : 0;
    keep_change();
}

static bool ask_number(uint64_t *number, uint64_t most)
{
    char text[NUMBER_TEXT];

    write_number(text, *number);
    if (!ui_edit_text(text, sizeof(text)))
        return false;
    if (read_number(text, most, number))
        return true;
    ui_toast(ui_tr(AUTHENTICATOR_NUMBER_WRONG));
    return false;
}

static void change_counter(void)
{
    uint64_t counter = draft.counter_or_period;

    if (!ask_number(&counter, INT64_MAX))
        return;
    draft.counter_or_period = counter;
    keep_change();
}

static void change_period(void)
{
    const char *const names[] = { ui_tr(AUTHENTICATOR_30_SECONDS),
                                  ui_tr(AUTHENTICATOR_60_SECONDS),
                                  ui_tr(AUTHENTICATOR_OTHER_NUMBER) };
    static const uint8_t periods[] = { 30, 60 };
    uint64_t period = account_period(&draft);
    int chosen = ui_choose(ui_tr(AUTHENTICATOR_PERIOD), names, ARRAYLEN(names),
                           period == 30 ? 0 : period == 60 ? 1 : 2);

    if (chosen < 0)
        return;
    if (chosen < (int)ARRAYLEN(periods))
        period = periods[chosen];
    else if (!ask_number(&period, MOST_PERIOD))
        return;
    if (period == 0) {
        ui_toast(ui_tr(AUTHENTICATOR_NUMBER_WRONG));
        return;
    }
    draft.counter_or_period = period;
    keep_change();
}

static void change_step(void)
{
    if (draft.is_timed)
        change_period();
    else
        change_counter();
}

static void change_digits(void)
{
    char texts[MOST_DIGITS][DIGITS_TEXT];
    const char *names[MOST_DIGITS];
    int chosen;

    for (int i = 0; i < MOST_DIGITS; i++) {
        rb->snprintf(texts[i], DIGITS_TEXT,
                     ui_plural(AUTHENTICATOR_COUNT_DIGITS, i + 1), i + 1);
        names[i] = texts[i];
    }
    chosen = ui_choose(ui_tr(AUTHENTICATOR_DIGITS), names, MOST_DIGITS,
                       draft.digits - 1);
    if (chosen < 0)
        return;
    draft.digits = chosen + 1;
    keep_change();
}

static void move(int step)
{
    int other = edited + step;
    char place[64], number[12], count[12];

    if (other < 0 || other >= accounts.count) {
        ui_toast(ui_tr(step < 0 ? AUTHENTICATOR_FIRST : AUTHENTICATOR_LAST));
        return;
    }
    if (!was_saved(accounts_swap(edited, other)))
        return;
    code_forget_counted();
    edited = view_state.account = other;
    rb->snprintf(number, sizeof(number), "%d", other + 1);
    rb->snprintf(count, sizeof(count), "%d", accounts.count);
    ui_format(place, sizeof(place), ui_tr(AUTHENTICATOR_PLACE), number, count);
    ui_toast(place);
}

static void move_up(void)
{
    move(-1);
}

static void move_down(void)
{
    move(1);
}

/* Back to the list: the account's own screen has nothing to show then */
static void remove_it(void)
{
    if (!ui_confirm_name(ui_tr(AUTHENTICATOR_DELETE_ASK), draft.name) ||
        !was_saved(accounts_remove(edited)))
        return;
    code_forget_counted();
    view_state.account = ui_clamp(edited, 0, accounts.count - 1);
    ui_pop();
    ui_pop();
    ui_toast(ui_tr(AUTHENTICATOR_DELETED));
}

/* ---- the rows ---- */

enum { ROW_NAME, ROW_SECRET, ROW_TYPE, ROW_STEP, ROW_DIGITS,
       ROW_UP, ROW_DOWN, ROW_DELETE, ROW_COUNT };
#define NEW_ROWS ROW_UP                 /* a new account has those before */

static const struct {
    ui_text_id label;
    void (*value)(char *text);          /* NULL: it is only an action */
    void (*change)(void);
} rows[ROW_COUNT] = {
    [ROW_NAME] = { LANG_NAME, name_value, change_name },
    [ROW_SECRET] = { AUTHENTICATOR_SECRET, secret_value, change_secret },
    [ROW_TYPE] = { AUTHENTICATOR_TYPE, type_value, change_type },
    [ROW_STEP] = { AUTHENTICATOR_PERIOD, step_value, change_step },
    [ROW_DIGITS] = { AUTHENTICATOR_DIGITS, digits_value, change_digits },
    [ROW_UP] = { AUTHENTICATOR_MOVE_UP, NULL, move_up },
    [ROW_DOWN] = { AUTHENTICATOR_MOVE_DOWN, NULL, move_down },
    [ROW_DELETE] = { LANG_DELETE, NULL, remove_it },
};

static void draw_row(struct rect r, int index, bool focused)
{
    static const enum ui_icon icons[ROW_COUNT] = {
        [ROW_UP] = UI_ICON_UP, [ROW_DOWN] = UI_ICON_DOWN,
        [ROW_DELETE] = UI_ICON_TRASH,
    };
    char value[NAME_SIZE];
    ui_text_id label = rows[index].label;

    (void)focused;
    if (index == ROW_STEP && !draft.is_timed)
        label = AUTHENTICATOR_NEXT_COUNTER;
    if (rows[index].value)
        rows[index].value(value);
    ui_list_row(r, icons[index], ui_tr(label),
                rows[index].value ? value : NULL);
}

static struct ui_list list = { .draw_row = draw_row, .first_id = ID_ROWS };

static void draw(void)
{
    struct rect area = ui_screen_area();
    bool is_new = edited == NEW_ACCOUNT;

    ui_header(&area, ui_tr(is_new ? AUTHENTICATOR_NEW : LANG_EDIT), true);
    if (is_new)
        ui_button(ui_cut_button_row(&area), ui_tr(AUTHENTICATOR_ADD_IT),
                  UI_PRIMARY, ID_ADD);
    list.count = is_new ? NEW_ROWS : ROW_COUNT;
    ui_list(area, &list);
}

/* ---- events ---- */

/* On to the new account's own screen */
static void add_it(void)
{
    if (!draft.name[0]) {
        ui_toast(ui_tr(AUTHENTICATOR_NAME_FIRST));
        return;
    }
    if (draft.secret_length <= 0) {
        ui_toast(ui_tr(AUTHENTICATOR_NEEDS_KEY));
        return;
    }
    if (!was_saved(accounts_add(&draft)))
        return;
    ui_pop();
    ui_pop();
    account_open(accounts.count - 1);
}

static bool event(const struct ui_event *event);

static const struct ui_screen edit_screen = {
    .name = "edit", .draw = draw, .event = event,
};

bool edit_may_leave(void)
{
    bool has_content = draft.name[0] || draft.secret_length > 0;

    return ui_current() != &edit_screen || edited != NEW_ACCOUNT ||
           !has_content || ui_confirm(ui_tr(AUTHENTICATOR_DISCARD_ASK));
}

static bool event(const struct ui_event *event)
{
    if (ui_list_event(&list, event) ||
        plain_menu_event(ui_tr(AUTHENTICATOR_EDIT), event))
        return true;
    if (event->type == UI_KEY_BACK)
        return !edit_may_leave();
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_ADD)
        add_it();
    else
        rows[event->target - ID_ROWS].change();
    return true;
}

static void show(int account)
{
    edited = account;
    list.area.h = 0;                    /* from its top */
    list.selected = 0;
    ui_push(&edit_screen);
}

void edit_open(int account)
{
    if (accounts.state != ACCOUNTS_READY) {
        was_saved(ACCOUNTS_READ_ONLY);
        return;
    }
    draft = accounts.of[account];
    show(account);
}

void edit_open_new(void)
{
    draft = (struct account){
        .is_timed = 1, .counter_or_period = USUAL_PERIOD,
        .digits = USUAL_DIGITS,
    };
    show(NEW_ACCOUNT);
}
