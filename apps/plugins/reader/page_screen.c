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
#include "plugin.h"
#include "invisible_chars.h"
#include "marks.h"
#include "reader_screens.h"

/* The part of the screen's width on each side that turns the page. */
#define TURN_SHARE       3
#define SWIPE_SHARE      6
#define MAX_ENTRIES      8
/* A link is small: a tap this near counts, in heights of a line. */
#define LINK_REACH       ui_metrics.text / 2
/* After a key the display stays on so long: more than a page takes to read. */
#define READING_TIME     (10 * 60 * HZ)
/* A wait gets a progress bar and a way out after this long. */
#define SHORT_WAIT       HZ

static struct rect text_area(void)
{
    struct rect area = ui_screen_area();
    if (UI_TOUCH)                   /* the glass goes up to the top edge */
        rect_cut_top(&area, ui_metrics.margin);
    rect_cut_top(&area, ui_corner_rows());
    ui_cut_footer(&area, ui_metrics.text + ui_metrics.gap);
    return area;
}

struct font_choice *page_font_choice(void)
{
    return &reader_settings.fonts[book_is_as_it_is()];
}

void page_load_font(int family, int size)
{
    if (!fonts_load(family, size) || book_has_room())
        return;
    fonts_load(FONTS_PLAYER, 0);
    ui_toast(ui_tr(READER_USING_PLAYERS_FONT));
}

void page_apply_settings(void)
{
    static const uint8_t gap_percent[SPACING_COUNT] = { 0, 15, 40 };
    struct rect area = text_area();
    struct book_format format = { .width = area.w, .height = area.h,
                                  .justify = reader_settings.justify };

    const struct font_choice *choice = page_font_choice();
    page_load_font(choice->family, choice->size);
    struct layout_font font = fonts_for_layout();
    /* The lines of a drawing touch. */
    if (!book_is_as_it_is())
        format.line_gap = font.line_height(font.context, 0)
                        * gap_percent[reader_settings.spacing] / 100;
    book_set_format(&format);
}

static long saved_at;               /* the tick of the last save */

bool page_save(void)
{
    saved_at = *rb->current_tick;
    if (book_state() != BOOK_READING)
        return true;
    bool place_saved = book_save();
    if (book_is_in_note())          /* the recent books know the page before it */
        return place_saved;
    /* The licenses, which the player's own menu opens. */
    if (!rb->strncmp(book_path(), ROCKBOX_DIR "/", sizeof(ROCKBOX_DIR)))
        return place_saved;
    return recent_add(book_path(), book_title(), book_progress(),
                      book_moving_records()) && place_saved;
}

/* ---- Drawing ---------------------------------------------------------------- */

/* Where the letter at text ends, with the accents that follow it on their own. */
static const unsigned char *letter_end(const unsigned char *text, ucschar_t *letter)
{
    const unsigned char *end = rb->utf8decode(text, letter), *next;
    ucschar_t mark;

    while (*end)
    {
        next = rb->utf8decode(end, &mark);
        if (!io_is_mark(mark))
            break;
        end = next;
    }
    return end;
}

/* Bold without a bold font: everything twice, a pixel apart. In a small font
 * the letters then need a gap; those of Arabic stay joined. A font that is
 * heavy already only gets the gap. */
static void draw_thickened(int x, int y, const struct layout_run *run, int font,
                           bool slanted, ui_color color)
{
    struct font *metrics = rb->font_get(font);
    int gap = fonts_letter_gap(run->style);
    const unsigned char *next = (const unsigned char *)run->text;

    if (!gap || run->is_right_to_left)
    {
        ui_text_run(x, y, run->text, font, slanted, color);
        ui_text_run(x + 1, y, run->text, font, slanted, color);
        return;
    }
    while (*next)
    {
        ucschar_t character;
        char letter[24];
        const unsigned char *start = next;

        next = letter_end(next, &character);
        rb->strlcpy(letter, (const char *)start, MIN((size_t)(next - start) + 1, sizeof(letter)));
        ui_text_run(x, y, letter, font, slanted, color);
        if (fonts_can_thicken())
            ui_text_run(x + 1, y, letter, font, slanted, color);
        /* a piece may begin with a mark */
        if (!io_is_mark(character) && !is_invisible_char(character))
            x += rb->font_get_width(metrics, character) + gap;
    }
}

