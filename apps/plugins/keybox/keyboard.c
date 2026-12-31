/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The characters, and below them a row with Space and OK. By touch the keys are
 * where Rockbox's own keyboard has them. With keys there are fewer columns, so
 * that every one is a few steps away, and the order is the alphabet's. */
#include "keyboard.h"
#include "field.h"
#include "plugintexts/keybox.h"

#if UI_TOUCH
#define COLUMNS 10
static const int row_lengths[] = { 10, 10, 9, 7 };
#define CHARACTERS 36
#else
#define COLUMNS 7
static const int row_lengths[] = { 7, 7, 7, 5 };
#define CHARACTERS 26
#endif
#define ROWS       ((int)ARRAYLEN(row_lengths) + 1)

enum key {
    KEY_SHIFT = CHARACTERS, KEY_DELETE, KEY_PAGE, KEY_SPACE, KEY_OK, KEYS
};

/* Shift changes between the two of a page */
static const char pages[][CHARACTERS + 1] = {
#if UI_TOUCH
    "1234567890" "qwertyuiop" "asdfghjkl" "zxcvbnm",
    "1234567890" "QWERTYUIOP" "ASDFGHJKL" "ZXCVBNM",
    "1234567890" ".,-_@!?#&/" ":+*=();'\"" "$%`<>^~",
    "1234567890" "[]{}<>\\|^~" ".,-_@!?#&" "/:+*=()",
#else
    "abcdefghijklmnopqrstuvwxyz",
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ",
    "1234567890.,-_@!?#&/:+*=()",
    "1234567890;'\"$%<>[]{}\\|^~`",
#endif
};
static int page;

static bool has_letters(void)
{
    return page < 2;
}

void keyboard_begin(void)
{
    page = 0;
    ui_set_focus(KEYBOARD_FIRST_ID +
                 (rb->strchr(pages[0], 'r') - pages[0]));
}

/* ---- drawing ---- */

/* What is only spoken is in English, as the clips are */
static const char *spoken_name(char c)
{
    static const char *const names[] = {
        "exclamation mark", "quote", "hash", "dollar", "percent", "and",
        "apostrophe", "open bracket", "close bracket", "star", "plus",
        "comma", "minus", "dot", "slash",                       /* ! to / */
        "colon", "semicolon", "less than", "equals", "greater than",
        "question mark", "at",                                  /* : to @ */
        "open square bracket", "backslash", "close square bracket",
        "power", "underscore", "backquote",                     /* [ to ` */
        "open brace", "bar", "close brace", "tilde",            /* { to ~ */
    };

    if (c >= '{')
        return names[c - '{' + 28];
    if (c >= '[' && c <= '`')
        return names[c - '[' + 22];
    if (c >= ':' && c <= '@')
        return names[c - ':' + 15];
    return c >= '!' && c <= '/' ? names[c - '!'] : NULL;
}

static void draw_character(struct rect r, int index)
{
    int id = KEYBOARD_FIRST_ID + index;
    char label[2] = { pages[page][index] };

    if (ui_speaks() && spoken_name(label[0]))
        ui_name(id, spoken_name(label[0]));
    /* by itself: a button's label keeps a margin, which a large font needs */
    ui_button(r, "", UI_SECONDARY, id);
    ui_text(r, label, ui_colors.text, UI_CENTER);
}

static void draw_shift(struct rect r)
{
    int id = KEYBOARD_FIRST_ID + KEY_SHIFT;

    ui_name(id, has_letters() ? "Capitals" : "More signs");
    ui_icon_button(r, UI_ICON_UP, page % 2 ? UI_PRIMARY : UI_SECONDARY, id);
}

static void draw_delete(struct rect r)
{
    int id = KEYBOARD_FIRST_ID + KEY_DELETE;

    ui_name(id, "Delete");
    ui_icon_button(r, UI_ICON_BACK, UI_SECONDARY, id);
}

#if UI_TOUCH
#define PAGE_LABEL  "!?#"
#define PAGE_SPOKEN "Signs"
#else
#define PAGE_LABEL  "1?#"
#define PAGE_SPOKEN "Digits and signs"
#endif

static void draw_last_row(struct rect r, int gap)
{
    int side = (r.w - 2 * gap) * 2 / 7;
    struct rect page_key = rect_cut_left(&r, side);
    struct rect ok = rect_cut_right(&r, side);
    int id = KEYBOARD_FIRST_ID;

    ui_name(id + KEY_PAGE, has_letters() ? PAGE_SPOKEN : "Letters");
    if (has_letters())
        draw_button(page_key, PAGE_LABEL, "?", UI_SECONDARY, id + KEY_PAGE);
    else
        draw_button(page_key, "abc", "a", UI_SECONDARY, id + KEY_PAGE);
    ui_name(id + KEY_SPACE, "Space");
    draw_button(rect_inset(r, gap, 0), ui_tr(KEYBOX_SPACE), "_", UI_SECONDARY,
                id + KEY_SPACE);
    ui_button(ok, "OK", UI_PRIMARY, id + KEY_OK);
}

static void draw_characters(struct rect row, int first, int length, int gap)
{
    int step = (row.w + gap) / COLUMNS;
    /* a shorter row is in the middle; with keys, the columns stay straight */
    int shift = UI_TOUCH ? (COLUMNS - length) * step / 2 : 0;

    for (int i = 0; i < length; i++)
        draw_character(rect_offset(rect_column(row, i, COLUMNS, gap), shift,
                                   0), first + i);
}

/* At the ends of the last characters' row, or both behind it */
static void draw_shift_and_delete(struct rect row, int gap)
{
#if UI_TOUCH
    int width = (row.w + gap) / COLUMNS * 3 / 2 - gap;

    draw_shift(rect_cut_left(&row, width));
    draw_delete(rect_cut_right(&row, width));
#else
    draw_shift(rect_column(row, COLUMNS - 2, COLUMNS, gap));
    draw_delete(rect_column(row, COLUMNS - 1, COLUMNS, gap));
#endif
}

void keyboard_draw(struct rect r)
{
    int gap = UI_SMALL ? 2 : 3, last = ROWS - 2, first = 0;
    /* ten keys side by side need the whole width */
    struct rect wide = UI_TOUCH ? rect_inset(r, 2 - r.x, 0) : r;
    bool mirrored = ui_mirror_pause();  /* its letters are Latin ones */

    for (int i = 0; i <= last; i++) {
        struct rect row = rect_row(wide, i, ROWS, gap);

        draw_characters(row, first, row_lengths[i], gap);
        if (i == last)
            draw_shift_and_delete(row, gap);
        first += row_lengths[i];
    }
    draw_last_row(rect_row(r, ROWS - 1, ROWS, gap), gap);
    ui_mirror_resume(mirrored);
}

/* ---- */

static void go_to_page(int other)
{
    page = other;
    ui_redraw();
}

int keyboard_key(int target)
{
    int key = target - KEYBOARD_FIRST_ID;
    char typed;

    if (key < 0 || key >= KEYS)
        return KEYBOARD_NONE;
    switch (key) {
    case KEY_SHIFT:
        go_to_page(page ^ 1);
        return KEYBOARD_NONE;
    case KEY_PAGE:
        go_to_page(has_letters() ? 2 : 0);
        return KEYBOARD_NONE;
    case KEY_DELETE:
        return KEYBOARD_DELETE;
    case KEY_SPACE:
        return ' ';
    case KEY_OK:
        return KEYBOARD_DONE;
    }
    typed = pages[page][key];
    if (page == 1)                      /* a capital is mostly the only one */
        go_to_page(0);
    return typed;
}
