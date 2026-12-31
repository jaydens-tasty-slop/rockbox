/* SPDX-License-Identifier: GPL-2.0-or-later */
/* My Player: what this player is, how it's doing and what is on its card.
 * This file is the overview, which leads to the other screens. */
#include "pages.h"
#include "plugintexts/playerinfo_english.h"
#include "lib/ui/ui_job.h"
#include "junk_list.h"
#include "report.h"
#include "lib/player_name.h"

enum { ID_BATTERY = 1, ID_STORAGE, ID_LISTENING, ID_TIDY, ID_HARDWARE };

static const struct { int id; void (*open)(void); } places[] = {
    { ID_BATTERY, battery_open }, { ID_STORAGE, storage_open },
    { ID_LISTENING, listening_open }, { ID_TIDY, tidy_open },
    { ID_HARDWARE, hardware_open },
};

/* ---- the menu ---- */

void save_report(void)
{
    /* the texts name REPORT_FILE: from right to left its slash goes last */
    ui_toast(ui_tr(report_save() ? PLAYERINFO_SAVED_AS
                                 : PLAYERINFO_NOT_WRITTEN));
}

static int open_app_menu(void)
{
    const char *entries[] = { ui_tr(PLAYERINFO_SAVE_REPORT) };
    const struct ui_app_menu menu = {
        .title = ui_tr(PLAYERINFO_NAME), .entries = entries,
        .count = ARRAYLEN(entries),
        .help = ui_tr(PLAYERINFO_HELP),
#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER  /* there is no Battery bench */
        .help_part = "",
#else
        .help_part = ui_tr(PLAYERINFO_HELP_BATTERY_TEST),
#endif
    };

    return ui_app_menu(&menu);
}

bool menu_event(const struct ui_event *event)
{
    if (event->type != UI_KEY_MENU)
        return false;
    int chosen = open_app_menu();
    chart_colors_load();
    if (chosen == 0)
        save_report();
    return true;
}

/* ---- tiles ---- */

struct tile {
    int id;
    const char *label;
    const char *digits;         /* or NULL */
    const char *text;           /* the digits' unit, or the text */
    const char *detail;         /* under it, where there is room */
    ui_color color;
};

/* With a large font the tiles are rows of a list, without the detail */
static void draw_tile_as_row(struct rect r, const struct tile *tile)
{
    char value[32];

    rb->snprintf(value, sizeof(value), "%s%s%s",
                 tile->digits ? tile->digits : "", tile->digits ? " " : "",
                 tile->text);
    ui_list_row(r, UI_ICON_NONE, tile->label, value);
}

static void draw_tile(struct rect r, const struct tile *tile)
{
    if (ui_has_large_font()) {
        draw_tile_as_row(r, tile);
        return;
    }
    ui_card(r, tile->id);
    r = rect_inset(r, ui_metrics.gap, ui_metrics.gap / 2);
    ui_text(rect_cut_top(&r, ui_metrics.text), tile->label,
            ui_colors.text_dim, UI_LEFT);
    if (r.h >= 2 * ui_metrics.text + ui_metrics.gap)
        ui_text(rect_cut_bottom(&r, ui_metrics.text), tile->detail,
                ui_colors.text_dim, UI_LEFT);
    r = rect_centered(r, r.w, MIN(r.h, ui_metrics.text * 3 / 2));
    draw_value(r, tile->digits, tile->text, tile->color, UI_LEFT);
}

static bool fits_in_tile(struct rect r, const char *digits, const char *unit)
{
    char value[40];

    rb->snprintf(value, sizeof(value), "%s %s", digits, unit);
    return ui_has_large_font() ||
           ui_text_width(value) <= r.w - 2 * ui_metrics.gap;
}