static void draw_run(int x, int y, const struct layout_run *run)
{
    int font = fonts_id(run->style);
    bool italic = run->style & FLAT_ITALIC;
    bool slanted = italic && rb->font_get(font)->height >= FONTS_SMALL;
    ui_color color = italic && !slanted ? ui_mix(ui_colors.text, ui_colors.accent, 60)
                                        : ui_colors.text;

    if (fonts_lacks(run->style))
        draw_thickened(x, y, run, font, slanted, color);
    else
        ui_text_run(x, y, run->text, font, slanted, color);
    if (run->style & LAYOUT_LINK)
        ui_fill((struct rect){ x, y + rb->font_get(font)->height - 1, run->width, 1 },
                ui_colors.accent);
}

/* A small corner before the rest of a line that was too long. */
static void draw_wrap_mark(int x, int y, int height)
{
    int size = LCD_WIDTH / LAYOUT_WRAP_DIVISOR / 2;

    x -= size + 1;
    ui_fill((struct rect){ x, y, 1, height / 2 }, ui_colors.accent);
    ui_fill((struct rect){ x, y + height / 2, size - 1, 1 }, ui_colors.accent);
}

static void draw_line(struct rect area, const struct layout_line *line)
{
    struct layout_run *run = book_run_memory();
    struct layout_cursor cursor;

    /* Some screens are drawn in strips, each with a call for all of the page. */
    if (!ui_visible((struct rect){ 0, area.y + line->y, LCD_WIDTH, line->height }))
        return;
    if (line->kind == FLAT_RULE)
    {
        struct rect rule = { area.x + area.w / 3, area.y + line->y + line->height / 2,
                             area.w / 3, 1 };
        ui_fill(rule, ui_colors.outline);
        return;
    }
    if (line->wrapped)
        draw_wrap_mark(area.x + line->x, area.y + line->y, line->height);
    layout_line_start(line, &cursor);
    while (book_next_run(line, &cursor, run))
        draw_run(area.x + run->x, area.y + line->y, run);
}

static void draw_progress(struct rect footer)
{
    char percent[8];
    int progress = book_progress();

    if (!ui_corner_rows())          /* between those it is wider higher up */
        rect_cut_top(&footer, ui_metrics.gap);
    rb->snprintf(percent, sizeof(percent), "%d%%", progress / 10);
    ui_name(UI_ID_SCREEN, percent);
    ui_text(rect_cut_right(&footer, ui_text_width("100%") + ui_metrics.gap), percent,
            ui_colors.text_dim, UI_RIGHT);
    if (book_can_return())
    {
        ui_icon(rect_cut_left(&footer, ui_metrics.text), UI_ICON_BACK, ui_colors.accent);
        rect_cut_left(&footer, ui_metrics.gap);
    }
    if (marks_on_page() >= 0)
    {
        ui_icon(rect_cut_left(&footer, ui_metrics.text), UI_ICON_BOOKMARK, ui_colors.accent);
        rect_cut_left(&footer, ui_metrics.gap);
    }
    ui_progress(rect_centered(footer, footer.w, 2), progress, ui_colors.accent);
}

/* ---- Waiting ----------------------------------------------------------------- */

static struct
{
    long since;
    long drawn;                     /* 0: the bar doesn't show yet */
    int permille;
} wait;

static struct rect wait_area(void)
{
    struct rect screen = ui_screen_area();
    return rect_cut_bottom(&screen, 2 * (ui_metrics.text + ui_metrics.gap));
}

static void draw_wait(void)
{
    struct rect area = wait_area();

    ui_text(rect_cut_top(&area, ui_metrics.text), ui_tr(READER_STOP_OPENING), ui_colors.text_dim,
            UI_CENTER);
    ui_progress(rect_centered(area, area.w, 2), wait.permille, ui_colors.accent);
}

/* Shown until the first page turn ever: a page has no header or buttons. */
static void draw_hint(struct rect area)
{
    const char *text = ui_tr(ui_has_large_font() ? READER_HINT_SHORT : READER_HINT);
    static int height;              /* measuring takes long */
    int margin = ui_metrics.margin;

    if (!height)
        height = ui_text_wrapped_height(area.w - 2 * margin, text) + 2 * margin;
    struct rect card = rect_cut_bottom(&area, height);
    if (!ui_visible(card))
        return;
    ui_card(card, 0);
    ui_text_wrapped(rect_inset(card, margin, margin), text, ui_colors.text, UI_LEFT);
}

