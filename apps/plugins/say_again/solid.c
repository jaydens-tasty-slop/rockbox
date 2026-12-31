/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "solid.h"
#include "patch.h"

#define SHADES      32                  /* from dark to light */
#define SHADE_BITS  8                   /* a corner's shade has these more */

/* A corner of the triangles, on the screen */
struct corner { short x, y, shade; };

static struct corner corners[MAX_RINGS][MAX_SEGMENTS];
static bool faces_viewer[MAX_RINGS][MAX_SEGMENTS];
static fb_data shades[SHADES];

/* What it is drawn on, and the part of the screen that may be */
static struct {
    fb_data *pixels;
    int stride;
    struct rect clip;
} canvas;

/* ---- light ---- */

/* From the upper left, in front */
static const struct vector to_light = { -7000, 10300, 10650 };

/* Not in proportion to the light: the shade, the colour itself and the shine
 * are three calm areas with soft edges, as on a painted toy */
static void mix_shades(ui_color shade, ui_color base, ui_color shine)
{
    enum { SHADE_END = 12, BASE_START = 19, BASE_END = 26 };

    for (int i = 0; i < SHADES; i++) {
        ui_color color = i < BASE_START
            ? ui_mix(shade, base, (i - SHADE_END) * 100 /
                                  (BASE_START - SHADE_END))
            : ui_mix(base, shine, (i - BASE_END) * 100 / (SHADES - BASE_END));
        shades[i] = LCD_RGBPACK(color >> 16, (color >> 8) & 0xff,
                                color & 0xff);
    }
}

/* ---- corners ---- */

/* The radius of a ring once the solid has flared out */
static int ring_radius(const struct solid *solid, int ring, int flare)
{
    int last = solid->ring_count - 1, radius = solid->rings[ring].radius;

    return radius + radius * flare * ring / (last * 100);
}

/* The direction a ring's surface looks in: `outwards` from the axis and
 * `upwards` along it. It is across the line between the neighbouring rings. */
static void ring_normal(const struct solid *solid, int ring, int flare,
                        int *outwards, int *upwards)
{
    int below = MAX(ring - 1, 0), above = MIN(ring + 1, solid->ring_count - 1);
    int rise = solid->rings[above].height - solid->rings[below].height;
    int widening = ring_radius(solid, above, flare) -
                   ring_radius(solid, below, flare);
    int length = 1;

    while (length * length < rise * rise + widening * widening)
        length += 4;
    *outwards = rise * UNIT_LENGTH / length;
    *upwards = -widening * UNIT_LENGTH / length;
}

static int shade_for(int light)         /* UNIT_LENGTH: straight at it */
{
    int shade = (light + UNIT_LENGTH) * (SHADES - 1) >>
                (UNIT_BITS + 1 - SHADE_BITS);

    return ui_clamp(shade, 0, (SHADES - 1) << SHADE_BITS);
}

static void find_corners(const struct solid *solid, const struct place *place,
                         int flare)
{
    int light_right = along(place->right, to_light);
    int light_up = along(place->up, to_light);
    int light_front = along(place->front, to_light);
    int radius[MAX_RINGS], outwards[MAX_RINGS], upwards[MAX_RINGS];

    for (int ring = 0; ring < solid->ring_count; ring++) {
        radius[ring] = ring_radius(solid, ring, flare);
        ring_normal(solid, ring, flare, &outwards[ring], &upwards[ring]);
    }
    for (int segment = 0; segment < solid->segments; segment++) {
        int angle = DEGREES(360) * segment / solid->segments;
        int sin = sine(angle), cos = cosine(angle);
        int light = (light_right * sin + light_front * cos) / UNIT_LENGTH;

        for (int ring = 0; ring < solid->ring_count; ring++) {
            struct spot spot = camera_spot(place_point(place,
                radius[ring] * sin / UNIT_LENGTH, solid->rings[ring].height,
                radius[ring] * cos / UNIT_LENGTH));
            corners[ring][segment] = (struct corner){
                spot.x, spot.y,
                shade_for((light * outwards[ring] +
                           light_up * upwards[ring]) / UNIT_LENGTH),
            };
        }
    }
}

/* ---- triangles ---- */

/* The first row or column whose middle is not before this position */
static inline int first_pixel(int position)
{
    return (position + 7) >> 4;
}

/* Where the line between two corners crosses the middle of a row */
static inline int crossing(const struct corner *from, const struct corner *to,
                           int y)
{
    return from->x + (to->x - from->x) * (y - from->y) / (to->y - from->y);
}