static void draw_storage_tile(struct rect r)
{
    struct card_space space = card_space();
    char digits[12], total[16], unit[24], detail[32];
    struct tile tile = {
        .id = ID_STORAGE, .label = ui_tr(PLAYERINFO_STORAGE),
        .text = ui_tr(PLAYERINFO_LOOK_INSIDE),
        .detail = "", .color = ui_colors.text,
    };

    if (space.total > 0) {
        const char *bytes = ui_format_bytes_split(digits, sizeof(digits),
                                                  space.free);

        rb->snprintf(unit, sizeof(unit), ui_tr(PLAYERINFO_UNIT_FREE), bytes);
        if (!fits_in_tile(r, digits, unit)) {
            tile.label = ui_tr(PLAYERINFO_FREE);
            rb->strlcpy(unit, bytes, sizeof(unit));
        }
        rb->snprintf(detail, sizeof(detail), ui_tr(PLAYERINFO_OF_TOTAL),
                     ui_format_bytes(total, sizeof(total), space.total));
        tile.digits = digits;
        tile.text = unit;
        tile.detail = detail;
    }
    draw_tile(r, &tile);
}

static void draw_listening_tile(struct rect r)
{
    uint32_t minutes = saved.listening.played_seconds / 60;
    char digits[12], detail[32];
    struct tile tile = {
        .id = ID_LISTENING, .label = ui_tr(PLAYERINFO_LISTENING),
        .text = ui_tr(PLAYERINFO_COUNT),
        .detail = ui_tr(PLAYERINFO_NEVER_DONE), .color = ui_colors.text,
    };

    if (saved.has_listening) {
        rb->snprintf(digits, sizeof(digits), "%u",
                     (unsigned)(minutes < 120 ? minutes : minutes / 60));
        tile.digits = digits;
        tile.text = ui_tr(minutes < 120 ? PLAYERINFO_UNIT_MIN
                                        : PLAYERINFO_UNIT_HOURS);
        rb->snprintf(detail, sizeof(detail),
                     ui_plural(PLAYERINFO_TRACK_COUNT, saved.listening.tracks),
                     saved.listening.tracks);
        tile.detail = detail;
    }
    draw_tile(r, &tile);
}

static void draw_tidy_tile(struct rect r)
{
    char when[24], last[48];
    struct tile tile = {
        .id = ID_TIDY, .label = ui_tr(PLAYERINFO_TIDY_UP),
        .text = ui_tr(PLAYERINFO_FIND_JUNK),
        .detail = ui_tr(PLAYERINFO_NEVER_DONE), .color = ui_colors.text,
    };

    if (saved.has_tidied && moment_is_set(&saved.tidied_when)) {
        rb->snprintf(last, sizeof(last), ui_tr(PLAYERINFO_LAST_ON),
                     format_moment(when, sizeof(when), &saved.tidied_when));
        tile.detail = last;
    } else if (saved.has_tidied)
        tile.detail = ui_tr(PLAYERINFO_DONE_BEFORE);
    draw_tile(r, &tile);
}

static void draw_hardware_tile(struct rect r)
{
    char name[24], built[16];
    struct tile tile = {
        .id = ID_HARDWARE, .label = ui_tr(PLAYERINFO_THIS_PLAYER),
        .color = ui_colors.text,
        .text = player_name(name, sizeof(name)),
        .detail = hardware_value(FACT_BUILT, built, sizeof(built)),
    };

    if (!tile.detail[0])
        tile.detail = rb->rbversion;
    draw_tile(r, &tile);
}

/* ---- the battery ---- */

static struct battery_reading shown;

