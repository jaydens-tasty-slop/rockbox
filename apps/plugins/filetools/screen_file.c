/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A file: for a song what its tags say and how it is made, and for every
 * file its size, its date and where it is. */
#include "properties.h"
#include "cover.h"
#include "song.h"
#include "tag_summary.h"

enum { ACTION_TAGS = 1, ACTION_CHECKSUM, ACTION_CHECK_LIST };

static char path[MAX_PATH];
static struct dirinfo info;
static bool is_song, cover_is_loaded, tags_are_read;
static enum file_kind kind;
/* For the two lines at the top. The song's tags are read anew by other
 * screens, so they are copies; artist is "" if a song has none. */
static char title[MAX_PATH], artist[MAX_PATH];

/* ---- the file on the card ---- */

bool file_info_read(const char *of, struct dirinfo *found)
{
    char folder[MAX_PATH];
    const char *name = path_name(of);
    struct dirent *entry;
    DIR *dir;

    path_folder(folder, of);
    dir = rb->opendir(folder);
    if (!dir)
        return false;
    while ((entry = rb->readdir(dir)) && rb->strcmp(entry->d_name, name))
        ;
    if (entry)
        *found = rb->dir_get_info(dir, entry);
    rb->closedir(dir);
    return entry != NULL;
}

/* ---- a song ---- */

/* The top of the screen, and the side of the cover in it */
static int hero_height(void)
{
    if (ui_has_few_lines())             /* only the title */
        return 2 * ui_metrics.text + ui_metrics.gap;
    return MAX(3 * ui_metrics.text, 2 * ui_metrics.target / 3) +
           ui_metrics.gap;
}

/* "FLAC, 912 kbps", "MP3, 192 kbps, variable" */
static void add_format(void)
{
    char bitrate[12], text[80];

    rb->snprintf(bitrate, sizeof(bitrate), "%u", song.bitrate);
    ui_format(text, sizeof(text),
              ui_tr(song.vbr ? FILES_CODEC_VARIABLE : FILES_CODEC_BITRATE),
              rb->get_codec_string(song.codectype), bitrate);
    facts_add(ui_tr(LANG_FORMAT), text);
}

static void add_sample_rate(void)
{
    unsigned tenths = (song.frequency + 50) / 100;
    char text[24];

    if (song.frequency == 0)
        return;
    rb->snprintf(text, sizeof(text), "%u.%u kHz", tenths / 10, tenths % 10);
    ui_number_signs(text);
    facts_add(ui_tr(FILES_SAMPLE_RATE), text);
}

/* A tag that is a text in some files and a number in others */
static void add_tag_number(const char *label, const char *text, int number)
{
    char digits[12];

    if (!text && number > 0) {
        rb->snprintf(digits, sizeof(digits), "%d", number);
        text = digits;
    }
    facts_add(label, text);
}

static void add_song_facts(void)
{
    char text[24];

    facts_add(ui_tr(LANG_ID3_LENGTH),
              ui_format_seconds(text, sizeof(text), song.length / 1000));
    facts_add(ui_tr(LANG_ID3_ARTIST), song.artist);
    facts_add(ui_tr(LANG_ID3_ALBUM), song.album);
    add_tag_number(ui_tr(LANG_TRACK), song.track_string, song.tracknum);
    add_tag_number(ui_tr(LANG_ID3_YEAR), song.year_string, song.year);
    facts_add(ui_tr(LANG_ID3_GENRE), song.genre_string);
    facts_add_action(ui_tr(FILES_ALL_TAGS),
                     ui_tr(ui_has_large_font() ? FILES_COMPOSER_SHORT
                                               : FILES_COMPOSER_AND_REST),
                     ACTION_TAGS);
    add_format();
    add_sample_rate();
    facts_add(ui_tr(FILES_PICTURE), cover_describe());
}

static void set_titles(void)
{
    const char *name = path_name(path);

    if (is_song && song.title)
        name = song.title;
    rb->strlcpy(title, name, sizeof(title));
    rb->strlcpy(artist, is_song && song.artist ? song.artist : "",
                sizeof(artist));
}

/* Under the title: the artist, or "Picture, .jpg, 43 KB"; "Picture, 43 KB"
 * where there is no room for that */
static const char *subtitle(char *text, size_t size, int width)
{
    char kind[64], bytes[24];

    if (is_song)
        return artist[0] ? artist : ui_tr(FILES_NO_ARTIST_TAG);
    ui_format_bytes(bytes, sizeof(bytes), (uint32_t)info.size);
    ui_format(text, size, ui_tr(FILES_TWO_PARTS),
              kind_describe(kind, sizeof(kind), title), bytes);
    if (ui_text_width(text) > width)
        ui_format(text, size, ui_tr(FILES_TWO_PARTS), kind_name(title), bytes);
    return text;
}

