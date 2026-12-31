/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The master password: asked for to open the list, chosen for a new one, or
 * changed. */
#include "keybox.h"
#include "field.h"
#include "keyboard.h"

enum { ID_SHOW = 1 };

enum step { STEP_OPEN, STEP_AGAIN, STEP_OLD, STEP_NEW, STEP_REPEAT };

static enum step step;
static char typed[FIELD_SIZE], first[FIELD_SIZE];
static bool is_shown;
static const char *message;             /* in place of the text; or NULL */

void password_forget(void)
{
    wipe(typed, sizeof(typed));
    wipe(first, sizeof(first));
    is_shown = false;
}

static void begin(enum step the_step, const char *the_message)
{
    step = the_step;
    message = the_message;
    wipe(typed, sizeof(typed));
    is_shown = false;
    keyboard_begin();
    ui_redraw();
    if (message)
        ui_say(message);
}

/* ---- drawing ---- */

static struct rect field_area(struct rect *area)
{
    return rect_cut_top(area, MAX(ui_metrics.text + 2 * ui_metrics.gap,
                                  ui_metrics.target));
}

/* The end of a text too long for the field */
static void draw_typed(struct rect r)
{
    const char *text = typed;

    while (*text && ui_text_width(text) > r.w)
        text++;
    ui_text(r, text, ui_colors.text, UI_LEFT);
}

static void draw_show_button(struct rect *r)
{
    const char *show = ui_tr(KEYBOX_SHOW), *hide = ui_tr(KEYBOX_HIDE);
    int widest = MAX(ui_text_width(show), ui_text_width(hide));

    ui_button(rect_cut_right(r, widest + 2 * ui_metrics.gap),
              is_shown ? hide : show, UI_SECONDARY, ID_SHOW);
    rect_cut_right(r, ui_metrics.gap);
}

static void draw_field(struct rect r)
{
    if (!message)                       /* it needs the room, and there is
                                         * nothing to show */
        draw_show_button(&r);
    ui_card(r, 0);
    r = rect_inset(r, ui_metrics.gap, 0);
    if (message)
        ui_text(r, ui_line_that_fits(r.w, message,
                    ui_tr(step == STEP_NEW ? KEYBOX_NO_MATCH : KEYBOX_WRONG)),
                ui_colors.negative, UI_LEFT);
    else if (is_shown)
        draw_typed(r);
    else if (!ui_is_read())
        draw_dots(r, count_characters(typed), ui_colors.text);
}

static void draw(void)
{
    static const ui_text_id titles[][2] = {
        [STEP_OPEN] = { KEYBOX_MASTER_PASSWORD, KEYBOX_PASSWORD },
        [STEP_AGAIN] = { KEYBOX_MASTER_PASSWORD, KEYBOX_PASSWORD },
        [STEP_OLD] = { KEYBOX_OLD_PASSWORD, KEYBOX_OLD_PASSWORD_SHORT },
        [STEP_NEW] = { KEYBOX_NEW_PASSWORD, KEYBOX_NEW_PASSWORD_SHORT },
        [STEP_REPEAT] = { KEYBOX_REPEAT_PASSWORD,
                          KEYBOX_REPEAT_PASSWORD_SHORT },
    };
    struct rect area = ui_screen_area();

    draw_title(&area, ui_tr(titles[step][0]), ui_tr(titles[step][1]));
    draw_field(field_area(&area));
    rect_cut_top(&area, ui_metrics.gap);
    keyboard_draw(area);
}

/* ---- typing ---- */

/* Only the field changes, so that fast typing keeps up */
static void redraw_field(void)
{
    struct rect area = ui_screen_area();

    rect_cut_top(&area, ui_metrics.header);
    ui_redraw_rect(field_area(&area));
}

static void type(char c)
{
    size_t length = rb->strlen(typed);

    message = NULL;
    if (length + 1 < sizeof(typed)) {
        typed[length] = c;
        typed[length + 1] = '\0';
    } else
        ui_toast(ui_tr(KEYBOX_TOO_LONG));
    redraw_field();
}

static void delete_last(void)
{
    size_t length = rb->strlen(typed);

    message = NULL;
    while (length > 0) {
        char removed = typed[--length];
        typed[length] = '\0';
        if (!ui_utf8_is_inside(&removed))
            break;
    }
    redraw_field();
}

/* ---- OK ---- */

static void open_list(void)
{
    switch (vault_open(typed)) {
    case VAULT_OPENED:
        password_forget();
        show_at_bottom(&list_screen);
        break;
    case VAULT_WRONG_PASSWORD:
        begin(STEP_OPEN, ui_tr(KEYBOX_WRONG_PASSWORD));
        break;
    case VAULT_UNREADABLE:
        begin(STEP_OPEN, NULL);
        ui_toast(ui_tr(UI_SMALL ? KEYBOX_FILE_UNREADABLE_SHORT
                                : KEYBOX_FILE_UNREADABLE));
        break;
    }
}

