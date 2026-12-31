/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Marble Tray: tilt a wooden tray and bring the marble to the green ring.
 * board.c has the rules, tray.c the drawing, levels.c the levels. */
#include "board.h"
#include "tray.h"
#include "lib/tilt/angle.h"
#include "lib/tilt/saved.h"
#include "../common/shell.h"
#include "plugintexts/tilt_english.h"

#define SAVED_FILE    "marbletray.dat"
#define SAVED_VERSION 1
#define MAX_LEVELS    64

/* The best time for each level in steps; 0: not solved yet */
static struct { uint16_t best[MAX_LEVELS]; } saved;

static int level_number;                /* 0 is the first */
static struct tray_view view;
static enum { ROLLING, FALLING, ARRIVING } phase;
static int falls, points_reached;

/* ---- results ---- */

static void print_time(char *text, size_t size, int steps)
{
    rb->snprintf(text, size, "%d.%d", steps / TILT_HZ,
                 steps % TILT_HZ * 10 / TILT_HZ);
}

/* Three for the time of a careful player, two for half as much again */
static int points_for(int level, int steps)
{
    int par = tray_levels[level].par;

    if (steps == 0)
        return 0;
    return steps <= par ? 3 : steps <= par * 3 / 2 ? 2 : 1;
}

static const char *best(void)
{
    static char text[48];
    char numbers[2][8];
    int solved = 0;

    for (int i = 0; i < tray_level_count; i++)
        solved += saved.best[i] > 0;
    if (solved == 0)
        return NULL;
    rb->snprintf(numbers[0], sizeof(numbers[0]), "%d", solved);
    rb->snprintf(numbers[1], sizeof(numbers[1]), "%d", tray_level_count);
    ui_format(text, sizeof(text), ui_tr(TILT_SOLVED), numbers[0], numbers[1]);
    return text;
}

/* ---- playing ---- */

static void put_marble_at_start(void)
{
    int start = view.level->start;

    view.marble = (struct marble){ cell_x(start), cell_y(start), 0, 0 };
    view.sunk = 0;
    phase = ROLLING;
}

static void begin(void)
{
    view.level = &tray_levels[level_number];
    falls = 0;
    view.number = level_number + 1;
    print_time(view.time, sizeof(view.time), 0);
    put_marble_at_start();
    tray_begin(&view);
}

static void play_next(void)
{
    level_number = (level_number + 1) % tray_level_count;
    shell_play();
}

void level_name(char *text, size_t size, int number)
{
    char digits[8];

    rb->snprintf(digits, sizeof(digits), "%d", number);
    ui_format(text, size, ui_tr(TILT_LEVEL), digits);
}

static void result_title(char *text, size_t size)
{
    level_name(text, size, view.number);
}

static void result_detail(char *text, size_t size)
{
    char points[32], fell[32];

    rb->snprintf(points, sizeof(points),
                 ui_plural(TILT_POINTS, points_reached), points_reached);
    rb->snprintf(fell, sizeof(fell), ui_plural(TILT_FALLS, falls), falls);
    ui_format(text, size, ui_tr(TILT_POINTS_AND_FALLS), points, fell);
}

static void finish(void)
{
    int steps = shell_steps() - TRAY_SUNK, was = saved.best[level_number];
    struct shell_result result = {
        .title = result_title, .detail = result_detail,
        .next = TILT_NEXT, .open_next = play_next,
        .is_best = was == 0 || steps < was,
    };

    print_time(result.value, sizeof(result.value), steps);
    points_reached = points_for(level_number, steps);
    if (result.is_best)
        saved.best[level_number] = MIN(steps, 0xffff);
    shell_finish(&result);
}

/* It goes down in the hole, or to rest in the ring */
static void sink(void)
{
    int x, y;

    view.sunk++;
    x = view.marble.x + view.marble.speed_x / 2;
    y = view.marble.y + view.marble.speed_y / 2;
    view.marble.speed_x /= 2;
    view.marble.speed_y /= 2;
    if (phase == ARRIVING) {
        x += (cell_x(view.level->goal) - x) / 4;
        y += (cell_y(view.level->goal) - y) / 4;
    }
    view.marble.x = x;
    view.marble.y = y;
    if (view.sunk < TRAY_SUNK)
        return;
    if (phase == ARRIVING)
        finish();
    else
        put_marble_at_start();
}

