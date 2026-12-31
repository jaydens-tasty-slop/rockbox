/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 The Rockbox YP3 port
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
/* One word at a time, in the same spot, so that the eyes rest. */
#include "plugin.h"
#include "invisible_chars.h"
#include "reader_screens.h"

enum { ID_AGAIN = 1, ID_SLOWER, ID_PLAY, ID_FASTER };

#define SPEED_STEP       25
#define TICK_RATE        50
/* A word's letter to look at is at this part of the width. */
#define FOCUS_PERCENT    38
#define WORD_SIZE        (LCD_WIDTH / 7)
/* Letters past this many make a word stay longer. */
#define SHORT_WORD       6

bool words_go_on;

static struct
{
    struct word word;
    bool playing;
    long due;                       /* the tick for the next word */
    int owed;                       /* milliseconds too few for a tick */
    int percent;                    /* as drawn */
} reading;

/* ---- Time --------------------------------------------------------------------- */

static int milliseconds_for(const struct word *word)
{
    static const uint8_t pause_percent[] = {
        [PAUSE_NONE] = 0, [PAUSE_SHORT] = 50, [PAUSE_LONG] = 150 };
    int percent = 100 + pause_percent[word->pause];

    if (word->letters > SHORT_WORD)
        percent += 20 * (word->letters - SHORT_WORD);
    return 600 * percent / reader_settings.words_a_minute;
}

static void set_due(void)
{
    long now = *rb->current_tick;

    reading.owed += milliseconds_for(&reading.word);
    int ticks = reading.owed * HZ / 1000;
    reading.owed -= ticks * 1000 / HZ;
    /* Late ones are made up for, but not a whole second of them. */
    if (TIME_AFTER(now, reading.due + HZ))
        reading.due = now;
    reading.due += ticks;
}

static void play(bool on)
{
    reading.playing = on;
    reading.due = *rb->current_tick + HZ / 2;
    ui_set_tick_rate(on ? TICK_RATE : 0);
    ui_redraw();
}

/* ---- Drawing ------------------------------------------------------------------- */

static struct rect controls_area(struct rect *area)
{
    return UI_TOUCH ? rect_cut_bottom(area, ui_metrics.button + ui_metrics.gap)
                    : rect_cut_bottom(area, 0);
}

static struct rect word_area(void)
{
    struct rect area = ui_screen_area();
    int height = 3 * rb->font_get(fonts_id(0))->height;

    rect_cut_top(&area, ui_metrics.header);
    rect_cut_bottom(&area, UI_TOUCH ? ui_metrics.button : ui_metrics.hint);
    rect_cut_bottom(&area, 2 * (ui_metrics.text + ui_metrics.gap));
    return rect_centered(area, area.w, MIN(height, area.h));
}

static int text_width(const char *text, int font)
{
    int width;
    rb->font_getstringsize((const unsigned char *)text, &width, NULL, font);
    return width;
}

/* The letter that the eye finds a word by: a bit before its middle. */
static int focus_letter(int letters)
{
    return letters < 2 ? 0 : letters < 14 ? (letters + 2) / 4 : 4;
}

/* Letters that the large font lacks: loose accents, and from Greek on all but
 * more Latin ones and signs. */
static bool needs_players_font(const char *word)
{
    const unsigned char *next = (const unsigned char *)word;
    ucschar_t character;

    if (page_font_choice()->family != FONTS_PLAYER)
        return false;
    while (*next)
    {
        next = rb->utf8decode(next, &character);
        if (character >= 0x300 && (character < 0x1e00 || character >= 0x2e80))
            return true;
    }
    return false;
}

/* Where the word's first letters end, with the marks on them. */
static int end_of_letters(const char *word, int letters)
{
    const unsigned char *at = (const unsigned char *)word, *next;
    ucschar_t character;

    for (; *at; at = next)
    {
        next = rb->utf8decode(at, &character);
        if (!rb->is_diacritic(character, NULL) && !is_invisible_char(character) && !letters--)
            break;
    }
    return at - (const unsigned char *)word;
}

/* In three parts, for the letter in the middle has another color. */
static void split_word(char parts[3][sizeof(reading.word.text)])
{
    const char *text = reading.word.text;
    int focus = focus_letter(reading.word.letters);
    int start = end_of_letters(text, focus), end = end_of_letters(text, focus + 1);

    rb->strlcpy(parts[0], text, start + 1);
    rb->strlcpy(parts[1], text + start, end - start + 1);
    rb->strcpy(parts[2], text + end);
}

static void draw_word(struct rect area)
{
    static char parts[3][sizeof(reading.word.text)];
    int font = fonts_id(0), widths[3], total = 0;

    if (!reading.word.letters)
        return;
    if (needs_players_font(reading.word.text) || text_width(reading.word.text, font) > area.w)
        font = FONT_UI;
    split_word(parts);
    for (int i = 0; i < 3; i++)
        total += widths[i] = text_width(parts[i], font);

    int spot = area.x + area.w * FOCUS_PERCENT / 100;
    int x = spot - widths[0] - widths[1] / 2;
    x = MAX(MIN(x, area.x + area.w - total), area.x);
    int y = area.y + (area.h - rb->font_get(font)->height) / 2;
    int mark = area.h / 6;
    ui_fill((struct rect){ spot, area.y, 1, mark }, ui_colors.outline);
    ui_fill((struct rect){ spot, area.y + area.h - mark, 1, mark }, ui_colors.outline);
    if (reading.word.is_right_to_left)
    {
        /* Its letters join and change places: it can't be cut. */
        ui_text_run(area.x + (area.w - total) / 2, y, reading.word.text, font, false,
                    ui_colors.text);
        return;
    }
    for (int i = 0; i < 3; i++)
    {
        ui_text_run(x, y, parts[i], font, false, i == 1 ? ui_colors.accent : ui_colors.text);
        x += widths[i];
    }
}

