/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "screen_play_time.h"
#include "core_ui.h"
#include "facts.h"
#include "numbers.h"
#include "paths.h"
#include "play_time.h"
#include "rows.h"
#include "work.h"

enum { ID_ALL = 1, ID_SAME_TAG };
enum { ACTION_SONGS = 1 };

static struct play_time count;
static bool same_tag;                   /* only the songs of this album */

/* A playlist file; path is "" for the current playlist */
static char path[MAX_PATH];
static struct dirinfo info;
static void (*show_songs)(const char *path);

static bool is_file(void)
{
    return path[0] != '\0';
}

/* ---- the facts ---- */

static unsigned percent(uint64_t part, uint64_t whole)
{
    return whole ? part * 100 / whole : 0;
}

static char *time_text(char *text, size_t size, uint64_t milliseconds)
{
    return ui_format_seconds(text, size, milliseconds / 1000);
}

/* "12:30 of 1:02:03, 20%" */
static void add_time_part(const char *label, uint64_t part, uint64_t whole)
{
    char part_text[16], whole_text[16], share[8], text[80];

    rb->snprintf(share, sizeof(share), "%u%%", percent(part, whole));
    ui_format(text, sizeof(text), ui_tr(FILES_OF_AND_SHARE),
              time_text(part_text, sizeof(part_text), part),
              time_text(whole_text, sizeof(whole_text), whole), share);
    facts_add(label, text);
}

static void add_current_facts(struct play_amount total)
{
    struct play_amount played = play_time_played(&count);
    struct play_amount left = play_time_left(&count);
    char text[96], first[24], second[24];

    if (same_tag)
        facts_add(play_time_tag_name(), play_time_tag_text());
    add_time_part(ui_tr(FILES_PLAYED), played.milliseconds, total.milliseconds);
    add_time_part(ui_tr(FILES_THIS_SONG), count.now.elapsed, count.now.length);
    ui_format(text, sizeof(text), ui_tr(FILES_OF),
              format_number(first, sizeof(first), played.songs),
              format_number(second, sizeof(second), total.songs));
    facts_add(ui_tr(FILES_SONG), text);
    ui_format(text, sizeof(text), ui_tr(FILES_PLAYED_AND_LEFT),
              ui_format_bytes(first, sizeof(first), played.bytes),
              ui_format_bytes(second, sizeof(second), left.bytes));
    facts_add(ui_tr(FILES_DATA), text);
}

static void add_averages(struct play_amount total)
{
    char text[32];

    if (total.songs == 0 || total.milliseconds == 0)
        return;
    facts_add(ui_tr(FILES_AVERAGE_SONG),
              ui_format_bytes(text, sizeof(text), total.bytes / total.songs));
    /* bytes a millisecond are 8 kbit a second */
    rb->snprintf(text, sizeof(text), "%u kbps",
                 (unsigned)(total.bytes * 8 / total.milliseconds));
    facts_add(ui_tr(FILES_AVERAGE_BITRATE), text);
}

static void add_file_facts(void)
{
    char text[MAX_PATH];

    facts_add_action(ui_tr(FILES_SONGS_TOGETHER),
                     ui_tr(FILES_TAGS_THEY_SHARE), ACTION_SONGS);
    facts_add(ui_tr(FILES_CHANGED),
              format_file_time(text, sizeof(text), info.mtime));
    facts_add(ui_tr(FILES_SIZE_OF_LIST),
              ui_format_bytes(text, sizeof(text), (uint32_t)info.size));
    path_folder(text, path);
    facts_add(ui_tr(FILES_FOLDER), text);
    facts_add(ui_tr(LANG_NAME), path_name(path));
}

static void fill_facts(void)
{
    struct play_amount total = play_time_total(&count);
    char text[80];

    facts_clear();
    if (is_file())
        facts_add(ui_tr(FILES_SONGS_LABEL),
                  format_number(text, sizeof(text), total.songs));
    else
        add_current_facts(total);
    if (count.failed > 0)
        facts_add(ui_tr(FILES_NOT_COUNTED_LABEL),
                  format_amount(text, sizeof(text), count.failed,
                                FILES_SONGS_UNREADABLE));
    facts_add(ui_tr(FILES_DATA_IN_ALL),
              ui_format_bytes(text, sizeof(text), total.bytes));
    add_averages(total);
    if (is_file())
        add_file_facts();
}

/* ---- drawing ---- */

