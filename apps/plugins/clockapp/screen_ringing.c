/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An alarm rings: snooze with a press, stop with a hold, so that nobody
 * stops it half asleep. */
#include "clock.h"
#include "alarms.h"
#include "bead.h"
#include "big_time.h"
#include "calendar.h"
#include "sound.h"
#include "state.h"
#include "lib/helper.h"

#define UNANSWERED_TICKS (10 * 60 * HZ)         /* then it stops by itself */
#define HOLD_TICKS       HZ
#define PULSE_TICKS      (2 * HZ)
#define TICKS_PER_SECOND 10

enum { ID_SNOOZE = 1, ID_STOP };

static int ringing = -1;                /* the alarm that does; -1: none */
static long ringing_since;
static bool plays_music;                /* and not the beeps */
static bool stop_is_held;
static long held_since;
static struct tm shown;

/* ---- the sound ---- */

#ifdef HAVE_SHARED_CODEC_PLUGIN_BUFFER
/* Music needs the memory Clock is in: an alarm with music leaves Clock and
 * lets the playlist go on */
static bool start_music(void)
{
    return false;
}

static bool must_leave_for_music(int alarm)
{
    return state.alarms[alarm].sound == ALARM_MUSIC &&
           rb->global_status->resume_index != -1;
}
#else
/* The track that is paused, or the playlist where it was last */
static bool start_music(void)
{
    int status = rb->audio_status();

    if (status & AUDIO_STATUS_PLAY) {
        rb->audio_resume();
        return true;
    }
    if (status || rb->global_status->resume_index == -1 ||
        rb->playlist_resume() == -1)
        return false;
    rb->playlist_resume_track(rb->global_status->resume_index,
                              rb->global_status->resume_crc32,
                              rb->global_status->resume_elapsed,
                              rb->global_status->resume_offset);
    return true;
}

static bool must_leave_for_music(int alarm)
{
    (void)alarm;
    return false;
}
#endif

/* ---- ringing ---- */

static void start_ringing(int alarm)
{
    ringing = alarm;
    ringing_since = *rb->current_tick;
    stop_is_held = false;
    plays_music = state.alarms[alarm].sound == ALARM_MUSIC && start_music();
    if (!plays_music)
        sound_start(SOUND_ALARM);
    backlight_force_on();
    rb->backlight_on();
}

static void snooze(void)
{
    alarm_snooze(ringing);
    if (plays_music && (rb->audio_status() & AUDIO_STATUS_PLAY))
        rb->audio_pause();
}

static void end_ringing(void)
{
    ringing = -1;
    clock_set_backlight();
    state_save();
    ui_pop();
}

/* It has been answered. An alarm that has no snooze stops either way. */
static void answer(bool wants_snooze)
{
    if (wants_snooze && state.alarms[ringing].snooze_minutes)
        snooze();
    else
        alarm_stop(ringing);
    end_ringing();
}

bool ringing_is_open(void)
{
    return ringing >= 0;
}

void ringing_abandon(void)
{
    if (ringing >= 0)
        alarm_stop(ringing);
    ringing = -1;
}

/* ---- drawing ---- */

/* From the top; the buttons follow in what is left */
static struct { struct rect time, track, stop; } places;

static void name_screen(const char *time)
{
    char name[TIME_TEXT + 8];

    rb->snprintf(name, sizeof(name), "Alarm %s", time);
    ui_say_times_of_day(true);
    ui_name(UI_ID_SCREEN, name);
    ui_say_times_of_day(false);
}

static void draw_title(struct rect r)
{
    const struct alarm *alarm = &state.alarms[ringing];
    const char *word = ui_tr(CLOCK_ALARM);
    char time[TIME_TEXT];
    int gap = ui_metrics.gap;

    ui_format_clock(time, TIME_TEXT, alarm->hour, alarm->minute);
    if (ui_is_read())
        name_screen(time);
    if (ui_has_large_font() && ui_text_width(word) + gap +
                               ui_text_width(time) > r.w) {
        char line[TIME_TEXT + 40];
        rb->snprintf(line, sizeof(line), "%s %s", word, time);
        ui_text(r, line, ui_colors.negative, UI_CENTER);
        return;
    }
    r = rect_centered(r, ui_text_width(word) + gap + ui_text_width(time),
                      r.h);
    ui_text(r, word, ui_colors.negative, UI_LEFT);
    ui_text(r, time, ui_colors.text_dim, UI_RIGHT);
}

/* A large bead that swells and shrinks. At its largest its glow, three times
 * the radius, just fits. */
static void draw_pulse(struct rect track)
{
    int phase = ui_now() % PULSE_TICKS * 200 / PULSE_TICKS;    /* 0..199 */
    int swell = phase < 100 ? phase : 200 - phase;
    int radius = UI_SUBPIXELS(track.h - 2) / 6 * (75 + swell / 4) / 100;

    track_line(track, 0, 1000, ui_colors.outline, 255);
    bead_draw_sized(track_point(track, 500), radius, ui_colors.negative);
}

static int held_permille(void)
{
    if (!stop_is_held)
        return 0;
    return MIN((ui_now() - held_since) * 1000 / HOLD_TICKS, 1000);
}

