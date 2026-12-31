/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Video player: the menu and the card about the file.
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
#include "player.h"
#include "subs.h"

#define DELAY_STEP      20      /* ms */

static struct {
    const char *title;
    struct osd_item items[12];
    int count, selected;
} card;

static void draw_menu_card(void)
{
    if (playback.osd_drawn)
        video_clear();
    video_redraw();
    osd_draw_menu(card.title, card.items, card.count, card.selected);
    rb->lcd_update();
    playback.osd_drawn = true;
}

static void draw_info_card(void)
{
    if (playback.osd_drawn)
        video_clear();
    video_redraw();
    osd_draw_info(card.title, card.items, card.count);
    rb->lcd_update();
    playback.osd_drawn = true;
}

static void add_info(const char *label, const char *value)
{
    card.items[card.count++] = (struct osd_item){ label, value, false };
}

/* "MP2 44.1 kHz mono"; whole kHz without the ".0", for the card's width */
static void describe_audio(char *buf, size_t size)
{
    if (audio_track < 0)
    {
        rb->strlcpy(buf, "None", size);
        return;
    }
    const struct aformat *format = &movie.tracks[audio_track].audio;
    const unsigned long tenths = format->rate / 100 % 10;
    char khz[8];

    if (tenths)
        rb->snprintf(khz, sizeof(khz), "%lu.%lu", format->rate / 1000UL,
                     tenths);
    else
        rb->snprintf(khz, sizeof(khz), "%lu", format->rate / 1000UL);
    rb->snprintf(buf, size, "%s %s kHz%s", movie.tracks[audio_track].codec,
                 khz, format->channels > 1 ? "" : " mono");
}

static void fill_info_card(const char *path)
{
    /* (the card points to them) */
    static char video[48], audio[48], caption_count[32], length[16], size[16],
                rate[16], fps[16], pictures[24];
    const char *name = rb->strrchr(path, '/');
    char how[24];

    card.title = name ? name + 1 : path;
    card.count = 0;
    add_info("Format", movie.format);

    video_describe(how, sizeof(how));
    rb->snprintf(video, sizeof(video), "%s %s",
                 movie.tracks[movie.video].codec, how);
    add_info("Video", video);

    if (movie.frame_us)
    {
        const uint32_t hundredths = 100000000 / movie.frame_us;
        rb->snprintf(fps, sizeof(fps), "%lu.%02lu",
                     (unsigned long)hundredths / 100,
                     (unsigned long)hundredths % 100);
        add_info("FPS", fps);
    }

    describe_audio(audio, sizeof(audio));
    add_info("Audio", audio);

    rb->snprintf(caption_count, sizeof(caption_count), "%d", subs_count());
    add_info("Captions", caption_count);

    osd_format_time(length, sizeof(length), movie.duration);
    add_info("Length", length);

    rb->snprintf(size, sizeof(size), "%lu.%lu MB",
                 (unsigned long)movie.file_size / 1000000,
                 (unsigned long)movie.file_size / 100000 % 10);
    add_info("Size", size);

    rb->snprintf(rate, sizeof(rate), "%lu kbit/s", movie.duration ?
                 (unsigned long)((uint64_t)movie.file_size * 8 / movie.duration)
                 : 0);
    add_info("Bit rate", rate);

    rb->snprintf(pictures, sizeof(pictures), "%lu (%lu dropped)",
                 (unsigned long)playback.shown,
                 (unsigned long)playback.dropped);
    add_info("Pictures", pictures);
}

enum result file_info(const char *path)
{
    fill_info_card(path);
    osd_card_open();
    draw_info_card();
    for (;;)
    {
        long button = wait_button(draw_info_card);
        if (default_event(button) == SYS_USB_CONNECTED)
            return R_USB;
#ifdef HAVE_TOUCHSCREEN
        if (button & BUTTON_TOUCHSCREEN)
        {
            int row;
            bool left;
            switch (card_touch(button, &row, &left))
            {
            case CT_NONE:
                continue;
            case CT_HOME:
                return R_HOME;
            default:        /* a tap anywhere, or Back */
                return R_CONTINUE;
            }
        }
#endif
        if (!(button & (BUTTON_REL | BUTTON_REPEAT)))
            return R_CONTINUE;
    }
}

