/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The scene is a strip of the canyon for each slice in sight, a model each,
 * and the rings between them. The strips are handed to the 3D engine from
 * the far end to the near one, so what is near covers what is far without a
 * depth buffer or sorting. Everything is one flat colour a triangle, drawn in
 * runs of pixels.
 *
 * x and y are the canyon's own; z is measured from the eye. */
#include "view.h"
#include "lib/appearance.h"
#include "lib/tilt/angle.h"

#define S3L_RESOLUTION_X LCD_WIDTH
#define S3L_RESOLUTION_Y LCD_HEIGHT
#define S3L_FLAT 1
#define S3L_SORT 0
#define S3L_Z_BUFFER 0
#define S3L_NEAR_CROSS_STRATEGY 2
#define S3L_PIXEL_FUNCTION draw_pixel
#include "../../s3l/small3dlib.h"

/* ---- colours ---- */

/* The parts of the canyon across it, by what they look like */
enum part { PLATEAU, UPPER_WALL, LOWER_WALL, BANK, RIVER, PARTS };

static struct {
    ui_color sky_top, sky_low;          /* the low one is the haze too */
    ui_color part[PARTS];
    ui_color ring, ring_side, next_ring, next_ring_side;
    ui_color kite[4], tail, shadow, text, text_shadow;
} paint;

static void choose_paint(void)
{
    bool dark = appearance_dark();

    paint.sky_top          = dark ? 0x1B1440 : 0x3E9BE0;
    paint.sky_low          = dark ? 0xC2587A : 0xCDEBFA;
    paint.part[PLATEAU]    = dark ? 0x4A2A55 : 0xA9B85A;
    paint.part[UPPER_WALL] = dark ? 0x7E3650 : 0xD98148;
    paint.part[LOWER_WALL] = dark ? 0x5B2747 : 0xB65E37;
    paint.part[BANK]       = dark ? 0x43254A : 0xE5BE7E;
    paint.part[RIVER]      = dark ? 0x3A4C96 : 0x3FA7B8;
    paint.ring             = dark ? 0x9C86D8 : 0xFFFFFF;
    paint.ring_side        = dark ? 0x6F5CB0 : 0xB9C7D6;
    paint.next_ring        = dark ? 0xFFE08A : 0xFFD23C;
    paint.next_ring_side   = dark ? 0xE0A64B : 0xE89A1C;
    paint.kite[0]          = dark ? 0xFF7D9C : 0xE8436A;
    paint.kite[1]          = dark ? 0x7DE3FF : 0x2B7FE0;
    paint.kite[2]          = dark ? 0xFFD36E : 0xFFC93C;
    paint.kite[3]          = dark ? 0xB6F09C : 0x42B883;
    paint.tail             = dark ? 0xFFE9C9 : 0x5A2E1C;
    paint.shadow           = dark ? 0x1A0F26 : 0x5B4630;
    paint.text             = 0xFFFFFF;
    paint.text_shadow      = dark ? 0x1B1440 : 0x1C5486;
}

/* ---- the models ---- */

#define SLICES_IN_SIGHT 15
#define RINGS_IN_SIGHT  3
#define POINTS_ACROSS   10
#define RING_CORNERS    8

enum { MODELS = SLICES_IN_SIGHT + RINGS_IN_SIGHT + 2 };

/* Across the canyon from the left: thousandths of its half width, those of
 * the walls' height, and the part from here to the next point */
static const struct { short aside, height; enum part part; }
profile[POINTS_ACROSS] = {
    { -4600, 1100, PLATEAU }, { -1450, 1000, UPPER_WALL },
    { -1200, 480, LOWER_WALL }, { -1000, 60, BANK }, { -500, 0, RIVER },
    { 500, 0, BANK }, { 1000, 60, LOWER_WALL }, { 1200, 480, UPPER_WALL },
    { 1450, 1000, PLATEAU }, { 4600, 1100, PLATEAU },
};

typedef S3L_Unit point[3];

static point slice_points[SLICES_IN_SIGHT][2 * POINTS_ACROSS];
static point ring_points[RINGS_IN_SIGHT][2 * RING_CORNERS];

