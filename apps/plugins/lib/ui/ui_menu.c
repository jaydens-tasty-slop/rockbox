/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Menus and questions: Rockbox's own, in the user's theme. */
#include "ui_internal.h"
#include "../display_text.h"
#include "../appearance.h"
#include "../playback_control.h"

#define MAX_ENTRIES 24

/* The user's theme (its background and status bar) is on only while one of
 * Rockbox's own screens shows */
static void theme_on(void)
{
    ui_keep_awake_pause(true);
    ui_palette_lend();
    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_enable(i, true, NULL);
}

static void theme_off(void)
{
    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_undo(i, false);
    ui_keep_awake_pause(false);
    ui_palette_load();
    ui_blank_next();
}

/* Is a menu's result one that leaves the app: Home, or USB? */
static bool leaves_app(int result)
{
    if (result == MENU_ATTACHED_USB)
        ui_leave_for_usb();
    else if (result == GO_TO_ROOT)
        ui_leave_for_home();
    else
        return false;
    return true;
}

/* NULL: where Rockbox has its menus. That is from the right in Arabic and
 * Hebrew, and English isn't read so. */
struct viewport *ui_menu_place(struct viewport *place)
{
    if (!ui_texts_fall_back() || !rb->lang_is_rtl())
        return NULL;
    FOR_NB_SCREENS(i) {
        rb->viewport_set_defaults(&place[i], i);
        place[i].flags &= ~VP_FLAG_ALIGNMENT_MASK;
    }
    return place;
}

/* Weak: in an app that uses ui_close_menus_when(), ui_interrupt.c has the one
 * that runs */
__attribute__((weak)) int ui_run_menu(const struct menu_item_ex *menu,
                                      int *selected)
{
    struct viewport place[NB_SCREENS];

    return rb->do_menu(menu, selected, ui_menu_place(place), false);
}

#if UI_SPEECH
static const char *const *entries_to_say;

/* The core says only entries from its own language files */
static int say_entry(int entry, void *data)
{
    (void)data;
    ui_speak_shown_now(entries_to_say[entry]);
    return 0;
}

static int when_menu_opens(int action, const struct menu_item_ex *menu,
                           struct gui_synclist *list)
{
    (void)menu;
    if (ui_speech_is_on())
        rb->gui_synclist_set_voice_callback(list, say_entry);
    return action;
}
#else
#define when_menu_opens NULL
#endif

/* Rockbox's list of strings; returns the index chosen, else a negative
 * result of do_menu() */
static int string_menu(const char *title, const char *const *strings,
                       int count, int *selected)
{
    const char *ordered[MAX_ENTRIES];
    const struct menu_callback_with_desc description = {
        when_menu_opens, (unsigned char *)title, Icon_NOICON
    };
    const struct menu_item_ex menu = {
        MT_RETURN_ID | MENU_HAS_DESC | MENU_ITEM_COUNT(count),
        { .strings = ordered }, { .callback_and_desc = &description }
    };

    ui_order_entries(ordered, strings, count);
#if UI_SPEECH
    entries_to_say = strings;
#endif
    ui_log_text("text", title);
    for (int i = 0; i < count; i++)
        ui_log_text("text", strings[i]);
    return ui_run_menu(&menu, selected);
}

int ui_choose(const char *title, const char *const *options, int count,
              int selected)
{
    if (ui_is_leaving())
        return -1;
    if (count > MAX_ENTRIES)
        ui_log_limit("ui_choose");
    selected = MAX(selected, 0);
    if (UI_SPEECH && ui_speech_is_on()) {
        ui_speak_shown_now(title);
        rb->talk_force_enqueue_next();  /* the first entry waits for it */
    }
    theme_on();
    int chosen = string_menu(title, options, MIN(count, MAX_ENTRIES),
                             &selected);
    theme_off();
    leaves_app(chosen);
    return MAX(chosen, -1);
}

/* ---- questions ---- */

#define QUESTION_LINES 3
#define LINE_BYTES 96

struct question {
    char text[QUESTION_LINES * LINE_BYTES];
    char lines[QUESTION_LINES][LINE_BYTES];
    int count, most;                    /* lines */
    int width;
};

/* The room for a question, which Rockbox's screen doesn't break itself, or,
 * in the card of a touch player, only at spaces */
