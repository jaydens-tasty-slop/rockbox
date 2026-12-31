/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The file, the menu, and the screen without a file */
#include "records.h"
#include "lib/appearance.h"

const struct records_app *records_app;
struct text_file records_text;

static int file = -1;
static char path[MAX_PATH];

/* ".pgn" without the dot, which the texts have */
static const char *ending_letters(void)
{
    return records_app->ending + 1;
}

/* ---- The file ---- */

static int read_file(void *context, uint32_t offset, void *to, int size)
{
    (void)context;
    if (rb->lseek(file, offset, SEEK_SET) < 0)
        return -1;
    return rb->read(file, to, size);
}

static void file_close(void)
{
    if (file >= 0)
        rb->close(file);
    file = -1;
}

/* false, with a toast, if it can't be opened */
static bool file_open(const char *new_path)
{
    size_t size = 0;
    uint32_t *memory = ui_plugin_memory(&size);

    file_close();
    file = rb->open(new_path, O_RDONLY);
    if (file < 0)
    {
        ui_toast(ui_tr(RECORDS_CANT_OPEN));
        return false;
    }
    rb->strlcpy(path, new_path, sizeof(path));
    text_open(&records_text, read_file, NULL, rb->ffilesize(file));
    records_app->index_start(memory, size / sizeof(*memory));
    records_list_reset();
    return true;
}

const char *records_file_name(void)
{
    return path_name(path);
}

static bool shows_in_browser(char *name, int attributes,
                             struct tree_context *context)
{
    (void)context;
    if (name[0] == '.')
        return false;
    return (attributes & ATTR_DIRECTORY)
           || path_ends_with(name, records_app->ending);
}

bool records_choose_file(void)
{
    static char chosen[MAX_PATH], title[64];
    struct browse_context browse = {
        .dirfilter = SHOW_ALL,
        .flags = BROWSE_SELECTONLY | BROWSE_NO_CONTEXT_MENU | BROWSE_DIRFILTER,
        .title = title, .icon = Icon_NOICON, .root = "/",
        .buf = chosen, .bufsize = sizeof(chosen),
        .callback_show_item = shows_in_browser,
    };

    chosen[0] = '\0';
    ui_format(title, sizeof(title), ui_tr(RECORDS_CHOOSE_ENDING),
              ending_letters());
    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_enable(i, true, NULL);
    rb->rockbox_browse(&browse);
    FOR_NB_SCREENS(i)
        rb->viewportmanager_theme_undo(i, false);
    rb->lcd_setfont(FONT_UI);
    ui_redraw();
    return (browse.flags & BROWSE_SELECTED) && chosen[0] && file_open(chosen);
}

/* ---- The files of Rockbox's games ---- */

static const struct records_own_file *own_file(int which)
{
    for (int i = 0; i < records_app->own_count; i++)
        if (rb->file_exists(records_app->own_files[i].path) && which-- == 0)
            return &records_app->own_files[i];
    return NULL;
}

int records_add_own(const char **entries, int count)
{
    const struct records_own_file *own;

    for (int i = 0; i < RECORDS_OWN_MAX && (own = own_file(i)); i++)
        entries[count++] = ui_tr(own->name);
    return count;
}

bool records_open_own(int which)
{
    const struct records_own_file *own = own_file(which);

    return own && file_open(own->path);
}

/* ---- For every screen ---- */

int records_menu(const char *const *entries, int count)
{
    const struct ui_app_menu menu = {
        .title = ui_tr(RECORDS_NAME), .entries = entries, .count = count,
        .help = ui_tr(RECORDS_HELP), .about = ui_tr(RECORDS_ABOUT),
    };

    return ui_app_menu(&menu);
}

bool records_time_is_up(long since)
{
    return TIME_AFTER(*rb->current_tick, since + HZ / 25);
}

/* A screen with few colours has to be told those of the board. mp_board.c
 * keeps its wood to itself, so it is here again. */
ui_color records_wood(bool dark_square)
{
    return ui_mix(dark_square ? 0x9A6A44 : 0xE4CBA0, ui_colors.background,
                  appearance_dark() ? 35 : 0);
}

const char *records_known_name(const char *name)
{
    return name[0] ? name : ui_tr(RECORDS_UNKNOWN);
}

void records_short_name(const char *name, char *out, int size)
{
    char *comma;

    rb->strlcpy(out, name, size);
    comma = rb->strchr(out, ',');
    if (comma && comma > out)
        *comma = '\0';
}

void records_write_parts(char *out, int size, const char *first,
                         const char *second)
{
    if (first[0] && second[0])
        ui_format(out, size, ui_tr(RECORDS_TWO_PARTS), first, second);
    else
        rb->strlcpy(out, first[0] ? first : second, size);
}

void records_write_line(struct text_writer *writer, int label,
                        const char *value, const char *more)
{
    char noted[128], line[192];

    if (!value[0])
        return;
    if (more[0])
        ui_format(noted, sizeof(noted), ui_tr(RECORDS_WITH_NOTE), value, more);
    else
        rb->strlcpy(noted, value, sizeof(noted));
    ui_format(line, sizeof(line), ui_tr(RECORDS_LABELLED), ui_tr(label), noted);
    text_write_string(writer, line);
    text_write_string(writer, "\n");
}

/* ---- Without a file ---- */

enum { ID_CHOOSE = 1, ID_OWN };

static void start_draw(void)
{
    struct rect area = ui_screen_area();
    const char *own_names[RECORDS_OWN_MAX];
    int own_count = records_add_own(own_names, 0);
    char text[320] = "";

    ui_header(&area, ui_tr(RECORDS_NAME), true);
    ui_key_hint(&area, ui_tr(own_count ? RECORDS_SELECT : RECORDS_CHOOSE_FILE),
                NULL);
    ui_button(ui_cut_buttons(&area),
              ui_tr(RECORDS_CHOOSE_FILE), UI_PRIMARY, ID_CHOOSE);
    rect_cut_bottom(&area, ui_metrics.gap);
    for (int i = own_count - 1; i >= 0; i--)
    {
        ui_button(ui_cut_buttons(&area), own_names[i],
                  UI_SECONDARY, ID_OWN + i);
        rect_cut_bottom(&area, ui_metrics.gap);
    }
    if (!UI_SMALL || !own_count)
        ui_format(text, sizeof(text), ui_tr(RECORDS_NO_FILE),
                  ending_letters());
    ui_message(area, UI_SMALL ? UI_ICON_NONE : UI_ICON_FILE,
               ui_tr(RECORDS_NO_FILE_TITLE), text);
}

static bool start_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU)
        records_menu(NULL, 0);
    else if (event->type != UI_ACTIVATE)
        return false;
    else if (event->target >= ID_OWN
             ? records_open_own(event->target - ID_OWN)
             : records_choose_file())
        ui_push(&records_list_screen);
    return true;
}

static const struct ui_screen start_screen = {
    .name = "start", .draw = start_draw, .event = start_event,
};

/* ---- */

static void leave(enum plugin_status status)
{
    if (status != PLUGIN_POWEROFF)      /* that can fail, and the app go on */
        file_close();
}

enum plugin_status records_run(const struct records_app *app,
                               const char *new_path)
{
    struct ui_app ui = {
        .name = app->name, .leave = leave, .uses_plugin_buffer = true,
        .texts = &game_records_texts,
    };

    records_app = app;
    ui_texts_load(ui.texts);    /* file_open() takes memory and may speak */
    ui.first = new_path && file_open(new_path) ? &records_list_screen
                                               : &start_screen;
    return ui_run(&ui);
}