/* Two triangles for each place across; the walls and the plateau come before
 * the ground, since they are behind it from within the canyon */
enum { SLICE_TRIANGLES = 2 * (POINTS_ACROSS - 1) };
static S3L_Index slice_triangles[SLICE_TRIANGLES][3];
static S3L_Index ring_triangles[2 * RING_CORNERS][3];

static S3L_Model3D models[MODELS];
static int model_count;

enum model_kind { A_SLICE, A_RING, THE_NEXT_RING, THE_SHADOW, THE_KITE };
static struct { enum model_kind kind; int slice; } about[MODELS];

static int first_slice;                 /* the nearest one drawn */
static int slice_offset;                /* its near edge is so far behind */

static void add_quad(S3L_Index (*triangles)[3], int index, int a, int b,
                     int c, int d)
{
    triangles[2 * index][0] = a;
    triangles[2 * index][1] = b;
    triangles[2 * index][2] = c;
    triangles[2 * index + 1][0] = b;
    triangles[2 * index + 1][1] = d;
    triangles[2 * index + 1][2] = c;
}

/* The place across that is drawn `index`th: from both sides inwards */
static int place_across(int index)
{
    return index % 2 ? POINTS_ACROSS - 2 - index / 2 : index / 2;
}

static void make_triangles(void)
{
    for (int i = 0; i < POINTS_ACROSS - 1; i++) {
        int at = place_across(i);

        add_quad(slice_triangles, i, at, at + 1, at + POINTS_ACROSS,
                 at + 1 + POINTS_ACROSS);
    }
    for (int i = 0; i < RING_CORNERS; i++)
        add_quad(ring_triangles, i, i, (i + 1) % RING_CORNERS,
                 i + RING_CORNERS, (i + 1) % RING_CORNERS + RING_CORNERS);
}

/* The points across the canyon at a slice's near edge */
static void set_edge(point *points, const struct canyon *canyon, int slice,
                     int z)
{
    int middle = canyon_middle(canyon, slice);
    int half_width = canyon_half_width(canyon, slice);

    for (int i = 0; i < POINTS_ACROSS; i++) {
        bool is_ground = profile[i].height < 100;
        int rough = is_ground ? 0 : canyon_noise(canyon, slice, 10 + i,
                                                 UNIT * 3 / 2) - UNIT / 2;

        points[i][0] = middle + half_width * profile[i].aside / 1000 +
                       (profile[i].aside > 0 ? rough / 3 : -rough / 3);
        points[i][1] = WALL_HEIGHT * profile[i].height / 1000 + rough;
        points[i][2] = z;
    }
}

static S3L_Model3D *add_model(enum model_kind kind, int slice, point *points,
                              int point_count, S3L_Index (*triangles)[3],
                              int triangle_count)
{
    S3L_Model3D *model = &models[model_count];

    about[model_count].kind = kind;
    about[model_count].slice = slice;
    model_count++;
    S3L_model3DInit(points[0], point_count, triangles[0], triangle_count,
                    model);
    /* seen from within the canyon, a slice's far sides are hidden anyway */
    model->config.backfaceCulling = kind == A_SLICE ? 2 : 0;
    return model;
}

static void add_ring(int which, const struct ring *ring, bool is_next, int z)
{
    point *points = ring_points[which];

    for (int i = 0; i < RING_CORNERS; i++) {
        int angle = DEGREES(360) * (2 * i + 1) / (2 * RING_CORNERS);
        int x = cosine(angle), y = sine(angle);

        points[i][0] = ring->x + RING_RADIUS * x / 1000;
        points[i][1] = ring->y + RING_RADIUS * y / 1000;
        points[i][2] = z;
        points[i + RING_CORNERS][0] = ring->x + RING_RADIUS * x / 800;
        points[i + RING_CORNERS][1] = ring->y + RING_RADIUS * y / 800;
        points[i + RING_CORNERS][2] = z;
    }
    add_model(is_next ? THE_NEXT_RING : A_RING, 0, points, 2 * RING_CORNERS,
              ring_triangles, 2 * RING_CORNERS);
}

/* ---- the eye and the kite ---- */

#define KITE_AHEAD (UNIT * 5 / 2)       /* of the eye */
#define TAIL_POINTS 7

