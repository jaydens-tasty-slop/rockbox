/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "font_letters.h"
#include "lib/ui/ui.h"

#define NO_LETTER    0xfffe     /* no font has this one */
#define WIDEST_GLYPH 40

struct glyph {
    char text[8];
    int width;
    fb_data row[WIDEST_GLYPH];
};

static void begin(struct glyph *glyph, uint32_t letter)
{
    *rb->utf8encode(letter, (unsigned char *)glyph->text) = '\0';
    /* it also loads the font that stands in for the user's */
    glyph->width = MIN(ui_text_width(glyph->text), WIDEST_GLYPH);
}

static const fb_data *row_of(struct glyph *glyph, int y)
{
    ui_text_picture(glyph->row, glyph->width, 1, glyph->text, y);
    return glyph->row;
}

/* The font doesn't tell, so this looks whether it draws the same as for a
 * letter that is surely missing */
bool font_has(uint32_t letter)
{
    static struct glyph glyph, missing;
    int height = rb->font_get(FONT_UI)->height;

    if (letter < 0x80)
        return true;
    begin(&glyph, letter);
    begin(&missing, NO_LETTER);
    if (glyph.width != missing.width)
        return true;
    for (int y = 0; y < height; y++)
        if (rb->memcmp(row_of(&glyph, y), row_of(&missing, y),
                       glyph.width * sizeof(fb_data)) != 0)
            return true;
    return false;
}
