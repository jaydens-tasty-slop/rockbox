/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "arguments.h"
#include "player.h"
#include "lib/arg_helper.h"
#include "lib/ui/ui_texts.h"
#include "plugintexts/pitch.h"

static struct {
    int speed, pitch;                   /* 0: not given */
    bool is_quiet, opens_screen;
} given;

/* The number in hundredths; 0: there is none, or it is negative */
static int read_hundredths(const char **text)
{
    long whole = 0, fraction = 0;

    if (!longnum_parse(text, &whole, &fraction) || whole < 0 || whole > 1000)
        return 0;
    return whole * PERCENT +
           fraction / (ARGPARSE_FRAC_DEC_MULTIPLIER / PERCENT);
}

static void read_stretch_switch(const char **text)
{
    bool allow;

    /* bool_parse() would read past the end */
    if (**text == '\0' || !bool_parse(text, &allow))
        return;
    allow = player_allow_stretch(allow) && allow;
    if (!given.is_quiet)
        rb->splashf(HZ, ui_tr(allow ? PITCH_STRETCH_IS_ON
                                    : PITCH_STRETCH_IS_OFF));
}

static int read_argument(char letter, const char **text, void *context)
{
    (void)context;
    if (**text == '=')
        (*text)++;
    switch (letter | 0x20) {            /* lower case */
    case 'q':
        given.is_quiet = true;
        break;
    case 'g':
        given.opens_screen = true;
        break;
    case 'p':
        given.pitch = read_hundredths(text);
        break;
    case 's':
        given.speed = read_hundredths(text);
        break;
    case 'k':
        read_stretch_switch(text);
        break;
    default:
        rb->splashf(HZ, ui_tr(PITCH_UNKNOWN_SWITCH), letter);
        break;
    }
    return 1;
}

static void show_percent(int name, int value)
{
    if (!given.is_quiet)
        rb->splashf(HZ, "%s: %d%s%02d%%", ui_tr(name), value / PERCENT,
                    ui_tr(UI_DECIMAL_SIGN), value % PERCENT);
}

bool arguments_run(const char *arguments)
{
    argparse(arguments, -1, NULL, read_argument);

    struct tuning tuning = player_get();
    /* a speed of its own needs time stretch */
    bool sets_speed = given.speed && player_can_stretch();
    if (sets_speed)
        tuning.apart = true;
    /* the old speed must not limit the new pitch */
    if (sets_speed && given.pitch)
        tuning.speed = given.pitch;
    if (given.pitch) {
        tuning_set_pitch(&tuning, given.pitch);
        show_percent(PITCH_PITCH, tuning.pitch);
    }
    if (sets_speed) {
        tuning_set_speed(&tuning, given.speed);
        show_percent(PITCH_SPEED, tuning.speed);
    }
    player_set(&tuning);
    return given.opens_screen;
}