static struct {
    int x, y;
    int bank;                           /* hundredths of a degree */
    int turn;                           /* the same */
    int shake;                          /* steps left */
    int lit;                            /* the kite flashes after a ring */
    int horizon;                        /* the screen's row it looks at */
} eye;
/* Where the kite was, for the tail */
static struct { int x, y; } trail[TAIL_POINTS * 2];
static int trail_steps;

static S3L_Scene scene;

/* The canyon's direction ahead of the kite */
static int heading(const struct flight *flight)
{
    int ahead = canyon_middle_at(&flight->canyon, flight->z + 8 * UNIT) -
                canyon_middle_at(&flight->canyon, flight->z);

    return to_polar(8 * UNIT, ahead).angle;
}

static int turns(int angle)             /* the engine's unit of angle */
{
    return angle * S3L_F / DEGREES(360);
}

void view_begin(const struct flight *flight)
{
    eye.x = flight->x;
    eye.y = flight->y + UNIT / 2;
    eye.bank = eye.turn = eye.shake = eye.lit = 0;
    for (int i = 0; i < COUNT(trail); i++) {
        trail[i].x = flight->x;
        trail[i].y = flight->y;
    }
    eye.horizon = LCD_HEIGHT * 9 / 20;
    make_triangles();
}

void view_step(const struct flight *flight, enum flight_event event,
               int lean_x)
{
    int middle = canyon_middle_at(&flight->canyon, flight->z);

    /* the eye keeps nearer to the canyon's middle than the kite does */
    eye.x += (middle + (flight->x - middle) * 3 / 4 - eye.x) / 5;
    eye.y += (flight->y * 3 / 4 + UNIT * 5 / 4 - eye.y) / 6;
    eye.bank += (ui_clamp(lean_x, DEGREES(-20), DEGREES(20)) - eye.bank) / 8;
    eye.turn += (heading(flight) / 2 - eye.turn) / 10;
    eye.shake = event == HITS_CANYON ? 12 : larger(eye.shake - 1, 0);
    eye.lit = event == THROUGH_RING ? 15 : larger(eye.lit - 1, 0);
    for (int i = COUNT(trail) - 1; i > 0; i--)
        trail[i] = trail[i - 1];
    trail[0].x = flight->x;
    trail[0].y = flight->y;
    trail_steps++;
}

/* A kite's sail from behind: its four corners and where its sticks cross,
 * which stands out towards the wind */
static point sail[] = {
    { 0, 200, 0 }, { 170, 40, 0 }, { 0, -250, 0 }, { -170, 40, 0 },
    { 0, 40, 60 },
};
static S3L_Index sail_triangles[][3] = {
    { 0, 1, 4 }, { 1, 2, 4 }, { 2, 3, 4 }, { 3, 0, 4 },
};

static point shadow_points[] = {
    { 0, 0, 110 }, { 150, 0, 0 }, { 0, 0, -160 }, { -150, 0, 0 },
};
static S3L_Index shadow_triangles[][3] = { { 0, 1, 2 }, { 2, 3, 0 } };

static void add_kite(const struct flight *flight)
{
    S3L_Model3D *shadow = add_model(THE_SHADOW, 0, shadow_points,
                                    COUNT(shadow_points), shadow_triangles,
                                    COUNT(shadow_triangles));
    S3L_Model3D *kite = add_model(THE_KITE, 0, sail, COUNT(sail),
                                  sail_triangles, COUNT(sail_triangles));

    shadow->transform.translation.x = flight->x;
    shadow->transform.translation.y = UNIT / 8;
    shadow->transform.translation.z = KITE_AHEAD;
    kite->transform.translation.x = flight->x;
    kite->transform.translation.y = flight->y;
    kite->transform.translation.z = KITE_AHEAD;
    kite->transform.rotation.z = turns(-eye.bank * 3 / 2);
    kite->transform.rotation.x = turns(flight->speed_y * DEGREES(30) / 61);
}