static void page_draw(void)
{
    struct rect screen = ui_screen_area(), area = text_area();
    const struct layout_page *page = book_page();

    if (book_state() == BOOK_FAILED)
    {
        ui_header(&screen, ui_tr(READER_NAME), false);
        ui_message(screen, UI_ICON_FILE, book_problem(), NULL);
        return;
    }
    if (book_state() != BOOK_READING)
    {
        ui_message(screen, UI_ICON_BOOKMARK, ui_tr(READER_OPENING), book_title());
        if (wait.drawn)
            draw_wait();
        return;
    }
    /* spoken it would be spelled, word by word */
    for (int i = 0; i < page->line_count && !ui_is_read(); i++)
        draw_line(area, &page->lines[i]);
    bool mirrored = ui_mirror_pause();  /* Left goes back in every language */
    draw_progress(ui_cut_footer(&screen, ui_metrics.text + ui_metrics.gap));
    ui_mirror_resume(mirrored);
    if (!reader_settings.knows_keys)
        draw_hint(area);
}

/* ---- The menu ---------------------------------------------------------------- */

static void open_links(void)
{
    uint32_t first = 0, second;

    book_next_link(&first);
    second = first;
    if (book_next_link(&second))
        ui_push(&links_screen);
    else
        page_follow_link(first);
}

static void keep_display_on(void)
{
    ui_keep_awake(reader_settings.display_goes_off ? 0 : READING_TIME);
}

static void change_display_time(void)
{
    reader_settings.display_goes_off = !reader_settings.display_goes_off;
    reader_settings_save();
    keep_display_on();
}

enum { ENTRY_DISPLAY = MAX_ENTRIES - 2 };

static void open_menu(void)
{
    const ui_text_id texts[MAX_ENTRIES] = {
        READER_LINKS_ON_PAGE, READER_CONTENTS, READER_BOOKMARKS, READER_GO_TO, READER_ONE_WORD,
        READER_TEXT,
        [ENTRY_DISPLAY] = reader_settings.display_goes_off ? READER_DISPLAY_ON_NO
                                                           : READER_DISPLAY_ON_YES,
        READER_CLOSE_BOOK };
    const char *labels[MAX_ENTRIES];
    static const struct ui_screen *const screens[MAX_ENTRIES] = {
        &links_screen, &contents_screen, &marks_screen, &go_to_screen, &words_screen, &text_screen,
        NULL, NULL };
    uint32_t link = 0;
    /* A text file has no contents and no links. */
    int first = book_next_link(&link) ? 0 : book_contents_count() ? 1 : 2;
    const struct ui_app_menu menu = {
        .title = ui_tr(READER_NAME), .entries = labels + first, .count = MAX_ENTRIES - first,
        .help = ui_tr(READER_HELP),
#ifdef READER_PICTURES
        .help_part = ui_tr(READER_HELP_PICTURES),
#else
        .help_part = "",
#endif
    };
    ui_tr_all(labels, texts, MAX_ENTRIES);
    int chosen = ui_app_menu(&menu);

    if (chosen < 0)
        return;
    if (chosen + first == ENTRY_DISPLAY)
        change_display_time();
    else if (screens[chosen + first] == &links_screen)
        open_links();
    else if (screens[chosen + first])
        ui_push(screens[chosen + first]);
    else
        ui_pop();
}

/* ---- Events ------------------------------------------------------------------- */

/* The timer runs only while there is something to open: a page at rest lets
 * the player sleep. */
static void follow_state(void)
{
    ui_set_tick_rate(book_state() == BOOK_OPENING ? 10 : 0);
}

/* For when the battery runs out: at most a minute's pages are lost. A page turn
 * does it and not a timer, so that the player can sleep on an open page. */
static void save_now_and_then(void)
{
    if (book_state() != BOOK_READING || TIME_BEFORE(*rb->current_tick, saved_at + 60 * HZ))
        return;
    saved_at = *rb->current_tick;
    if (!book_save())
        ui_toast(ui_tr(READER_PLACE_NOT_SAVED));
}

static void turn_page(bool forward)
{
    if (!reader_settings.knows_keys)
    {
        reader_settings.knows_keys = true;
        reader_settings_save();
        ui_redraw();
        return;
    }
    if (book_state() != BOOK_READING)
        return;                     /* still on the way to the last page asked for */
    if (forward ? !book_next_page() : !book_previous_page())
        ui_toast(ui_tr(forward ? READER_THE_END : READER_FIRST_PAGE));
    else
        save_now_and_then();
    follow_state();
}

#ifdef READER_PICTURES
static bool wants_picture;          /* one is unpacked in the next tick */
#endif

void page_follow_link(uint32_t at)
{
#ifdef READER_PICTURES
    if (book_link_is_picture(at))
    {
        page_save();                /* to come back to */
        book_open_picture(at);
        wants_picture = true;
        follow_state();
        return;
    }
#endif
    if (!book_follow_link(at))
        ui_toast(ui_tr(READER_LEADS_OUT));
    follow_state();
    ui_redraw();
}

