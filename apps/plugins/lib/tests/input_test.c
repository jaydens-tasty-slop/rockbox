/* SPDX-License-Identifier: GPL-2.0-or-later */
/* What was pressed during long work: does it end the work, and does it reach
 * the screen afterwards? */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"
#include "input/player.h"

/* ---- the tests ---- */

static void press(long key)
{
    pressed[pressed_count++] = key;
    pressed[pressed_count++] = key | BUTTON_REL;
}

static bool left_does(const struct ui_event *event)
{
    return event->type == UI_KEY_LEFT;
}

/* The next event of this type reaches the screen */
static bool comes(enum ui_event_type type)
{
    struct ui_event event;

    while (ui_input_get(&event, 0) == UI_INPUT_EVENT)
        if (event.type == type)
            return true;
    return false;
}

static void test_idle_presses(long key, int count)
{
    ui_input_init();
    for (int i = 0; i < count; i++)
        press(key);
    CHECK(!ui_wants_away(left_does));
    press(BUTTON_LEFT);
    CHECK(ui_wants_away(left_does));
    CHECK(ui_wants_away(left_does));    /* until the screen has it */
    CHECK(comes(UI_KEY_LEFT));
    CHECK(!ui_wants_away(left_does));
}

static void test_all_at_once(void)
{
    ui_input_init();
    for (int i = 0; i < 5; i++)
        press(BUTTON_SELECT);
    press(BUTTON_LEFT);
    CHECK(ui_wants_away(left_does));
    CHECK(comes(UI_KEY_LEFT));
}

static void test_last_idle_press_stays(void)
{
    ui_input_init();
    press(BUTTON_DOWN);
    press(BUTTON_DOWN);
    press(BUTTON_DOWN);
    press(BUTTON_UP);
    CHECK(!ui_wants_away(left_does));
    CHECK(comes(UI_KEY_UP));
}

static void test_usb(void)
{
    struct ui_event event;

    ui_input_init();
    press(BUTTON_UP);
    press(BUTTON_UP);
    press(BUTTON_UP);
    pressed[pressed_count++] = SYS_USB_CONNECTED;
    CHECK(ui_wants_away(left_does));
    while (ui_input_get(&event, 0) == UI_INPUT_EVENT)
        CHECK_NUMBER(event.type, UI_KEY_UP);
    CHECK_NUMBER(pressed_count, 0);
}

static void send(long button)
{
    pressed[pressed_count++] = button;
}

static void test_interrupted_by_key(void)
{
    ui_input_init();
    CHECK(!ui_interrupted());
    send(BUTTON_SELECT | BUTTON_REPEAT);        /* held since before */
    send(BUTTON_SELECT | BUTTON_REL);
    CHECK(!ui_interrupted());
    send(BUTTON_NONE);
    CHECK(!ui_interrupted());
    press(BUTTON_DOWN);
    CHECK(ui_interrupted());
    CHECK(ui_interrupted());            /* all levels of the work hear it */
    CHECK(comes(UI_KEY_DOWN));
    CHECK(!ui_interrupted());
    press(BUTTON_DOWN);
    CHECK(ui_interrupted());
    ui_forget_presses();
    CHECK(!ui_interrupted());
    CHECK(!comes(UI_KEY_DOWN));
}

static bool never(const struct ui_event *event) { (void)event; return false; }
static bool by_wish(void) { return ui_wants_away(never); }

/* The core does something with it at once, and the work goes on. What the core
 * may have shown is drawn over. */
static void test_event_of_the_core(bool (*asks)(void), long event)
{
    ui_input_init();
    handled = 0;
    drawn_again = false;
    send(event);
    CHECK(!asks());
    CHECK_NUMBER(handled, event);
    CHECK_NUMBER(drawn_again, event != SYS_BATTERY_UPDATE &&
                              event != SYS_BT_VOLUME);
}

/* It waits until the work has ended, and nothing is taken after it */
static void test_system(bool (*asks)(void), long event, bool forget)
{
    struct ui_event next;

    ui_input_init();
    handled = 0;
    left_for_usb = false;
    send(event);
    send(SYS_BATTERY_UPDATE);
    CHECK(asks());
    CHECK(asks());
    CHECK_NUMBER(handled, 0);
    CHECK_NUMBER(pressed_count, 1);
    if (forget) {
        ui_forget_presses();
        CHECK_NUMBER(left_for_usb, event == SYS_USB_CONNECTED);
    } else {
        CHECK_NUMBER(ui_input_get(&next, 0) == UI_INPUT_USB,
                     event == SYS_USB_CONNECTED);
    }
    CHECK(handled);
    CHECK(!asks());
}