/* How fast the shade changes across a triangle, per 1/16 px, times 1024 */
struct slope { int across, down; };

static int times_1024_over(int change, int area)
{
    if (abs(change) <= INT_MAX / 1024)
        return change * 1024 / area;
    return (int64_t)change * 1024 / area;       /* slow */
}

static struct slope shade_slope(const struct corner *a, const struct corner *b,
                                const struct corner *c, int area)
{
    int shade_b = b->shade - a->shade, shade_c = c->shade - a->shade;

    return (struct slope){
        times_1024_over(shade_b * (c->y - a->y) - shade_c * (b->y - a->y),
                        area),
        times_1024_over(shade_c * (b->x - a->x) - shade_b * (c->x - a->x),
                        area),
    };
}

static void draw_row(int y, int left, int right, int shade, int step)
{
    fb_data *row = canvas.pixels + y * canvas.stride;

    for (int x = left; x < right; x++) {
        int index = shade >> (SHADE_BITS + 10);
        row[x] = shades[ui_clamp(index, 0, SHADES - 1)];
        shade += step;
    }
}

static void order_by_height(const struct corner **a, const struct corner **b)
{
    if ((*a)->y > (*b)->y) {
        const struct corner *lower = *a;
        *a = *b;
        *b = lower;
    }
}

static void draw_triangle(const struct corner *a, const struct corner *b,
                          const struct corner *c)
{
    order_by_height(&a, &b);
    order_by_height(&b, &c);
    order_by_height(&a, &b);

    int area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
    int top = MAX(first_pixel(a->y), canvas.clip.y);
    int bottom = MIN(first_pixel(c->y), rect_bottom(canvas.clip));

    if (area == 0 || top >= bottom)
        return;
    struct slope slope = shade_slope(a, b, c, area);
    for (int row = top; row < bottom; row++) {
        int y = row * 16 + 8;
        int one = crossing(a, c, y);
        int other = y < b->y ? crossing(a, b, y) : crossing(b, c, y);
        int left = MAX(first_pixel(MIN(one, other)), canvas.clip.x);
        int right = MIN(first_pixel(MAX(one, other)),
                        rect_right(canvas.clip));

        if (left < right)
            draw_row(row, left, right, a->shade * 1024 +
                     (left * 16 + 8 - a->x) * slope.across +
                     (y - a->y) * slope.down, slope.across * 16);
    }
}

/* ---- the surface ---- */

/* The four corners of a piece between two rings and two segments, in order
 * around it */
struct piece { const struct corner *corners[4]; };

static struct piece piece_at(const struct solid *solid, int ring, int segment)
{
    int next = (segment + 1) % solid->segments;

    return (struct piece){ {
        &corners[ring][segment], &corners[ring][next],
        &corners[ring + 1][next], &corners[ring + 1][segment],
    } };
}

/* Its corners go round the same way on the screen as on the solid, seen from
 * outside. Worked out from the diagonals, so that a piece at a pole, with two
 * corners in one place, counts too. */
static bool is_facing(const struct piece *piece)
{
    const struct corner *const *corner = piece->corners;
    int first_x = corner[2]->x - corner[0]->x;
    int first_y = corner[2]->y - corner[0]->y;
    int second_x = corner[3]->x - corner[1]->x;
    int second_y = corner[3]->y - corner[1]->y;

    return first_x * second_y - first_y * second_x < 0;
}

static void find_facing(const struct solid *solid)
{
    for (int ring = 0; ring < solid->ring_count - 1; ring++)
        for (int segment = 0; segment < solid->segments; segment++) {
            struct piece piece = piece_at(solid, ring, segment);
            faces_viewer[ring][segment] = is_facing(&piece);
        }
}

static void draw_surface(const struct solid *solid, int first_ring, bool facing)
{
    for (int ring = first_ring; ring < solid->ring_count - 1; ring++)
        for (int segment = 0; segment < solid->segments; segment++) {
            struct piece piece = piece_at(solid, ring, segment);
            const struct corner *const *corner = piece.corners;

            if (faces_viewer[ring][segment] != facing)
                continue;
            draw_triangle(corner[0], corner[1], corner[2]);
            draw_triangle(corner[0], corner[2], corner[3]);
        }
}

/* ---- the outline ---- */

int ink_thickness(void)
{
    return UI_SMALL ? 20 : 34;
}

static void draw_edge(const struct corner *from, const struct corner *to,
                      ui_color ink)
{
    patch_line((struct spot){ from->x, from->y },
               (struct spot){ to->x, to->y }, ink_thickness(), ink);
}