static void check_again(void)
{
    if (vault_has_password(typed)) {
        password_forget();
        ui_pop();
    } else
        begin(STEP_AGAIN, ui_tr(KEYBOX_WRONG_PASSWORD));
}

static void check_old(void)
{
    if (vault_has_password(typed))
        begin(STEP_NEW, NULL);
    else
        begin(STEP_OLD, ui_tr(KEYBOX_WRONG_PASSWORD));
}

static void take_new(void)
{
    if (!typed[0]) {
        ui_toast(ui_tr(KEYBOX_TYPE_FIRST));
        return;
    }
    rb->strlcpy(first, typed, sizeof(first));
    begin(STEP_REPEAT, NULL);
}

/* The file is written at once, even if it has no entries yet */
static void take_repeated(void)
{
    bool is_change = vault.is_open;
    enum vault_result result;

    if (rb->strcmp(first, typed)) {
        wipe(first, sizeof(first));
        begin(STEP_NEW, ui_tr(UI_SMALL ? KEYBOX_DIFFERENT_SHORT
                                       : KEYBOX_DIFFERENT));
        return;
    }
    result = is_change ? vault_change_password(typed) : vault_create(typed);
    if (!is_done(result))
        return;
    password_forget();
    if (is_change)
        ui_pop();
    else
        show_at_bottom(&list_screen);
    if (result == VAULT_SAVED)
        ui_toast(ui_tr(is_change ? KEYBOX_CHANGED : KEYBOX_SAVED));
}

static void done(void)
{
    static void (*const actions[])(void) = {
        [STEP_OPEN] = open_list, [STEP_AGAIN] = check_again,
        [STEP_OLD] = check_old,
        [STEP_NEW] = take_new, [STEP_REPEAT] = take_repeated,
    };

    actions[step]();
}

/* ---- events ---- */

/* Rockbox's keyboard has all other characters */
static void type_others(void)
{
    char text[FIELD_SIZE];

    if (!ui_confirm(ui_tr(KEYBOX_OTHER_ASK)))
        return;
    rb->strlcpy(text, typed, sizeof(text));
    if (type_in_rockbox(text, sizeof(text))) {
        rb->strlcpy(typed, text, sizeof(typed));
        message = NULL;
    }
    wipe(text, sizeof(text));
}

/* Reset is first: a second tap on its row lands on ask_reset()'s "No" */
static void open_menu(void)
{
    const char *const entries[] = { ui_tr(KEYBOX_RESET),
                                    ui_tr(KEYBOX_OTHER_CHARACTERS) };
    int first = step == STEP_OPEN ? 0 : 1;
    int chosen = keybox_menu(entries + first, ARRAYLEN(entries) - first);

    if (chosen < 0)
        return;
    if (chosen + first == 0)
        ask_reset();
    else
        type_others();
}

static void press(int target)
{
    int key = keyboard_key(target);

    if (target == ID_SHOW) {
        is_shown = !is_shown;
        redraw_field();
    } else if (key == KEYBOARD_DELETE)
        delete_last();
    else if (key == KEYBOARD_DONE)
        done();
    else if (key != KEYBOARD_NONE)
        type(key);
}

static bool event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE)
        press(event->target);
    else if (event->type == UI_KEY_MENU)
        open_menu();
    else {
        if (event->type == UI_KEY_BACK && step == STEP_AGAIN) {
            if (ui_confirm(ui_tr(KEYBOX_LOCK_ASK)))
                lock_now();
            return true;
        }
        if (event->type == UI_KEY_BACK)
            password_forget();
        return false;
    }
    return true;
}

static void enter_unlock(void)
{
    begin(STEP_OPEN, NULL);
}

const struct ui_screen unlock_screen = {
    .name = "unlock", .enter = enter_unlock, .draw = draw, .event = event,
    .grid = true, .is_private = true,
};

static void open_with(enum step the_step)
{
    static const struct ui_screen password_screen = {
        .name = "password", .draw = draw, .event = event, .grid = true,
        .is_private = true,
    };

    password_forget();
    ui_push(&password_screen);
    begin(the_step, NULL);
}

void password_open_new(void)
{
    open_with(STEP_NEW);
}

/* The change stays in memory meanwhile, not encrypted, as does the list:
 * screen_edit.c's draft. lock_now() and leaving wipe it. */
void password_open_again(void)
{
    ui_forget_said();
    rb->lcd_clear_display();            /* as in lock_now() */
    if (password_is_asked_again())
        begin(STEP_AGAIN, NULL);
    else
        open_with(STEP_AGAIN);
}

bool password_is_asked_again(void)
{
    return vault.is_open && step == STEP_AGAIN &&
           ui_current()->is_private;
}

void password_open_change(void)
{
    open_with(STEP_OLD);
}
