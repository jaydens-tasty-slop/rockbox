/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 Jayden Milne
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
#include "plugin.h"

/* main.c's boot hook starts this with AUTOROCK_ARG (target config) on
 * every boot: it shows once per release, and the marker holds the version
 * it was shown for. Opened from Apps, it always shows. */
#define WELCOME_SEEN     PLUGIN_APPS_DATA_DIR "/welcome.seen"

/* Nobody is held up by it: it goes after this, and shows again next boot */
#define WELCOME_TIMEOUT  (30 * HZ)

/* Only Home dismisses the screen, to teach it: Up + Left (the YP3-S's Up +
 * Right reads as it too), or a tap of on/off where a board has that key (the
 * TS17, which can't press the chord, and the YP3-V). show() returns
 * PLUGIN_GOTO_ROOT for it, PLUGIN_USB_CONNECTED, or PLUGIN_OK when the time
 * is up. */

#ifdef HAVE_MODERN_PLUGINS
#include "lang.h"
#include "lib/ui/ui.h"
#include "plugintexts/welcome.h"
#include "plugintexts/welcome_english.h"

/* What differs between the boards: the key that is Home, in the button at the
 * bottom, the one that turns the page, and the tips about keys */
struct board_texts {
    ui_text_id press_home, more;
    ui_text_id tips[2];                 /* 0: none */
};

static const struct board_texts *board_texts(void)
{
#ifdef TS17_LARK
    static const struct board_texts ts17 = {
        WELCOME_CONTINUE_ON_OFF, WELCOME_MORE,
        { WELCOME_ON_OFF_HELD },
    };

    return &ts17;
#else
    static const struct board_texts yp3 = {
        WELCOME_CONTINUE_UP_LEFT, WELCOME_MORE,
        { WELCOME_FILES },
    };
    static const struct board_texts yp3s = {
        WELCOME_CONTINUE_UP_RIGHT, WELCOME_MORE,
        { WELCOME_FILES },
    };
    static const struct board_texts yp3v = {
        WELCOME_CONTINUE_POWER, WELCOME_MORE,
        { WELCOME_FILES_POWER, WELCOME_POWER_HELD },
    };
    static const struct board_texts yp3c = {
        WELCOME_CONTINUE_M, WELCOME_MORE_VOLUME,
        { WELCOME_M_TAPPED, WELCOME_VOLUME_KEYS },
    };

    switch (rb->yp3_board()) {
    case YP3_BOARD_YP3S:
        return &yp3s;
    case YP3_BOARD_YP3V:
        return &yp3v;
    case YP3_BOARD_YP3C:
        return &yp3c;
    default:
        return &yp3;
    }
#endif
}

/* ---- the text, in as many pages as it takes ---- */

static int page, page_count;            /* from 0; 0: not counted yet */
static long closes_at;

/* Paragraph `number`, NULL after the last. Its menus and screens have the
 * names that they have in Rockbox. */
static const char *paragraph(int number)
{
    static char text[384];
    const ui_text_id *tips = board_texts()->tips;

    switch (number) {
    case 0:
        return ui_tr(WELCOME_TITLE);
    case 1:
        return ui_tr(WELCOME_HOME);
    case 2:
    case 3:
        if (!tips[number - 2])
            return "";
        ui_format(text, sizeof(text), ui_tr(tips[number - 2]),
                  ui_tr(LANG_NOW_PLAYING));
        return text;
    case 4:
        ui_format(text, sizeof(text), ui_tr(WELCOME_LOOK),
                  ui_tr(LANG_SETTINGS), ui_tr(LANG_THEME_MENU),
                  ui_tr(LANG_CUSTOM_THEME));
        return text;
    case 5:
        return ui_tr(WELCOME_BUGS);
    default:
        return NULL;
    }
}

static void draw_paragraph(struct rect r, int number, const char *text)
{
    bool is_title = number == 0;

    ui_text_wrapped(r, text, is_title ? ui_colors.accent : ui_colors.text,
                    is_title ? UI_CENTER : UI_LEFT);
}