/* ---- the menu's rows ---- */

struct menu_row {
    const char *label;
    bool (*available)(void);    /* NULL: always */
    const char *(*value)(void);
    /* A row that changes a value: Left takes direction -1, Right and Select
     * 1. R_CONTINUE: the menu stays. */
    enum result (*adjust)(int direction);
    /* The others, on Select: run a card of their own, or lead there */
    enum result (*run)(const char *path);
    enum result leads_to;
};

static bool has_captions(void)
{
    return subs_count() > 0;
}

static const char *captions_value(void)
{
    static char text[24];
    label_captions(subs_selected(), text, sizeof(text));
    return text;
}

static enum result adjust_captions(int direction)
{
    next_captions(direction);
    return R_CONTINUE;
}

static const char *audio_value(void)
{
    static char text[24];
    label_audio(text, sizeof(text));
    return text;
}

static enum result adjust_audio(int direction)
{
    return next_audio(direction) ? R_CONTINUE : R_END;
}

static bool has_own_sound(void)
{
    return audio_track >= 0 && !sink_latency_ms();
}

#ifdef HAVE_BLUETOOTH
static bool has_bluetooth_sound(void)
{
    return audio_track >= 0 && sink_latency_ms();
}
#endif

static const char *delay_value(void)
{
    static char text[16];
    rb->snprintf(text, sizeof(text), "%+d ms", *delay_now());
    return text;
}

static enum result adjust_delay(int direction)
{
    int *delay = delay_now();
    *delay = MIN(MAX(*delay + direction * DELAY_STEP, -DELAY_MAX), DELAY_MAX);
    return R_CONTINUE;
}

static const char *const rotation_labels[] = {
    "Clockwise", "Anticlockwise", "Never" };

static const char *rotation_value(void)
{
    return rotation_labels[settings.rotation];
}

static enum result adjust_rotation(int direction)
{
    settings.rotation = step_choice(settings.rotation, direction,
                                    ARRAYLEN(rotation_labels));
    video_set_rotation(settings.rotation);
    return R_CONTINUE;
}

#ifdef VIDEO_ZOOM
static const char *const size_labels[] = {
    "Fill, cuts edges", "Fit", "Original" };

static const char *size_value(void)
{
    return size_labels[settings.picture_size];
}

static enum result adjust_size(int direction)
{
    settings.picture_size = step_choice(settings.picture_size, direction,
                                        ARRAYLEN(size_labels));
    video_set_picture_size(settings.picture_size);
    return R_CONTINUE;
}
#endif

static const char *then_value(void)
{
    return settings.then == THEN_NEXT ? "Next" : "Stop";
}

static enum result adjust_then(int direction)
{
    (void)direction;
    settings.then = settings.then == THEN_NEXT ? THEN_STOP : THEN_NEXT;
    return R_CONTINUE;
}

static const struct menu_row menu_rows[] = {
    { .label = "Play", .leads_to = R_PLAY },
    { .label = "Captions", .available = has_captions,
      .value = captions_value, .adjust = adjust_captions },
    { .label = "Audio", .available = has_audio_choice,
      .value = audio_value, .adjust = adjust_audio },
    { .label = "Sound delay", .available = has_own_sound,
      .value = delay_value, .adjust = adjust_delay },
#ifdef HAVE_BLUETOOTH
    { .label = "BT delay", .available = has_bluetooth_sound,
      .value = delay_value, .adjust = adjust_delay },
#endif
    { .label = "Turn video", .value = rotation_value,
      .adjust = adjust_rotation },
#ifdef VIDEO_ZOOM
    { .label = "Picture size", .value = size_value, .adjust = adjust_size },
#endif
    { .label = "At the end", .value = then_value, .adjust = adjust_then },
    { .label = "File info", .run = file_info },
    { .label = "Play from start", .leads_to = R_START },
    { .label = "Quit", .leads_to = R_QUIT },
};

/* ---- the menu ---- */

