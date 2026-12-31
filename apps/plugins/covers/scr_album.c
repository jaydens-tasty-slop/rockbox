/* SPDX-License-Identifier: GPL-2.0-or-later */
/* One album: its songs, and playing them. */
#include "pages.h"
#include "maker.h"
#include "play.h"
#include "songs.h"

enum { ID_PLAY = 1, ID_SHUFFLE, ID_ADD, ID_FIRST_SONG };

static struct album album;
static int number;
static bool is_reading;
static int playing_row;
static uint32_t playing_file;           /* its path's sum; 0: none */

static void draw_song(struct rect r, int row, bool focused);
static struct ui_list list = {
    .draw_row = draw_song, .first_id = ID_FIRST_SONG,
};

/* ---- reading ---- */

static void find_playing_row(void)
{
    const char *path = playing_path();
    uint32_t sum = path ? rb->crc_32(path, rb->strlen(path), 0) : 0;

    if (sum == playing_file)
        return;
    playing_file = sum;
    playing_row = path ? song_find(path) : -1;
    ui_redraw();
}

static void read_songs(void)
{
    is_reading = songs_read_more();
    list.count = song_count();
    if (!is_reading) {
        playing_file = 0;
        find_playing_row();
        list.selected = MAX(playing_row, 0);
        list.area.h = 0;                /* it opens at that song */
        ui_set_focus(playing_row >= 0 ? ID_FIRST_SONG + playing_row : ID_PLAY);
    }
    ui_redraw();
}

static void album_tick(void)
{
    struct picture_wish wish = { number, LARGE_SIDE };
    int height = list.row_height ? list.row_height : ui_metrics.row;

    maker_pause(is_reading || ui_anim_running(&list.scroll));
    pictures_want(&wish, 1);
    if (pictures_load())
        ui_redraw();
    if (is_reading) {
        read_songs();
        return;
    }
    if (songs_load(ui_anim_value(&list.scroll) / height,
                   list.area.h / height + 2))
        ui_redraw_rect(list.area);
    find_playing_row();
}

/* ---- drawing ---- */

static void draw_song(struct rect r, int row, bool focused)
{
    const struct song *song = song_at(row);
    bool is_playing = row == playing_row;
    ui_color color = is_playing ? ui_colors.accent : ui_colors.text;
    char text[12];

    (void)focused;
    if (!song || !ui_visible(r))
        return;
    struct rect left = rect_cut_left(&r, ui_text_width("00") + ui_metrics.gap);
    if (is_playing)
        ui_icon(rect_centered(left, ui_metrics.icon, ui_metrics.icon),
                UI_ICON_PLAY, ui_colors.accent);
    else if (song->track > 0) {
        rb->snprintf(text, sizeof(text), "%d", song->track);
        ui_text(left, text, ui_colors.text_dim, UI_LEFT);
    }
    if (!UI_SMALL && song->seconds > 0) {
        ui_format_seconds(text, sizeof(text), song->seconds);
        int width = MAX(ui_text_width(text), ui_text_width("00:00"));
        ui_text(rect_cut_right(&r, width + ui_metrics.gap), text,
                ui_colors.text_dim, UI_RIGHT);
    }
    ui_text(r, song->title, color, UI_LEFT);
}

/* "1998, 12 songs" */
static void describe_songs(char *text, size_t size)
{
    char songs[48], year[8];

    rb->snprintf(songs, sizeof(songs),
                 ui_plural(COVERS_SONGS, album.song_count), album.song_count);
    rb->snprintf(year, sizeof(year), "%d", album.year);
    if (album.year)
        ui_format(text, size, ui_tr(COVERS_YEAR_AND_SONGS), year, songs);
    else
        rb->strlcpy(text, songs, size);
}

static void draw_top(struct rect r)
{
    if (!ui_visible(r))
        return;
    struct picture_view picture = picture_of(number, r.h);
    struct rect cover = rect_cut_left(&r, r.h);
    char text[DETAILS_SIZE];
    int lines = ui_clamp(r.h / ui_metrics.text, 1, 3);

    draw_cover(cover, picture.blocks, picture.side, 0);
    rect_cut_left(&r, ui_metrics.gap * 3 / 2);
    r = rect_centered(r, r.w, lines * ui_metrics.text);
    ui_text(rect_cut_top(&r, ui_metrics.text), shown_title(album.title),
            ui_colors.text, UI_LEFT);
    if (lines == 1)
        return;
    ui_text(rect_cut_top(&r, ui_metrics.text), lines == 3 ?
            shown_artist(album.artist) :
            album_details(&album, text, sizeof(text)), ui_colors.text_dim,
            UI_LEFT);
    if (lines == 2)
        return;
    describe_songs(text, sizeof(text));
    ui_text(rect_cut_top(&r, ui_metrics.text), text, ui_colors.text_dim,
            UI_LEFT);
}

