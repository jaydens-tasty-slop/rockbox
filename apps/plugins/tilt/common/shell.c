/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "shell.h"
#include "setup.h"
#include "lib/ui/ui_mirror.h"

/* How far a player that was slow for a moment catches up */
#define MAX_STEPS_AT_ONCE 4
#define STEP_TICKS        (HZ / TILT_HZ)

/* To get a grip on it, before a game and after a pause */
#define READY_STEPS  TILT_HZ
#define RESUME_STEPS (TILT_HZ / 2)

/* On the start screen the sensor is only asked whether it is there */
#define START_TICK_HZ 10

static const struct shell_app *app;

static const struct ui_screen start_screen, play_screen, pause_screen,
                              over_screen;

/* ---- the menu ---- */

static void choose_steering(void)
{
    const char *const ways[] = { ui_tr(TILT_BY_TILT), ui_tr(TILT_BY_KEYS) };
    struct tilt_settings changed = *tilt_settings();
    int chosen = ui_choose(ui_tr(TILT_STEER_WITH), ways, ARRAYLEN(ways),
                           changed.steer_with_keys);

    if (chosen < 0)
        return;
    changed.steer_with_keys = chosen;
    tilt_change_settings(changed);
}

static void level_now(void)
{
    tilt_level_now();
    ui_toast(ui_tr(TILT_IS_LEVEL_NOW));
}

void shell_menu(void)
{
    const char *const entries[] = {
        ui_tr(TILT_LEVEL_NOW), ui_tr(TILT_SET_UP), ui_tr(TILT_STEER_WITH),
    };
    static void (*const actions[])(void) = {
        level_now, setup_open, choose_steering,
    };
    const struct ui_app_menu menu = {
        .title = ui_tr(app->title), .entries = entries,
        .count = ARRAYLEN(entries),
        .help = ui_tr(app->help), .about = ui_tr(app->about),
    };
    int chosen = ui_app_menu(&menu);

    if (chosen >= 0)
        actions[chosen]();
}

/* ---- the start screen ---- */

enum { ID_PLAY = 1, ID_OPTION };

/* What to know before playing: no sensor, or the best so far */
static const char *start_note(void)
{
    if (!tilt_has_sensor())
        return ui_tr(TILT_NO_SENSOR_STEER);
    return app->best ? app->best() : NULL;
}

static void draw_start_buttons(struct rect row)
{
    struct ui_choice play = {
        ui_tr(app->open ? TILT_LEVELS
                        : app->is_toy ? TILT_START : TILT_PLAY),
        UI_PRIMARY, ID_PLAY
    };

    if (app->option)
        ui_buttons_in(row, (struct ui_choice){ app->option(), UI_SECONDARY,
                                               ID_OPTION }, play);
    else
        ui_button(row, play.label, play.style, play.id);
}

static void draw_start(void)
{
    struct rect area = ui_screen_area(), text;
    const char *note = start_note(), *how = ui_tr(app->how);
    bool mirrored;

    ui_header(&area, ui_tr(app->title), true);
    ui_key_hint_if_room(&area,
                        ui_tr(UI_SMALL ? TILT_HOLD_MENU : TILT_HOLD_FOR_MENU));
    rect_cut_bottom(&area, ui_metrics.gap / 2);
    draw_start_buttons(ui_cut_buttons(&area));
    rect_cut_bottom(&area, ui_metrics.gap / 2);
    if (note)
        ui_text(rect_cut_bottom(&area, ui_metrics.text), note,
                ui_colors.accent, UI_CENTER);
    text = rect_cut_bottom(&area, ui_text_wrapped_height(area.w, how) +
                                  ui_metrics.gap / 2);
    ui_text_wrapped(text, how, ui_colors.text, UI_CENTER);
    area = rect_inset(area, 0, ui_metrics.gap / 2);
    /* a large font may leave no room for it */
    if (area.h < LCD_HEIGHT / 8)
        return;
    mirrored = ui_mirror_pause();
    app->picture(area);
    ui_mirror_resume(mirrored);
}

static void enter_start(void)
{
    ui_set_focus(ID_PLAY);
}

static void probe_sensor(void)
{
    bool had_sensor = tilt_has_sensor();

    tilt_update();
    if (tilt_has_sensor() != had_sensor)
        ui_redraw();
}

