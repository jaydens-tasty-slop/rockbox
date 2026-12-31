/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdlib.h>
#include <string.h>
#include "climb.h"
#include "lib/tilt/angle.h"

/* A bounce rises 46 units and is back after 0.95 s */
#define GRAVITY      42
#define BOUNCE_SPEED 1000
#define THROW_SPEED  1700
#define LIFT_SPEED   620
#define LIFT_STEPS   110
#define MAX_FALL     (5 * UNIT)

#define FULL_STEER   620        /* sideways, for 1000 of steering */
#define STEER_EASING 6          /* a sixth of the way to it each step */

#define SAFE_STEPS   50

/* The drop lands on what is within its footprint of a foothold's edge */
#define FOOTPRINT    (3 * UNIT)

/* From one foothold to the next: always within a bounce */
#define FIRST_GAP    (17 * UNIT)
#define LAST_GAP     (31 * UNIT)
#define GAP_SPREAD   (8 * UNIT)
#define WIDEST       (13 * UNIT)        /* half of it */
#define NARROWEST    (8 * UNIT)
/* It is as hard as it gets at 60 m */
#define HARDEST      (60 * METRE)

static int wrap_x(int x)
{
    if (x < 0)
        return x + WORLD_WIDTH;
    return x >= WORLD_WIDTH ? x - WORLD_WIDTH : x;
}

int way_round(int from, int to)
{
    int way = to - from;

    if (way > WORLD_WIDTH / 2)
        return way - WORLD_WIDTH;
    return way < -WORLD_WIDTH / 2 ? way + WORLD_WIDTH : way;
}

int drop_radius(const struct climb *climb)
{
    return (4 + climb->water) * UNIT;
}

/* ---- making the world ---- */

/* From `easy` at the ground to `hard` at the top */
static int by_height(int y, int easy, int hard)
{
    int thousandths = smaller(y / (HARDEST / 1000), 1000);

    return easy + (hard - easy) * thousandths / 1000;
}

/* What may come, by how high it begins and how often it comes there out of
 * 100; the rest are leaves. */
static const struct {
    enum foothold_kind kind;
    int from, first_percent, last_percent;
} foothold_odds[] = {
    { DRY_LEAF, 3 * METRE, 12, 30 },
    { BUD,      2 * METRE, 8,  7 },
    { BEETLE,   6 * METRE, 10, 30 },
};

static const struct {
    enum floater_kind kind;
    int from, first_percent, last_percent;
} floater_odds[] = {
    { RAINDROP, 2 * METRE,  14, 10 },
    { THORN,    8 * METRE,  6,  22 },
    { SEED,     12 * METRE, 4,  4 },
};

static enum foothold_kind choose_foothold(struct climb *climb, int y)
{
    int roll = random_below(&climb->random, 100);

    for (int i = 0; i < COUNT(foothold_odds); i++) {
        if (y < foothold_odds[i].from)
            continue;
        roll -= by_height(y, foothold_odds[i].first_percent,
                          foothold_odds[i].last_percent);
        if (roll < 0)
            return foothold_odds[i].kind;
    }
    return LEAF;
}

static enum floater_kind choose_floater(struct climb *climb, int y)
{
    int roll = random_below(&climb->random, 100);

    for (int i = 0; i < COUNT(floater_odds); i++) {
        if (y < floater_odds[i].from)
            continue;
        roll -= by_height(y, floater_odds[i].first_percent,
                          floater_odds[i].last_percent);
        if (roll < 0)
            return floater_odds[i].kind;
    }
    return NOTHING;
}

static struct foothold make_foothold(struct climb *climb, int y)
{
    int half_width = by_height(y, WIDEST, NARROWEST);
    struct foothold made = {
        .kind = choose_foothold(climb, y), .y = y, .half_width = half_width,
        .x = half_width + random_below(&climb->random,
                                       (WORLD_WIDTH - 2 * half_width) / UNIT) *
                          UNIT,
    };

    if (made.kind == BUD)
        made.half_width = smaller(half_width, 9 * UNIT);
    if (made.kind == BEETLE)
        made.speed = (random_below(&climb->random, 2) ? 1 : -1) *
                     by_height(y, UNIT / 3, UNIT);
    return made;
}

/* Beside the way up rather than on the foothold, half a gap above it */
static void add_floater(struct climb *climb, const struct foothold *beside)
{
    enum floater_kind kind = choose_floater(climb, beside->y);

    if (kind == NOTHING)
        return;
    for (int i = 0; i < MAX_FLOATERS; i++) {
        struct floater *floater = &climb->floaters[i];

        if (floater->kind != NOTHING)
            continue;
        *floater = (struct floater){
            .kind = kind, .y = beside->y + 13 * UNIT,
            .x = wrap_x(beside->x + (34 + random_below(&climb->random, 60)) *
                                    UNIT),
            .speed = kind == RAINDROP ? -UNIT / 4 : 0,
        };
        return;
    }
}

static void add_foothold(struct climb *climb)
{
    struct foothold *foothold = &climb->footholds[climb->next_foothold];

    climb->top += by_height(climb->top, FIRST_GAP, LAST_GAP) +
                  random_below(&climb->random, GAP_SPREAD / UNIT) * UNIT;
    *foothold = make_foothold(climb, climb->top);
    add_floater(climb, foothold);
    climb->next_foothold = (climb->next_foothold + 1) % MAX_FOOTHOLDS;
}