/* The available rows onto the card, and into `shown` in the same order */
static void fill_menu_card(const struct menu_row **shown)
{
    card.title = "Video";       /* (File info sets its own) */
    card.count = 0;
    for (unsigned i = 0; i < ARRAYLEN(menu_rows); i++)
    {
        const struct menu_row *row = &menu_rows[i];
        if (row->available && !row->available())
            continue;
        shown[card.count] = row;
        card.items[card.count++] = (struct osd_item){
            row->label, row->value ? row->value() : NULL, row->adjust != NULL };
    }
}

#ifdef HAVE_TOUCHSCREEN
/* A finger on the menu, as the key it comes to: a tap selects its row, and
 * adjusts it by the side that was tapped. *redraw is cleared if nothing
 * moved. */
static struct key_press touch_menu(long button, bool *redraw)
{
    const int first = osd_card_first();
    int row;
    bool left;

    switch (card_touch(button, &row, &left))
    {
    case CT_HOME:
        return (struct key_press){ K_HOME, EV_PRESS };
    case CT_CLOSE:
        return (struct key_press){ K_BACK, EV_PRESS };
    case CT_ROW:
        if (row < 0)
            break;
        card.selected = row;
        if (!card.items[row].adjust)
            return (struct key_press){ K_SELECT, EV_TAP };
        return (struct key_press){ left ? K_LEFT : K_RIGHT, EV_PRESS };
    default:
        /* a held finger's repeats: drawn again only when a drag scrolled the
         * card */
        *redraw = osd_card_first() != first;
        break;
    }
    return (struct key_press){ K_NONE, EV_NONE };
}
#endif

/* The key that acts on the menu now, or K_NONE */
static enum key read_menu_key(long button, bool *redraw)
{
    struct key_press press;

#ifdef HAVE_TOUCHSCREEN
    if (button & BUTTON_TOUCHSCREEN)
        press = touch_menu(button, redraw);
    else
#endif
    {
        (void)redraw;
        press.key = key_of(button);
        press.event = event_of(button);
    }
#if CONFIG_KEYPAD == TS28_PAD
    /* the volume keys move in a menu, as in the TS28's lists */
    if (press.key == K_VOL_UP)
        press.key = K_UP;
    else if (press.key == K_VOL_DOWN)
        press.key = K_DOWN;
#endif
    /* Select on its release (its hold opened this); the rest on their press
       and repeats */
    if (press.key == K_SELECT)
        return press.event == EV_TAP ? K_SELECT : K_NONE;
    return press.event == EV_TAP || press.event == EV_RELEASE ? K_NONE
                                                              : press.key;
}

/* The menu closes on button's press (or repeat) */
static enum result close_menu(long button)
{
    ignore_rest_of(button);
    return R_CONTINUE;
}

static enum result select_row(const struct menu_row *row, const char *path)
{
    if (row->adjust)
        return row->adjust(1);
    if (!row->run)
        return row->leads_to;
    enum result result = row->run(path);
    if (result == R_CONTINUE)
        osd_card_open();        /* the menu slides in again */
    return result;
}

/* Returns R_CONTINUE when it is closed without a choice */
enum result menu(const char *path)
{
    const struct menu_row *shown[ARRAYLEN(menu_rows)];
    enum result result = R_CONTINUE;
    bool redraw = true;

    card.selected = 0;
    osd_card_open();
    while (result == R_CONTINUE)
    {
        fill_menu_card(shown);
        if (redraw)
            draw_menu_card();
        redraw = true;

        long button = wait_button(draw_menu_card);
        if (default_event(button) == SYS_USB_CONNECTED)
            return R_USB;

        const enum key key = read_menu_key(button, &redraw);
        const struct menu_row *row = shown[card.selected];
        switch (key)
        {
        case K_UP:
            card.selected = step_choice(card.selected, -1, card.count);
            break;
        case K_DOWN:
            card.selected = step_choice(card.selected, 1, card.count);
            break;
        case K_LEFT:
            if (!row->adjust)
                return close_menu(button);
            result = row->adjust(-1);
            break;
        case K_RIGHT:
            if (row->adjust)
                result = row->adjust(1);
            break;
        case K_SELECT:
            result = select_row(row, path);
            break;
        case K_MENU:
        case K_BARS:
        case K_BACK:
            return close_menu(button);
        case K_QUIT:
            return R_QUIT;
        case K_HOME:
            return R_HOME;
        default:
            break;
        }
    }
    return result;
}
