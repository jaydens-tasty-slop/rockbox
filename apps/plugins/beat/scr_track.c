/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A track from a .tempo file: its parts, and where it is in them. */
#include "beat.h"
#include "plugintexts/beat.h"

enum { ID_BACKWARD = 1, ID_PLAY, ID_ONWARD };

static void track_enter(void)
{
    static bool told;
    char text[96];

    metronome_keep_light();
    if (ui_focus() == 0)
        ui_set_focus(ID_PLAY);
    if (told || track.error_count == 0 || track.part_count == 0)
        return;
    told = true;
    rb->snprintf(text, sizeof(text),
                 ui_plural(BEAT_LEFT_OUT, track.error_count),
                 track.error_count);
    ui_toast(text);
}

/* ---- drawing ---- */

static const ui_text_id error_texts[] = {
    [TEMPO_MISSING] = BEAT_ERROR_MISSING,
    [TEMPO_BAD_TEMPO] = BEAT_ERROR_TEMPO,
    [TEMPO_BAD_METER] = BEAT_ERROR_METER,
    [TEMPO_BAD_PATTERN] = BEAT_ERROR_PATTERN,
    [TEMPO_BAD_VOLUME] = BEAT_ERROR_VOLUME,
    [TEMPO_TOO_LONG] = BEAT_ERROR_LONG,
};

static void draw_nothing(struct rect r)
{
    char detail[128];

    if (track.error_count > 0) {
        char line[12];
        rb->snprintf(line, sizeof(line), "%d", track.first_error_line);
        ui_format(detail, sizeof(detail), ui_tr(BEAT_LINE_ERROR), line,
                  ui_tr(error_texts[track.first_error]));
    } else
        rb->strlcpy(detail, ui_tr(BEAT_NO_PARTS), sizeof(detail));
    ui_message(r, UI_ICON_FILE, ui_tr(BEAT_NOTHING), detail);
}

static void describe_bar(char *text, size_t size, const struct part *part,
                         struct position at)
{
    char bar[12], bars[12];

    if (part->bars == 0) {
        rb->snprintf(text, size, ui_tr(BEAT_BAR), (unsigned)at.bar + 1);
        return;
    }
    rb->snprintf(bar, sizeof(bar), "%u", (unsigned)at.bar + 1);
    rb->snprintf(bars, sizeof(bars), "%u", (unsigned)part->bars);
    ui_format(text, size, ui_tr(BEAT_BAR_OF), bar, bars);
}

static void describe_part(char *text, size_t size, struct position at)
{
    char part[12], parts[12];

    rb->snprintf(part, sizeof(part), "%d", at.part + 1);
    rb->snprintf(parts, sizeof(parts), "%d", track.part_count);
    ui_format(text, size, ui_tr(BEAT_PART_OF), part, parts);
}

static void draw_place(struct rect r, const struct part *part,
                       struct position at)
{
    char text[64];

    describe_bar(text, sizeof(text), part, at);
    struct rect line = rect_cut_top(&r, ui_metrics.text);
    ui_text(line, text, ui_colors.text, UI_LEFT);
    describe_part(text, sizeof(text), at);
    ui_text(line, text, ui_colors.text_dim, UI_RIGHT);

    rect_cut_top(&r, UI_SMALL ? 2 : 6);
    if (part->bars > 0)
        ui_progress(rect_cut_top(&r, UI_SMALL ? 3 : 6),
                    (at.bar * part->beats + at.beat + 1) * 1000 /
                    (part->bars * part->beats), ui_colors.accent);
}

static void draw_part_line(struct rect r, const struct part *part)
{
    char meter[12];

    rb->snprintf(meter, sizeof(meter), "%d/%d", part->beats, part->unit);
    struct rect right = rect_cut_right(&r, ui_text_width(meter));
    ui_text(right, meter, ui_colors.text, UI_RIGHT);
    rect_cut_right(&r, ui_metrics.gap);
    ui_text(r, part->label[0] ? part->label : tempo_name(metronome_tempo()),
            ui_colors.text_dim, UI_LEFT);
}

static void draw_controls(struct rect r)
{
    /* as on a tape, back is at the left in every language */
    bool mirrored = ui_mirror_pause();

    ui_icon_button(rect_column(r, 0, 3, ui_metrics.gap), UI_ICON_PREVIOUS,
                   UI_SECONDARY, ID_BACKWARD);
    ui_icon_button(rect_column(r, 1, 3, ui_metrics.gap),
                   engine_running() ? UI_ICON_PAUSE : UI_ICON_PLAY,
                   UI_PRIMARY, ID_PLAY);
    ui_icon_button(rect_column(r, 2, 3, ui_metrics.gap), UI_ICON_NEXT,
                   UI_SECONDARY, ID_ONWARD);
    ui_mirror_resume(mirrored);
}