/* Keep footholds up to a bit above the screen; the lowest ones move up */
static void grow_world(struct climb *climb)
{
    while (climb->top < climb->camera + climb->view_height + 10 * UNIT)
        add_foothold(climb);
    for (int i = 0; i < MAX_FLOATERS; i++)
        if (climb->floaters[i].y < climb->camera - 2 * FLOATER_REACH)
            climb->floaters[i].kind = NOTHING;
}

void climb_begin(struct climb *climb, int view_height, unsigned seed)
{
    memset(climb, 0, sizeof(*climb));
    climb->view_height = view_height;
    climb->random = seed;
    climb->water = 2;
    climb->x = WORLD_WIDTH / 2;
    climb->y = 14 * UNIT;
    climb->speed_y = BOUNCE_SPEED;
    /* a first leaf as wide as the ground, so that nobody falls at once */
    climb->footholds[0] = (struct foothold){
        .kind = LEAF, .x = WORLD_WIDTH / 2, .y = 12 * UNIT,
        .half_width = WORLD_WIDTH * 3 / 8,
    };
    climb->next_foothold = 1;
    climb->top = 12 * UNIT;
    grow_world(climb);
}

/* ---- a step ---- */

static void move_footholds(struct climb *climb)
{
    for (int i = 0; i < MAX_FOOTHOLDS; i++) {
        struct foothold *foothold = &climb->footholds[i];

        if (foothold->fall_speed && foothold->y > climb->camera - 20 * UNIT) {
            foothold->fall_speed += GRAVITY / 2;
            foothold->y -= foothold->fall_speed;
        }
        foothold->x += foothold->speed;
        if (foothold->x < foothold->half_width ||
            foothold->x > WORLD_WIDTH - foothold->half_width)
            foothold->speed = -foothold->speed;
    }
}

static void bounce_on(struct climb *climb, struct foothold *foothold)
{
    bool throws = foothold->kind == BUD && !foothold->is_open;

    climb->y = foothold->y;
    climb->speed_y = throws ? THROW_SPEED : BOUNCE_SPEED;
    climb->happened = throws ? THROWN : BOUNCED;
    if (foothold->kind == BUD)
        foothold->is_open = true;
    if (foothold->kind == DRY_LEAF)
        foothold->fall_speed = 1;
}

/* The drop passes footholds on its way up and lands on them on its way
 * down */
static void land(struct climb *climb, int y_before)
{
    if (climb->speed_y >= 0)
        return;
    for (int i = 0; i < MAX_FOOTHOLDS; i++) {
        struct foothold *foothold = &climb->footholds[i];

        if (foothold->half_width == 0 || foothold->fall_speed ||
            y_before < foothold->y || climb->y > foothold->y)
            continue;
        if (abs(way_round(climb->x, foothold->x)) <=
            foothold->half_width + FOOTPRINT) {
            bounce_on(climb, foothold);
            return;
        }
    }
}

static void touch(struct climb *climb, struct floater *floater)
{
    if (floater->kind == THORN) {
        if (climb->safe_steps > 0)
            return;
        climb->water--;
        climb->safe_steps = SAFE_STEPS;
        climb->happened = PRICKED;
    } else if (floater->kind == RAINDROP) {
        climb->water = smaller(climb->water + 1, MAX_WATER);
        climb->happened = DRANK;
    } else {
        climb->lift_steps = LIFT_STEPS;
        climb->happened = LIFTED;
    }
    floater->kind = NOTHING;
}

static void move_floaters(struct climb *climb)
{
    int radius = drop_radius(climb), middle = climb->y + radius;
    int reach = (radius + FLOATER_REACH) / UNIT;

    for (int i = 0; i < MAX_FLOATERS; i++) {
        struct floater *floater = &climb->floaters[i];
        int across, up;

        if (floater->kind == NOTHING)
            continue;
        floater->y += floater->speed;
        across = way_round(climb->x, floater->x) / UNIT;
        up = (floater->y - middle) / UNIT;
        if (across * across + up * up < reach * reach)
            touch(climb, floater);
    }
}

static void move_drop(struct climb *climb, int steering)
{
    int wanted = ui_clamp(steering, -1000, 1000) * FULL_STEER / 1000;

    climb->speed_x += (wanted - climb->speed_x) / STEER_EASING;
    climb->x = wrap_x(climb->x + climb->speed_x);
    if (climb->lift_steps > 0) {
        climb->lift_steps--;
        climb->speed_y = LIFT_SPEED;
    } else
        climb->speed_y = larger(climb->speed_y - GRAVITY, -MAX_FALL);
    climb->y += climb->speed_y;
    if (climb->safe_steps > 0)
        climb->safe_steps--;
}

/* The screen follows the drop up, never down */
static void follow(struct climb *climb)
{
    int wanted = climb->y - climb->view_height * 9 / 20;

    climb->highest = larger(climb->highest, climb->y);
    climb->camera = larger(climb->camera, wanted);
}

bool climb_step(struct climb *climb, int steering)
{
    int y_before = climb->y;

    climb->happened = QUIET;
    move_footholds(climb);
    move_drop(climb, steering);
    land(climb, y_before);
    move_floaters(climb);
    follow(climb);
    grow_world(climb);
    return climb->water > 0 &&
           climb->y > climb->camera - 2 * drop_radius(climb);
}
