/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Text at whatever size a puzzle asks for. A card seldom has more than one
 * or two fonts, so it is drawn: the library's numerals, letters made of
 * strokes like them, and where strokes would run together, dots. */
#include "lettering.h"
#include "lib/ui/ui_mirror.h"

#define TINY_HEIGHT 6           /* up to here: 3 x 5 dots */
#define SMALL_HEIGHT 8          /* up to here: the player's fixed font */

/* ---- 3 x 5 dots: five rows, the left dot the highest bit ---- */

struct dots { char character; unsigned short rows; };
#define DOTS(a, b, c, d, e) \
    ((a) << 12 | (b) << 9 | (c) << 6 | (d) << 3 | (e))

static const struct dots tiny[] = {
    { '0', DOTS(7, 5, 5, 5, 7) }, { '1', DOTS(2, 6, 2, 2, 7) },
    { '2', DOTS(7, 1, 7, 4, 7) }, { '3', DOTS(7, 1, 3, 1, 7) },
    { '4', DOTS(5, 5, 7, 1, 1) }, { '5', DOTS(7, 4, 7, 1, 7) },
    { '6', DOTS(7, 4, 7, 5, 7) }, { '7', DOTS(7, 1, 2, 2, 2) },
    { '8', DOTS(7, 5, 7, 5, 7) }, { '9', DOTS(7, 5, 7, 1, 7) },
    { 'A', DOTS(2, 5, 7, 5, 5) }, { 'B', DOTS(6, 5, 6, 5, 6) },
    { 'C', DOTS(3, 4, 4, 4, 3) }, { 'D', DOTS(6, 5, 5, 5, 6) },
    { 'E', DOTS(7, 4, 6, 4, 7) }, { 'F', DOTS(7, 4, 6, 4, 4) },
    { 'G', DOTS(3, 4, 5, 5, 3) }, { 'H', DOTS(5, 5, 7, 5, 5) },
    { 'I', DOTS(7, 2, 2, 2, 7) }, { 'J', DOTS(1, 1, 1, 5, 2) },
    { 'K', DOTS(5, 5, 6, 5, 5) }, { 'L', DOTS(4, 4, 4, 4, 7) },
    { 'M', DOTS(5, 7, 7, 5, 5) }, { 'N', DOTS(6, 5, 5, 5, 5) },
    { 'O', DOTS(2, 5, 5, 5, 2) }, { 'P', DOTS(6, 5, 6, 4, 4) },
    { 'Q', DOTS(2, 5, 5, 6, 3) }, { 'R', DOTS(6, 5, 6, 5, 5) },
    { 'S', DOTS(3, 4, 2, 1, 6) }, { 'T', DOTS(7, 2, 2, 2, 2) },
    { 'U', DOTS(5, 5, 5, 5, 7) }, { 'V', DOTS(5, 5, 5, 5, 2) },
    { 'W', DOTS(5, 5, 7, 7, 5) }, { 'X', DOTS(5, 5, 2, 5, 5) },
    { 'Y', DOTS(5, 5, 2, 2, 2) }, { 'Z', DOTS(7, 1, 2, 4, 7) },
    { '+', DOTS(0, 2, 7, 2, 0) }, { '-', DOTS(0, 0, 7, 0, 0) },
    { '/', DOTS(1, 1, 2, 4, 4) }, { '*', DOTS(0, 5, 2, 5, 0) },
    { '?', DOTS(7, 1, 2, 0, 2) }, { '!', DOTS(2, 2, 2, 0, 2) },
    { '=', DOTS(0, 7, 0, 7, 0) }, { '.', DOTS(0, 0, 0, 0, 2) },
};

static int tiny_rows(char character)
{
    for (unsigned i = 0; i < ARRAYLEN(tiny); i++)
        if (tiny[i].character == character)
            return tiny[i].rows;
    return 0;
}