static void set_scene(const struct flight *flight)
{
    /* what the flight calls z is the kite's */
    int eye_z = flight->z - KITE_AHEAD, ring = flight->next_ring;
    int ring_count = 0;
    int first = eye_z >= 0 ? eye_z / SLICE : (eye_z - SLICE + 1) / SLICE;

    first_slice = first;
    slice_offset = eye_z - first * SLICE;
    model_count = 0;
    /* the last ring stays until the eye has gone through it too */
    if (ring > 0 && canyon_ring(&flight->canyon, ring - 1).z > eye_z)
        ring--;
    while (ring_count < RINGS_IN_SIGHT &&
           canyon_ring(&flight->canyon, ring + ring_count).z <
           (first + SLICES_IN_SIGHT) * SLICE)
        ring_count++;

    for (int i = SLICES_IN_SIGHT - 1; i >= 0; i--) {
        int slice = first + i, z = i * SLICE - slice_offset;
        point *points = slice_points[i];

        set_edge(points, &flight->canyon, slice, z);
        set_edge(points + POINTS_ACROSS, &flight->canyon, slice + 1,
                 z + SLICE);
        /* a ring at this slice's far edge is behind it */
        if (ring_count > 0) {
            int last = ring + ring_count - 1;
            struct ring placed = canyon_ring(&flight->canyon, last);

            if (placed.z == (slice + 1) * SLICE) {
                ring_count--;
                add_ring(ring_count, &placed, last == flight->next_ring,
                         z + SLICE);
            }
        }
        add_model(A_SLICE, i, points, 2 * POINTS_ACROSS, slice_triangles,
                  SLICE_TRIANGLES);
    }
    add_kite(flight);

    S3L_sceneInit(models, model_count, &scene);
    scene.camera.transform.translation.x = eye.x +
        (eye.shake % 4 < 2 ? eye.shake : -eye.shake) * 4;
    scene.camera.transform.translation.y = eye.y;
    scene.camera.transform.rotation.x =
        turns(to_polar(LCD_WIDTH, eye.horizon - LCD_HEIGHT / 2).angle);
    scene.camera.transform.rotation.y = turns(-eye.turn);
    scene.camera.transform.rotation.z = turns(-eye.bank);
}

/* ---- pixels ---- */

/* The haze thickens with the distance and hides where the canyon begins */
static int haze(int distance)
{
    const int far = (SLICES_IN_SIGHT - 2) * SLICE;

    return ui_clamp(distance * 100 / far, 0, 100);
}

static ui_color slice_color(int slice, int triangle)
{
    int place = place_across(triangle / 2);
    ui_color color = paint.part[profile[place].part];
    /* the sun is on the left, and no two rocks are quite alike */
    int light = (place > POINTS_ACROSS / 2 ? 10 : 0) +
                ((first_slice + slice) * 7 + triangle * 5) % 4 * 3;

    if (profile[place].part != RIVER)
        color = ui_mix(color, paint.sky_low, light);
    return ui_mix(color, paint.sky_low,
                  haze(slice * SLICE - slice_offset + triangle % 2 * SLICE));
}

static ui_color triangle_color(int model, int triangle)
{
    bool lit = eye.lit % 4 >= 2;

    switch (about[model].kind) {
    case A_SLICE:
        return slice_color(about[model].slice, triangle);
    case A_RING:
        return triangle % 2 ? paint.ring_side : paint.ring;
    case THE_NEXT_RING:
        return triangle % 2 ? paint.next_ring_side : paint.next_ring;
    case THE_SHADOW:
        return paint.shadow;
    default:
        return lit ? 0xFFFFFF : paint.kite[triangle];
    }
}

/* The engine gives a triangle's pixels one by one, left to right and row by
 * row: a run of them is drawn at once */
static struct {
    int x, y, length;
    int model, triangle;
    ui_color color;
} run;

static void end_run(void)
{
    if (run.length > 0)
        ui_fill((struct rect){ run.x, run.y, run.length, 1 }, run.color);
    run.length = 0;
}

static inline void draw_pixel(S3L_PixelInfo *pixel)
{
    if (pixel->y == run.y && pixel->x == run.x + run.length &&
        pixel->triangleIndex == run.triangle &&
        pixel->modelIndex == run.model) {
        run.length++;
        return;
    }
    end_run();
    if (pixel->triangleIndex != run.triangle ||
        pixel->modelIndex != run.model) {
        run.model = pixel->modelIndex;
        run.triangle = pixel->triangleIndex;
        run.color = triangle_color(run.model, run.triangle);
    }
    run.x = pixel->x;
    run.y = pixel->y;
    run.length = 1;
}

