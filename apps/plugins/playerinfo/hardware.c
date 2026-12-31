/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "hardware.h"
#include "format.h"
#include "lib/ui/ui_format.h"
#include "lib/ui/ui_texts.h"
#include "listening.h"
#include "plugintexts/playerinfo.h"
#include "settings_report.h"
#include "lib/player_name.h"
#ifdef SIMULATOR
#include "sim_values.h"
#endif

/* MEMORYSIZE counts whole megabytes */
#ifdef PLAYER_RAM_SIZE
#define MEMORY_BYTES PLAYER_RAM_SIZE
#else
#define MEMORY_BYTES ((uint64_t)MEMORYSIZE * 1024 * 1024)
#endif

static const ui_text_id labels[FACT_COUNT] = {
    [FACT_PLAYER] = PLAYERINFO_PLAYER,
    [FACT_VERSION] = PLAYERINFO_VERSION,
    [FACT_BUILT] = PLAYERINFO_MADE_ON,
    [FACT_UP_TIME] = PLAYERINFO_ON_FOR,
    [FACT_PROCESSOR] = PLAYERINFO_PROCESSOR,
    [FACT_MEMORY] = PLAYERINFO_MEMORY,
    [FACT_PLUGIN_MEMORY] = PLAYERINFO_APP_MEMORY,
    [FACT_SCREEN] = PLAYERINFO_SCREEN,
    [FACT_CARD] = PLAYERINFO_CARD,
    [FACT_DATABASE] = PLAYERINFO_DATABASE,
    [FACT_SETTINGS] = PLAYERINFO_SETTINGS,
    [FACT_FEATURES] = PLAYERINFO_FEATURES,
};

const char *hardware_label(enum hardware_fact fact)
{
    return ui_tr(labels[fact]);
}

static const ui_text_id features[] = {
#ifdef HAVE_TOUCHSCREEN
    PLAYERINFO_HAS_TOUCH,
#endif
#ifdef HAVE_BLUETOOTH
    PLAYERINFO_HAS_BLUETOOTH,
#endif
#if CONFIG_TUNER
    PLAYERINFO_HAS_RADIO,
#endif
#ifdef HAVE_RECORDING
    PLAYERINFO_HAS_RECORDING,
#endif
#if CONFIG_RTC
    PLAYERINFO_HAS_CLOCK,
#endif
#ifdef HAVE_TAGCACHE
    PLAYERINFO_HAS_DATABASE,
#endif
#ifdef HAVE_ALBUMART
    PLAYERINFO_HAS_ALBUM_ART,
#endif
#ifndef HAVE_NO_VOICE
    PLAYERINFO_HAS_VOICE,
#endif
#ifdef HAVE_PITCHCONTROL
    PLAYERINFO_HAS_PITCH,
#endif
#ifdef HAVE_USBSTACK
    PLAYERINFO_HAS_USB,
#endif
};

static bool has_speaker(void)
{
#if !defined(HAVE_SPEAKER)
    return false;
#elif defined(YP3_SL6801)
    return rb->yp3_board() != YP3_BOARD_YP3A;
#else
    return true;
#endif
}

static void add_to_list(char *list, size_t size, ui_text_id name)
{
    static char joined[FACT_TEXT];

    if (list[0])
        ui_format(joined, sizeof(joined), ui_tr(PLAYERINFO_LIST), list,
                  ui_tr(name));
    else
        rb->strlcpy(joined, ui_tr(name), sizeof(joined));
    rb->strlcpy(list, joined, size);
}

static char *describe_features(char *text, size_t size)
{
    for (unsigned i = 0; i < ARRAYLEN(features); i++)
        add_to_list(text, size, features[i]);
    if (has_speaker())
        add_to_list(text, size, PLAYERINFO_HAS_SPEAKER);
    return text;
}

struct card_space card_space(void)
{
    unsigned long total_kib = 0, free_kib = 0;