static bool page_touch(const struct ui_event *event)
{
    int side = LCD_WIDTH / TURN_SHARE;
    int moved = event->x - event->start_x;
    struct rect area = text_area();
    uint32_t link;

    if (event->type == UI_TOUCH_UP)
    {
        if (abs(moved) < LCD_WIDTH / SWIPE_SHARE || abs(moved) < abs(event->y - event->start_y))
            return false;
        turn_page(moved < 0);
    }
    else if (reader_settings.knows_keys
             && book_find_link(event->x - area.x, event->y - area.y, LINK_REACH, &link))
        page_follow_link(link);
    else if (event->x < side || event->x >= LCD_WIDTH - side)
        turn_page(event->x >= side);
    else
        open_menu();
    return true;
}

static bool page_event(const struct ui_event *event)
{
    if (book_state() != BOOK_READING)
        return false;
    switch (event->type)
    {
    case UI_KEY_RIGHT:
    case UI_KEY_DOWN:
        turn_page(true);
        return true;
    case UI_KEY_LEFT:
    case UI_KEY_UP:
        turn_page(false);
        return true;
    case UI_KEY_BACK:
        if (!book_return())
            return false;
        follow_state();
        return true;
    case UI_KEY_SELECT:
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_TOUCH_TAP:
    case UI_TOUCH_UP:
        return page_touch(event);
    default:
        return false;
    }
}

static bool stops_wait(const struct ui_event *event)
{
    switch (event->type)
    {
    case UI_KEY_LEFT:
    case UI_KEY_BACK:
        return !event->repeat;
    case UI_TOUCH_TAP:
    case UI_TOUCH_UP:
        return true;
    default:
        return false;
    }
}

static bool watch_wait(int permille)
{
    long now = *rb->current_tick;

    if (TIME_BEFORE(now, wait.since + SHORT_WAIT))
        return true;
    if (!wait.drawn)
        ui_forget_presses();        /* from before the bar said how to stop */
    if (!wait.drawn || TIME_AFTER(now, wait.drawn + HZ / 5))
    {
        wait.permille = MAX(permille, 0);
        wait.drawn = now;
        ui_redraw_rect(wait_area());
        ui_draw_now();
        /* A big book takes longer than the light's time. */
        rb->backlight_on();
        rb->reset_poweroff_timer();
    }
    return !ui_wants_away(stops_wait);
}

static void work_on_book(void)
{
    wait.since = *rb->current_tick;
    wait.drawn = 0;
    book_set_watch(watch_wait);
    book_work();
    book_set_watch(NULL);
    wait.drawn = 0;
    if (book_state() != BOOK_STOPPED)
        return;
    ui_forget_presses();            /* the one that stopped it */
    ui_pop();
}

/* A chapter that takes long to unpack is done here, after "Opening" shows. */
static void page_tick(void)
{
    static bool shown;

    if (book_state() != BOOK_OPENING)
    {
        shown = false;
        return;
    }
    if (!shown)
    {
        shown = true;
        ui_redraw();
        return;
    }
    bool was_known = book_is_known();
    work_on_book();
#ifdef READER_PICTURES
    if (book_state() == BOOK_SHOWS_PICTURE)
    {
        ui_quit();
        return;
    }
    if (wants_picture)
    {
        ui_forget_presses();        /* the one that stopped it */
        ui_toast(ui_tr(READER_NO_PICTURE));
    }
    wants_picture = false;
#endif
    if (book_is_known() && !was_known)
    {
        page_apply_settings();
        return;                     /* with the text in the next tick */
    }
    shown = false;
    if (!page_save())
        ui_toast(ui_tr(READER_PLACE_NOT_SAVED));
    follow_state();
    ui_redraw();
    if (words_go_on && book_state() == BOOK_READING)
        ui_push(&words_screen);
    words_go_on = false;
}

static void page_enter(void)
{
    if (book_state() != BOOK_OPENING)
        words_go_on = false;        /* the next chapter couldn't be opened */
    book_rest();                    /* its files, after the contents */
    /* A new book is indexed before the fonts load: both need open files. */
    if (book_is_known())
        page_apply_settings();
    else
        fonts_unload();
    keep_display_on();
    follow_state();
}

const struct ui_screen page_screen = {
    .name = "page", .enter = page_enter, .draw = page_draw, .event = page_event,
    .tick = page_tick,
};