static void draw_stop_button(struct rect r)
{
    int size, x, y, thickness = 3;

    ui_text(rect_cut_bottom(&r, ui_metrics.text), ui_tr(CLOCK_HOLD_TO_STOP),
            ui_colors.negative, UI_CENTER);
    size = MIN(r.h - 4, ui_metrics.target * 3 / 2);
    x = rect_mid_x(r);
    y = rect_mid_y(r);
    ui_ring(x, y, size / 2, thickness, ui_colors.negative);
    if (stop_is_held)
        ui_arc(x, y, size / 2, thickness + 1, 0, held_permille() * 360 / 1000,
               ui_colors.text);
    ui_fill(rect_centered(r, size / 4, size / 4), ui_colors.negative);
}

/* With keys there is no button: a line fills while Select is held */
static void draw_stop_line(struct rect r)
{
    ui_text(rect_cut_top(&r, ui_metrics.text),
            ui_tr(ui_has_large_font() && !ui_is_read()
                      ? CLOCK_HOLD_SELECT_SHORT : CLOCK_HOLD_SELECT),
            ui_colors.negative, UI_CENTER);
    rect_cut_top(&r, ui_metrics.gap);
    if (stop_is_held)
        ui_progress(rect_cut_top(&r, 3), held_permille(),
                    ui_colors.negative);
}

static void draw_answers(struct rect area)
{
    int minutes = state.alarms[ringing].snooze_minutes;
    char label[64];

    if (UI_TOUCH && minutes) {
        rb->snprintf(label, sizeof(label), ui_tr(CLOCK_SNOOZE_MINUTES),
                     minutes);
        ui_button(rect_cut_top(&area, ui_metrics.button), label, UI_PRIMARY,
                  ID_SNOOZE);
    }
    rect_cut_top(&area, ui_metrics.gap);
    places.stop = area;
    ui_target(area, ID_STOP);
    if (UI_TOUCH)
        draw_stop_button(area);
    else
        draw_stop_line(area);
    if (stop_is_held)
        ui_animate(area);
}

static void draw(void)
{
    struct rect area = ui_screen_area();
    char time[TIME_TEXT];

    if (ringing < 0)
        return;
    ui_key_hint(&area, ui_tr(state.alarms[ringing].snooze_minutes
                                 ? CLOCK_SNOOZE : CLOCK_KEY_STOP), NULL);
    rect_cut_top(&area, ui_metrics.gap);
    draw_title(rect_cut_top(&area, ui_metrics.text));
    rect_cut_top(&area, ui_metrics.gap);
    places.time = rect_cut_top(&area, area.h * 3 / 10);
    ui_format_clock_split(time, TIME_TEXT, shown.tm_hour, shown.tm_min);
    big_time_draw(places.time, time, ui_colors.text, UI_CENTER);
    places.track = rect_cut_top(&area, TRACK_SIZE * 3);
    draw_pulse(places.track);
    draw_answers(area);
}

/* ---- it goes on ---- */

static bool time_has_passed(long since, int ticks)
{
    return !TIME_BEFORE(*rb->current_tick, since + ticks);
}

static void enter(void)
{
    shown = *time_now();
}

static void tick(void)
{
    int minute = shown.tm_min;

    /* Select held down, which comes as no event of its own */
    if (!UI_TOUCH && ui_is_pressed(ID_STOP) != stop_is_held) {
        stop_is_held = !stop_is_held;
        held_since = *rb->current_tick;
        ui_redraw_rect(places.stop);
    }
    if (time_has_passed(ringing_since, UNANSWERED_TICKS)) {
        alarm_miss(ringing);
        end_ringing();
        return;
    }
    if (stop_is_held && time_has_passed(held_since, HOLD_TICKS)) {
        answer(false);
        return;
    }
    shown = *time_now();
    if (shown.tm_min != minute) {
        rb->backlight_on();
        ui_redraw_rect(places.time);
    }
    ui_redraw_rect(places.track);
}

/* A finger on the stop button, or off it */
static void hold(bool held)
{
    stop_is_held = held;
    held_since = *rb->current_tick;
}

static bool event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_TOUCH_DOWN:
        hold(event->target == ID_STOP);
        return true;
    case UI_TOUCH_DRAG:
        if (!rect_contains(places.stop, event->x, event->y))
            hold(false);
        return true;
    case UI_TOUCH_UP:
    case UI_TOUCH_TAP:
        hold(false);
        return true;
    case UI_ACTIVATE:
        hold(false);
        if (event->target == ID_SNOOZE)
            answer(true);
        return true;
    case UI_KEY_SELECT:
    case UI_KEY_BACK:
        answer(true);
        return true;
    case UI_KEY_SELECT_LONG:
        answer(false);
        return true;
    default:
        return false;
    }
}

void ringing_open(int alarm)
{
    static const struct ui_screen ringing_screen = {
        .name = "ring", .enter = enter, .draw = draw, .event = event,
        .tick = tick, .tick_hz = TICKS_PER_SECOND, .keep_awake = true,
    };

    if (must_leave_for_music(alarm)) {
        alarm_stop(alarm);
        clock_leave_for_music();
        return;
    }
    if (ringing_is_open()) {            /* the one before counts as stopped */
        alarm_stop(ringing);
        start_ringing(alarm);
        ui_redraw();
        return;
    }
    start_ringing(alarm);
    ui_push(&ringing_screen);
}
