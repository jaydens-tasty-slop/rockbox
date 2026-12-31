/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "obbo.h"
#include "say_again.h"
#include "face.h"
#include "patch.h"
#include "pose.h"
#include "solid.h"

/* ---- its shapes: { height, radius }, from bottom to top ---- */

static const struct ring body_rings[] = {
    {    0,   0 }, {   12, 230 }, {   70, 400 }, {  180, 535 },
    {  320, 620 }, {  480, 655 }, {  640, 648 }, {  800, 612 },
    {  940, 556 }, { 1070, 475 }, { 1175, 372 }, { 1250, 250 },
    { 1290, 125 }, { 1300,   0 },
};
static const struct ring ear_rings[] = {
    { -60,  44 }, { 130,  50 }, { 280,  60 }, { 400,  86 }, { 490, 138 },
    { 548, 212 }, { 572, 272 },
};
static const struct ring arm_rings[] = {
    {   0,  40 }, {  60,  88 }, { 150,  90 }, { 235,  98 }, { 300,  84 },
    { 338,  45 }, { 350,   0 },
};
static const struct ring foot_rings[] = {
    { -70,   0 }, { -62, 120 }, { -25, 172 }, {  25, 178 }, {  75, 140 },
    { 105,  70 }, { 115,   0 },
};

static const struct solid
    body_solid = { body_rings, ARRAYLEN(body_rings), 18, 0 },
    ear_solid = { ear_rings, ARRAYLEN(ear_rings), 14, 3 },
    arm_solid = { arm_rings, ARRAYLEN(arm_rings), 10, 0 },
    foot_solid = { foot_rings, ARRAYLEN(foot_rings), 12, 0 };

/* ---- and colours ---- */

static const struct paint
    skin = {
        .shade = 0x63429C, .base = 0x9A72D2, .shine = 0xC8A8F2,
        .ink = 0x2C1B4A,
    },
    brass = {                           /* its ears and shoes */
        .shade = 0xBC7420, .base = 0xF0B03C, .shine = 0xFFE08A,
        .ink = 0x4A2A14, .throat = 0x5C2C22, .rim = 0xFFDE82,
    };

void obbo_tell_colors(void)
{
    const ui_color colors[] = {
        skin.base, skin.shade, stage_color(STAGE_WALL), brass.base,
        skin.shine, stage_color(STAGE_FLOOR), brass.shade, skin.ink,
    };

    ui_use_colors(colors, ARRAYLEN(colors));
}

/* ---- where its parts are ---- */

static struct place body, ears[2], arms[2], feet[2];

static int side_of(int index)           /* -1: left, 1: right */
{
    return index ? 1 : -1;
}

/* A part of the body starts out turned as the body is */
static struct place place_on_body(int x, int y, int z)
{
    struct place place = body;

    place.origin = place_point(&body, x, y, z);
    place.wide = place.tall = NATURAL_SIZE;
    return place;
}

/* `amount` of a number of units, given in 1/256 percent */
static int part_of(int units, int amount)
{
    return units * (amount / 8) / (100 * 32);
}

/* Its spring takes it a little below the ground, where it can't go */
static int hop_height(void)
{
    return MAX(pose_joint(HOP), 0);
}

static struct vector above_ground(int height)
{
    struct place floor = camera_floor();

    return place_point(&floor, 0, height, 0);
}

static void place_body(void)
{
    enum { LEGS = 45 };
    int stretch = part_of(NATURAL_SIZE, pose_joint(STRETCH));

    body = camera_floor();
    body.origin = above_ground(LEGS + part_of(1300, hop_height()));
    swing(&body.up, &body.front, pose_joint(NOD));
    swing(&body.up, &body.right, pose_joint(LEAN));
    swing(&body.front, &body.right, pose_joint(TURN));
    body.tall = NATURAL_SIZE + stretch;
    body.wide = NATURAL_SIZE - stretch / 2;
}

static void place_ear(int index)
{
    int side = side_of(index);
    struct place *ear = &ears[index];

    *ear = place_on_body(side * 255, 1165, -30);
    swing(&ear->up, &ear->right, side * pose_joint(EAR_LEFT + index));
    swing(&ear->up, &ear->front, pose_joint(EAR_LEFT_FRONT + index));
}

