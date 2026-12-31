/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Spirit Level: lay the player on something, or stand it on an edge, and it
 * says how level that is. measure.c does the sums. */
#define TEXTS_FOR_spiritlevel
#include "measure.h"
#include "lib/tilt/angle.h"
#include "lib/tilt/saved.h"
#include "../common/setup.h"
#include "lib/tilt/tilt.h"
#include "plugintexts/tilt_english.h"

#define SAVED_FILE    "spiritlevel.dat"
#define SAVED_VERSION 1

enum unit { IN_DEGREES, IN_PERCENT, IN_MILLIMETRES, UNIT_COUNT };

static const ui_text_id unit_names[UNIT_COUNT] = {
    [IN_DEGREES] = TILT_DEGREES, [IN_PERCENT] = TILT_PERCENT,
    [IN_MILLIMETRES] = TILT_MM_PER_METRE,
};

static struct {
    int32_t unit;
    int32_t offset_x, offset_y;
} saved;

/* It is level within this: two steps of a usual sensor */
#define LEVEL_ENOUGH 15
/* The bubble is at the end of its way from here on */
#define FULL_SCALE   DEGREES(8)

/* The bubble moves by so much of what is left in each step: slow enough to
 * read, and it takes out the sensor's noise */
#define STEADY 8
#define FINE   16

static struct reading now;              /* smoothed */
static int fine_x, fine_y;              /* the same in 1/FINE */
static bool is_held;                    /* the user keeps a reading */

static const struct ui_screen level_screen, calibrate_screen;

/* ---- reading ---- */

static struct reading read_raw(struct offset offset)
{
    struct vector v = tilt_vector();

    return measure(-v.x, v.y, v.z, offset, now.pose);
}

/* true: what shows is another reading now */
static bool update_reading(void)
{
    struct reading was = now;
    struct reading raw = read_raw((struct offset){ saved.offset_x,
                                                   saved.offset_y });

    if (raw.pose != now.pose) {
        fine_x = raw.x * FINE;
        fine_y = raw.y * FINE;
    }
    fine_x += (raw.x * FINE - fine_x) / STEADY;
    fine_y += (raw.y * FINE - fine_y) / STEADY;
    now.pose = raw.pose;
    now.x = fine_x / FINE;
    now.y = fine_y / FINE;
    now.total = to_polar(now.x, now.y).length;
    return now.pose != was.pose || now.x != was.x || now.y != was.y;
}

static bool is_level(void)
{
    return now.total <= LEVEL_ENOUGH;
}

static void print_value(char *text, size_t size)
{
    int tenths = saved.unit == IN_DEGREES ? (now.total + 5) / 10
                                            : slope_of(now.total);

    if (saved.unit == IN_MILLIMETRES)
        rb->snprintf(text, size, "%d", tenths);
    else
        rb->snprintf(text, size, "%d.%d", tenths / 10, tenths % 10);
}

/* ---- drawing ---- */

static struct rect value_area, dial_area;
static char value_shown[12];
static bool level_shown;

/* Where the bubble is: it floats to the side that is higher */
static int bubble_offset(int lower_side_down, int way)
{
    return -ui_clamp(lower_side_down, -FULL_SCALE, FULL_SCALE) *
           UI_SUBPIXELS(way) / FULL_SCALE;
}

static void draw_bubble(int x, int y, int radius)
{
    int size = UI_SUBPIXELS(radius);

    ui_circle_sub(x, y, size, is_level() ? ui_colors.positive
                                         : ui_colors.accent, 255);
    ui_circle_sub(x - size / 3, y - size / 3, size / 4, 0xFFFFFF, 170);
}

/* Lying flat: rings around the middle */
static void draw_dial(struct rect r)
{
    int radius = MIN(r.w, r.h) / 2 - 1, bubble = MAX(radius / 5, 4);
    int x = rect_mid_x(r), y = rect_mid_y(r), way = radius - bubble;
    /* it stays inside the round glass */
    struct polar at = to_polar(now.x, now.y);
    int length = smaller(at.length, FULL_SCALE);

    ui_circle(x, y, radius, ui_colors.surface);
    ui_ring(x, y, radius, 1, ui_colors.outline);
    ui_ring(x, y, bubble + way / 2, 1, ui_colors.outline);
    ui_ring(x, y, bubble + 2, MAX(radius / 40, 1), ui_colors.text_dim);
    ui_fill((struct rect){ x - radius, y, 2 * radius, 1 },
            ui_colors.outline);
    ui_fill((struct rect){ x, y - radius, 1, 2 * radius },
            ui_colors.outline);
    draw_bubble(UI_SUBPIXELS(x) +
                bubble_offset(length * cosine(at.angle) / 1000, way),
                UI_SUBPIXELS(y) +
                bubble_offset(length * sine(at.angle) / 1000, way), bubble);
}