static void draw_shuffle_icon(struct rect r, ui_color color)
{
    static const struct ui_stroke strokes[] = {
        { 5, 25, 28, 25 }, { 28, 25, 66, 75 }, { 66, 75, 92, 75 },
        { 5, 75, 28, 75 }, { 28, 75, 66, 25 }, { 66, 25, 92, 25 },
        { 78, 10, 93, 25 }, { 78, 40, 93, 25 },
        { 78, 60, 93, 75 }, { 78, 90, 93, 75 },
    };
    int side = MIN(ui_metrics.icon, r.h);

    if (!ui_visible(r))
        return;
    ui_strokes(rect_centered(r, side, side), strokes, ARRAYLEN(strokes), 2,
               color);
}

static void draw_buttons(struct rect r)
{
    int gap = ui_metrics.gap;
    struct rect shuffle = rect_column(r, 1, 3, gap);

    ui_icon_button(rect_column(r, 0, 3, gap), UI_ICON_PLAY, UI_PRIMARY,
                   ID_PLAY);
    ui_icon_button(shuffle, UI_ICON_NONE, UI_SECONDARY, ID_SHUFFLE);
    draw_shuffle_icon(shuffle, ui_colors.text);
    ui_icon_button(rect_column(r, 2, 3, gap), UI_ICON_PLUS, UI_SECONDARY,
                   ID_ADD);
}

/* What Select does with the focus where it is */
static const char *select_hint(void)
{
    switch (ui_focus()) {
    case ID_SHUFFLE:
        return ui_tr(LANG_SHUFFLE);
    case ID_ADD:
        return ui_tr(LANG_ADD);
    default:
        return ui_tr(LANG_PLAY);
    }
}

static void album_draw(void)
{
    struct rect area = ui_screen_area();
    int gap = ui_metrics.gap;

    if (UI_TOUCH)
        ui_header(&area, ui_tr(LANG_ID3_ALBUM), true);
    else
        rect_cut_top(&area, MAX(ui_corner_rows() / 2, 2));
    ui_key_hint_if_room(&area, select_hint());
    draw_top(ui_inside_corners(rect_cut_top(&area, SMALL_SIDE), 0));
    rect_cut_top(&area, gap / 2);
    draw_buttons(rect_cut_top(&area, UI_TOUCH ? ui_metrics.button
                                              : ui_metrics.text + gap / 2));
    rect_cut_top(&area, gap / 2);
    if (is_reading)
        ui_text(area, ui_tr(COVERS_READING), ui_colors.text_dim, UI_CENTER);
    else if (list.count == 0)
        ui_message(area, UI_ICON_NONE, ui_tr(COVERS_NO_SONGS),
                   ui_tr(COVERS_DATABASE_CHANGED));
    else
        ui_list(area, &list);
}

/* ---- playing ---- */

static void played(enum play_result result)
{
    if (result == PLAY_ON_LEAVING)
        leave_for(PLUGIN_GOTO_WPS);
    else if (result == PLAY_FAILED)
        ui_toast(ui_tr(COVERS_CANNOT_PLAY));
    ui_redraw();                        /* the core may have drawn */
}

static void add(bool next)
{
    char text[64];
    int added = add_album(next);

    rb->snprintf(text, sizeof(text), ui_plural(COVERS_SONGS_ADDED, added),
                 added);
    ui_toast(added > 0 ? text : ui_tr(COVERS_NOT_ADDED));
    ui_redraw();
}

static void choose_how_to_add(void)
{
    static const ui_text_id names[] = {
        COVERS_PLAY_AFTER_SONG, COVERS_ADD_AT_END,
    };
    const char *places[ARRAYLEN(names)];

    ui_tr_all(places, names, ARRAYLEN(names));
    int chosen = ui_choose(ui_tr(COVERS_ADD_TO_PLAYLIST), places,
                           ARRAYLEN(places), -1);

    if (chosen >= 0)
        add(chosen == 0);
}

static bool album_event(const struct ui_event *event)
{
    if (event->type == UI_ACTIVATE && !is_reading) {
        if (event->target == ID_SHUFFLE)
            played(play_album_shuffled());
        else if (event->target == ID_ADD)
            choose_how_to_add();
        else
            played(play_album_from(MAX(event->target - ID_FIRST_SONG, 0)));
        return true;
    }
    return ui_list_event(&list, event) || menu_event(event);
}

static void begin_songs(void)
{
    size_t size;
    void *memory = pictures_lend(&size);

    songs_begin(&album, memory, size);
}

void album_play(int the_number)
{
    album_read(the_number, &album);
    begin_songs();
    while (songs_read_more())
        rb->yield();
    played(play_album_from(0));
    ui_replace(ui_current());           /* it gets its pictures again */
}

static void album_enter(void)
{
    begin_songs();
    is_reading = true;
    list.count = 0;
    playing_row = -1;
}

void album_open(int the_number)
{
    static const struct ui_screen screen = {
        .name = "album", .enter = album_enter, .draw = album_draw,
        .event = album_event, .tick = album_tick, .tick_hz = 25,
    };

    number = the_number;
    album_read(number, &album);
    pictures_arrange(1);
    ui_push(&screen);
}
