/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Dew Point's rules: a drop of dew that keeps bouncing climbs a garden. Plain
 * C, with no drawing, so that tests/climb_test.c can play it on a PC.
 *
 * The world is 128 units wide whatever the screen, and goes round: what
 * leaves at one side comes in at the other. Heights grow upwards. Places are
 * in 1/256 of a unit and speeds in those a step, 50 steps a second. */
#ifndef DEWPOINT_CLIMB_H
#define DEWPOINT_CLIMB_H

#include <stdbool.h>

#define UNIT        256
#define WORLD_WIDTH (128 * UNIT)

/* 100 units are a metre on the scoreboard */
#define METRE       (100 * UNIT)

enum foothold_kind {
    LEAF,
    DRY_LEAF,                   /* bears one bounce and falls */
    BUD,                        /* opens, and throws the drop up high */
    BEETLE,                     /* walks from side to side */
};

struct foothold {
    enum foothold_kind kind;
    int x, y;                   /* the middle of its upper side */
    int half_width;
    int speed;                  /* a beetle's */
    int fall_speed;             /* a dry leaf's after its bounce; 0: it
                                 * hangs */
    bool is_open;               /* a bud's */
};

/* What floats between the footholds */
enum floater_kind { NOTHING, RAINDROP, THORN, SEED };
struct floater { enum floater_kind kind; int x, y, speed; };

#define MAX_FOOTHOLDS 16
#define MAX_FLOATERS  5
#define FLOATER_REACH (5 * UNIT)

/* The drop is as large as the water it has. A raindrop adds some, a thorn
 * takes some, and with none left it is gone. */
#define MAX_WATER   3

enum climb_sound { QUIET, BOUNCED, THROWN, DRANK, PRICKED, LIFTED };

struct climb {
    int x, y;                   /* the drop's lowest point */
    int speed_x, speed_y;
    int water;
    int lift_steps;             /* left under a dandelion seed */
    int safe_steps;             /* no thorn pricks so soon after another */
    int highest;                /* y so far */
    int camera;                 /* y at the bottom of the screen */
    int view_height;            /* of the screen, in the world */
    struct foothold footholds[MAX_FOOTHOLDS];
    struct floater floaters[MAX_FLOATERS];
    int next_foothold;          /* the lowest: it is the next to be moved up */
    int top;                    /* y of the topmost */
    unsigned random;
    enum climb_sound happened;  /* in the last step */
};

int drop_radius(const struct climb *climb);

void climb_begin(struct climb *climb, int view_height, unsigned seed);

/* One step. `steering` is the way to go, from -1000 to 1000. false: the drop
 * fell, or has no water left. */
bool climb_step(struct climb *climb, int steering);

/* The way round the world from one x to another, -64..64 units */
int way_round(int from, int to);

#endif