/* An app that has to give its memory back first gets USB before the core does;
 * all else is as for others */
static void test_app_leaves_before_usb(bool at_work)
{
    struct ui_event next;

    leaves_before_usb = true;
    ui_input_init();
    handled = 0;
    send(SYS_USB_CONNECTED);
    CHECK(!at_work || ui_interrupted());
    CHECK_NUMBER(ui_input_get(&next, 0), UI_INPUT_USB);
    CHECK_NUMBER(handled, 0);
    send(SYS_POWEROFF);
    CHECK(!at_work || ui_interrupted());
    CHECK(ui_input_get(&next, 0) != UI_INPUT_USB);
    CHECK_NUMBER(handled, SYS_POWEROFF);
    leaves_before_usb = false;
}

static void test_presses_dropped(void)
{
    ui_input_init();
    press(BUTTON_DOWN);
    CHECK(!ui_system_interrupted());
    CHECK(!comes(UI_KEY_DOWN));
}

/* ---- Up+Left: Home ---- */

static void test_chord(long first)
{
    ui_input_init();
    pressed[pressed_count++] = first;
    CHECK_NUMBER(next_type(), -1);      /* it waits for the other key */
    tick += 2;
    pressed[pressed_count++] = BUTTON_UP | BUTTON_LEFT;
    CHECK_NUMBER(next_type(), UI_INTERNAL_HOME);
    tick += HZ;
    CHECK_NUMBER(next_type(), -1);      /* and the first did nothing */
}

static void test_one_key_of_the_chord(void)
{
    ui_input_init();
    pressed[pressed_count++] = BUTTON_LEFT;
    CHECK_NUMBER(next_type(), -1);
    tick += HZ / 10;                    /* still down */
    CHECK_NUMBER(next_type(), UI_KEY_LEFT);
    CHECK_NUMBER(next_type(), -1);

    press(BUTTON_LEFT);                 /* let go at once */
    CHECK_NUMBER(next_type(), UI_KEY_LEFT);
    CHECK_NUMBER(next_type(), -1);
}

static void test_two_keys_in_turn(void)
{
    ui_input_init();
    press(BUTTON_UP);
    press(BUTTON_LEFT);
    CHECK_NUMBER(next_type(), UI_KEY_UP);
    CHECK_NUMBER(next_type(), UI_KEY_LEFT);
    CHECK_NUMBER(next_type(), -1);
}

/* Taps far quicker than a thumb's, each one looked for as it comes */
static void test_quick_taps(long key, int type, int ticks_down, int ticks_up)
{
    int events = 0;

    ui_input_init();
    for (int i = 0; i < 40; i++) {
        pressed[pressed_count++] = key;
        events += next_type() == type;
        tick += ticks_down;
        events += next_type() == type;
        pressed[pressed_count++] = key | BUTTON_REL;
        events += next_type() == type;
        tick += ticks_up;
        events += next_type() == type;
    }
    CHECK_NUMBER(events, 40);
}

/* A key held: its first step after the short wait, and each repeat at once */
static void test_held_key(void)
{
    struct ui_event event;

    ui_input_init();
    pressed[pressed_count++] = BUTTON_UP;
    CHECK_NUMBER(next_type(), -1);
    tick += HZ / 20;
    CHECK_NUMBER(next_type(), UI_KEY_UP);
    for (int i = 1; i <= 20; i++) {
        pressed[pressed_count++] = BUTTON_UP | BUTTON_REPEAT;
        CHECK_NUMBER(ui_input_get(&event, 0), UI_INPUT_EVENT);
        CHECK_NUMBER(event.type, UI_KEY_UP);
        CHECK_NUMBER(event.repeat, i);
    }
}

/* The centre held for `ticks` with the YP3's repeats: the first after 0.3 s,
 * then as far apart as they come */
