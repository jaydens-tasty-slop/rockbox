/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "dice_draw.h"
#include "lib/tilt/angle.h"

/* The viewer is so many radiuses away: near corners look a little larger */
#define VIEWER_DISTANCE (5 * SOLID_UNIT)

/* Each face is drawn twice: a little too large in the colour of its edge, so
 * that no gap shows between two, and then smaller in its own. In percent. */
#define WITH_EDGE    102
#define WITHOUT_EDGE 93

/* Numbers fade out on faces that turn away. A small die has only the one to
 * the viewer: the others would be specks. */
#define NUMBER_GONE       480
#define NUMBER_FULL       700
#define SMALL_NUMBER_GONE 812
#define SMALL_NUMBER_FULL 814
#define SMALL_RADIUS UI_SUBPIXELS(17)

static const struct look {
    enum solid_shape shape;
    ui_color color, ink;
    short size;                 /* percent: they look equally large */
    short lean, yaw;            /* at rest, degrees */
} looks[DIE_KINDS] = {
    [DIE_3]   = { SOLID_CUBE, 0x8478D8, 0xFFFFFF, 108, 24, 14 },
    [DIE_4]   = { SOLID_TETRAHEDRON, 0x2AA198, 0xFFFFFF, 106, 34, 8 },
    [DIE_6]   = { SOLID_CUBE, 0xF0E8D8, 0x2B2622, 108, 24, 14 },
    [DIE_8]   = { SOLID_OCTAHEDRON, 0xE08A2E, 0xFFFFFF, 102, 12, 6 },
    [DIE_10]  = { SOLID_TRAPEZOHEDRON, 0x3E80D6, 0xFFFFFF, 104, 10, 0 },
    [DIE_12]  = { SOLID_DODECAHEDRON, 0xB8509A, 0xFFFFFF, 98, 8, 0 },
    [DIE_20]  = { SOLID_ICOSAHEDRON, 0xC93F34, 0xFFFFFF, 100, 6, 0 },
    [DIE_100] = { SOLID_TRAPEZOHEDRON, 0x5E6B7A, 0xFFFFFF, 104, 10, 0 },
};

/* ---- which side says what ---- */

/* A die with three sides is a cube with each number twice */
static int face_for(enum die_kind kind, int value)
{
    int faces = solids[looks[kind].shape].face_count;

    if (value == 0)
        return faces - 1;
    return kind == DIE_3 ? 2 * value - 1 : (value - 1) % faces;
}

/* The hundred numbers of a d100 don't fit on ten faces: while it rolls it
 * shows ten of them, and one of those is the value */
static int number_on(const struct die_view *view, int face)
{
    if (view->kind == DIE_3)
        return face / 2 + 1;
    if (view->kind != DIE_100)
        return face + 1;
    int value = view->value ? view->value : die_sides[DIE_100];
    int faces_on = face - face_for(DIE_100, view->value) + 100;
    return (value - 1 + faces_on * 37) % 100 + 1;
}

struct turn die_at_rest(enum die_kind kind, int value, int spin)
{
    const struct look *look = &looks[kind];

    return turn_to_face(&solids[look->shape].faces[face_for(kind, value)],
                        spin, DEGREES(look->lean), DEGREES(look->yaw));
}

/* ---- from the solid to the screen ---- */

static struct spot project(const struct die_view *view, struct point p)
{
    int radius = view->radius * looks[view->kind].size / 100;
    int nearness = VIEWER_DISTANCE - p.z;

    return (struct spot){
        view->middle.x + p.x * radius / nearness * VIEWER_DISTANCE /
                         SOLID_UNIT,
        view->middle.y - p.y * radius / nearness * VIEWER_DISTANCE /
                         SOLID_UNIT,
    };
}

/* A face as it lies now. `across` and `up` are the directions of its
 * number. */
struct plane {
    struct spot corners[MAX_FACE_CORNERS];
    int count;
    struct point normal, middle, across, up;
};

static bool faces_viewer(const struct plane *plane)
{
    struct spot a = plane->corners[0], b = plane->corners[1];
    struct spot c = plane->corners[2];

    /* anticlockwise from outside, on a screen whose y goes down */
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) < 0;
}

static struct plane place_face(const struct die_view *view,
                               const struct solid *solid, int index,
                               const struct spot *corners)
{
    const struct solid_face *face = &solid->faces[index];
    struct plane plane = {
        .count = face->corner_count,
        .normal = turn_point(&view->turn, face->normal),
        .middle = turn_point(&view->turn, face->middle),
        .up = turn_point(&view->turn, face->up),
    };
    struct point up = plane.up, out = plane.normal;

    plane.across = (struct point){
        (up.y * out.z - up.z * out.y) / SOLID_UNIT,
        (up.z * out.x - up.x * out.z) / SOLID_UNIT,
        (up.x * out.y - up.y * out.x) / SOLID_UNIT,
    };
    for (int i = 0; i < plane.count; i++)
        plane.corners[i] = corners[face->corners[i]];
    return plane;
}