/* ---- every file ---- */

/* "43.1 KB, 44,165 bytes" */
static void add_size(void)
{
    char bytes[24], exact[48], text[80];

    ui_format_bytes(bytes, sizeof(bytes), (uint32_t)info.size);
    rb->strlcpy(text, bytes, sizeof(text));
    if (info.size >= 1024)              /* below that it is in bytes */
        ui_format(text, sizeof(text), ui_tr(FILES_TWO_PARTS), bytes,
                  format_amount(exact, sizeof(exact), info.size,
                                FILES_BYTES));
    facts_add(ui_tr(FILES_SIZE), text);
}

static void add_file_facts(void)
{
    char text[MAX_PATH];

    add_size();
    facts_add(ui_tr(FILES_TYPE),
              kind_describe(text, sizeof(text), path_name(path)));
    facts_add(ui_tr(FILES_CHANGED),
              format_file_time(text, sizeof(text), info.mtime));
    facts_add(ui_tr(LANG_NAME), path_name(path));
    path_folder(text, path);
    facts_add(ui_tr(FILES_FOLDER), text);
    facts_add_action(ui_tr(FILES_CHECKSUM),
                     ui_has_large_font() ? "MD5" : ui_tr(FILES_WORK_OUT_MD5),
                     ACTION_CHECKSUM);
}

/* In draw(), for the texts to be in the language that is drawn or said */
static void fill_facts(void)
{
    facts_clear();
    if (kind == KIND_CHECKSUMS)
        facts_add_action(ui_tr(FILES_CHECK_THE_FILES),
                         ui_tr(FILES_AS_THE_LIST_SAYS), ACTION_CHECK_LIST);
    if (tags_are_read)
        add_song_facts();
    add_file_facts();
}

static void file_enter(void)
{
    if (ui_focus() == 0)
        facts_show_top();
    tags_are_read = is_song && song_read(path);
    if (tags_are_read && !cover_is_loaded) {
        cover_load(hero_height());
        cover_is_loaded = true;
    }
}

/* ---- the screen ---- */

static void draw_hero(struct rect r)
{
    if (ui_has_few_lines()) {
        ui_text_wrapped(r, title, ui_colors.text, UI_LEFT);
        return;
    }

    struct rect picture = rect_cut_left(&r, r.h);
    char text[96];

    if (!cover_draw(picture)) {
        ui_card(picture, 0);
        ui_icon(rect_centered(picture, r.h / 2, r.h / 2), icon_of_kind(kind),
                ui_colors.accent);
    }
    rect_cut_left(&r, ui_metrics.gap);

    int title_height = wrapped_height(r.w, title, 2);
    r = rect_centered(r, r.w, title_height + ui_metrics.text);
    ui_text_wrapped(rect_cut_top(&r, title_height), title, ui_colors.text,
                    UI_LEFT);
    ui_text(r, subtitle(text, sizeof(text), r.w), ui_colors.text_dim, UI_LEFT);
}

static void file_draw(void)
{
    struct rect area = ui_screen_area();

    fill_facts();
    ui_header(&area, ui_tr(is_song ? FILES_SONG : LANG_PROPERTIES), true);
    ui_key_hint_if_room(&area, facts_hint());
    draw_hero(rect_cut_top(&area, hero_height()));
    rect_cut_top(&area, ui_metrics.gap);
    facts_draw(area);
}

static void show_all_tags(void)
{
    struct tm changed;

    rb->gmtime_r(&info.mtime, &changed);
    if (song_read(path))
        core_show_tags(&song, &changed, 1);
}

static bool file_event(const struct ui_event *event)
{
    int action;

    if (!facts_event(event, &action))
        return app_menu_event(event);
    if (action == ACTION_TAGS)
        show_all_tags();
    else if (action == ACTION_CHECKSUM)
        checksum_show(path);
    else if (action == ACTION_CHECK_LIST)
        check_list_show(path);
    return true;
}

const struct ui_screen file_screen = {
    .name = "file", .enter = file_enter, .draw = file_draw,
    .event = file_event,
};

bool file_prepare(const char *of)
{
    if (!file_info_read(of, &info))
        return false;
    rb->strlcpy(path, of, sizeof(path));
    kind = kind_of_file(path_name(path));
    is_song = kind == KIND_MUSIC && song_read(path);
    cover_forget();
    cover_is_loaded = false;
    set_titles();
    return true;
}