static bool start_event(const struct ui_event *event)
{
    if (event->type == UI_KEY_MENU) {
        shell_menu();
        return true;
    }
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_OPTION)
        app->change_option();
    else if (app->open)
        app->open();
    else
        shell_play();
    return true;
}

static const struct ui_screen start_screen = {
    .name = "start", .enter = enter_start, .draw = draw_start,
    .event = start_event, .tick = probe_sensor, .tick_hz = START_TICK_HZ,
};

/* ---- playing: what the app lays out itself isn't mirrored ---- */

static unsigned steps_played;
static long last_step;                  /* when it was due, in ticks */
static int ready_steps;                 /* left to wait; 0: it plays */
static bool is_new;                     /* level isn't taken yet */

unsigned shell_steps(void)
{
    return steps_played;
}

static void begin(void)
{
    bool mirrored = ui_mirror_pause();

    steps_played = 0;
    is_new = true;
    ready_steps = app->is_toy ? 1 : READY_STEPS;
    app->begin();
    ui_mirror_resume(mirrored);
}

void shell_play(void)
{
    begin();
    if (ui_current() == &over_screen)
        ui_replace(&play_screen);
    else
        ui_push(&play_screen);
}

/* The steps that are due. A menu or a slow frame doesn't make them pile
 * up. */
static int steps_due(void)
{
    int due = (*rb->current_tick - last_step) / STEP_TICKS;

    if (due > MAX_STEPS_AT_ONCE) {
        due = 1;
        last_step = *rb->current_tick;
    } else
        last_step += due * STEP_TICKS;
    return due;
}

static void wait_until_ready(int steps)
{
    ready_steps = MAX(ready_steps - steps, 0);
    if (ready_steps > 0)
        return;
    if (is_new)
        tilt_level_now();
    is_new = false;
    ui_redraw();
}

static void play_steps(int steps)
{
    bool mirrored = ui_mirror_pause();

    for (int i = 0; i < steps && ui_current() == &play_screen; i++) {
        steps_played++;
        app->step();
    }
    if (ui_current() == &play_screen)
        app->redraw();
    ui_mirror_resume(mirrored);
}

static void tick_play(void)
{
    int steps = steps_due();

    if (steps == 0)
        return;
    tilt_update();
    if (ready_steps > 0)
        wait_until_ready(steps);
    else
        play_steps(steps);
}

static void draw_ready(void)
{
    struct rect screen = { 0, 0, LCD_WIDTH, LCD_HEIGHT };
    struct rect card = rect_centered(screen, LCD_WIDTH * 7 / 8,
                                     2 * ui_metrics.text +
                                     4 * ui_metrics.gap);

    ui_fill_round(card, ui_metrics.radius, ui_colors.surface);
    card = rect_inset(card, ui_metrics.gap, ui_metrics.gap);
    ui_text(rect_row(card, 0, 2, 0),
            ui_tr(is_new && !tilt_by_keys() ? TILT_HOLD_LEVEL : TILT_READY),
            ui_colors.text, UI_CENTER);
    ui_text(rect_row(card, 1, 2, 0), ui_tr(TILT_HOW_TO_PAUSE),
            ui_colors.text_dim, UI_CENTER);
}

static void draw_play(void)
{
    bool mirrored = ui_mirror_pause();

    app->draw();
    ui_mirror_resume(mirrored);
    if (app->is_toy)                    /* there is nothing to read */
        ui_name(UI_ID_SCREEN, app->name);
    if (ready_steps > 0 && !app->is_toy)
        draw_ready();
}

static void enter_play(void)
{
    last_step = *rb->current_tick;
    if (!is_new)
        ready_steps = app->is_toy ? 1 : RESUME_STEPS;
}

static bool play_event(const struct ui_event *event)
{
    if ((app->event && app->event(event)) || tilt_event(event))
        return true;
    switch (event->type) {
    case UI_KEY_SELECT:
    case UI_KEY_BACK:
    case UI_KEY_MENU:
    case UI_TOUCH_TAP:
        ui_push(&pause_screen);
        return true;
    default:
        return false;
    }
}

static const struct ui_screen play_screen = {
    .name = "play", .enter = enter_play, .draw = draw_play,
    .event = play_event, .tick = tick_play, .tick_hz = TILT_HZ,
    .keep_awake = true, .diagonals = true, UI_PAUSES_LOCKED(ui_always, NULL)
};

/* ---- pause ---- */