static const char *select_hint(void)
{
    switch (ui_focus()) {
    case ID_BACKWARD:
        return ui_tr(BEAT_HINT_BACK);
    case ID_ONWARD:
        return ui_tr(BEAT_HINT_ON);
    default:
        return ui_tr(engine_running() ? BEAT_HINT_STOP : BEAT_HINT_START);
    }
}

static void track_draw(void)
{
    struct rect area = ui_screen_area();
    char digits[8];

    ui_header(&area, track_name, true);
    if (track.part_count == 0) {
        draw_nothing(area);
        return;
    }
    ui_key_hint(&area, select_hint(), NULL);
    rect_cut_bottom(&area, UI_TOUCH ? 0 : ui_metrics.gap);
    draw_controls(ui_cut_buttons(&area));
    rect_cut_bottom(&area, ui_metrics.gap);

    struct rect moving = area;          /* all this follows the beat */
    /* the tempo needs what a large font leaves */
    struct rect stage = rect_cut_top(&area, area.h *
                                            (ui_is_crowded() ? 28 : 42) / 100);
    ui_fill_round(stage, ui_metrics.radius,
                  stage_background(ui_colors.surface));
    stage_draw(stage);
    rect_cut_top(&area, ui_metrics.gap / 2);

    const struct part *part = metronome_part();
    draw_part_line(rect_cut_top(&area, ui_metrics.text), part);
    draw_place(rect_cut_bottom(&area, ui_metrics.text + (UI_SMALL ? 5 : 12)),
               part, metronome_position());
    rect_cut_bottom(&area, ui_metrics.gap);
    rect_cut_top(&area, ui_metrics.gap / 2);

    rb->snprintf(digits, sizeof(digits), "%d", metronome_tempo());
    int height = ui_digits_fit(area.w, area.h, "0000");
    ui_digits(rect_centered(area, area.w, height), digits, ui_colors.text,
              UI_CENTER);
    if (engine_running())
        ui_animate(moving);
}

/* ---- events ---- */

static void seek(void (*move)(struct sequence *sequence, int direction),
                 int direction)
{
    bool running = engine_running();

    /* what was filled ahead is not heard any more: start afresh there */
    struct position at = metronome_position();
    engine_stop();
    engine_sequence.at = at;
    move(&engine_sequence, direction);
    if (running)
        metronome_start();
    ui_redraw();
}

static void stop_here(void)
{
    struct position at = metronome_position();

    metronome_stop();
    engine_sequence.at = at;
}

static void open_menu(void)
{
    const char *entries[] = {
        ui_tr(settings.repeat_track ? BEAT_REPEAT_ON : BEAT_REPEAT_OFF),
        ui_tr(BEAT_SOUND_LIGHT), ui_tr(BEAT_LARGE_BEAT),
    };
    const struct ui_app_menu menu = {
        .title = ui_tr(BEAT_TRACK_TITLE), .entries = entries,
        .count = ARRAYLEN(entries), .help = ui_tr(BEAT_TRACK_HELP),
    };

    switch (ui_app_menu(&menu)) {
    case 0:
        settings.repeat_track = !settings.repeat_track;
        engine_sequence.repeat = settings.repeat_track;
        ui_toast(ui_tr(settings.repeat_track ? BEAT_REPEATS : BEAT_ONCE));
        break;
    case 1:
        ui_push(&sound_screen);
        break;
    case 2:
        ui_push(&big_screen);
        break;
    default:
        break;
    }
}

static bool track_activate(int target)
{
    switch (target) {
    case ID_BACKWARD:
        seek(sequence_seek, -1);
        return true;
    case ID_ONWARD:
        seek(sequence_seek, 1);
        return true;
    case ID_PLAY:
        if (engine_running())
            stop_here();
        else
            metronome_start();
        return true;
    default:
        return false;
    }
}

static void change_volume(int steps)
{
    char text[48], volume[12];

    rb->adjust_volume(steps);
    rb->snprintf(volume, sizeof(volume), "%d", rb->global_status->volume);
    ui_format(text, sizeof(text), ui_tr(BEAT_VOLUME_NOW), volume,
              rb->sound_unit(SOUND_VOLUME));
    ui_toast(text);
}

static bool track_event(const struct ui_event *event)
{
    int direction = event->target == ID_BACKWARD ? -1 : 1;

    switch (event->type) {
    case UI_KEY_UP:
        change_volume(1);
        return true;
    case UI_KEY_DOWN:
        change_volume(-1);
        return true;
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_ACTIVATE:
        return track_activate(event->target);
    case UI_ACTIVATE_LONG:
        if (event->target == ID_PLAY)
            return false;
        seek(sequence_seek_part, direction);
        return true;
    default:
        return false;
    }
}

const struct ui_screen track_screen = {
    .name = "track", .enter = track_enter, .draw = track_draw,
    .event = track_event,
};
