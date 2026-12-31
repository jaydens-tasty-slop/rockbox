/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dice_tray.h"
#include "dice_draw.h"
#include "dice_random.h"
#include "lib/tilt/angle.h"
#include "lib/appearance.h"

/* Parts of a movement are in thousandths */
#define WHOLE 1000

#define SHORTEST_THROW (HZ * 8 / 10)
#define LONGEST_THROW  (HZ * 13 / 10)
/* One leaves the hand after the other */
#define THROW_SPREAD   (HZ / 4)

/* A die that lies still is turned by at most so much */
#define MOST_SPIN      DEGREES(11)

/* Higher is nearer: at the top of its first hop a die looks so much larger */
#define HOP_GROWTH     350

static struct flight {
    long start;
    int duration;               /* 0: it lies still */
    int from_x, from_y;         /* the way it comes, of length WHOLE, y up */
    int roll_angle;
    int spin;
} flights[MAX_DICE];

/* ---- where they lie ---- */

static int place_size(struct rect area, int columns, int count)
{
    int rows = (count + columns - 1) / columns;

    return MIN(area.w / columns, area.h / rows);
}

static int best_columns(struct rect area, int count)
{
    int best = 1;

    for (int columns = 2; columns <= count; columns++)
        if (place_size(area, columns, count) > place_size(area, best, count))
            best = columns;
    return best;
}

struct rect tray_place(struct rect area, int die, int count)
{
    bool mirrored = ui_mirror_pause();  /* dice lie where they fell */
    int columns = best_columns(area, count);
    int rows = (count + columns - 1) / columns;
    int size = place_size(area, columns, count);
    int row = die / columns;
    int in_row = row == rows - 1 ? count - row * columns : columns;
    struct rect line = rect_row(area, row, rows, 0);

    line = rect_centered(line, MIN(area.w, in_row * size * 5 / 4), size);
    struct rect place = rect_column(line, die % columns, in_row, 0);

    ui_mirror_resume(mirrored);
    return rect_centered(place, size, size);
}

/* ---- the throw ---- */

static void throw_one(struct flight *flight, int from_side)
{
    int angle = from_side + random_between(-DEGREES(16), DEGREES(16));

    *flight = (struct flight){
        .start = *rb->current_tick + random_between(0, THROW_SPREAD),
        .duration = random_between(SHORTEST_THROW, LONGEST_THROW),
        .from_x = cosine(angle), .from_y = sine(angle),
        .roll_angle = DEGREES(random_between(500, 900)),
        .spin = random_between(-MOST_SPIN, MOST_SPIN),
    };
}

void tray_throw(int count, unsigned held)
{
    /* all from one hand, at the bottom right or left */
    int from_side = random_between(0, 1) ? -DEGREES(50) : -DEGREES(130);

    for (int die = 0; die < count; die++) {
        if (held & 1u << die)
            flights[die].duration = 0;
        else
            throw_one(&flights[die], from_side);
    }
    for (int die = count; die < MAX_DICE; die++)
        flights[die].duration = 0;
}

void tray_stop(void)
{
    for (int die = 0; die < MAX_DICE; die++)
        flights[die].duration = 0;
}

long tray_rests_at(void)
{
    long latest = ui_now();

    for (int die = 0; die < MAX_DICE; die++) {
        const struct flight *flight = &flights[die];
        long end = flight->start + flight->duration;

        if (flight->duration && TIME_AFTER(end, latest))
            latest = end;
    }
    return latest;
}

bool tray_is_rolling(void)
{
    return TIME_AFTER(tray_rests_at(), ui_now());
}

/* ---- on the way ---- */

/* How much of the time is over */
static int progress(const struct flight *flight)
{
    if (!flight->duration)
        return WHOLE;
    return ui_clamp((ui_now() - flight->start) * WHOLE / flight->duration, 0,
                    WHOLE);
}

/* How much of the way is left: it slows down all the time */
static int way_left(int progress)
{
    int left = WHOLE - progress;

    return left * left / WHOLE * left / WHOLE;
}

