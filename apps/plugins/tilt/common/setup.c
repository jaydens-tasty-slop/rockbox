/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "setup.h"
#include "lib/tilt/tilt.h"
#include "lib/ui/ui_mirror.h"

/* The tilt that counts as one, and how long it must last */
#define CLEAR_TILT  280         /* thousandths of g: 16 degrees */
#define HOLD_STEPS  (TILT_HZ / 4)
/* The hand is still when a reading stays this near the last */
#define STILL       25
#define STILL_STEPS (TILT_HZ * 3 / 4)
#define FACING      300         /* the glass faces up or down for certain */

enum stage { HOLD_STILL, TILT_RIGHT, TILT_AWAY, TRY_IT, NO_SENSOR };
enum { ID_DONE = 1, ID_AGAIN };

static const struct { ui_text_id title, text; } words[] = {
    [HOLD_STILL] = { TILT_STILL_TITLE, TILT_STILL },
    [TILT_RIGHT] = { TILT_RIGHT_TITLE, TILT_RIGHT_SIDE },
    [TILT_AWAY]  = { TILT_AWAY_TITLE, TILT_TOP_EDGE },
    [TRY_IT]     = { TILT_TRY_TITLE, TILT_TRY },
    [NO_SENSOR]  = { TILT_NO_SENSOR_TITLE, TILT_NO_SENSOR },
};

static enum stage stage;
static int steps_held;
static struct vector rest, last_reading;
static struct tilt_settings found;

/* The ball, in thousandths of the way from the middle to the edge */
static struct lean ball;
static struct rect tray, ball_drawn;

/* ---- working it out ---- */

static void go_to(enum stage next)
{
    stage = next;
    steps_held = 0;
    ball = (struct lean){ 0, 0 };
    ui_set_focus(ID_DONE);
    ui_say(ui_tr(words[stage].title));
    ui_redraw();
}

static bool is_near(struct vector a, struct vector b)
{
    return abs(a.x - b.x) + abs(a.y - b.y) + abs(a.z - b.z) < STILL;
}

static void wait_for_rest(struct vector reading)
{
    steps_held = is_near(reading, last_reading) ? steps_held + 1 : 0;
    if (steps_held < STILL_STEPS)
        return;
    rest = reading;
    found = *tilt_settings();
    if (abs(reading.z) > FACING)
        found.flip_z = reading.z < 0;
    go_to(TILT_RIGHT);
}

/* What tilting right changes is the screen's x, and it goes down with the
 * right side */
static void learn_right(struct vector reading)
{
    int x = reading.x - rest.x, y = reading.y - rest.y;
    int change = abs(x) > abs(y) ? x : y;

    ball.x = MIN(abs(change) * 1000 / CLEAR_TILT, 1000);
    steps_held = abs(change) > CLEAR_TILT ? steps_held + 1 : 0;
    if (steps_held < HOLD_STEPS)
        return;
    found.swap_axes = abs(y) > abs(x);
    found.flip_x = change > 0;
    go_to(TILT_AWAY);
}

/* The other axis is the screen's y, and goes down with the top edge. The
 * player may still be tilted to the right, so only that one counts. */
static void learn_away(struct vector reading)
{
    int change = found.swap_axes ? reading.x - rest.x : reading.y - rest.y;

    ball.y = -MIN(abs(change) * 1000 / CLEAR_TILT, 1000);
    steps_held = abs(change) > CLEAR_TILT ? steps_held + 1 : 0;
    if (steps_held < HOLD_STEPS)
        return;
    found.flip_y = change > 0;
    found.steer_with_keys = false;
    tilt_change_settings(found);
    go_to(TRY_IT);
}

static void roll_ball(void)
{
    struct lean lean = tilt_lean();

    ball.x = ui_clamp(ball.x + lean.x / 40, -1000, 1000);
    ball.y = ui_clamp(ball.y + lean.y / 40, -1000, 1000);
}

/* ---- drawing ---- */

static int ball_radius(void)
{
    return MAX(tray.w / 14, 5);
}

static struct rect ball_rect(void)
{
    int reach = tray.w / 2 - ball_radius() - 3;
    int size = 2 * ball_radius() + 2;

    return rect_offset(rect_centered(tray, size, size),
                       ball.x * reach / 1000, ball.y * reach / 1000);
}

/* Where the ball is to go */
static void draw_arrow(void)
{
    struct rect r = tray;

    if (stage == TILT_RIGHT)
        r = rect_cut_right(&r, tray.w / 4);
    else if (stage == TILT_AWAY)
        r = rect_cut_top(&r, tray.h / 4);
    else
        return;
    ui_icon(rect_centered(r, ui_metrics.icon, ui_metrics.icon),
            stage == TILT_RIGHT ? UI_ICON_FORWARD : UI_ICON_UP,
            ui_colors.text_dim);
}

static void draw_tray(struct rect area)
{
    int size = MIN(area.w, area.h);
    bool mirrored = ui_mirror_pause();
    struct rect r;

    tray = rect_centered(area, size, size);
    ui_fill_round(tray, ui_metrics.radius, ui_colors.surface);
    draw_arrow();
    ui_mirror_resume(mirrored);
    r = ball_rect();
    ui_circle(rect_mid_x(r), rect_mid_y(r), ball_radius(),
              stage == TRY_IT ? ui_colors.positive : ui_colors.accent);
}

static void draw_buttons(struct rect *area)
{
    if (stage != TRY_IT && stage != NO_SENSOR)
        return;
    ui_button_pair(area,
                   (struct ui_choice){ ui_tr(TILT_AGAIN), UI_SECONDARY,
                                       ID_AGAIN },
                   (struct ui_choice){ ui_tr(UI_DONE), UI_PRIMARY, ID_DONE });
    rect_cut_bottom(area, ui_metrics.gap);
}

static void draw(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(words[stage].title), false);
    draw_buttons(&area);
    rect_cut_top(&area, ui_metrics.gap / 2);
    rect_cut_top(&area, ui_text_wrapped(area, ui_tr(words[stage].text),
                                        ui_colors.text, UI_CENTER));
    if (stage != NO_SENSOR)
        draw_tray(rect_inset(area, 0, ui_metrics.gap));
}

/* ---- the screen ---- */

static void tick(void)
{
    struct vector reading;

    tilt_update();
    reading = tilt_raw();
    if (stage != NO_SENSOR && !tilt_has_sensor()) {
        go_to(NO_SENSOR);
        return;
    }
    if (stage == HOLD_STILL)
        wait_for_rest(reading);
    else if (stage == TILT_RIGHT)
        learn_right(reading);
    else if (stage == TILT_AWAY)
        learn_away(reading);
    else if (stage == TRY_IT)
        roll_ball();
    last_reading = reading;
    ui_redraw_rect(ball_drawn);
    ball_drawn = ball_rect();
    ui_redraw_rect(ball_drawn);
}

static void enter(void)
{
    go_to(HOLD_STILL);
}

static bool event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    if (event->target == ID_DONE) {
        tilt_level_now();
        ui_pop();
    } else {
        go_to(HOLD_STILL);
    }
    return true;
}

void setup_open(void)
{
    static const struct ui_screen setup_screen = {
        .name = "tilt-setup", .enter = enter, .draw = draw, .event = event,
        .tick = tick, .tick_hz = TILT_HZ, .keep_awake = true,
    };

    ui_push(&setup_screen);
}