static void draw_sky(void)
{
    enum { BANDS = 16 };
    int height = larger(eye.horizon / BANDS, 1);

    for (int i = 0; i < BANDS; i++)
        ui_fill((struct rect){ 0, i * height, LCD_WIDTH, height },
                ui_mix(paint.sky_top, paint.sky_low, i * 100 / (BANDS - 1)));
    ui_fill((struct rect){ 0, BANDS * height, LCD_WIDTH,
                           LCD_HEIGHT - BANDS * height }, paint.sky_low);
}

/* The tail follows where the kite has been, with a knot at every joint */
static void draw_tail(void)
{
    enum { APART = UNIT / 9 };
    int from_x = 0, from_y = 0;

    for (int i = 0; i < TAIL_POINTS; i++) {
        S3L_Vec4 point, seen;
        int sway = sine(wrap_angle(DEGREES(50) * i +
                                   trail_steps % 60 * DEGREES(6))) *
                   i * UNIT / 120000;

        S3L_vec4Set(&point, trail[2 * i].x + sway,
                    trail[2 * i].y - UNIT / 2 - i * UNIT / 30,
                    KITE_AHEAD - i * APART, UNIT);
        S3L_project3DPointToScreen(point, scene.camera, &seen);
        if (i > 0)
            ui_line(from_x, from_y, seen.x, seen.y, MAX(LCD_WIDTH / 100, 1),
                    paint.tail);
        if (i % 2 == 0 && i > 0)
            ui_circle(seen.x, seen.y, LCD_WIDTH / 64,
                      paint.kite[i / 2 % 4]);
        from_x = seen.x;
        from_y = seen.y;
    }
}

static void draw_scene(const struct flight *flight)
{
    choose_paint();
    set_scene(flight);
    draw_sky();
    run.length = 0;
    run.model = run.triangle = -1;
    S3L_newFrame();
    S3L_drawScene(scene);
    end_run();
    draw_tail();
}

/* ---- what is written over it ---- */

static void draw_text(struct rect r, const char *text, enum ui_align align)
{
    ui_text(rect_offset(r, 1, 1), text, paint.text_shadow, align);
    ui_text(r, text, paint.text, align);
}

static void draw_clock(struct rect r, int steps)
{
    int full = 30 * STEPS_A_SECOND;
    bool is_short = steps < 8 * STEPS_A_SECOND;

    ui_fill_alpha(r, paint.text_shadow, 140);
    r.w = r.w * smaller(steps, full) / full;
    ui_fill(r, is_short ? ui_colors.negative : paint.next_ring);
}

void view_draw(const struct flight *flight)
{
    struct rect area = rect_inset((struct rect){ 0, 0, LCD_WIDTH,
                                                 LCD_HEIGHT },
                                  ui_metrics.margin, ui_metrics.gap);
    char text[16];

    draw_scene(flight);
    if (flight->has_clock) {
        draw_clock(rect_cut_top(&area, MAX(LCD_HEIGHT / 80, 3)),
                   flight->steps_left);
        area = rect_cut_top(&area, ui_metrics.text + 2);
        rb->snprintf(text, sizeof(text), "%d s",
                     flight->steps_left / STEPS_A_SECOND);
        draw_text(area, text, UI_RIGHT);
    } else
        area = rect_cut_top(&area, ui_metrics.text + 2);
    rb->snprintf(text, sizeof(text), "%d", flight->rings);
    draw_text(area, text, UI_LEFT);
}

void view_picture(struct rect r)
{
    static struct flight flight;
    struct rect clip = ui_clip(r);

    flight_begin(&flight, 5, false);
    flight.z = (FIRST_RING - 5) * SLICE;
    flight.x = canyon_middle_at(&flight.canyon, flight.z);
    view_begin(&flight);
    eye.bank = DEGREES(-8);
    eye.horizon = rect_mid_y(r) - r.h / 6;
    draw_scene(&flight);
    ui_clip_restore(clip);
}
