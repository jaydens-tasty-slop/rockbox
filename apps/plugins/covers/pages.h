/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The app's screens, and what they share. */
#ifndef COVERS_PAGES_H
#define COVERS_PAGES_H

#include "lib/ui/ui.h"
#include "lib/ui/ui_mirror.h"
#include "lang.h"
#include "plugintexts/covers.h"
#include "album_list.h"
#include "draw_cover.h"
#include "pictures.h"
#include "saved.h"

/* The first screen: it waits for the album list, and says what is missing.
 * Then one of the next two takes its place. */
extern const struct ui_screen start_screen;
/* What it opens then, by the plugin's parameter, which must stay in memory:
 * "all" for the page that makes all pictures, a song's path for its album;
 * NULL or anything else for the albums as they were left. */
void start_with(const char *parameter);
/* One large picture in front, the others beside it */
extern const struct ui_screen shelf_screen;
/* Many small ones */
extern const struct ui_screen grid_screen;

/* Each opens a screen on top of the present one */
void letters_open(void);
void album_open(int number);
void all_pictures_open(void);

/* Play it without opening it. The pictures in memory are lost. */
void album_play(int number);

/* The shelf or the grid, whichever is open; the other one takes its place */
void switch_view(void);

/* The menu of every screen: true if the event was for it */
bool menu_event(const struct ui_event *event);

/* The picture maker, with the app's memory. false: it can't run. */
bool start_maker(void);

/* Leave the app for this, unless Home or USB comes first */
void leave_for(enum plugin_status status);

/* ---- the place in the list ---- */

/* The album that is in front on the shelf and marked in the grid */
int place(void);
void set_place(int position);
/* The album's number there */
int number_at(int position);
/* The same album in another order */
void set_order(enum album_order order);
enum album_order order_now(void);

/* ---- a page of equal cells that scrolls (cells.c) ---- */

struct cells {
    int count, columns, selected;
    int cell_height;
    int gap;                    /* between two in a row */
    bool left_goes_up;          /* from a row's first to the last above it */
    void (*draw_cell)(struct rect r, int index, bool is_selected);
    /* its own */
    struct ui_list list;
};
/* A cell's id is its index + 1 */
void cells_draw(struct rect r, struct cells *cells);
/* true: the event was used. A chosen cell comes as UI_ACTIVATE. */
bool cells_event(struct cells *cells, const struct ui_event *event);
void cells_select(struct cells *cells, int index);
/* What is in view */
int cells_first(const struct cells *cells);
int cells_in_view(const struct cells *cells);

/* ---- texts ---- */

/* What the list calls "No album" and "Various artists" is the app's own name,
 * in the player's language; others come back as they are */
const char *shown_title(const char *title);
const char *shown_artist(const char *artist);
/* A mark's letter or year, or "Other" in the player's language */
const char *mark_text(const char *label);
/* "Artist, 1998" */
const char *album_details(const struct album *album, char *text, size_t size);
#define DETAILS_SIZE (ALBUM_ARTIST_SIZE + 8)

/* What Up and Down do, at the right end of the key hint. `area`: before
 * ui_key_hint() with this `select` cut it. What doesn't fit is left out.
 * Nothing with touch. */
void draw_up_down_hint(struct rect area, const char *select, const char *up,
                       const char *down);

#endif