/* Standing on an edge: a vial along that edge */
static void draw_vial(struct rect r, bool is_upright)
{
    int thickness = MIN(MIN(r.w, r.h) / 2, LCD_WIDTH / 4);
    int bubble = thickness / 2 - MAX(thickness / 10, 2);
    struct rect vial = is_upright ? rect_centered(r, thickness, r.h)
                                  : rect_centered(r, r.w, thickness);
    int way = (is_upright ? vial.h : vial.w) / 2 - thickness / 2;
    int x = rect_mid_x(vial), y = rect_mid_y(vial);

    ui_fill_round(vial, thickness / 2, ui_colors.surface);
    ui_outline_round(vial, thickness / 2, 1, ui_colors.outline);
    draw_bubble(UI_SUBPIXELS(x) + (is_upright ? 0
                                   : bubble_offset(now.x, way)),
                UI_SUBPIXELS(y) + (is_upright ? bubble_offset(now.y, way)
                                   : 0), bubble);
    for (int side = -1; side <= 1; side += 2) {
        int mark = side * (bubble + 3);

        ui_fill(is_upright
                ? (struct rect){ vial.x, y + mark, vial.w, 2 }
                : (struct rect){ x + mark, vial.y, 2, vial.h },
                ui_colors.text);
    }
}

static void draw_value(struct rect r)
{
    struct rect label = rect_cut_bottom(&r, ui_metrics.text);
    char text[12];

    print_value(text, sizeof(text));
    ui_text(label, ui_tr(is_held ? TILT_HELD : is_level() ? TILT_IS_LEVEL
                                 : unit_names[saved.unit]),
            is_level() ? ui_colors.positive : ui_colors.text_dim, UI_CENTER);
    ui_digits(rect_centered(r, r.w, r.h - ui_metrics.gap), text,
              is_level() ? ui_colors.positive : ui_colors.text, UI_CENTER);
}

static void draw_level(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(TILT_SPIRIT_NAME), true);
    if (!tilt_has_sensor()) {
        ui_message(area, UI_ICON_CLOSE, ui_tr(TILT_SPIRIT_NO_SENSOR),
                   ui_tr(TILT_SPIRIT_NO_ANSWER));
        return;
    }
    ui_key_hint(&area, ui_tr(is_held ? TILT_GO_ON : TILT_HOLD_READING), NULL);
    value_area = rect_cut_top(&area, area.h * 2 / 5);
    ui_say_changes(value_area);
    rect_cut_top(&area, ui_metrics.gap);
    dial_area = area;

    if (ui_visible(value_area))
        draw_value(value_area);
    if (now.pose == LIES_FLAT)
        draw_dial(dial_area);
    else
        draw_vial(dial_area, now.pose == ON_ITS_SIDE);
}

/* ---- the screen ---- */

static void tick_level(void)
{
    bool had_sensor = tilt_has_sensor();
    char text[12];

    tilt_update();
    if (tilt_has_sensor() != had_sensor)
        ui_redraw();
    if (!tilt_has_sensor() || is_held || !update_reading())
        return;
    ui_redraw_rect(dial_area);
    print_value(text, sizeof(text));
    if (rb->strcmp(text, value_shown) == 0 && is_level() == level_shown)
        return;
    rb->strlcpy(value_shown, text, sizeof(value_shown));
    level_shown = is_level();
    ui_redraw_rect(value_area);
}

static void choose_unit(void)
{
    const char *names[UNIT_COUNT];
    int chosen;

    ui_tr_all(names, unit_names, UNIT_COUNT);
    chosen = ui_choose(ui_tr(TILT_UNIT), names, UNIT_COUNT, saved.unit);
    if (chosen >= 0)
        saved.unit = chosen;
}

static void open_menu(void)
{
    const char *const entries[] = {
        ui_tr(TILT_UNIT), ui_tr(TILT_CALIBRATE), ui_tr(TILT_SET_UP),
    };
    const struct ui_app_menu menu = {
        .title = ui_tr(TILT_SPIRIT_NAME), .entries = entries,
        .count = ARRAYLEN(entries),
        .help = ui_tr(TILT_SPIRIT_HELP), .about = ui_tr(TILT_SPIRIT_ABOUT),
    };

    switch (ui_app_menu(&menu)) {
    case 0:
        choose_unit();
        break;
    case 1:
        ui_push(&calibrate_screen);
        break;
    case 2:
        setup_open();
        break;
    }
}

