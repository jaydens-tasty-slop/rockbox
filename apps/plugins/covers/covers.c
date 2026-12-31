/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Covers: the music by its album pictures.
 *
 * album_list*.c   which albums there are, from the database
 * picture_*.c     small pictures of them in one file, made by maker.c's thread
 * pictures.c      those in memory
 * songs.c, play.c the songs of one, and playing them
 * scr_*.c         the screens */
#include "pages.h"
#include "between_frames.h"
#include "db_files.h"
#include "maker.h"
#if defined(YP4_SL6806) || defined(D30_SL6806) || \
    (defined(YP3_VARIANT_T28M) && defined(YP3_DEV))
#define TEXTS_STAY_ENGLISH      /* no memory for others */
#elif defined(YP3_VARIANT_T28M)
#include "lib/ui/ui_left_to_right.h"
#endif
#include "plugintexts/covers_english.h"

#ifdef HAVE_LCD_PALETTE
/* The pictures fill the memory */
#define STRIP_ROWS 6
extern fb_data ui_band[] __attribute__((aligned(sizeof(long))));
UI_STRIP_ROWS(STRIP_ROWS);
_Static_assert(sizeof(union between_frames) <=
               LCD_WIDTH * STRIP_ROWS * sizeof(fb_data), "strips too small");
union between_frames *const between_frames = (void *)ui_band;
#else
static union between_frames own_memory;
union between_frames *const between_frames = &own_memory;
#endif

/* ---- the place in the list ---- */

static int position;

int place(void)
{
    return position;
}

int number_at(int where)
{
    return album_number_at(order_now(), where);
}

void set_place(int where)
{
    position = ui_clamp(where, 0, album_count() - 1);
}

enum album_order order_now(void)
{
    return saved.order;
}

void set_order(enum album_order order)
{
    int number = number_at(position);

    saved.order = order;
    set_place(album_position_of(order, number));
}

static void remember_place(void)
{
    static struct album album;

    if (album_count() > 0 && album_read(number_at(position), &album))
        saved.album = album.key;
}

/* ---- views and the menu ---- */

void switch_view(void)
{
    ui_replace(ui_current() == &grid_screen ? &shelf_screen : &grid_screen);
}

static bool is_view(void)
{
    return ui_current() == &grid_screen || ui_current() == &shelf_screen;
}

static void choose_order(void)
{
    static const ui_text_id names[ORDER_COUNT] = {
        LANG_ID3_ARTIST, LANG_ID3_ALBUM, LANG_ID3_YEAR,
    };
    const char *orders[ORDER_COUNT];

    ui_tr_all(orders, names, ORDER_COUNT);
    int chosen = ui_choose(ui_tr(COVERS_SORT_BY), orders, ORDER_COUNT,
                           order_now());

    if (chosen < 0)
        return;
    set_order(chosen);
    ui_replace(ui_current());           /* it looks at the place again */
}

/* What the help says of Now Playing's covers */
static const char *theme_help(void)
{
#ifdef HAVE_ALBUMART_CACHE
    return ui_tr(COVERS_HELP_THEME);
#else
    return "";
#endif
}

bool menu_event(const struct ui_event *event)
{
    static const ui_text_id names[] = {
        COVERS_SORT_BY, COVERS_SHELF_OR_GRID, COVERS_MAKE_ALL,
    };
    const char *entries[ARRAYLEN(names)];
    const struct ui_app_menu menu = {
        .title = ui_tr(COVERS_NAME), .entries = entries,
        .count = ARRAYLEN(names), .help = ui_tr(COVERS_HELP),
        .help_part = theme_help(),
    };
    const struct ui_app_menu short_menu = {
        .title = ui_tr(COVERS_NAME), .help = ui_tr(COVERS_HELP),
        .help_part = theme_help(),
    };

    if (event->type != UI_KEY_MENU && event->type != UI_KEY_SELECT_LONG)
        return false;
    ui_tr_all(entries, names, ARRAYLEN(names));
    switch (ui_app_menu(is_view() ? &menu : &short_menu)) {
    case 0:
        choose_order();
        break;
    case 1:
        switch_view();
        break;
    case 2:
        all_pictures_open();
        break;
    }
    return true;
}

/* ---- the app ---- */

static union {
    long align;
    char bytes[PICTURES_BYTES];
} picture_memory;
static union {
    long align;
    char bytes[WORK_BYTES];
} work_memory;

/* What pictures are mixed from on a screen of few colours */
static void use_picture_colors(void)
{
    static const ui_color colors[] = {
        0xd03028, 0x2860c0, 0x309850, 0xf0c030, 0x70c0e0, 0x803890, 0xb07850,
    };

    ui_use_colors(colors, ARRAYLEN(colors));
}

bool start_maker(void)
{
    use_picture_colors();
    pictures_init(picture_memory.bytes);
    return maker_start(work_memory.bytes, sizeof(work_memory));
}

static enum plugin_status leave_status = PLUGIN_OK;

void leave_for(enum plugin_status status)
{
    leave_status = status;
    ui_quit();
}

static void app_leave(enum plugin_status status)
{
    (void)status;
    remember_place();
    maker_stop();
    saved_store();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "covers", .first = &start_screen, .leave = app_leave,
        .texts = &covers_texts,
    };

    start_with(parameter);
    db_init();
    album_list_init();
    saved_load();
    enum plugin_status status = ui_run(&app);
    return status == PLUGIN_OK ? leave_status : status;
}