static void place_arm(int index)
{
    int side = side_of(index);
    int lift = MAX(pose_joint(ARM_LEFT + index), 0);
    struct place *arm = &arms[index];

    *arm = place_on_body(side * 560, 640, 190);
    swing(&arm->up, &arm->right, side * (DEGREES(180) - lift));
    swing(&arm->up, &arm->front, pose_joint(ARM_LEFT_FRONT + index));
}

/* The feet stay on the ground when the body leans or turns, but point a
 * little to where it turns; in the air their toes hang */
static void place_foot(int index)
{
    int side = side_of(index);
    int hop = hop_height(), lift = pose_joint(FOOT_LEFT + index);
    struct place floor = camera_floor();
    struct place *foot = &feet[index];

    *foot = floor;
    foot->origin = place_point(&floor, side * 290,
                               80 + part_of(1300, hop) + part_of(300, lift),
                               330 + part_of(200, lift));
    swing(&foot->front, &foot->right,
          pose_joint(TURN) / 2 + side * DEGREES(15));
    swing(&foot->up, &foot->front, hop - lift / 2);
}

void obbo_place(void)
{
    place_body();
    for (int i = 0; i < 2; i++) {
        place_ear(i);
        place_arm(i);
        place_foot(i);
    }
}

struct spot body_spot(int around, int height)
{
    int above = 1;

    while (above < body_solid.ring_count - 1 &&
           body_rings[above].height < height)
        above++;

    struct ring low = body_rings[above - 1], high = body_rings[above];
    int radius = low.radius + (high.radius - low.radius) *
                 (height - low.height) / (high.height - low.height);

    return camera_spot(place_point(&body, radius * sine(around) / UNIT_LENGTH,
                                   height,
                                   radius * cosine(around) / UNIT_LENGTH));
}

/* ---- its shadow ---- */

#define SHADOW_POINTS 16

static void find_shadow(struct spot points[SHADOW_POINTS])
{
    struct place floor = camera_floor();
    int radius = 760 - part_of(760, hop_height());

    for (int i = 0; i < SHADOW_POINTS; i++) {
        int angle = DEGREES(360) / SHADOW_POINTS * i;
        points[i] = camera_spot(place_point(&floor,
            radius * sine(angle) / UNIT_LENGTH, 0,
            100 + radius * cosine(angle) / UNIT_LENGTH));
    }
}

/* ---- all of it ---- */

struct rect obbo_bounds(void)
{
    struct spot shadow[SHADOW_POINTS];
    struct rect bounds = solid_bounds(&body_solid, &body, 0);

    find_shadow(shadow);
    bounds = rect_union(bounds, patch_bounds(shadow, SHADOW_POINTS));
    for (int i = 0; i < 2; i++) {
        bounds = rect_union(bounds, solid_bounds(&ear_solid, &ears[i],
                                                 pose_joint(EAR_FLARE) / 256));
        bounds = rect_union(bounds, solid_bounds(&arm_solid, &arms[i], 0));
        bounds = rect_union(bounds, solid_bounds(&foot_solid, &feet[i], 0));
    }
    return bounds;
}

/* The arms that are in front of the body, or those behind it */
static void draw_arms(bool in_front)
{
    for (int i = 0; i < 2; i++)
        if ((arms[i].origin.z + arms[i].up.z / 100 >= body.origin.z) ==
            in_front)
            solid_draw(&arm_solid, &arms[i], &skin, 0);
}

void obbo_draw(void)
{
    struct spot shadow[SHADOW_POINTS];

    find_shadow(shadow);
    patch_fill(shadow, SHADOW_POINTS, 0x000000, 70);
    for (int i = 0; i < 2; i++)
        solid_draw(&ear_solid, &ears[i], &brass,
                   pose_joint(EAR_FLARE) / 256);
    draw_arms(false);
    solid_draw(&body_solid, &body, &skin, 0);
    face_draw(&skin);
    for (int i = 0; i < 2; i++)
        solid_draw(&foot_solid, &feet[i], &brass, 0);
    draw_arms(true);
}

/* ---- touching it ---- */

struct spot obbo_crown(void)
{
    struct spot crown = body_spot(0, 1300);

    return (struct spot){ crown.x / 16, crown.y / 16 };
}

enum obbo_part obbo_part_at(int x, int y)
{
    int chin = body_spot(0, 640).y / 16, hips = body_spot(0, 190).y / 16;

    if (!rect_contains(obbo_bounds(), x, y))
        return OBBO_NOTHING;
    return y < chin ? OBBO_HEAD : y < hips ? OBBO_BELLY : OBBO_FEET;
}
