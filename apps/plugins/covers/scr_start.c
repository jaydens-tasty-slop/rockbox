/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Waiting for the album list, or what is missing for it. */
#include "pages.h"
#include "db_files.h"
#include "maker.h"
#include "play.h"

#define TICKS_A_SECOND 5
/* A list made before is there at once: don't show a message for that */
#define QUIET_TICKS    (HZ / 2)

static long opened_at;
static bool maker_runs;
static bool makes_all;
static const char *shown_song;  /* its path; NULL: none was asked for */

void start_with(const char *parameter)
{
    makes_all = parameter && !rb->strcmp(parameter, "all");
    shown_song = parameter && parameter[0] == '/' ? parameter : NULL;
}

/* In front: the album asked for, else what plays now, else what was there the
 * last time. false: the album asked for isn't in the list. */
static bool find_place(void)
{
    size_t size;
    void *memory = pictures_lend(&size);
    int number = album_of(shown_song ? shown_song : playing_path(), memory);
    bool found = number >= 0;

    ui_log("wanted: album %d", number);
    if (!found)
        number = album_find(saved.album);
    set_place(number < 0 ? 0 : album_position_of(order_now(), number));
    return found || !shown_song;
}

static bool list_is_ready(void)
{
    enum maker_state state = maker_state();

    return maker_runs && state != MAKER_LISTING && state != MAKER_LIST_FAILED &&
           album_count() > 0;
}

static void start_enter(void)
{
    opened_at = *rb->current_tick;
}

static void start_on_tick(void)
{
    if (!maker_runs && db_state() == DB_READY)
        maker_runs = start_maker();
    if (list_is_ready()) {
        bool found = find_place();

        ui_replace(saved.opens_in_grid ? &grid_screen : &shelf_screen);
        if (makes_all)
            all_pictures_open();
        else if (!found)
            ui_toast(ui_tr(COVERS_NOT_IN_DATABASE));
        else if (!UI_TOUCH)
            ui_toast(ui_tr(UI_HOLD_LEFT));
        return;
    }
    ui_redraw();
}

/* ---- */

static void draw_listing(struct rect r)
{
    int found = album_list_albums_found();
    char text[48] = "";

    if (ui_now() - opened_at <= QUIET_TICKS)
        return;
    if (found > 0)
        rb->snprintf(text, sizeof(text), ui_plural(COVERS_ALBUMS_FOUND, found),
                     found);
    rect_cut_bottom(&r, ui_metrics.gap);
    struct rect bar = rect_cut_bottom(&r, ui_metrics.gap);
    ui_progress(rect_inset(bar, ui_metrics.margin, 0), album_list_progress(),
                ui_colors.accent);
    ui_message(r, UI_ICON_NOTE, ui_tr(COVERS_READING_MUSIC), text);
}

static void draw_building(struct rect r)
{
    char text[64];
    int found = db_songs_found();

    rb->snprintf(text, sizeof(text), ui_plural(COVERS_SONGS_SO_FAR, found),
                 found);
    ui_message(r, UI_ICON_NOTE, ui_tr(COVERS_BUILDING), text);
}

static void start_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(COVERS_NAME), false);
    if (maker_runs && maker_state() == MAKER_LIST_FAILED)
        ui_message(area, UI_ICON_FILE, ui_tr(COVERS_CANNOT_LIST),
                   ui_tr(COVERS_CARD_PROTECTED));
    else if (maker_runs && maker_state() != MAKER_LISTING)
        ui_message(area, UI_ICON_NOTE, ui_tr(COVERS_NO_MUSIC),
                   ui_tr(COVERS_COPY_MUSIC));
    else if (maker_runs || db_state() == DB_READY)
        draw_listing(area);
    else if (db_state() == DB_BUSY)
        draw_building(area);
    else
        ui_message(area, UI_ICON_NOTE, ui_tr(COVERS_NO_DATABASE),
                   ui_has_large_font() && !ui_is_read()
                       ? ui_tr(COVERS_OPEN_DATABASE_SHORT)
                       : ui_tr(COVERS_OPEN_DATABASE));
}

const struct ui_screen start_screen = {
    .name = "start", .enter = start_enter, .draw = start_draw,
    .event = menu_event, .tick = start_on_tick, .tick_hz = TICKS_A_SECOND,
};