static struct spot spot_on(const struct die_view *view,
                           const struct plane *plane, int across, int up)
{
    return project(view, (struct point){
        plane->middle.x + (plane->across.x * across + plane->up.x * up) /
                          SOLID_UNIT,
        plane->middle.y + (plane->across.y * across + plane->up.y * up) /
                          SOLID_UNIT,
        plane->middle.z + (plane->across.z * across + plane->up.z * up) /
                          SOLID_UNIT,
    });
}

/* ---- light ---- */

static ui_color faded(const struct die_view *view, ui_color color)
{
    return ui_mix(color, ui_colors.surface, view->fade);
}

/* The light comes from above, on the left, before the screen */
static ui_color lit(const struct die_view *view, struct point normal)
{
    static const struct point light = { -390, 560, 730 };
    ui_color color = looks[view->kind].color;
    int light_on_it = (normal.x * light.x + normal.y * light.y +
                       normal.z * light.z) / SOLID_UNIT;
    int dark = ui_clamp((800 - light_on_it) / 13, 0, 70);
    int bright = ui_clamp((light_on_it - 800) / 8, 0, 25);

    return faded(view, ui_mix(ui_mix(color, 0x101420, dark), 0xFFFFFF,
                              bright));
}

static void fill_face(const struct plane *plane, int percent, ui_color color)
{
    struct spot corners[MAX_FACE_CORNERS], middle = { 0, 0 };

    for (int i = 0; i < plane->count; i++) {
        middle.x += plane->corners[i].x;
        middle.y += plane->corners[i].y;
    }
    middle.x /= plane->count;
    middle.y /= plane->count;
    for (int i = 0; i < plane->count; i++)
        corners[i] = (struct spot){
            middle.x + (plane->corners[i].x - middle.x) * percent / 100,
            middle.y + (plane->corners[i].y - middle.y) * percent / 100,
        };
    polygon_fill(corners, plane->count, color);
}

/* ---- spots ---- */

/* Where the spots of a cube are: bits 0-8 are the places from the top left
 * to the bottom right */
static const unsigned short spots_of[] = {
    0, 0x010, 0x101, 0x111, 0x145, 0x155, 0x16D,
};

static void draw_spot(const struct die_view *view, const struct plane *plane,
                      int across, int up)
{
    enum { CORNERS = 10, RADIUS = 115 };
    struct spot corners[CORNERS];

    for (int i = 0; i < CORNERS; i++) {
        int angle = DEGREES(360) * i / CORNERS;
        corners[i] = spot_on(view, plane,
                             across + cosine(angle) * RADIUS / 1000,
                             up + sine(angle) * RADIUS / 1000);
    }
    polygon_fill(corners, CORNERS, faded(view, looks[view->kind].ink));
}

static void draw_spots(const struct die_view *view, const struct plane *plane,
                       int number)
{
    enum { SPACING = 330 };

    for (int place = 0; place < 9; place++)
        if (spots_of[number] & 1 << place)
            draw_spot(view, plane, (place % 3 - 1) * SPACING,
                      (1 - place / 3) * SPACING);
}

/* ---- numbers ---- */

/* The pen's way in a box from -30, -50 to 30, 50, y up */
struct pen_point { signed char x, y; };
#define MAX_PEN_POINTS 17

static const struct { unsigned char count; struct pen_point way[MAX_PEN_POINTS]; }
numerals[10] = {
    { 11, { {0, 50}, {20, 42}, {29, 20}, {29, -20}, {20, -42}, {0, -50},
            {-20, -42}, {-29, -20}, {-29, 20}, {-20, 42}, {0, 50} } },
    { 3,  { {-18, 30}, {4, 50}, {4, -50} } },
    { 8,  { {-27, 24}, {-20, 43}, {0, 50}, {20, 43}, {27, 25}, {21, 5},
            {-28, -50}, {29, -50} } },
    { 13, { {-26, 36}, {-12, 49}, {6, 50}, {22, 42}, {26, 26}, {19, 9},
            {0, 3}, {21, -4}, {29, -23}, {21, -42}, {4, -50}, {-14, -48},
            {-28, -34} } },
    { 4,  { {14, -50}, {14, 50}, {-29, -24}, {29, -24} } },
    { 10, { {24, 50}, {-20, 50}, {-24, 6}, {0, 13}, {20, 6}, {29, -17},
            {20, -41}, {0, -50}, {-16, -47}, {-28, -34} } },
    { 12, { {18, 48}, {-4, 36}, {-22, 10}, {-28, -18}, {-20, -42}, {0, -50},
            {20, -42}, {28, -20}, {19, 3}, {0, 11}, {-20, 3}, {-28, -18} } },
    { 3,  { {-28, 50}, {29, 50}, {-6, -50} } },
    { 17, { {0, 4}, {-20, 12}, {-25, 28}, {-16, 45}, {0, 50}, {16, 45},
            {25, 28}, {20, 12}, {0, 4}, {-22, -7}, {-30, -26}, {-20, -44},
            {0, -50}, {20, -44}, {30, -26}, {22, -7}, {0, 4} } },
    { 12, { {-18, -48}, {4, -36}, {22, -10}, {28, 18}, {20, 42}, {0, 50},
            {-20, 42}, {-28, 20}, {-19, -3}, {0, -11}, {20, -3},
            {28, 18} } },
};
#define NUMERAL_HEIGHT  100
#define NUMERAL_SPACING 84

