/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keybox: passwords behind one master password. */
#include "keybox.h"
#include "lib/ui/ui_kept_widths.h"
#include "plugintexts/keybox_english.h"

/* With few colours: a screen in 4 strips, not 14. Each strip reads the
 * keyboard's letters from the card again, as they are more than the core can
 * keep. The strip is 38 KB of the 128 that a plugin has to itself; 3 strips
 * would leave too little room for translations. */
UI_STRIP_ROWS(80);

#define LOCKS_AFTER (60 * HZ)           /* in the dark */
#define POLL_HZ     2                   /* while the list is open */

/* ---- the bottom of the stack ---- */

static const struct ui_screen *bottom;

void show_at_bottom(const struct ui_screen *screen)
{
    while (ui_current() != bottom)
        ui_pop();
    bottom = screen;
    ui_replace(screen);
    ui_set_poll_rate(vault.is_open ? POLL_HZ : 0);
}

const struct ui_screen *screen_for_file(void)
{
    return vault_look() == FILE_LOCKED ? &unlock_screen : &start_screen;
}

/* ---- locking ---- */

static bool must_lock;                  /* the next poll does it */
static bool must_ask;                   /* or only asks: it keeps changes */
static bool is_dark;
static long dark_since;
static bool had_usb;                    /* a charger, or a computer */
static bool keyboard_is_open;           /* Rockbox's */

static void forget_all(void)
{
    vault_lock();
    password_forget();
    edit_forget();
    ui_forget_said();
}

void lock_now(void)
{
    must_lock = false;
    forget_all();
    rb->lcd_clear_display();            /* for a display that goes on before
                                         * the next screen is drawn */
    show_at_bottom(screen_for_file());
}

/* It asks again but once, unless Rockbox's keyboard then shows the password */
static void watch_the_dark(void)
{
    if (rb->is_backlight_on(false) || !vault.is_open ||
        (password_is_asked_again() && !keyboard_is_open)) {
        is_dark = false;
        return;
    }
    if (!is_dark) {
        is_dark = true;
        dark_since = *rb->current_tick;
    }
    if (TIME_AFTER(*rb->current_tick, dark_since + LOCKS_AFTER))
        must_lock = must_ask = true;
}

static void poll(void)
{
    had_usb = rb->usb_inserted();
    watch_the_dark();
    if (must_lock && edit_has_changes() &&
        (must_ask || !password_is_asked_again())) {
        must_lock = false;
        if (must_ask)
            password_open_again();
    }
    must_ask = false;
    if (must_lock) {
        ui_log("locked");
        lock_now();
    }
}

static void lock_soon(void)
{
    must_lock = true;
    ui_set_poll_rate(POLL_HZ);
}

static void forget_and_lock_soon(void)
{
    forget_all();
    lock_soon();
}

/* One of Rockbox's screens is open. If a computer takes the card meanwhile,
 * only this hears of it; it can't be told from a charger. true: the screen has
 * to close. Only the keyboard does, which can show a password. What was typed in
 * it is kept: then the entry has unsaved changes, and Keybox doesn't lock,
 * unless it's asking for the password already. */
static bool menu_must_close(void)
{
    watch_the_dark();
    if (rb->usb_inserted() && !had_usb) {
        if (keyboard_is_open)
            lock_soon();
        else if (!edit_has_changes() || password_is_asked_again())
            forget_and_lock_soon();
    }
    return must_lock && keyboard_is_open;
}

bool type_in_rockbox(char *text, size_t size)
{
    bool is_typed;

    keyboard_is_open = true;
    is_typed = ui_edit_text(text, size);
    keyboard_is_open = false;
    return is_typed;
}

/* Switching off can still fail: then the app goes on, locked */
static void leave(enum plugin_status status)
{
    (void)status;
    forget_and_lock_soon();
}

/* ---- the menu ---- */

int keybox_menu(const char *const *entries, int count)
{
    const struct ui_app_menu menu = {
        .title = "Keybox", .entries = entries, .count = count,
        .help = ui_tr(KEYBOX_HELP), .about = ui_tr(KEYBOX_ABOUT),
    };

    return ui_app_menu(&menu);
}

bool plain_menu_event(const struct ui_event *event)
{
    if (event->type != UI_KEY_MENU)
        return false;
    keybox_menu(NULL, 0);
    return true;
}

/* Not ui_confirm(): there Select says yes, and Select has just opened this */
void ask_reset(void)
{
    const char *const answers[] = { ui_tr(KEYBOX_KEEP),
                                    ui_tr(KEYBOX_DELETE_ALL) };

    if (ui_choose(ui_tr(KEYBOX_RESET_ASK), answers, ARRAYLEN(answers), 0) != 1)
        return;
    if (!vault_reset()) {
        ui_toast_long(ui_tr(UI_SMALL ? KEYBOX_NOT_DELETED_SHORT
                                     : KEYBOX_NOT_DELETED));
        return;
    }
    lock_now();
    ui_toast(ui_tr(KEYBOX_ALL_DELETED));
}

/* ---- saving ---- */

bool may_change(void)
{
    return !vault.is_read_only || is_done(VAULT_READ_ONLY);
}

bool may_save(void)
{
    return may_change() &&
           (!vault.is_cut_off || ui_confirm(ui_tr(KEYBOX_SAVE_DAMAGED)));
}

bool is_done(enum vault_result result)
{
    static const ui_text_id reasons[] = {
        [VAULT_NOT_SAVED] = UI_SMALL ? KEYBOX_NOT_SAVED_SHORT
                                     : KEYBOX_NOT_SAVED,
        [VAULT_HALF_SAVED] = UI_SMALL ? KEYBOX_HALF_SAVED_SHORT
                                      : KEYBOX_HALF_SAVED,
        [VAULT_READ_ONLY] = UI_SMALL ? KEYBOX_READ_ONLY_SHORT
                                     : KEYBOX_READ_ONLY,
        [VAULT_CHANGED_OUTSIDE] = UI_SMALL ? KEYBOX_FILE_CHANGED_SHORT
                                           : KEYBOX_FILE_CHANGED,
    };

    if (result == VAULT_SAVED)
        return true;
    if (result == VAULT_CHANGED_OUTSIDE)
        lock_now();
    ui_toast_long(ui_tr(reasons[result]));
    return result == VAULT_HALF_SAVED;
}

/* ---- */

/* Home and Now Playing leave as well */
static bool may_leave(void)
{
    return !edit_has_changes() || ui_confirm(ui_tr(KEYBOX_DISCARD_ASK));
}

enum plugin_status plugin_start(const void *parameter)
{
    static struct ui_app keybox = {
        .name = "keybox", .leave = leave, .may_leave = may_leave,
        .poll = poll, .texts = &keybox_texts,
    };
    enum plugin_status status;

    (void)parameter;
    keybox.first = bottom = screen_for_file();
    ui_close_menus_when(menu_must_close);
    status = ui_run(&keybox);
    ui_close_menus_when(NULL);
    return status;
}
