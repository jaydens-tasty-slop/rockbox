/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Dice: rolls any mix of dice, tosses a coin, picks a number. This file is
 * what the screens share. */
#include "dice.h"
#include "dice_state.h"
#include "safe_file.h"
#include "plugintexts/tabletop_english.h"
#ifdef HAVE_ACCELEROMETER
#include "lib/tilt/tilt.h"
#endif

int dice_menu(const char *title, const char *const *entries, int count)
{
    const struct ui_app_menu menu = {
        .title = title, .entries = entries, .count = count,
        .help = ui_tr(TABLETOP_DICE_HELP),
#ifdef HAVE_ACCELEROMETER
        .help_part = ui_tr(TABLETOP_DICE_HELP_SHAKE),
#else
        .help_part = "",
#endif
        .about = ui_tr(TABLETOP_DICE_ABOUT),
    };

    return ui_app_menu(&menu);
}

void write_range(char *text, size_t size, int lowest, int highest)
{
    char from[8], to[8];

    rb->snprintf(from, sizeof(from), "%d", lowest);
    rb->snprintf(to, sizeof(to), "%d", highest);
    ui_format(text, size, ui_tr(TABLETOP_RANGE), from, to);
}

void write_roll_parts(char *text, size_t size, const struct roll *roll)
{
    size_t length = 0;
    int dice = set_dice(&roll->set), modifier = roll->set.modifier;

    for (int die = 0; die < dice && length < size; die++)
        length += rb->snprintf(text + length, size - length,
                               die ? " + %d" : "%d", roll->values[die]);
    if (modifier && length < size)
        rb->snprintf(text + length, size - length, " %c %d",
                     modifier < 0 ? '-' : '+', abs(modifier));
}

/* ---- shaking ---- */

#ifdef HAVE_ACCELEROMETER
/* With the screen dark the player is in a pocket: that isn't a roll, nor is
 * taking it out. So often it is looked whether it is lit again. */
#define DARK_HZ 2

bool dice_was_shaken(void)
{
    static int settling;        /* readings to pass over */
    bool shaken;

    if (!rb->is_backlight_on(false)) {
        settling = TILT_HZ / 2;
        return false;
    }
    tilt_update();
    shaken = tilt_was_shaken();
    if (settling == 0)
        return shaken;
    settling--;
    return false;
}

int dice_shake_rate(void)
{
    if (state.no_shaking || !tilt_has_sensor())
        return 0;
    return rb->is_backlight_on(false) ? TILT_HZ : DARK_HZ;
}
#else
bool dice_was_shaken(void)
{
    return false;
}

int dice_shake_rate(void)
{
    return 0;
}
#endif

/* ---- */

static void leave(enum plugin_status status)
{
    (void)status;
    state_save();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app dice = {
        .name = "dice", .first = &dice_roll_screen, .leave = leave,
        .texts = &tabletop_texts,
    };

    (void)parameter;
    state_load();
    ui_texts_load(dice.texts);
    if (safe_file_is_unread())
        rb->splash(3 * HZ, ui_tr(TABLETOP_DICE_UNREAD));
#ifdef HAVE_ACCELEROMETER
    tilt_start();
#endif
    return ui_run(&dice);
}