static void draw_tiny(int x, int y, char character, ui_color color)
{
    int rows = tiny_rows(character);

    for (int dot = 0; dot < 15; dot++)
        if (rows & (1 << (14 - dot)))
            ui_fill((struct rect){ x + dot % 3, y + dot / 3, 1, 1 }, color);
}

/* ---- letters as strokes, in a box of 100 x 100 ---- */

struct letter {
    char character;
    unsigned char width;        /* percent of its height */
    unsigned char count;
    struct ui_stroke strokes[7];
};

static const struct letter letters[] = {
    { 'A', 72, 3, { {0,100,50,0}, {50,0,100,100}, {18,66,82,66} } },
    { 'B', 60, 7, { {0,0,0,100}, {0,0,70,0}, {70,0,86,24}, {86,24,70,47},
                    {0,47,70,47}, {70,47,100,74}, {100,74,0,100} } },
    { 'C', 66, 7, { {100,18,74,0}, {74,0,28,0}, {28,0,0,28}, {0,28,0,72},
                    {0,72,28,100}, {28,100,74,100}, {74,100,100,82} } },
    { 'D', 64, 6, { {0,0,0,100}, {0,0,60,0}, {60,0,100,32}, {100,32,100,68},
                    {100,68,60,100}, {60,100,0,100} } },
    { 'E', 56, 4, { {0,0,0,100}, {0,0,100,0}, {0,48,84,48},
                    {0,100,100,100} } },
    { 'F', 54, 3, { {0,0,0,100}, {0,0,100,0}, {0,48,84,48} } },
    { 'G', 68, 7, { {96,14,28,0}, {28,0,0,28}, {0,28,0,72}, {0,72,28,100},
                    {28,100,100,86}, {100,86,100,54}, {100,54,60,54} } },
    { 'H', 64, 3, { {0,0,0,100}, {100,0,100,100}, {0,48,100,48} } },
    { 'I', 14, 1, { {50,0,50,100} } },
    { 'J', 48, 4, { {100,0,100,76}, {100,76,72,100}, {72,100,28,100},
                    {28,100,0,76} } },
    { 'K', 62, 3, { {0,0,0,100}, {96,0,0,62}, {32,42,100,100} } },
    { 'L', 54, 2, { {0,0,0,100}, {0,100,100,100} } },
    { 'M', 80, 4, { {0,100,0,0}, {0,0,50,64}, {50,64,100,0},
                    {100,0,100,100} } },
    { 'N', 66, 3, { {0,100,0,0}, {0,0,100,100}, {100,100,100,0} } },
    { 'O', 70, 7, { {28,0,72,0}, {72,0,100,30}, {100,30,100,70},
                    {100,70,72,100}, {72,100,28,100}, {28,100,0,50},
                    {0,50,28,0} } },
    { 'P', 60, 5, { {0,0,0,100}, {0,0,72,0}, {72,0,100,27}, {100,27,72,54},
                    {72,54,0,54} } },
    { 'Q', 72, 7, { {30,0,72,0}, {72,0,100,50}, {100,50,72,100},
                    {72,100,30,100}, {30,100,0,50}, {0,50,30,0},
                    {62,70,100,106} } },
    { 'R', 62, 6, { {0,0,0,100}, {0,0,72,0}, {72,0,100,27}, {100,27,72,54},
                    {72,54,0,54}, {54,54,100,100} } },
    { 'S', 60, 7, { {96,14,66,0}, {66,0,8,14}, {8,14,8,36}, {8,36,96,62},
                    {96,62,96,86}, {96,86,34,100}, {34,100,0,84} } },
    { 'T', 66, 2, { {0,0,100,0}, {50,0,50,100} } },
    { 'U', 64, 5, { {0,0,0,72}, {0,72,28,100}, {28,100,72,100},
                    {72,100,100,72}, {100,72,100,0} } },
    { 'V', 70, 2, { {0,0,50,100}, {50,100,100,0} } },
    { 'W', 92, 4, { {0,0,24,100}, {24,100,50,24}, {50,24,76,100},
                    {76,100,100,0} } },
    { 'X', 64, 2, { {0,0,100,100}, {100,0,0,100} } },
    { 'Y', 66, 3, { {0,0,50,50}, {100,0,50,50}, {50,50,50,100} } },
    { 'Z', 62, 3, { {0,0,100,0}, {100,0,0,100}, {0,100,100,100} } },
    { '*', 50, 2, { {0,32,100,80}, {100,32,0,80} } },
    { '=', 52, 2, { {0,36,100,36}, {0,66,100,66} } },
    { '!', 14, 2, { {50,0,50,66}, {50,100,50,100} } },
    { '?', 54, 6, { {0,20,28,0}, {28,0,74,0}, {74,0,100,24}, {100,24,50,52},
                    {50,52,50,68}, {50,100,50,100} } },
};