static void measure_question(struct question *question,
                             const struct viewport *vp)
{
#if defined(HAVE_SKIN_FX) && defined(HAVE_TOUCHSCREEN)
    /* the card's margins and padding: gui_yesno_draw_alert() */
    question->width = vp->width - vp->width / 10 * 2 -
                      2 * MAX(14, ui_metrics.text * 3 / 4);
    question->most = QUESTION_LINES;
#else
    /* "Are you sure?" is above it, and what the keys do below */
#ifdef HAVE_YESNO_FIT
    question->width = vp->width - 4;    /* yesno.c breaks wider ones */
    question->most = QUESTION_LINES;    /* it finds the room */
#else
    question->width = vp->width - 2;
    question->most = ui_clamp(vp->height / ui_metrics.text - 3, 1,
                              QUESTION_LINES);
#endif
#endif
}

/* In place: it stays as long as it was */
static void order_line(char *line)
{
    if (ui_order_line)
        rb->memmove(line, ui_order_line(line), rb->strlen(line));
}

/* false: there is more text than room */
static bool break_question(struct question *question)
{
    const char *text = question->text;

    for (question->count = 0; *text; question->count++) {
        if (question->count == question->most)
            return false;
        int length = MIN(ui_line_length(text, question->width),
                         LINE_BYTES - 1);
        char *line = question->lines[question->count];
        rb->strlcpy(line, text, length + 1);
        order_line(line);
        text += length;
        while (*text == ' ')
            text++;
    }
    return true;
}

/* The question with the first `length` bytes of the name. false: too long */
static bool try_name(struct question *question, const char *format,
                     const char *name, int length)
{
    char part[LINE_BYTES * 2];
    bool is_whole = !name[length];

    length = ui_utf8_cut(name, length);
    rb->snprintf(part, sizeof(part), "%.*s%s", length, name,
                 is_whole ? "" : "...");
    rb->snprintf(question->text, sizeof(question->text), format, part);
    return break_question(question);
}

static void fit_name(struct question *question, const char *format,
                     const char *name)
{
    int fits = 0, too_long = MIN((int)rb->strlen(name), LINE_BYTES * 2 - 4);

    if (try_name(question, format, name, too_long))
        return;
    while (too_long - fits > 1) {
        int middle = (fits + too_long) / 2;
        if (try_name(question, format, name, middle))
            fits = middle;
        else
            too_long = middle;
    }
    try_name(question, format, name, fits);
}

/* As rb->yesno_pop_confirm(), which cuts a long line */
static bool ask(const struct question *question)
{
    const char *lines[QUESTION_LINES + 1] = { ui_tr_id(LANG_ARE_YOU_SURE) };
    const struct text_message message = { lines, question->count + 1 };

    for (int i = 0; i < question->count; i++)
        lines[i + 1] = question->lines[i];
    if (rb->gui_syncyesno_run(&message, NULL, NULL) == YESNO_YES)
        return true;
    ui_splash(HZ, ui_tr(LANG_CANCEL));
    return false;
}

static bool fit_and_ask(const char *format, const char *name)
{
    size_t size;
    /* not on the small stack; nothing draws meanwhile */
    struct question *question = ui_scratch(&size);
    struct viewport vp;

    ui_palette_lend();
    _Static_assert(sizeof(*question) <= 1024, "more than ui_scratch() has");
    rb->viewportmanager_theme_enable(SCREEN_MAIN, true, &vp);
    measure_question(question, &vp);
    fit_name(question, format, name);
    bool yes = ask(question);
    rb->viewportmanager_theme_undo(SCREEN_MAIN, false);
    ui_palette_load();
    ui_blank_next();
    return yes;
}

bool ui_confirm(const char *question)
{
    if (UI_SPEECH && ui_speech_is_on())
        ui_speak_shown_now(question);
    return fit_and_ask("%s", question);
}

#if UI_SPEECH
/* The whole name, before it is cut to fit */
static void say_question(const char *format, const char *name)
{
    const char *spoken = ui_spoken_text(format);
    size_t size;
    char *text = ui_scratch(&size);

    rb->snprintf(text, size, spoken ? spoken : format, name);
    ui_speak_now(text);
}
#endif

bool ui_confirm_name(const char *format, const char *name)
{
#if UI_SPEECH
    if (ui_speech_is_on())
        say_question(format, name);
#endif
    return fit_and_ask(format, name);
}

bool ui_keyboard_is_open;

bool ui_edit_text(char *text, size_t size)
{
    bool is_done;

    ui_keyboard_is_open = true;
    is_done = rb->kbd_input(text, size, NULL) == 0;
    ui_keyboard_is_open = false;
    ui_blank_next();
    return is_done;
}

/* ---- help and about ---- */

