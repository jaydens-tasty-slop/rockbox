/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "pages.h"

static const char *in_language(const char *name, const char *own, int id)
{
    return rb->strcmp(name, own) == 0 ? ui_tr(id) : name;
}

const char *shown_title(const char *title)
{
    return in_language(title, no_album_name, COVERS_NO_ALBUM);
}

const char *shown_artist(const char *artist)
{
    return in_language(artist, various_artists_name, COVERS_VARIOUS_ARTISTS);
}

const char *mark_text(const char *label)
{
    return in_language(label, OTHER_MARK, COVERS_OTHER_LETTERS);
}

const char *album_details(const struct album *album, char *text, size_t size)
{
    const char *artist = shown_artist(album->artist);
    char year[8];

    rb->snprintf(year, sizeof(year), "%d", album->year);
    if (album->year && artist[0])
        ui_format(text, size, ui_tr(COVERS_ARTIST_AND_YEAR), artist, year);
    else
        rb->strlcpy(text, album->year ? year : artist, size);
    return text;
}

#if UI_TOUCH

void draw_up_down_hint(struct rect area, const char *select, const char *up,
                       const char *down)
{
    (void)area;
    (void)select;
    (void)up;
    (void)down;
}

#else

static int part_width(const char *label)
{
    return ui_metrics.text * 2 / 3 + ui_text_width(label) + ui_metrics.gap;
}

static void draw_part(struct rect *strip, enum ui_icon arrow,
                      const char *label)
{
    struct rect part = rect_cut_right(strip, part_width(label));
    struct rect mark = rect_cut_left(&part, ui_metrics.text * 2 / 3);

    ui_icon(rect_centered(mark, mark.w, mark.w), arrow, ui_colors.accent);
    ui_text(part, label, ui_colors.text, UI_LEFT);
}

void draw_up_down_hint(struct rect area, const char *select, const char *up,
                       const char *down)
{
    struct rect strip = ui_bar_inside_corners(ui_cut_key_hint(&area));
    int taken = ui_text_width(select) + ui_metrics.text + ui_metrics.gap;
    int left = strip.w - taken;

    if (left < part_width(up))
        return;
    if (left >= part_width(up) + part_width(down))
        draw_part(&strip, UI_ICON_DOWN, down);
    draw_part(&strip, UI_ICON_UP, up);
}

#endif
