/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Menu, Back and the centre in a game (game_keys in struct ui_screen) and
 * elsewhere, a controller's A and B, and what a key that is still held does
 * when the screen changes */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"
#include "input/player.h"

static void go_to(bool game) { screen.game_keys = game; }

static void start(bool game)
{
    ui_input_init();
    go_to(game);
}

/* One button of the queue comes to this event, or to none (-1) */
static void gives(long button, int type)
{
    pressed[pressed_count++] = button;
    CHECK_NUMBER(next_type(), type);
    CHECK_NUMBER(next_type(), -1);
}

/* Held for so many ticks, it repeats; what came of it, -1 for nothing */
static int hold(long key, int ticks)
{
    int came = -1;

    for (int i = 0; i < ticks; i += 5) {
        tick += 5;
        pressed[pressed_count++] = key | BUTTON_REPEAT;
        int type = next_type();
        CHECK(type == -1 || came == -1);        /* once */
        came = type == -1 ? came : type;
    }
    return came;
}

/* At once, and nothing more however long it is held */
static void test_a_and_b(long key, int type)
{
    start(true);
    gives(key, type);
    CHECK_NUMBER(hold(key, 3 * HZ), -1);
    gives(key | BUTTON_REL, -1);
    gives(key, type);
    gives(key | BUTTON_REL, -1);
}

static void test_centre(void)
{
    start(true);
    gives(BUTTON_SELECT, -1);
    CHECK_NUMBER(hold(BUTTON_SELECT, HZ / 2), -1);
    gives(BUTTON_SELECT | BUTTON_REL, UI_KEY_SELECT);

    gives(BUTTON_SELECT, -1);
    CHECK_NUMBER(hold(BUTTON_SELECT, 7 * HZ / 10), -1);
    CHECK_NUMBER(hold(BUTTON_SELECT, 5), UI_KEY_BACK);
    CHECK_NUMBER(hold(BUTTON_SELECT, 3 * HZ), -1);
    gives(BUTTON_SELECT | BUTTON_REL, -1);
}

/* Without the flag all is as ever */
static void test_elsewhere(void)
{
    start(false);
    gives(BUTTON_MENU, -1);
    gives(BUTTON_MENU | BUTTON_REL, UI_KEY_MENU);
    gives(BUTTON_BACK, -1);
    gives(BUTTON_BACK | BUTTON_REL, UI_KEY_BACK);
    gives(BUTTON_BACK, -1);
    CHECK_NUMBER(hold(BUTTON_BACK, HZ / 2), -1);
    gives(BUTTON_BACK | BUTTON_REL, UI_KEY_BACK);
    gives(BUTTON_BACK, -1);
    CHECK_NUMBER(hold(BUTTON_BACK, 9 * HZ / 10), UI_INTERNAL_HOME);
    gives(BUTTON_BACK | BUTTON_REL, -1);
    gives(BUTTON_SELECT, UI_INTERNAL_SELECT_DOWN);
    CHECK_NUMBER(hold(BUTTON_SELECT, 2 * HZ), UI_KEY_SELECT_LONG);
    gives(BUTTON_SELECT | BUTTON_REL, -1);
    gives(BUTTON_PAD_A, UI_INTERNAL_SELECT_DOWN);
    gives(BUTTON_PAD_A | BUTTON_REL, UI_KEY_SELECT);
    gives(BUTTON_PAD_B, UI_KEY_BACK);
}

static void test_controller(void)
{
    test_a_and_b(BUTTON_PAD_A, UI_KEY_A);
    test_a_and_b(BUTTON_PAD_B, UI_KEY_B);
    gives(BUTTON_PAD_MENU, UI_KEY_MENU);
    gives(BUTTON_PAD_HOME, UI_INTERNAL_HOME);
}

/* The key goes down on one screen, and is held and let go on another */
static void test_screen_changes(long key, bool from_game)
{
    start(from_game);
    pressed[pressed_count++] = key;
    while (next_type() != -1)
        ;
    go_to(!from_game);
    CHECK_NUMBER(hold(key, 3 * HZ), -1);
    gives(key | BUTTON_REL, -1);
}

/* The held centre asks "Leave the game?": it mustn't answer too */
static void test_question(void)
{
    start(true);
    gives(BUTTON_SELECT, -1);
    CHECK_NUMBER(hold(BUTTON_SELECT, HZ), UI_KEY_BACK);
    go_to(false);
    CHECK_NUMBER(hold(BUTTON_SELECT, 3 * HZ), -1);
    gives(BUTTON_SELECT | BUTTON_REL, -1);
    gives(BUTTON_SELECT, UI_INTERNAL_SELECT_DOWN);      /* the answer */
    gives(BUTTON_SELECT | BUTTON_REL, UI_KEY_SELECT);
}

int main(void)
{
    static const long keys[] = {
        BUTTON_SELECT, BUTTON_MENU, BUTTON_BACK, BUTTON_PAD_A, BUTTON_PAD_B
    };

    test_a_and_b(BUTTON_MENU, UI_KEY_A);
    test_a_and_b(BUTTON_BACK, UI_KEY_B);
    test_centre();
    test_elsewhere();
    test_controller();
    for (unsigned i = 0; i < ARRAYLEN(keys); i++) {
        test_screen_changes(keys[i], true);
        test_screen_changes(keys[i], false);
    }
    test_question();
    return check_result();
}