    rb->card_space(&total_kib, &free_kib);
#ifdef SIMULATOR
    return sim_card_space();
#endif
    return (struct card_space){ (uint64_t)total_kib * 1024,
                                (uint64_t)free_kib * 1024 };
}

/* A release's version ends in its date, yymmdd: "d6e563558b-261222" */
static char *describe_build_date(char *text, size_t size)
{
    const char *dash = rb->strrchr(rb->rbversion, '-');
    int date = dash ? rb->atoi(dash + 1) : 0;
    int month = date / 100 % 100, day = date % 100;

    if (month < 1 || month > 12 || day < 1 || day > 31 || date > 999999)
        text[0] = '\0';
    else
        rb->snprintf(text, size, "20%02d-%02d-%02d", date / 10000, month, day);
    return text;
}

static char *describe_processor(char *text, size_t size)
{
#if (CONFIG_PLATFORM & PLATFORM_NATIVE)
    rb->snprintf(text, size, "%ld MHz", *rb->cpu_frequency / 1000000);
#else
    rb->strlcpy(text, "Simulated", size);
#endif
    return text;
}

static char *describe_card(char *text, size_t size)
{
    struct card_space space = card_space();
    char total[16], free[16];

    if (space.total == 0)
        text[0] = '\0';
    else
        ui_format(text, size, ui_tr(PLAYERINFO_FREE_OF),
                  ui_format_bytes(free, sizeof(free), space.free),
                  ui_format_bytes(total, sizeof(total), space.total));
    return text;
}

static void describe_screen(char *text, size_t size)
{
#ifdef HAVE_LCD_PALETTE
    const ui_text_id form = PLAYERINFO_SCREEN_COLOURS;
    const int colors = LCD_PALETTE_COLORS;
#else
    const ui_text_id form = PLAYERINFO_SCREEN_SIZE;
    const int colors = LCD_DEPTH;
#endif
    char width[8], height[8], color_text[8];

    rb->snprintf(width, sizeof(width), "%d", LCD_WIDTH);
    rb->snprintf(height, sizeof(height), "%d", LCD_HEIGHT);
    rb->snprintf(color_text, sizeof(color_text), "%d", colors);
    ui_format(text, size, ui_tr(form), width, height, color_text);
}

static char *describe_database(char *text, size_t size)
{
    switch (listening_state()) {
    case LISTENING_NO_DATABASE:
        text[0] = '\0';
        break;
    case LISTENING_NOT_BUILT:
        rb->strlcpy(text, ui_tr(PLAYERINFO_NOT_BUILT), size);
        break;
    default:
        rb->strlcpy(text, ui_tr(listening_plays_are_counted()
                                ? PLAYERINFO_PLAYS_COUNTED
                                : PLAYERINFO_PLAYS_NOT_COUNTED_DB), size);
        break;
    }
    return text;
}

char *hardware_value(enum hardware_fact fact, char *text, size_t size)
{
    text[0] = '\0';
    switch (fact) {
    case FACT_PLAYER:
        return player_name(text, size);
    case FACT_VERSION:
        rb->strlcpy(text, rb->rbversion, size);
        break;
    case FACT_BUILT:
        return describe_build_date(text, size);
    case FACT_UP_TIME:
        return format_rough_duration(text, size, *rb->current_tick / HZ);
    case FACT_PROCESSOR:
        return describe_processor(text, size);
    case FACT_MEMORY:
        return ui_format_bytes(text, size, MEMORY_BYTES);
    case FACT_PLUGIN_MEMORY:
        return ui_format_bytes(text, size, PLUGIN_BUFFER_SIZE);
    case FACT_SCREEN:
        describe_screen(text, size);
        break;
    case FACT_CARD:
        return describe_card(text, size);
    case FACT_DATABASE:
        return describe_database(text, size);
    case FACT_SETTINGS:
        rb->snprintf(text, size,
                     ui_plural(PLAYERINFO_CHANGED, settings_changed_count()),
                     settings_changed_count());
        break;
    default:
        return describe_features(text, size);
    }
    return text;
}
