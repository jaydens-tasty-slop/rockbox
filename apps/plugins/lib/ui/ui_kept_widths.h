/* SPDX-License-Identifier: GPL-2.0-or-later */
/* For an app that shows many letters at once, such as a keyboard: include this
 * in one of its files, and a text is measured once. With few colours a screen
 * is drawn in strips, and what is measured in draw() is measured again for
 * each. The core keeps about 17 letters of a usual font, so the same letters
 * are read from the card again and again. It takes about 400 bytes there and
 * nothing on other players. */
#ifndef PLUGIN_UI_KEPT_WIDTHS_H
#define PLUGIN_UI_KEPT_WIDTHS_H

#include "ui.h"

#ifdef HAVE_LCD_PALETTE
static struct kept_width {
    unsigned hash;
    unsigned short length, width;
} kept_widths[32];

/* In place of the library's */
int ui_text_width(const char *text)
{
    static const struct font *kept_font;
    static int kept_height;
    const struct font *font = rb->font_get(FONT_UI);
    unsigned hash = 2166136261u;        /* by content: the same buffer may */
    int length = 0, width, height;      /* have another text now */

    if (font != kept_font || ui_metrics.text != kept_height)
        memset(kept_widths, 0, sizeof(kept_widths));
    kept_font = font;
    kept_height = ui_metrics.text;

    for (; text[length]; length++)
        hash = (hash ^ (unsigned char)text[length]) * 16777619u;

    struct kept_width *kept =
        &kept_widths[(hash ^ hash >> 16) % ARRAYLEN(kept_widths)];
    if (kept->hash == hash && kept->length == length)
        return kept->width;

    rb->font_getstringsize(text, &width, &height, FONT_UI);
    if (length <= USHRT_MAX && width <= USHRT_MAX)
        *kept = (struct kept_width){ hash, length, width };
    return width;
}
#endif

#endif
