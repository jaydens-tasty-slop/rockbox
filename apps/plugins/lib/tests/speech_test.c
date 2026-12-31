/* SPDX-License-Identifier: GPL-2.0-or-later */
/* When the UI library speaks: after a key, also while the display is off and
 * nothing is drawn */
#include "../../testing/check.h"
#include "../ui/ui_internal.h"

/* ---- the player, and an app with one button that slides in ---- */

static volatile long tick;
static struct user_settings settings = { .talk_menu = true };
static bool dark, damage;
static long moves_until;
static bool moves;                      /* as the last draw left it */
static int draws;
static char said[200];

static size_t copy_text(char *to, const char *from, size_t size)
{
    return snprintf(to, size, "%s", from);
}

const struct speech_api speech_api = { &tick, &settings, copy_text, strlen,
                                       memset };
struct ui_metrics ui_metrics = { .text = 10 };

#define BUTTON 7
static const struct rect button = { 0, 0, 50, 20 };

void ui_draw_unseen(void)
{
    draws++;
    ui_speech_target(button, BUTTON);
    if (ui_speech_reads())
        ui_speech_text(button, tick < moves_until ? "moving" : "there");
    if (dark)                           /* else the frames find out */
        moves = tick < moves_until;
}

bool ui_is_dark(void) { return dark; }
bool ui_damage_pending(void) { return damage; }
bool ui_is_animating(void) { return moves; }
bool ui_focus_shown(void) { return true; }
int ui_focus(void) { return BUTTON; }
int ui_pressed(void) { return 0; }
bool ui_has_targets(void) { return true; }
int ui_target_at(int x, int y) { (void)x; (void)y; return BUTTON; }

void ui_speak(const char *text, bool of_day)
{
    (void)of_day;
    strcat(strcat(said, text), ".");
}
void ui_speak_now(const char *text) { ui_speak(text, false); }
void ui_speak_shown_now(const char *text) { ui_speak(text, false); }
const char *ui_spoken_text(const char *text) { return text; }
bool ui_texts_are_translated(void) { return false; }
void ui_speak_cut(void) {}
void ui_speak_next(void) {}
int ui_speak_wait(void) { return -1; }
unsigned ui_speech_hash(const char *text)
{
    unsigned hash = 0;

    while (*text)
        hash = hash * 31 + (unsigned char)*text++;
    return hash;
}

/* ---- the tests ---- */

/* The loop for so many ticks: how often it ran */
static int run(int ticks)
{
    long end = tick + ticks;
    int runs = 0;

    while (tick <= end && runs < 1000) {
        ui_speech_run();
        runs++;
        int wait = ui_speech_wait();
        if (wait < 0)
            break;
        tick += wait;
    }
    tick = end;
    return runs;
}

static void press(int moves_for)
{
    said[0] = '\0';
    draws = 0;
    moves = moves_for > 0;
    moves_until = tick + moves_for;
    ui_speech_key();
    ui_speech_repeat();
}

static void test_light(void)
{
    dark = false;
    damage = true;
    press(0);
    ui_speech_run();
    CHECK_TEXT(said, "");               /* it is drawn first */
    damage = false;
    run(HZ);
    CHECK_TEXT(said, "there.");
}

static void test_dark(void)
{
    dark = damage = true;               /* the damage stays */
    press(0);
    CHECK(run(HZ) <= 2);                /* and the loop sleeps */
    CHECK_TEXT(said, "there.");
}

static void test_dark_and_moving(void)
{
    dark = damage = true;
    press(HZ / 2);
    CHECK(run(2 * HZ) <= 6);
    CHECK_TEXT(said, "moving.there.");
}

static void test_voice_off(void)
{
    dark = damage = true;
    settings.talk_menu = false;
    press(HZ / 2);
    CHECK(run(2 * HZ) <= 2);
    CHECK_TEXT(said, "");
    CHECK_NUMBER(draws, 0);
    settings.talk_menu = true;
}

int main(void)
{
    test_light();
    test_dark();
    test_dark_and_moving();
    test_voice_off();
    return check_result();
}