static void draw_battery_card(struct rect r)
{
    char digits[8], text[64], runtime[32];
    ui_color color = battery_color(&shown);

    ui_card(r, ID_BATTERY);
    r = rect_inset(r, ui_metrics.gap * 3 / 2, ui_metrics.gap);

    /* one line on a small screen, two where there is room */
    if (r.h >= 9 * ui_metrics.text / 2 && shown.state == BATTERY_IN_USE) {
        rb->snprintf(text, sizeof(text), ui_tr(PLAYERINFO_SINCE_CHARGE),
                     format_rough_duration(runtime, sizeof(runtime),
                                           rb->global_status->runtime));
        ui_text(rect_cut_bottom(&r, ui_metrics.text), text,
                ui_colors.text_dim, UI_LEFT);
    }
    ui_text(rect_cut_bottom(&r, ui_metrics.text + ui_metrics.gap / 2),
            battery_describe(text, sizeof(text), &shown), ui_colors.text,
            UI_LEFT);
    rect_cut_bottom(&r, ui_metrics.gap / 2);

    struct rect picture = rect_cut_right(&r, r.w * 2 / 5);
    int height = MIN(picture.w / 2, picture.h);
    draw_battery(rect_centered(picture, picture.w, height), shown.percent,
                 color);
    rb->snprintf(digits, sizeof(digits), "%d", shown.percent);
    draw_value(r, shown.percent < 0 ? NULL : digits,
               shown.percent < 0 ? ui_tr(PLAYERINFO_NOT_KNOWN) : "%", color,
               UI_LEFT);
}

static void draw_battery_row(struct rect r)
{
    char digits[8], text[32];

    rb->snprintf(digits, sizeof(digits), "%d %%", shown.percent);
    ui_list_row(r, UI_ICON_NONE,
                shown.percent < 0 ? ui_tr(LANG_BATTERY_MENU) : digits,
                battery_describe(text, sizeof(text), &shown));
}

/* ---- the overview ---- */

static void draw_overview_row(struct rect r, int index, bool focused)
{
    static void (*const draw[])(struct rect r) = {
        draw_battery_row, draw_storage_tile, draw_listening_tile,
        draw_tidy_tile, draw_hardware_tile,
    };

    (void)focused;
    draw[index](r);
}

static struct ui_list overview_list = {
    .count = ARRAYLEN(places), .draw_row = draw_overview_row,
    .first_id = ID_BATTERY,
};

static void overview_draw(void)
{
    struct rect area = ui_screen_area();
    int gap = ui_metrics.gap;

    ui_header(&area, ui_tr(PLAYERINFO_NAME), true);
    if (ui_has_large_font()) {
        ui_list(area, &overview_list);
        return;
    }
    ui_key_hint_if_room(&area, ui_tr(UI_OPEN));
    rect_cut_top(&area, UI_SMALL ? 0 : gap / 2);
    rect_cut_bottom(&area, UI_SMALL ? gap / 2 : 0);

    draw_battery_card(rect_cut_top(&area, area.h * 2 / 5));
    rect_cut_top(&area, gap);
    draw_storage_tile(rect_cell(area, 0, 2, 0, 2, gap));
    draw_listening_tile(rect_cell(area, 1, 2, 0, 2, gap));
    draw_tidy_tile(rect_cell(area, 0, 2, 1, 2, gap));
    draw_hardware_tile(rect_cell(area, 1, 2, 1, 2, gap));
}

static bool overview_event(const struct ui_event *event)
{
    if (ui_has_large_font() && ui_list_event(&overview_list, event))
        return true;
    if (event->type != UI_ACTIVATE)
        return menu_event(event);
    for (unsigned i = 0; i < ARRAYLEN(places); i++)
        if (places[i].id == event->target)
            places[i].open();
    return true;
}

static void overview_enter(void)
{
    chart_colors_load();
    shown = battery_read();
}

static void overview_tick(void)
{
    struct battery_reading now = battery_read();

    if (now.percent == shown.percent && now.state == shown.state &&
        now.minutes_left == shown.minutes_left)
        return;
    shown = now;
    ui_redraw();
}

static const struct ui_screen overview_screen = {
    .name = "overview", .enter = overview_enter, .draw = overview_draw,
    .event = overview_event, .tick = overview_tick, .tick_hz = 1,
};

static void app_leave(enum plugin_status status)
{
    (void)status;
    ui_job_abandon();
    junk_list_save();
    saved_store();
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "playerinfo", .first = &overview_screen, .leave = app_leave,
        .uses_plugin_buffer = true,     /* what Tidy up finds */
        .texts = &playerinfo_texts,
    };

    (void)parameter;
    saved_load();
    ui_say_times_of_day(true);          /* there are no others here */
    return ui_run(&app);
}