/* Upside down a 6 is a 9: a line is under both */
static const struct pen_point underline[2] = { {-24, -72}, {24, -72} };

struct pen {
    const struct die_view *view;
    const struct plane *plane;
    int shift;                  /* of the numeral it writes, in its units */
    int height;                 /* of the number, on the face */
    int thickness, opacity;
};

static struct spot pen_spot(const struct pen *pen, struct pen_point p)
{
    return spot_on(pen->view, pen->plane,
                   (p.x + pen->shift) * pen->height / NUMERAL_HEIGHT,
                   p.y * pen->height / NUMERAL_HEIGHT);
}

static void write_way(const struct pen *pen, const struct pen_point *way,
                      int count)
{
    ui_color ink = faded(pen->view, looks[pen->view->kind].ink);
    struct spot from = pen_spot(pen, way[0]);

    for (int i = 1; i < count; i++) {
        struct spot to = pen_spot(pen, way[i]);
        ui_line_sub(from.x, from.y, to.x, to.y, pen->thickness, ink,
                    pen->opacity);
        from = to;
    }
}

static void write_number(struct pen *pen, int number)
{
    int digits = number > 99 ? 3 : number > 9 ? 2 : 1;

    pen->shift = (digits - 1) * NUMERAL_SPACING / 2;
    for (int rest = number; rest > 0; rest /= 10) {
        write_way(pen, numerals[rest % 10].way, numerals[rest % 10].count);
        pen->shift -= NUMERAL_SPACING;
    }
    if (number == 6 || number == 9) {
        pen->shift = 0;
        write_way(pen, underline, 2);
    }
}

static void draw_number(const struct die_view *view, const struct solid *solid,
                        const struct plane *plane, int number)
{
    bool is_small = view->radius < SMALL_RADIUS;
    int gone = is_small ? SMALL_NUMBER_GONE : NUMBER_GONE;
    int full = is_small ? SMALL_NUMBER_FULL : NUMBER_FULL;
    int opacity = (plane->normal.z - gone) * 255 / (full - gone);
    /* two digits are as wide as they may be, so they are less high */
    int height = solid->number_height *
                 (number > 99 ? 58 : number > 9 ? 78 : 100) / 100;
    struct pen pen = {
        .view = view, .plane = plane, .height = height,
        .thickness = MAX(view->radius * height / SOLID_UNIT * 16 / 100,
                         UI_SUBPIXELS(1)),
        .opacity = MIN(opacity, 255),
    };

    if (opacity > 0)
        write_number(&pen, number);
}

/* ---- the die ---- */

void die_draw(const struct die_view *view)
{
    const struct solid *solid = &solids[looks[view->kind].shape];
    struct spot corners[MAX_SOLID_CORNERS];

    for (int i = 0; i < solid->corner_count; i++)
        corners[i] = project(view, turn_point(&view->turn,
                                              solid->corners[i]));
    for (int i = 0; i < solid->face_count; i++) {
        struct plane plane = place_face(view, solid, i, corners);
        if (faces_viewer(&plane))
            fill_face(&plane, WITH_EDGE,
                      ui_mix(lit(view, plane.normal),
                             faded(view, 0xFFFFFF), 30));
    }
    for (int i = 0; i < solid->face_count; i++) {
        struct plane plane = place_face(view, solid, i, corners);
        if (!faces_viewer(&plane))
            continue;
        fill_face(&plane, WITHOUT_EDGE, lit(view, plane.normal));
        if (looks[view->kind].shape == SOLID_CUBE)
            draw_spots(view, &plane, number_on(view, i));
        else
            draw_number(view, solid, &plane, number_on(view, i));
    }
}
