/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "space.h"
#include "fixedpoint.h"

#define CAMERA_DISTANCE 7000
#define CAMERA_TILT     DEGREES(9)      /* it looks down on the character */

static struct {
    struct spot ground;
    int zoom;                           /* 1/16 px for 1000 units */
} camera;

int sine(int angle)
{
    int degrees = angle >> 8, part = angle & 0xff;

    degrees %= 360;
    int here = fp14_sin(degrees), next = fp14_sin(degrees + 1);
    return here + (next - here) * part / 256;
}

int cosine(int angle)
{
    return sine(angle + DEGREES(90));
}

/* a, b times the parts of a turn, summed */
static struct vector mixed(struct vector a, int part_a, struct vector b,
                           int part_b)
{
    return (struct vector){
        (a.x * part_a + b.x * part_b) / UNIT_LENGTH,
        (a.y * part_a + b.y * part_b) / UNIT_LENGTH,
        (a.z * part_a + b.z * part_b) / UNIT_LENGTH,
    };
}

void swing(struct vector *axis, struct vector *towards, int angle)
{
    struct vector before = *axis;
    int sin = sine(angle), cos = cosine(angle);

    *axis = mixed(before, cos, *towards, sin);
    *towards = mixed(*towards, cos, before, -sin);
}

int along(struct vector a, struct vector b)
{
    return (a.x * b.x + a.y * b.y + a.z * b.z) / UNIT_LENGTH;
}

struct vector place_point(const struct place *place, int x, int y, int z)
{
    x = x * place->wide / NATURAL_SIZE;
    y = y * place->tall / NATURAL_SIZE;
    z = z * place->wide / NATURAL_SIZE;

    struct vector across = mixed(place->right, x, place->front, z);
    struct vector above = mixed(place->up, y, place->up, 0);

    return (struct vector){
        place->origin.x + across.x + above.x,
        place->origin.y + across.y + above.y,
        place->origin.z + across.z + above.z,
    };
}

void camera_set(struct spot ground, int pixels)
{
    camera.ground = ground;
    camera.zoom = pixels * 16;
}

int camera_length(int units)
{
    return units * camera.zoom / 1000;
}

/* Things nearer than 0, 0, 0 look larger */
struct spot camera_spot(struct vector point)
{
    int distance = CAMERA_DISTANCE - point.z;
    int x = point.x * CAMERA_DISTANCE / distance;
    int y = point.y * CAMERA_DISTANCE / distance;

    return (struct spot){
        camera.ground.x + camera_length(x), camera.ground.y - camera_length(y),
    };
}

struct place camera_floor(void)
{
    struct place floor = {
        .right = { UNIT_LENGTH, 0, 0 }, .up = { 0, UNIT_LENGTH, 0 },
        .front = { 0, 0, UNIT_LENGTH }, .wide = NATURAL_SIZE, .tall = NATURAL_SIZE,
    };

    swing(&floor.up, &floor.front, CAMERA_TILT);
    return floor;
}