static void test_held_centre(int ticks, int type)
{
    int came = -1;

    ui_input_init();
    pressed[pressed_count++] = BUTTON_SELECT;
    CHECK_NUMBER(next_type(), UI_INTERNAL_SELECT_DOWN);
    long pressed_at = tick;
    for (int held = 3 * HZ / 10; held <= ticks; held += 4 * HZ / 25) {
        tick = pressed_at + held;
        pressed[pressed_count++] = BUTTON_SELECT | BUTTON_REPEAT;
        int event = next_type();
        CHECK(event == -1 || came == -1);       /* once */
        came = event == -1 ? came : event;
    }
    tick = pressed_at + ticks;
    pressed[pressed_count++] = BUTTON_SELECT | BUTTON_REL;
    int let_go = next_type();
    CHECK(let_go == -1 || came == -1);
    CHECK_NUMBER(came == -1 ? let_go : came, type);
}

static void test_diagonals(void)
{
    ui_input_init();
    screen.diagonals = true;
    pressed[pressed_count++] = BUTTON_LEFT;
    CHECK_NUMBER(next_type(), UI_KEY_LEFT);     /* at once */
    pressed[pressed_count++] = BUTTON_UP | BUTTON_LEFT;
    CHECK_NUMBER(next_type(), -1);
    screen.diagonals = false;
}

/* How long a message of 2 s stays if a key is held from one tick to another.
 * The key's events are gone if it ended it, else they wait. */
static void test_message(int from, int until, int ends_after)
{
    ui_input_init();
    tick = 1000;
    held.key = BUTTON_SELECT;
    held.from = tick + from;
    held.until = tick + until;
    ui_splash(200, "Read this");
    CHECK_NUMBER(tick - 1000, ends_after);
    CHECK_NUMBER(status(), BUTTON_NONE);
    held.until = 0;
}

static void test_messages(void)
{
    test_message(0, 0, 200);
    CHECK_NUMBER(waiting(), 0);
    test_message(50, 65, 65);
    CHECK_NUMBER(waiting(), 0);
    CHECK(!comes(UI_KEY_SELECT));
    /* the press that led here doesn't end it, the next one does */
    test_message(-5, 20, 200);
    CHECK_NUMBER(waiting(), 1);         /* its release */

    ui_input_init();
    press(BUTTON_DOWN);
    left_for_usb = false;
    send(SYS_USB_CONNECTED);
    ui_splash(200, "Read this");
    CHECK_NUMBER(waiting(), 3);         /* for whoever asks next */
    CHECK(!left_for_usb);
    ui_input_init();
    long before = tick;
    ui_splash(0, "Working");
    CHECK_NUMBER(tick, before);
}

int main(void)
{
    test_chord(BUTTON_UP);
    test_chord(BUTTON_LEFT);
    test_chord(BUTTON_RIGHT);           /* the YP3-S's */
    test_one_key_of_the_chord();
    test_two_keys_in_turn();
    test_held_key();
    test_held_centre(HZ / 10, UI_KEY_SELECT);
    test_held_centre(HZ / 2, UI_KEY_SELECT);
    test_held_centre(9 * HZ / 10, UI_KEY_SELECT_LONG);
    test_held_centre(3 * HZ, UI_KEY_SELECT_LONG);
    for (int down = 1; down <= 12; down++) {
        test_quick_taps(BUTTON_UP, UI_KEY_UP, down, 1);
        test_quick_taps(BUTTON_LEFT, UI_KEY_LEFT, down, 12 - down);
    }
    test_diagonals();
    for (int count = 0; count < 8; count++)
    {
        test_idle_presses(BUTTON_UP, count);
        test_idle_presses(BUTTON_SELECT, count);    /* two events each */
    }
    test_all_at_once();
    test_last_idle_press_stays();
    test_usb();
    test_interrupted_by_key();
    test_presses_dropped();
    bool (*const asks[])(void) = { ui_interrupted, by_wish,
                                   ui_system_interrupted };
    for (int i = 0; i < 3; i++) {
        test_event_of_the_core(asks[i], SYS_BATTERY_UPDATE);
        test_event_of_the_core(asks[i], SYS_CHARGER_CONNECTED);
        test_event_of_the_core(asks[i], SYS_PHONE_UNPLUGGED);
        test_event_of_the_core(asks[i], SYS_BT_VOLUME);
        test_event_of_the_core(asks[i], SYS_SPLASH);
        for (int forget = 0; forget < 2; forget++) {
            test_system(asks[i], SYS_USB_CONNECTED, forget);
            test_system(asks[i], SYS_POWEROFF, forget);
            test_system(asks[i], SYS_REBOOT, forget);
        }
    }
    test_app_leaves_before_usb(false);
    test_app_leaves_before_usb(true);
    test_messages();
    return check_result();
}
