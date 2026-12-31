/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The app's menu: the settings with their values. */
#include "lamp.h"
#include "sleep_timer.h"
#include "state.h"
#include "lang.h"

#define LABEL_SIZE   64
#define MOST_OPTIONS MAX((int)SIGNAL_COUNT, (int)STRENGTH_COUNT)

static const ui_text_id off_on[] = { LANG_OFF, LANG_ON };
#ifndef HAVE_LCD_PALETTE
static const ui_text_id looks[] = { AMBIENT_SMOOTH, AMBIENT_DITHERED };
#endif
static const ui_text_id strengths[] = {
    AMBIENT_FULL, AMBIENT_SOFT, AMBIENT_PALE,
};
static const ui_text_id opens_with[] = {
    AMBIENT_THE_LAMP, AMBIENT_LAST_SCENE,
};
static const ui_text_id sleep_actions[] = {
    AMBIENT_SCREEN_OFF, AMBIENT_PLAYER_OFF,
};

static const struct setting {
    ui_text_id name;
    uint8_t *value;
    const ui_text_id *options;
    int count;                          /* 2 change at once */
} settings[] = {
#if CONFIG_RTC
    { AMBIENT_SMALL_CLOCK, &state.shows_clock, off_on, 2 },
#endif
#if MUSIC_PLAYS_BESIDE
    { AMBIENT_FOLLOWS_MUSIC, &state.follows_music, off_on, 2 },
#endif
#ifndef HAVE_LCD_PALETTE                /* it can't do otherwise */
    { AMBIENT_LOOK, &state.is_dithered, looks, 2 },
#endif
    { AMBIENT_COLOURS, &state.color_strength, strengths, STRENGTH_COUNT },
    { AMBIENT_SIGNAL, &state.signal_pattern, signal_names, SIGNAL_COUNT },
    { AMBIENT_OPENS_WITH, &state.opens, opens_with, 2 },
    { AMBIENT_TIMER, &state.sleep_action, sleep_actions, 2 },
};

enum { ENTRY_SCENES, ENTRY_SLEEP, ENTRY_SETTINGS,
       ENTRY_COUNT = ENTRY_SETTINGS + ARRAYLEN(settings) };

void choose_sleep_timer(void)
{
    static const uint8_t minutes[] = { 0, 5, 10, 15, 30, 45, 60, 90, 120 };
    static const ui_text_id name_ids[ARRAYLEN(minutes)] = {
        LANG_OFF, AMBIENT_5_MINUTES, AMBIENT_10_MINUTES,
        AMBIENT_15_MINUTES, AMBIENT_30_MINUTES, AMBIENT_45_MINUTES,
        AMBIENT_1_HOUR, AMBIENT_90_MINUTES, AMBIENT_2_HOURS,
    };
    const char *names[ARRAYLEN(minutes)];
    int last = 0;

    for (unsigned i = 0; i < ARRAYLEN(minutes); i++)
        if (minutes[i] == state.sleep_minutes)
            last = i;
    ui_tr_all(names, name_ids, ARRAYLEN(minutes));
    int chosen = ui_choose(ui_tr(AMBIENT_SLEEP_TIMER), names,
                           ARRAYLEN(minutes), last);
    if (chosen < 0)
        return;
    sleep_timer_start(minutes[chosen]);
    if (chosen > 0)
        state.sleep_minutes = minutes[chosen];
}

static void change(const struct setting *setting)
{
    int value = *setting->value;

    if (setting->count == 2) {
        value = !value;
    } else {
        const char *options[MOST_OPTIONS];

        ui_tr_all(options, setting->options, setting->count);
        value = ui_choose(ui_tr(setting->name), options, setting->count,
                          value);
    }
    if (value >= 0)
        *setting->value = value;
}

static void write_labels(char labels[][LABEL_SIZE])
{
    rb->strlcpy(labels[ENTRY_SCENES], ui_tr(AMBIENT_LIGHTS_AND_SCENES),
                LABEL_SIZE);
    if (sleep_timer_is_on())
        rb->snprintf(labels[ENTRY_SLEEP], LABEL_SIZE,
                     ui_tr(AMBIENT_SLEEP_TIMER_LEFT),
                     sleep_timer_minutes_left());
    else
        rb->strlcpy(labels[ENTRY_SLEEP], ui_tr(AMBIENT_SLEEP_TIMER_OFF),
                    LABEL_SIZE);
    for (unsigned i = 0; i < ARRAYLEN(settings); i++) {
        const struct setting *setting = &settings[i];
        int value = *setting->value % setting->count;

        rb->snprintf(labels[ENTRY_SETTINGS + i], LABEL_SIZE, "%s: %s",
                     ui_tr(setting->name), ui_tr(setting->options[value]));
    }
}

/* What only some players have: the way out, and the choice of looks */
static void write_help_part(char *text, size_t size)
{
#ifdef HAVE_TOUCH_GESTURES
    rb->strlcpy(text, ui_tr(AMBIENT_HELP_SWIPE), size);
#elif UI_TOUCH
    rb->strlcpy(text, ui_tr(AMBIENT_HELP_QUIT), size);
#else
    text[0] = '\0';
#endif
#ifndef HAVE_LCD_PALETTE
    rb->strlcat(text, ui_tr(AMBIENT_HELP_LOOK), size);
#endif
}

void lamp_menu(void)
{
    static char labels[ENTRY_COUNT][LABEL_SIZE];
    static const char *entries[ENTRY_COUNT];
    static int selected;
    char help_part[256];
    const struct ui_app_menu menu = {
        .title = ui_tr(AMBIENT_LAMP), .entries = entries,
        .count = ENTRY_COUNT, .selected = &selected,
        .help = ui_tr(AMBIENT_HELP),
        .help_part = help_part,
        .about = ui_tr(AMBIENT_ABOUT),
    };
    int chosen;

    for (int i = 0; i < ENTRY_COUNT; i++)
        entries[i] = labels[i];
    write_help_part(help_part, sizeof(help_part));
    do {
        write_labels(labels);
        chosen = ui_app_menu(&menu);
        if (chosen == ENTRY_SCENES)
            scenes_open();
        else if (chosen == ENTRY_SLEEP)
            choose_sleep_timer();
        else if (chosen >= ENTRY_SETTINGS)
            change(&settings[chosen - ENTRY_SETTINGS]);
    } while (chosen >= ENTRY_SETTINGS);
}