/* It falls out of the hand and hops twice more, lower each time */
static int height_above(int progress)
{
    static const struct { short from, to, top; } hops[] = {
        { -280, 280, WHOLE }, { 280, 560, 380 }, { 560, 740, 130 },
    };

    for (int i = 0; i < COUNT(hops); i++) {
        int length = hops[i].to - hops[i].from;
        int along = progress - hops[i].from;

        if (progress < hops[i].to)      /* a parabola, 0 at both ends */
            return 4 * along * (length - along) / length * hops[i].top /
                   length;
    }
    return 0;
}

/* ---- drawing ---- */

static void draw_shadow(struct spot ground, int radius, int height)
{
    int opacity = (appearance_dark() ? 34 : 15) * (WHOLE - height / 2) /
                  WHOLE;

    /* some circles over each other, for a soft edge */
    for (int percent = 74; percent <= 98; percent += 6)
        ui_circle_sub(ground.x + radius * (8 + height / 25) / 100,
                      ground.y + radius * (16 + height / 12) / 100,
                      radius * percent / 100, 0x000000, opacity);
}

static void draw_die(struct rect area, struct rect place,
                     const struct roll *roll, int die)
{
    const struct flight *flight = &flights[die];
    int done = progress(flight), left = way_left(done);
    int height = height_above(done);
    int distance = UI_SUBPIXELS(area.w + area.h) * 2 / 3 * left / WHOLE;
    int radius = UI_SUBPIXELS(place.w) * 46 / 100;
    struct spot ground = {
        UI_SUBPIXELS(rect_mid_x(place)) + distance * flight->from_x / WHOLE,
        UI_SUBPIXELS(rect_mid_y(place)) - distance * flight->from_y / WHOLE,
    };
    struct die_view view = {
        .kind = set_die_kind(&roll->set, die), .value = roll->values[die],
        .middle = { ground.x, ground.y - radius * height / WHOLE },
        .radius = radius + radius * height / WHOLE * HOP_GROWTH / WHOLE,
        .fade = roll->values[die] ? 0 : 45,
    };

    view.turn = die_at_rest(view.kind, view.value, flight->spin);
    if (left > 0)
        view.turn = turn_rolling(&view.turn, -flight->from_x,
                                 -flight->from_y,
                                 flight->roll_angle / WHOLE * left);
    draw_shadow(ground, radius, height);
    die_draw(&view);
}

/* A die that is held has a lock on it, one with the focus only a frame */
static void draw_marks(struct rect place, bool is_held, int id)
{
    int size = MAX(ui_metrics.icon, place.w / 5);
    struct rect badge;

    if (ui_is_focused(id) || is_held)
        ui_outline_round(rect_inset(place, 1, 1), ui_metrics.radius,
                         ui_is_focused(id) ? 2 : 1, ui_colors.accent);
    if (!is_held)
        return;
    badge = (struct rect){ rect_right(place) - size,
                           rect_bottom(place) - size, size, size };
    ui_circle(rect_mid_x(badge), rect_mid_y(badge), size / 2,
              ui_colors.accent);
    ui_icon(rect_centered(badge, size * 7 / 10, size * 7 / 10), UI_ICON_LOCK,
            ui_colors.on_accent);
}

/* "4", and with other than the usual kind "d20. 4" */
static void say_die(struct rect place, const struct roll *roll, int die)
{
    int sides = die_sides[set_die_kind(&roll->set, die)];
    int value = roll->values[die];
    char text[16];

    if (!ui_is_read())
        return;
    if (sides != 6 || !value)
        rb->snprintf(text, sizeof(text), value ? "d%d. %d" : "d%d", sides,
                     value);
    else
        rb->snprintf(text, sizeof(text), "%d", value);
    ui_spoken(place, text);
}

void tray_draw(struct rect area, const struct roll *roll, unsigned held,
               int first_id)
{
    int count = set_dice(&roll->set);
    struct rect previous = ui_clip(area);
    struct rect inside = rect_inset(area, ui_metrics.gap / 2,
                                    ui_metrics.gap / 2);

    for (int die = 0; die < count; die++) {
        struct rect place = tray_place(inside, die, count);

        ui_target(place, first_id + die);
        say_die(place, roll, die);
        draw_die(area, place, roll, die);
        draw_marks(place, held & 1u << die, first_id + die);
        if (held & 1u << die)
            ui_spoken_state(place, true);
    }
    ui_clip_restore(previous);
    if (tray_is_rolling())
        ui_animate(area);
}
