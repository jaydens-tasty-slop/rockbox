/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An app that needs the screen while one of Rockbox's own is open. Only the
 * apps that use ui_close_menus_when() have this file in them. */
#include "ui_internal.h"
#include "../display_text.h"

#define LOOK_TICKS (HZ / 2)

/* It is Back in every screen of Rockbox's. The YP3 has no such key of its own,
 * but a game controller's. */
#ifdef HAVE_PAD_BUTTONS
#define CLOSING_KEY BUTTON_PAD_B
#else
#define CLOSING_KEY BUTTON_BACK
#endif

/* In the keyboard that one deletes a letter. This one is its Done, so that
 * nothing typed is lost. */
#ifdef HAVE_PAD_BUTTONS
#define DONE_KEY BUTTON_PAD_MENU
#define DONE_IS_HELD false
#else
#ifdef BUTTON_SELECT
#define DONE_KEY BUTTON_SELECT
#else
#define DONE_KEY BUTTON_PLAY
#endif
#define DONE_IS_HELD true
#endif

static bool (*app_needs_screen)(void);
static bool must_close;                 /* since the last look */
static long next_look;

/* true: this was a look, and the app needs the screen */
static bool look(void)
{
    if (TIME_BEFORE(*rb->current_tick, next_look))
        return false;
    next_look = *rb->current_tick + LOOK_TICKS;
    must_close = app_needs_screen();
    if (must_close)
        ui_log("needs screen");
    return must_close;
}

/* It does nothing while USB has the player. A question takes no answer in the
 * dark. */
static void close_screen(void)
{
    int key = ui_keyboard_is_open ? DONE_KEY : CLOSING_KEY;

    if (ui_keyboard_is_open) {          /* its text may be a secret: the
                                         * light waits for the next screen */
        rb->lcd_clear_display();
        rb->lcd_update();
        ui_dark_draw_later();
    }
    rb->backlight_on();
    if (rb->button_queue_count())
        return;                         /* it is to be read there, not later */
    rb->button_queue_post(key, 0);
    if (ui_keyboard_is_open && DONE_IS_HELD)
        rb->button_queue_post(key | BUTTON_REPEAT, 0);
    rb->button_queue_post(key | BUTTON_REL, 0);
}

/* A screen of Rockbox's is about to wait for a key */
static void before_key(unsigned short id, void *data)
{
    (void)id;
    (void)data;
    if (look())
        close_screen();
}

void ui_close_menus_when(bool (*needs_screen)(void))
{
    app_needs_screen = needs_screen;
    if (needs_screen)
        rb->add_event(GUI_EVENT_ACTIONUPDATE, before_key);
    else
        rb->remove_event(GUI_EVENT_ACTIONUPDATE, before_key);
}

/* ---- menus: they close also when the keys are locked ---- */

static menu_callback_type own_callback;         /* the menu's, or NULL */

static int close_if_needed(int action, const struct menu_item_ex *menu,
                           struct gui_synclist *list)
{
    if (own_callback)
        action = own_callback(action, menu, list);
    return must_close ? ACTION_STD_CANCEL : action;
}

int ui_run_menu(const struct menu_item_ex *menu, int *selected)
{
    struct menu_callback_with_desc description = *menu->callback_and_desc;
    struct menu_item_ex closing_menu = {
        menu->flags, { .strings = menu->strings },
        { .callback_and_desc = &description }
    };
    struct viewport place[NB_SCREENS];

    own_callback = description.menu_callback;
    description.menu_callback = close_if_needed;
    must_close = false;
    return rb->do_menu(&closing_menu, selected, ui_menu_place(place), false);
}

/* ---- the text of help and about ---- */

bool display_text_wait(void)
{
    while (true) {
        long button = rb->button_get_w_tmo(LOOK_TICKS);

        if (rb->default_event_handler(button) == SYS_USB_CONNECTED)
            return true;
        look();
        if (must_close)
            return false;
        if (display_text_answered(button))
            return false;
    }
}