/* The edges with a piece that faces the viewer on one side only. They also
 * hide the steps of the triangles' edges. */
static void draw_outline(const struct solid *solid, ui_color ink)
{
    int last = solid->ring_count - 1;

    for (int ring = 0; ring < last; ring++)
        for (int segment = 0; segment < solid->segments; segment++) {
            int next = (segment + 1) % solid->segments;
            bool facing = faces_viewer[ring][segment];
            const struct corner *far_corner = &corners[ring + 1][next];

            if (facing != faces_viewer[ring][next])
                draw_edge(&corners[ring][next], far_corner, ink);
            if (ring + 1 < last && facing != faces_viewer[ring + 1][segment])
                draw_edge(&corners[ring + 1][segment], far_corner, ink);
        }
}

/* ---- the inside of an open one ---- */

/* It is darker the deeper it is, wherever the light comes from */
static void shade_by_depth(const struct solid *solid)
{
    int last = solid->ring_count - 1, depth = last - solid->throat;

    for (int ring = solid->throat; ring <= last; ring++)
        for (int segment = 0; segment < solid->segments; segment++)
            corners[ring][segment].shade = ((SHADES - 1) << SHADE_BITS) *
                                           (ring - solid->throat) / depth;
}

/* A ring wider than it is: the surface drawn next covers the rest */
static void draw_throat(const struct solid *solid, ui_color color)
{
    const struct corner *ring = corners[solid->throat + 1];
    struct spot points[MAX_SEGMENTS];

    for (int segment = 0; segment < solid->segments; segment++)
        points[segment] = (struct spot){ ring[segment].x, ring[segment].y };
    patch_fill(points, solid->segments, color, 255);
}

static void draw_rim(const struct solid *solid, ui_color ink)
{
    const struct corner *rim = corners[solid->ring_count - 1];

    for (int segment = 0; segment < solid->segments; segment++)
        draw_edge(&rim[segment], &rim[(segment + 1) % solid->segments], ink);
}

static void draw_inside(const struct solid *solid, const struct paint *paint)
{
    draw_throat(solid, paint->throat);
    shade_by_depth(solid);
    mix_shades(paint->throat, ui_mix(paint->throat, paint->rim, 70),
               paint->rim);
    draw_surface(solid, solid->throat, false);
}

/* ---- */

/* The pixels that its triangles cover are among these */
static struct rect corner_bounds(const struct solid *solid)
{
    int left = INT_MAX, right = INT_MIN, top = INT_MAX, bottom = INT_MIN;

    for (int ring = 0; ring < solid->ring_count; ring++)
        for (int segment = 0; segment < solid->segments; segment++) {
            struct corner corner = corners[ring][segment];

            left = MIN(left, corner.x);
            right = MAX(right, corner.x);
            top = MIN(top, corner.y);
            bottom = MAX(bottom, corner.y);
        }
    return (struct rect){ first_pixel(left), first_pixel(top),
                          first_pixel(right) - first_pixel(left),
                          first_pixel(bottom) - first_pixel(top) };
}

struct rect solid_bounds(const struct solid *solid, const struct place *place,
                         int flare)
{
    struct rect bounds = { 0, 0, 0, 0 };
    int border = ink_thickness() / 16 + 2;

    for (int ring = 0; ring < solid->ring_count; ring++) {
        int height = solid->rings[ring].height;
        struct spot middle = camera_spot(place_point(place, 0, height, 0));
        int reach = camera_length(ring_radius(solid, ring, flare) *
                                  place->wide / NATURAL_SIZE) * 9 / 8 / 16 +
                    border;
        struct rect around = { middle.x / 16 - reach, middle.y / 16 - reach,
                               2 * reach + 1, 2 * reach + 1 };
        bounds = ring ? rect_union(bounds, around) : around;
    }
    return bounds;
}

void solid_draw(const struct solid *solid, const struct place *place,
                const struct paint *paint, int flare)
{
    find_corners(solid, place, flare);
    canvas.clip = ui_clip_get();
    canvas.pixels = ui_image_pixels(corner_bounds(solid), &canvas.stride);
    find_facing(solid);
    mix_shades(paint->shade, paint->base, paint->shine);
    draw_surface(solid, 0, true);
    draw_outline(solid, paint->ink);
    if (solid->throat && place->up.z > 0)
        draw_inside(solid, paint);
    if (solid->throat)
        draw_rim(solid, paint->ink);
}