static bool level_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_KEY_MENU:
        open_menu();
        return true;
    case UI_KEY_SELECT:
    case UI_TOUCH_TAP:
        is_held = !is_held;
        return true;
    default:
        return false;
    }
}

static const struct ui_screen level_screen = {
    .name = "level", .draw = draw_level, .event = level_event,
    .tick = tick_level, .tick_hz = TILT_HZ, .keep_awake = true,
};

/* ---- calibrating ---- */

enum { ID_MEASURE = 1 };

/* After the key it has to lie still for a moment; then the mean of some
 * readings is taken */
#define SETTLE_STEPS  (TILT_HZ / 2)
#define MEASURE_STEPS TILT_HZ

static struct {
    int step;                           /* 0: the first place, 1: turned */
    int steps_left;                     /* of a measurement; 0: none runs */
    int sum_x, sum_y;
    struct reading first;
} calibration;

static void enter_calibrate(void)
{
    calibration.step = 0;
    calibration.steps_left = 0;
    is_held = false;
    ui_set_focus(ID_MEASURE);
}

static void draw_calibrate(void)
{
    static const ui_text_id steps[] = {
        TILT_CALIBRATE_FIRST, TILT_CALIBRATE_SECOND,
    };
    struct rect area = ui_screen_area(), button;

    ui_header(&area, ui_tr(TILT_CALIBRATE), false);
    button = rect_cut_bottom(&area, ui_metrics.button + ui_metrics.gap);
    rect_cut_bottom(&button, ui_metrics.gap);
    ui_button(button,
              ui_tr(calibration.steps_left ? TILT_KEEP_STILL : TILT_MEASURE),
              UI_PRIMARY, ID_MEASURE);
    ui_page_dots(rect_cut_bottom(&area, ui_metrics.text), calibration.step,
                 2);
    rect_cut_top(&area, ui_metrics.gap);
    ui_text_wrapped(area, ui_tr(steps[calibration.step]),
                    ui_colors.text, UI_CENTER);
}

static void end_measurement(void)
{
    struct reading mean = {
        .x = calibration.sum_x / MEASURE_STEPS,
        .y = calibration.sum_y / MEASURE_STEPS,
    };
    struct offset offset;

    ui_redraw();
    if (calibration.step == 0) {
        calibration.first = mean;
        calibration.step = 1;
        ui_say(ui_tr(TILT_TURN_ROUND));
        return;
    }
    offset = offset_from(calibration.first, mean);
    saved.offset_x = offset.x;
    saved.offset_y = offset.y;
    ui_log("offset %d %d", offset.x, offset.y);
    ui_pop();
    ui_toast(ui_tr(TILT_CALIBRATED));
}

static void tick_calibrate(void)
{
    struct reading raw;

    tilt_update();
    if (calibration.steps_left == 0)
        return;
    raw = read_raw((struct offset){ 0, 0 });
    now.pose = raw.pose;
    if (raw.pose != LIES_FLAT) {
        calibration.steps_left = 0;
        ui_toast(ui_tr(TILT_ON_ITS_BACK));
        ui_redraw();
        return;
    }
    if (calibration.steps_left <= MEASURE_STEPS) {
        calibration.sum_x += raw.x;
        calibration.sum_y += raw.y;
    }
    if (--calibration.steps_left == 0)
        end_measurement();
}

static bool calibrate_event(const struct ui_event *event)
{
    if (event->type != UI_ACTIVATE)
        return false;
    if (calibration.steps_left == 0) {
        calibration.steps_left = SETTLE_STEPS + MEASURE_STEPS;
        calibration.sum_x = calibration.sum_y = 0;
    }
    return true;
}

static const struct ui_screen calibrate_screen = {
    .name = "calibrate", .enter = enter_calibrate, .draw = draw_calibrate,
    .event = calibrate_event, .tick = tick_calibrate, .tick_hz = TILT_HZ,
    .keep_awake = true,
};

/* ---- */

static void leave(enum plugin_status status)
{
    (void)status;
    saved_write(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved));
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct ui_app app = {
        .name = "Spirit Level", .first = &level_screen, .leave = leave,
        .texts = &tilt_texts,
    };

    (void)parameter;
    if (saved_read(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved)) &&
        (saved.unit < 0 || saved.unit >= UNIT_COUNT))
        saved.unit = IN_DEGREES;
    tilt_start();
    return ui_run(&app);
}