static const struct letter *find_letter(char character)
{
    for (unsigned i = 0; i < ARRAYLEN(letters); i++)
        if (letters[i].character == character)
            return &letters[i];
    return NULL;
}

/* The library draws strokes in a square: narrow them within it */
static void draw_letter(int x, int y, int height, const struct letter *letter,
                        ui_color color)
{
    struct ui_stroke narrow[ARRAYLEN(letter->strokes)];
    int thickness = MAX((height + 4) / 8, 1);
    int width = height * letter->width / 100;
    struct rect square = { x - (height - width) / 2, y, height, height };

    for (int i = 0; i < letter->count; i++) {
        narrow[i] = letter->strokes[i];
        narrow[i].x0 = 50 + (narrow[i].x0 - 50) * letter->width / 100;
        narrow[i].x1 = 50 + (narrow[i].x1 - 50) * letter->width / 100;
    }
    ui_strokes(rect_inset(square, thickness / 2, thickness / 2), narrow,
               letter->count, thickness, color);
}

/* ---- a line of text ---- */

static char capital(char character)
{
    return character >= 'a' && character <= 'z' ? character - 'a' + 'A'
                                                : character;
}

static int character_width(int height, char character)
{
    const struct letter *letter;
    char text[2] = { character, '\0' };

    if (height <= TINY_HEIGHT)
        return 3;
    if (height <= SMALL_HEIGHT)
        return rb->font_get_width(rb->font_get(FONT_SYSFIXED), character);
    letter = find_letter(character);
    return letter ? height * letter->width / 100
                  : ui_digits_width(height, text);
}

static int space_between(int height)
{
    return height <= TINY_HEIGHT ? 1 : height <= SMALL_HEIGHT ? 0
                                     : MAX(height / 8, 1);
}

int lettering_width(int height, const char *text)
{
    int width = 0;

    for (; *text; text++)
        width += character_width(height, capital(*text)) +
                 (text[1] ? space_between(height) : 0);
    return width;
}

static void draw_character(int x, int y, int height, char character,
                           ui_color color)
{
    const struct letter *letter = find_letter(character);
    char text[2] = { character, '\0' };

    if (height <= TINY_HEIGHT)
        draw_tiny(x, y + (height - 5) / 2, character, color);
    else if (height <= SMALL_HEIGHT)
        ui_text_run(x, y + (height - 7) / 2, text, FONT_SYSFIXED, false,
                    color);
    else if (letter)
        draw_letter(x, y, height, letter, color);
    else
        ui_digits((struct rect){ x, y, LCD_WIDTH, height }, text, color,
                  UI_LEFT);
}

void lettering(int x, int y, int height, const char *text, ui_color color,
               enum ui_align align)
{
    int width = lettering_width(height, text);

    if (ui_is_read()) {
        ui_spoken(((struct rect){ x - 1, y, 2, height }), text);
        return;
    }
    if (align == UI_CENTER)
        x -= width / 2;
    else if (align == UI_RIGHT)
        x -= width;
    bool mirrored = ui_mirror_pause();
    for (; *text; text++) {
        char character = capital(*text);
        draw_character(x, y, height, character, color);
        x += character_width(height, character) + space_between(height);
    }
    ui_mirror_resume(mirrored);
}