/* A page of text, clear of round corners */
static struct rect page_area(void)
{
#ifdef HAVE_LCD_ROUNDED_CORNERS
    const int across = LCD_CORNER_RADIUS / 5, down = LCD_CORNER_RADIUS * 3 / 8;
#else
    const int across = 5, down = 5;
#endif

    return rect_inset((struct rect){ 0, 0, LCD_WIDTH, LCD_HEIGHT }, across,
                      down);
}

struct page_colors {
    unsigned text, background;
};

/* A page of text in the border's colours; without a border the theme's are
 * already set. Inlined: an app with help texts only has no use for more. */
static inline struct page_colors begin_page(void)
{
    struct page_colors before = { rb->lcd_get_foreground(),
                                  rb->lcd_get_background() };

    ui_palette_lend();
#ifdef UI_CANVAS_BORDER
    rb->lcd_set_foreground(ui_native_color(ui_colors.text));
    rb->lcd_set_background(ui_native_color(ui_colors.background));
#endif
    return before;
}

static inline void set_colors(struct page_colors colors)
{
    rb->lcd_set_foreground(colors.text);
    rb->lcd_set_background(colors.background);
}

void ui_show_words(int count, char **words, struct style_text *style)
{
    struct page_colors before = begin_page();

#ifndef UI_CANVAS_BORDER        /* the game's colours are still set */
    rb->lcd_set_foreground(rb->global_settings->fg_color);
    rb->lcd_set_background(rb->global_settings->bg_color);
#endif
    if (display_text(count, words, style, NULL, true))
        ui_leave_for_usb();
    set_colors(before);
    ui_palette_load();
    ui_blank_next();
}

/* A help text has a '|' between its paragraphs, and perhaps "{1}" where
 * `part` goes. It can be long, so it is read line by line. */
struct help_place {
    const char *text;
    const char *in_part;        /* NULL: not in `part` */
};

/* '\0' at the end */
static char read_help(struct help_place *place, const char *part)
{
    const char **from = &place->text;

    if (part && !place->in_part && *place->text == '{') {
        place->text += 3;
        place->in_part = part;
    }
    if (place->in_part && *place->in_part)
        from = &place->in_part;
    else
        place->in_part = NULL;
    if (!**from)
        return '\0';
    char c = *(*from)++;
    return c == '|' ? '\n' : c;
}

static bool has_more_help(struct help_place place, const char *part)
{
    return read_help(&place, part) != '\0';
}

static void draw_help_line(struct rect r, const char *line)
{
    int x = ui_aligned(r, ui_text_width(line), UI_LEFT);

    rb->lcd_putsxy(x, r.y, ui_order_line ? ui_order_line(line) : line);
}

/* The next line's place, on a new page once a key was pressed if this one is
 * full. false: USB was connected */
static bool take_line(struct rect *page, struct rect *line)
{
    if (page->h < ui_metrics.text) {
        rb->lcd_update();
        if (display_text_wait())
            return false;
        rb->lcd_clear_display();
        *page = page_area();
    }
    *line = rect_cut_top(page, ui_metrics.text);
    return true;
}

/* Reads the next line, which ends at a space or, with an empty line after it,
 * at the end of its paragraph. Returns whether it is the paragraph's last. */
static bool read_help_line(struct help_place *place, const char *part, char *line,
                      size_t size)
{
    struct help_place ahead = *place;
    size_t count = 0;

    while (count < size - 1 && (line[count] = read_help(&ahead, part)))
        count++;
    line[count] = '\0';

    int length = ui_line_length(line, page_area().w);
    char end = line[length];
    for (int i = length + (end == ' ' || end == '\n'); i > 0; i--)
        read_help(place, part);
    line[length] = '\0';
    return end == '\n';
}

/* Page after page, turned with any key. true: USB was connected */
static bool show_pages(const char *text, const char *part)
{
    enum { MOST_IN_LINE = 512 };        /* bytes, of narrow Thai letters too */
    struct help_place place = { text, NULL };
    struct rect page = page_area(), r;
    size_t size;
    char *line = ui_scratch(&size);             /* nothing draws meanwhile */

    rb->lcd_set_viewport(NULL);
    rb->lcd_set_drawmode(DRMODE_SOLID);
    rb->button_clear_queue();
    rb->lcd_clear_display();
    while (has_more_help(place, part)) {
        bool is_last = read_help_line(&place, part, line,
                                      MIN(size, MOST_IN_LINE));

        if (!take_line(&page, &r))
            return true;
        draw_help_line(r, line);
        if (is_last && !take_line(&page, &r))
            return true;
    }
    rb->lcd_update();
    return display_text_wait();
}