enum { ID_RESUME = 1, ID_LEVEL, ID_AGAIN, ID_MENU, ID_LEAVE };

static const struct { ui_text_id label; int id; } pause_buttons[] = {
    { TILT_GO_ON, ID_RESUME }, { TILT_LEVEL_NOW, ID_LEVEL },
    { TILT_START_AGAIN, ID_AGAIN }, { TILT_MENU, ID_MENU },
    { TILT_LEAVE, ID_LEAVE },
};

static void draw_pause(void)
{
    struct rect area = ui_screen_area();
    int height;

    ui_header(&area, ui_tr(TILT_PAUSED), false);
    rect_cut_top(&area, ui_metrics.gap);
    height = MIN(rect_row(area, 0, ARRAYLEN(pause_buttons), ui_metrics.gap).h,
                 ui_metrics.button);
    for (int i = 0; i < (int)ARRAYLEN(pause_buttons); i++) {
        if (app->is_toy && pause_buttons[i].id == ID_AGAIN)
            continue;
        ui_button(rect_cut_top(&area, height), ui_tr(pause_buttons[i].label),
                  i == 0 ? UI_PRIMARY : UI_SECONDARY, pause_buttons[i].id);
        rect_cut_top(&area, ui_metrics.gap);
    }
}

/* The sensor goes on being read, for "Level now" */
static void tick_pause(void)
{
    tilt_update();
}

static bool pause_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    switch (event->target) {
    case ID_LEVEL:
        level_now();
        break;
    case ID_MENU:
        shell_menu();
        break;
    case ID_AGAIN:
        begin();
        ui_pop();
        break;
    case ID_LEAVE:
        ui_pop();
        ui_pop();
        break;
    default:
        ui_pop();
        break;
    }
    return true;
}

static const struct ui_screen pause_screen = {
    .name = "pause", .draw = draw_pause, .event = pause_event,
    .tick = tick_pause, .tick_hz = TILT_HZ / 5,
};

/* ---- the result ---- */

enum { ID_NEXT = 1, ID_BACK };

static struct shell_result result;

static void draw_over(void)
{
    struct rect area = ui_screen_area(), row;
    char title[48], detail[64];

    result.title(title, sizeof(title));
    result.detail(detail, sizeof(detail));
    ui_header(&area, title, false);
    row = rect_cut_bottom(&area, ui_metrics.button + ui_metrics.gap);
    rect_cut_bottom(&row, ui_metrics.gap);
    ui_buttons_in(row, (struct ui_choice){ ui_tr(TILT_LEAVE), UI_SECONDARY,
                                           ID_BACK },
                  (struct ui_choice){ ui_tr(result.next), UI_PRIMARY,
                                      ID_NEXT });
    ui_text(rect_cut_top(&area, area.h / 4),
            result.is_best ? ui_tr(TILT_NEW_BEST) : "", ui_colors.positive,
            UI_CENTER);
    ui_text(rect_cut_bottom(&area, area.h / 3), detail,
            ui_colors.text_dim, UI_CENTER);
    ui_digits(rect_centered(area, area.w,
                            ui_digits_fit(area.w, area.h, result.value)),
              result.value, ui_colors.text, UI_CENTER);
}

static void enter_over(void)
{
    ui_set_focus(ID_NEXT);
}

static bool over_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_BACK)
        ui_pop();
    else if (result.open_next)
        result.open_next();
    else
        shell_play();
    return true;
}

static const struct ui_screen over_screen = {
    .name = "over", .enter = enter_over, .draw = draw_over,
    .event = over_event,
};

void shell_finish(const struct shell_result *finished)
{
    char title[48];

    result = *finished;
    result.title(title, sizeof(title));
    ui_log("over %s %s%s", title, result.value,
           result.is_best ? " best" : "");
    ui_replace(&over_screen);
    ui_say(result.value);
}

/* ---- */

void redraw_moved(struct rect *last, struct rect now)
{
    ui_redraw_rect(*last);
    ui_redraw_rect(now);
    *last = now;
}

static void leave(enum plugin_status status)
{
    (void)status;
    if (app->save)
        app->save();
}

enum plugin_status shell_run(const struct shell_app *the_app)
{
    const struct ui_app ui = {
        .name = the_app->name, .first = &start_screen, .leave = leave,
        .texts = &tilt_texts,
    };

    app = the_app;
    tilt_start();
    return ui_run(&ui);
}