/* Whole lines. All pages but the last end with a line that says how to go on */
static int page_height(int height, int number)
{
    int line = ui_metrics.text + ui_metrics.text / 8;   /* ui_text_wrapped() */

    if (number < page_count - 1)
        height -= ui_metrics.text;
    return MAX(height / line, 1) * line;
}

/* Draws one page (-1: none) in r, and returns how many there are. A paragraph
 * that a page has no room for begins the next; one longer than a page goes on
 * there with its next line. */
static int draw_page(struct rect r, int wanted)
{
    struct rect previous = ui_clip((struct rect){
        r.x, r.y, r.w, page_height(r.h, wanted) });
    int number = 0, y = 0, full = page_height(r.h, number);
    const char *text;

    for (int i = 0; (text = paragraph(i)) != NULL; i++) {
        int height = ui_text_wrapped_least_height(r.w, text);

        if (y > 0 && y + height > full) {
            full = page_height(r.h, ++number);
            y = 0;
        }
        for (;; y -= full, full = page_height(r.h, ++number)) {
            if (number == wanted)
                draw_paragraph((struct rect){ r.x, r.y + y, r.w, height },
                               i, text);
            if (y + height <= full)
                break;
        }
        if (height > 0)
            y += height + ui_metrics.gap;
    }
    ui_clip_restore(previous);
    return number + 1;
}

/* ---- the screen ---- */

/* '|' in it starts a line, so that the key's name isn't broken */
static const char *press_home_text(void)
{
    static char text[128];

    rb->strlcpy(text, ui_tr(board_texts()->press_home), sizeof(text));
    char *bar = rb->strchr(text, '|');
    if (bar)
        *bar = '\n';
    return text;
}

static void draw_press_home(struct rect *area)
{
    const char *text = press_home_text();
    int gap = ui_metrics.gap;
    int height = ui_text_wrapped_least_height(area->w - 2 * gap, text);
    struct rect button = rect_cut_bottom(area, height + gap);

    rect_cut_bottom(area, gap);
    ui_fill_round(button, ui_metrics.radius, ui_colors.accent);
    ui_text_wrapped(rect_centered(button, button.w - 2 * gap, height), text,
                    ui_colors.on_accent, UI_CENTER);
}

/* The last page has more room than the others: that can save one */
static void count_pages(struct rect area)
{
    page_count = INT_MAX;               /* the last is never reached */
    page_count = draw_page(area, -1) - 1;
    if (draw_page(area, -1) > page_count)
        page_count++;
}

static void welcome_draw(void)
{
    struct rect area = rect_inset(ui_screen_area(), 0, ui_metrics.margin);

    draw_press_home(&area);
    if (page_count == 0)        /* once: measuring is slow with few letters
                                 * in the font (fallback.fnt) */
        count_pages(area);
    draw_page(area, page);
    if (page < page_count - 1)
        ui_text(rect_cut_bottom(&area, ui_metrics.text),
                ui_tr(board_texts()->more), ui_colors.accent, UI_CENTER);
}

static void turn_page(int step)
{
    int next = ui_clamp(page + step, 0, page_count - 1);

    if (next == page)
        return;
    page = next;
    closes_at = *rb->current_tick + WELCOME_TIMEOUT;    /* someone reads */
}

/* Keys that do nothing here are used too: Left would leave */
static bool welcome_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_DOWN && event->repeat == 0)
        turn_page(1);
    else if (event->type == UI_KEY_UP && event->repeat == 0)
        turn_page(-1);
    return true;
}

static void welcome_tick(void)
{
    if (TIME_AFTER(*rb->current_tick, closes_at))
        ui_quit_to(PLUGIN_OK);
}

static bool ignore_volume_key(int step)
{
    (void)step;
    return true;
}

static enum plugin_status show(void)
{
    static const struct ui_screen screen = {
        .name = "welcome", .draw = welcome_draw, .event = welcome_event,
        .tick = welcome_tick, .tick_hz = 2, .keep_awake = true,
    };
    static const struct ui_app app = {
        .name = "welcome", .first = &screen, .texts = &welcome_texts,
        .volume_key = ignore_volume_key,
    };