static void draw_controls(struct rect area)
{
    static const enum ui_icon icons[] = {
        UI_ICON_PREVIOUS, UI_ICON_MINUS, UI_ICON_PLAY, UI_ICON_PLUS };
    int width = (area.w - 3 * ui_metrics.gap) / 4;

    if (!UI_TOUCH)
        return;
    rect_cut_top(&area, ui_metrics.gap);
    for (int i = 0; i < 4; i++)
    {
        bool is_play = ID_AGAIN + i == ID_PLAY;
        ui_icon_button(rect_cut_left(&area, width),
                       is_play && reading.playing ? UI_ICON_PAUSE : icons[i],
                       is_play ? UI_PRIMARY : UI_SECONDARY, ID_AGAIN + i);
        rect_cut_left(&area, ui_metrics.gap);
    }
}

static struct rect status_area(void)
{
    struct rect area = ui_screen_area();
    rect_cut_bottom(&area, UI_TOUCH ? ui_metrics.button + ui_metrics.gap : ui_metrics.hint);
    return rect_cut_bottom(&area, 2 * (ui_metrics.text + ui_metrics.gap));
}

static void draw_status(struct rect area)
{
    char speed[24], percent[8];
    struct rect line = rect_cut_top(&area, ui_metrics.text + ui_metrics.gap);

    rb->snprintf(speed, sizeof(speed), ui_tr(READER_A_MINUTE), (int)reader_settings.words_a_minute);
    rb->snprintf(percent, sizeof(percent), "%d%%", reading.percent);
    ui_text_pair(line, speed, ui_colors.text_dim, percent, ui_colors.text_dim);
    ui_progress(rect_centered(area, area.w, 2), reading.percent * 10, ui_colors.accent);
}

static void words_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(READER_WORDS), false);
    ui_key_hint(&area, ui_tr(reading.playing ? READER_PAUSE : READER_PLAY),
                ui_tr(READER_BACK_UP));
    bool mirrored = ui_mirror_pause();
    draw_controls(controls_area(&area));
    ui_mirror_resume(mirrored);
    draw_status(status_area());
    draw_word(word_area());
}

/* ---- Events --------------------------------------------------------------------- */

static void show_next_word(void)
{
    while (!book_next_word(&reading.word))
    {
        if (!book_next_chapter())
        {
            play(false);
            ui_toast(ui_tr(READER_THE_END));
            return;
        }
        if (book_state() == BOOK_READING)
            continue;
        /* The page opens a long chapter, and comes back here. */
        words_go_on = true;
        ui_pop();
        return;
    }
    ui_redraw_rect(word_area());
    if (book_progress() / 10 == reading.percent)
        return;
    reading.percent = book_progress() / 10;
    ui_redraw_rect(status_area());
}

static void words_enter(void)
{
    int family = page_font_choice()->family;

    /* The player's own font has one size, a small one. */
    page_load_font(family == FONTS_PLAYER ? FONTS_LARGE : family, WORD_SIZE);
    words_go_on = false;
    reading.owed = 0;
    book_start_words();
    play(true);
    show_next_word();
}

static void words_tick(void)
{
    if (!reading.playing || TIME_BEFORE(*rb->current_tick, reading.due))
        return;
    set_due();
    show_next_word();
    rb->backlight_on();
    rb->reset_poweroff_timer();
}

static void change_speed(int step)
{
    int speed = reader_settings.words_a_minute + step;

    reader_settings.words_a_minute = MAX(SLOWEST_WORDS, MIN(speed, FASTEST_WORDS));
    ui_redraw_rect(status_area());
}

static void back_up(void)
{
    book_previous_sentence();
    show_next_word();
    reading.due = *rb->current_tick + HZ / 2;
}

/* What the keys and the buttons do. */
static bool act(int id)
{
    switch (id)
    {
    case ID_AGAIN:
        back_up();
        break;
    case ID_SLOWER:
        change_speed(-SPEED_STEP);
        break;
    case ID_FASTER:
        change_speed(SPEED_STEP);
        break;
    case ID_PLAY:
        play(!reading.playing);
        if (!reading.playing)
            reader_settings_save();
        break;
    default:
        return false;
    }
    return true;
}

static bool words_event(const struct ui_event *event)
{
    if (event->type == ui_onward_key())
        return act(ID_AGAIN);
    switch (event->type)
    {
    case UI_ACTIVATE:
        return act(event->target);
    case UI_KEY_SELECT:
    case UI_TOUCH_TAP:
        return act(ID_PLAY);
    case UI_KEY_UP:
        return act(ID_FASTER);
    case UI_KEY_DOWN:
        return act(ID_SLOWER);
    default:
        return false;
    }
}

const struct ui_screen words_screen = {
    .name = "words", .enter = words_enter, .draw = words_draw, .event = words_event,
    .tick = words_tick,
};