static void hero_label(char *text, size_t size, uint64_t total)
{
    char total_text[16];

    if (is_file())
        rb->strlcpy(text, ui_tr(count.complete ? FILES_IN_ALL : FILES_SO_FAR),
                    size);
    else if (!count.complete)
        rb->strlcpy(text, ui_tr(count.after_complete ? FILES_LEFT
                                                     : FILES_LEFT_SO_FAR),
                    size);
    else
        rb->snprintf(text, size, ui_tr(FILES_LEFT_OF),
                     time_text(total_text, sizeof(total_text), total));
}

static void draw_hero(struct rect r)
{
    uint64_t total = play_time_total(&count).milliseconds;
    uint64_t left = play_time_left(&count).milliseconds;
    char digits[16], label[64];
    int done = play_time_progress(&count);

    if (count.complete && !is_file())
        done = total ? (total - left) * 1000 / total : 0;

    draw_busy_strip(rect_cut_bottom(&r, busy_strip_height()), done);
    rect_cut_bottom(&r, ui_metrics.gap);
    hero_label(label, sizeof(label), total);
    ui_text(rect_cut_bottom(&r, ui_metrics.text), label, ui_colors.text_dim,
            UI_LEFT);
    rect_cut_bottom(&r, ui_metrics.gap);
    draw_large_amount(r, time_text(digits, sizeof(digits), left), "");
}

/* All songs, or those that Single Mode plays */
static void draw_scope(struct rect *area)
{
    const char *tag = play_time_tag_name();
    const char *labels[2];

    if (is_file() || !tag)
        return;
    labels[0] = ui_tr(FILES_ALL_SONGS);
    labels[1] = ui_tr(play_time_only_this());
    ui_segments(rect_cut_top(area, ui_metrics.button), labels, 2, same_tag,
                ID_ALL);
    rect_cut_top(area, ui_metrics.gap);
}

static void play_time_draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, is_file() ? path_name(path) : ui_tr(FILES_PLAYING_TIME),
              true);
    ui_key_hint_if_room(&area, facts_hint());
    draw_scope(&area);
    draw_hero(rect_cut_top(&area, ui_metrics.text * (UI_SMALL ? 3 : 4) +
                                  2 * ui_metrics.gap));
    rect_cut_top(&area, ui_metrics.gap);
    fill_facts();
    facts_draw(area);
}

/* ---- counting ---- */

static void start(void)
{
    if (is_file())
        play_time_start_file(&count, path);
    else if (!play_time_start_current(&count, same_tag)) {
        ui_toast(ui_tr(FILES_PLAYLIST_ENDED));
        ui_set_tick_rate(0);
        return;
    }
    ui_set_tick_rate(WORK_TICKS_A_SECOND);
}

/* Once a second, when everything is counted */
static void follow(void)
{
    if (!play_time_follow(&count))
        start();
    ui_redraw();
}

static void play_time_tick(void)
{
    if (count.complete) {
        follow();
        return;
    }
    if (!work_do_some(play_time_step)) {
        ui_set_tick_rate(is_file() ? 0 : 1);
        ui_redraw();
    } else if (work_shows_now())
        ui_redraw();
}

static void play_time_enter(void)
{
    if (ui_focus() == 0)
        facts_show_top();
    if (play_time_is_running())
        ui_set_tick_rate(WORK_TICKS_A_SECOND);
    else if (!count.complete)
        start();
    else if (!is_file())
        ui_set_tick_rate(1);            /* follow the music */
}

/* ---- events ---- */

static bool play_time_event(const struct ui_event *event)
{
    int action;

    if (event->type == UI_ACTIVATE && !is_file() &&
        (event->target == ID_ALL || event->target == ID_SAME_TAG)) {
        same_tag = event->target == ID_SAME_TAG;
        start();
        return true;
    }
    if (!facts_event(event, &action))
        return app_menu_event(event);
    if (action == ACTION_SONGS) {
        play_time_stop();               /* both read the same song */
        show_songs(path);
    }
    return true;
}

const struct ui_screen play_time_screen = {
    .name = "play time", .enter = play_time_enter, .draw = play_time_draw,
    .event = play_time_event, .tick = play_time_tick,
};

bool play_time_prepare_current(void)
{
    path[0] = '\0';
    same_tag = false;
    return play_time_start_current(&count, false);
}

void play_time_prepare_file(const char *of, const struct dirinfo *file_info,
                            void (*show)(const char *path))
{
    rb->strlcpy(path, of, sizeof(path));
    info = *file_info;
    show_songs = show;
    count.complete = false;
}