static void step(void)
{
    struct lean lean = tilt_lean();

    if (phase != ARRIVING)
        print_time(view.time, sizeof(view.time), shell_steps());
    if (phase != ROLLING) {
        sink();
        return;
    }
    switch (marble_step(view.level, &view.marble, lean.x, lean.y)) {
    case IN_HOLE:
        phase = FALLING;
        falls++;
        ui_log("fell at %u", shell_steps());
        break;
    case AT_GOAL:
        phase = ARRIVING;
        break;
    default:
        break;
    }
    tray_roll(&view);
}

static void redraw(void)
{
    tray_redraw(&view);
}

static void draw(void)
{
    tray_draw(&view);
}

/* ---- choosing a level ---- */

enum { ID_LEVELS = 1 };

static struct ui_list levels;

static void draw_level_row(struct rect r, int index, bool focused)
{
    char name[32], widest[40], time[12] = "";
    bool has_room;

    (void)focused;
    /* a large font on a small screen: the number alone */
    ui_format(widest, sizeof(widest), ui_tr(TILT_LEVEL), "00 000.0");
    has_room = ui_text_width(widest) + 2 * r.h < r.w;
    if (has_room) {
        level_name(name, sizeof(name), index + 1);
        ui_format(widest, sizeof(widest), ui_tr(TILT_LEVEL), "00");
    } else {
        rb->snprintf(name, sizeof(name), "%d", index + 1);
        rb->strlcpy(widest, "00", sizeof(widest));
    }
    if (saved.best[index] > 0)
        print_time(time, sizeof(time), saved.best[index]);
    ui_list_row(r, UI_ICON_NONE, name, time);
    /* between the name and the time */
    rect_cut_left(&r, ui_text_width(widest) + 2 * ui_metrics.gap);
    rect_cut_right(&r, ui_text_width("000.0") + 2 * ui_metrics.gap);
    tray_points(r, points_for(index, saved.best[index]));
}

static void enter_levels(void)
{
    levels.count = tray_level_count;
    levels.draw_row = draw_level_row;
    levels.first_id = ID_LEVELS;
    ui_set_focus(ID_LEVELS + level_number);
    ui_list_show(&levels, level_number);
}

static void draw_levels(void)
{
    struct rect area = ui_screen_area();

    ui_header(&area, ui_tr(TILT_LEVELS), false);
    ui_list(area, &levels);
}

static bool levels_event(const struct ui_event *event)
{
    if (ui_list_event(&levels, event))
        return true;
    if (event->type != UI_ACTIVATE || event->target < ID_LEVELS)
        return false;
    level_number = event->target - ID_LEVELS;
    shell_play();
    return true;
}

static const struct ui_screen levels_screen = {
    .name = "levels", .enter = enter_levels, .draw = draw_levels,
    .event = levels_event,
};

static void open_levels(void)
{
    level_number = 0;
    while (level_number < tray_level_count - 1 &&
           saved.best[level_number] > 0)
        level_number++;
    ui_push(&levels_screen);
}

/* ---- */

static void save(void)
{
    saved_write(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved));
}

enum plugin_status plugin_start(const void *parameter)
{
    static const struct shell_app marble_tray = {
        .name = "Marble Tray",
        .title = TILT_MARBLE_NAME, .how = TILT_MARBLE_HOW,
        .help = TILT_MARBLE_HELP, .about = TILT_MARBLE_ABOUT,
        .picture = tray_picture, .best = best, .open = open_levels,
        .begin = begin, .step = step, .redraw = redraw, .draw = draw,
        .save = save,
    };

    (void)parameter;
    saved_read(SAVED_FILE, SAVED_VERSION, &saved, sizeof(saved));
    return shell_run(&marble_tray);
}