/* Without the theme, whose title and status bar would be drawn over it */
static void show_text(const char *text, const char *part)
{
    theme_off();
#ifdef UI_CANVAS_BORDER
    struct page_colors before = begin_page();
#else
    ui_palette_lend();
#endif
    if (show_pages(text, part))
        ui_leave_for_usb();
#ifdef UI_CANVAS_BORDER
    set_colors(before);
#endif
    theme_on();
}

/* ---- the app's menu ---- */

enum common_entry {
#if UI_SPEECH
    ENTRY_SAY,
#endif
    ENTRY_PLAYBACK, ENTRY_APPEARANCE, ENTRY_HELP, ENTRY_ABOUT, ENTRY_QUIT,
    COMMON_ENTRIES
};

static const ui_text_id common_names[COMMON_ENTRIES] = {
#if UI_SPEECH
    [ENTRY_SAY] = UI_SAY_SCREEN,
#endif
    [ENTRY_PLAYBACK] = LANG_PLAYBACK_CONTROL,
    [ENTRY_APPEARANCE] = UI_APPEARANCE,
    [ENTRY_HELP] = UI_HELP,
    [ENTRY_ABOUT] = UI_ABOUT,
    [ENTRY_QUIT] = LANG_MENU_QUIT,
};

/* As appearance_menu(), but it says when it leaves the app */
static bool choose_appearance(void)
{
    const char *names[] = { ui_tr(UI_FOLLOW_THEME), ui_tr(UI_LIGHT),
                            ui_tr(UI_DARK) };
    int before = appearance_get(), selected = before;
    int chosen = string_menu(ui_tr(UI_APPEARANCE), names, ARRAYLEN(names),
                             &selected);

    if (chosen >= 0 && chosen != before) {
        appearance_set(chosen);
        ui_theme_load();
        ui_palette_lend();              /* the menu is still there */
    }
    return leaves_app(chosen);
}

/* true: the menu is done */
static bool run_common_entry(enum common_entry entry,
                             const struct ui_app_menu *menu)
{
    switch (entry) {
#if UI_SPEECH
    case ENTRY_SAY:
        ui_speech_say_screen();
        return true;
#endif
    case ENTRY_PLAYBACK:
        playback_control_init(NULL);
        return leaves_app(ui_run_menu(&playback_control_menu, NULL));
    case ENTRY_APPEARANCE:
        return choose_appearance();
    case ENTRY_HELP:
        show_text(menu->help, menu->help_part);
        return false;
    case ENTRY_ABOUT:
        show_text(menu->about, NULL);
        return false;
    default:
        ui_quit();
        return true;
    }
}

static bool has_entry(const struct ui_app_menu *menu, enum common_entry entry)
{
    switch (entry) {
#if UI_SPEECH
    case ENTRY_SAY:
        return ui_speech_can_say_screen();
#endif
    case ENTRY_PLAYBACK:
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
        return false;                   /* no music while a plugin is open */
#else
        return !menu->no_playback;
#endif
    case ENTRY_HELP:
        return menu->help;
    case ENTRY_ABOUT:
        return menu->about;
    default:
        return true;
    }
}

int ui_app_menu(const struct ui_app_menu *menu)
{
    const char *strings[MAX_ENTRIES];
    enum common_entry common[COMMON_ENTRIES];
    int own = MIN(menu->count, MAX_ENTRIES - COMMON_ENTRIES), count = own;
    int selected = menu->selected ? *menu->selected : 0, chosen;

    if (ui_is_leaving())        /* Home in what the last entry opened */
        return -1;
    if (menu->count > own)
        ui_log_limit("ui_app_menu");
    memcpy(strings, menu->entries, own * sizeof(strings[0]));
    for (int entry = 0; entry < COMMON_ENTRIES; entry++) {
        if (!has_entry(menu, entry))
            continue;
        common[count - own] = entry;
        strings[count++] = ui_tr(common_names[entry]);
    }

    theme_on();
    do {
        chosen = string_menu(menu->title, strings, count, &selected);
    } while (chosen >= own && !run_common_entry(common[chosen - own], menu));
    theme_off();
    leaves_app(chosen);
    if (menu->selected)
        *menu->selected = selected;
#if UI_SPEECH
    if (chosen >= own && common[chosen - own] == ENTRY_SAY)
        return UI_MENU_SAYS;
#endif
    return chosen < own ? MAX(chosen, UI_MENU_LEFT) : UI_MENU_LEFT;
}