    /* The theme's font is missing: the built-in one has Latin letters only */
    if (rb->font_get(FONT_UI) == rb->font_get(FONT_SYSFIXED))
        ui_texts_stay_english(&welcome_texts);
    closes_at = *rb->current_tick + WELCOME_TIMEOUT;
    return ui_run(&app);
}

#else /* !HAVE_MODERN_PLUGINS: without the plugin UI library, in English */
#include "lib/text_screen.h"

#define HOME_CHORD       (BUTTON_UP | BUTTON_LEFT)
#ifdef BUTTON_POWER
#define HOME_KEY         BUTTON_POWER
#else
#define HOME_KEY         0
#endif

static const char welcome_text[] =
    "Welcome to Unofficial Rockbox\n\n"
    "%s\n\n"
    "To change the look: Settings > Theme Settings > Browse Theme Files\n\n"
    "Report bugs to rockslop.jayd.ml\n\n"
    "Press Home (%s) to continue.";

static enum plugin_status show(void)
{
    char text[sizeof(welcome_text) + 128];

    rb->snprintf(text, sizeof(text), welcome_text,
                 rb->key_text(KEY_TEXT_WELCOME),
                 rb->key_text(KEY_TEXT_HOME_NAMED));
    switch (text_screen_keys(text, HOME_CHORD, HOME_KEY, WELCOME_TIMEOUT)) {
    case TEXT_SCREEN_KEYS:
        return PLUGIN_GOTO_ROOT;
    case TEXT_SCREEN_USB:
        return PLUGIN_USB_CONNECTED;
    default:
        return PLUGIN_OK;
    }
}
#endif

/* The keys that dismissed the screen may still be down: wait for their
 * release, so that the next screen doesn't see it */
static void drop_keys(void)
{
    while (rb->button_status() != BUTTON_NONE)
        rb->sleep(HZ / 50);
    rb->button_clear_queue();
}

static bool seen(void)
{
    char version[64];
    int fd = rb->open(WELCOME_SEEN, O_RDONLY);
    int len;

    if (fd < 0)
        return false;
    len = rb->read_line(fd, version, sizeof(version));
    rb->close(fd);
    return len > 0 && !rb->strcmp(version, rb->rbversion);
}

static void mark_seen(void)
{
    int fd = rb->open(WELCOME_SEEN, O_WRONLY | O_CREAT | O_TRUNC, 0666);

    if (fd < 0)
        return;
    rb->fdprintf(fd, "%s\n", rb->rbversion);
    /* On a full card this fails, though the file is closed, and the core
     * would stop the boot to report a leak: a good close of the same
     * descriptor clears that */
    if (rb->close(fd) < 0)
        rb->close(rb->open(WELCOME_SEEN, O_RDONLY));
}

enum plugin_status plugin_start(const void *parameter)
{
#ifdef AUTOROCK_ARG
    bool boot = parameter && !rb->strcmp(parameter, AUTOROCK_ARG);
#else
    bool boot = false;      /* no boot hook in dev and simulator builds */
    (void)parameter;
#endif
    enum plugin_status result;

#ifdef YP3_SL6801
    /* The YP3-C has a key to go back, which leads Home when held */
    if (boot && rb->yp3_board() == YP3_BOARD_YP3C)
        return PLUGIN_OK;
#endif
    if (boot && seen())
        return PLUGIN_OK;
    /* A boot with the cable in (straight after an install) goes into USB
     * mode: leave the cable to the UI and show this on a later boot */
    if (boot && rb->usb_inserted())
        return PLUGIN_OK;
    result = show();
    if (result != PLUGIN_GOTO_ROOT)     /* a stuck key mustn't hold up a boot */
        return result;
    drop_keys();
    if (boot)
        mark_seen();
    return PLUGIN_OK;                   /* opened from Apps, back there */
}
