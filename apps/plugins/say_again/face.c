/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "face.h"
#include "patch.h"
#include "pose.h"

/* An oval on the body: angles are in 1/256 degrees, heights in units */
struct oval { int around, height, half_width, half_height; };

/* The belly is a loudspeaker: a rim, a cone and a cap */
#define BELLY_HEIGHT    385
static const struct { int half_width, half_height; ui_color color; } belly[] = {
    { DEGREES(29), 262, 0xF8EBCB },
    { DEGREES(22), 200, 0xD9BE97 },
    { DEGREES(9), 84, 0xF8EBCB },
};

#define EYE_AROUND      DEGREES(19)
#define EYE_HEIGHT      975
#define EYE_WIDTH       (DEGREES(23) / 2)   /* half of it */
#define EYE_TALLNESS    158
#define MOUTH_HEIGHT    750
#define MOUTH_WIDTH     DEGREES(9)
#define CHEEK_AROUND    DEGREES(35)
#define CHEEK_HEIGHT    800

static const ui_color
    blush_color = 0xFF7F9A,
    eye_color = 0xFFFDF6, pupil_color = 0x15262C, glint_color = 0xFFFFFF,
    mouth_color = 0x64222F, tongue_color = 0xEE7A70;

#define OVAL_POINTS     20
#define STROKE_POINTS   7

static int percent_of(int value, enum joint joint)
{
    return value * (pose_joint(joint) / 8) / (100 * 32);
}

/* ---- ovals ---- */

/* The part of an oval between two heights */
static void draw_oval_between(struct oval oval, int lowest, int highest,
                              ui_color color, int opacity)
{
    struct spot points[OVAL_POINTS];

    for (int i = 0; i < OVAL_POINTS; i++) {
        int angle = DEGREES(360) / OVAL_POINTS * i;
        int height = oval.height +
                     oval.half_height * cosine(angle) / UNIT_LENGTH;
        points[i] = body_spot(
            oval.around + oval.half_width * sine(angle) / UNIT_LENGTH,
            ui_clamp(height, lowest, highest));
    }
    patch_fill(points, OVAL_POINTS, color, opacity);
}

static void draw_oval(struct oval oval, ui_color color, int opacity)
{
    draw_oval_between(oval, INT_MIN, INT_MAX, color, opacity);
}

/* A curve from one side to the other, its middle `bend` above its ends */
static void draw_curve(int around, int height, int half_width, int bend,
                       int thickness, ui_color color)
{
    struct spot points[STROKE_POINTS];
    int half = STROKE_POINTS / 2;

    for (int i = 0; i < STROKE_POINTS; i++) {
        int across = i - half;
        points[i] = body_spot(around + half_width * across / half,
                              height + bend / 2 -
                              bend * across * across / (half * half));
    }
    patch_stroke(points, STROKE_POINTS, thickness, color);
}

/* ---- eyes ---- */

static void draw_closed_eye(int around, bool smiling, ui_color ink)
{
    draw_curve(around, EYE_HEIGHT - EYE_TALLNESS / 4, EYE_WIDTH,
               smiling ? 120 : -70, ink_thickness() * 3 / 2, ink);
}

static void draw_pupil(int around, int lowest, int highest)
{
    struct oval pupil = {
        around + percent_of(EYE_WIDTH * 4 / 10, GAZE),
        EYE_HEIGHT + percent_of(EYE_TALLNESS * 4 / 10, GAZE_UP),
        EYE_WIDTH * 6 / 10, EYE_TALLNESS * 62 / 100,
    };
    struct oval glint = {
        pupil.around - pupil.half_width * 3 / 8,
        pupil.height + pupil.half_height * 3 / 8,
        pupil.half_width * 3 / 8, pupil.half_height * 3 / 8,
    };

    draw_oval_between(pupil, lowest, highest, pupil_color, 255);
    draw_oval_between(glint, lowest, highest, glint_color, 255);
}

static void draw_eye(int around, ui_color ink)
{
    struct oval eye = { around, EYE_HEIGHT, EYE_WIDTH, EYE_TALLNESS };
    int closed = percent_of(2 * EYE_TALLNESS, LID);
    int raised = percent_of(2 * EYE_TALLNESS, LOW_LID);
    int highest = EYE_HEIGHT + EYE_TALLNESS - MAX(closed, 0);
    int lowest = EYE_HEIGHT - EYE_TALLNESS + MAX(raised, 0);

    if (highest - lowest < EYE_TALLNESS / 2) {
        draw_closed_eye(around, raised > closed, ink);
        return;
    }
    draw_oval_between(eye, lowest, highest, eye_color, 255);
    draw_pupil(around, lowest, highest);
}

/* ---- the mouth ---- */

/* An open mouth: flat above when it smiles, round when it doesn't */
static void draw_open_mouth(int half_width, int opening)
{
    int smile = ui_clamp(pose_joint(SMILE) / 256, 0, 100);
    int above = opening * (100 - smile) / 200, below = opening - above;
    struct spot mouth[OVAL_POINTS], tongue[OVAL_POINTS];

    for (int i = 0; i < OVAL_POINTS; i++) {
        int angle = DEGREES(360) / OVAL_POINTS * i;
        int up = cosine(angle), across = sine(angle);
        int around = half_width * across / UNIT_LENGTH;
        int height = (up > 0 ? above : below) * up / UNIT_LENGTH;

        mouth[i] = body_spot(around, MOUTH_HEIGHT + 25 + height);
        tongue[i] = body_spot(around, MOUTH_HEIGHT + 25 +
                                      MIN(height, -below * 55 / 100));
    }
    patch_fill(mouth, OVAL_POINTS, mouth_color, 255);
    patch_fill(tongue, OVAL_POINTS, tongue_color, 255);
}

static void draw_mouth(ui_color ink)
{
    enum { JUST_OPEN = 28, WIDE_OPEN = 260 };
    int half_width = MOUTH_WIDTH + percent_of(MOUTH_WIDTH, MOUTH_WIDE);
    int opening = percent_of(WIDE_OPEN, MOUTH_OPEN);

    if (opening < JUST_OPEN)
        draw_curve(0, MOUTH_HEIGHT, half_width, percent_of(-90, SMILE),
                   ink_thickness() * 5 / 4, ink);
    else
        draw_open_mouth(half_width, opening);
}

/* ---- */

/* The cone moves with what it says */
static void draw_belly(void)
{
    int throb = percent_of(100, BELLY);

    for (int i = 0; i < (int)ARRAYLEN(belly); i++) {
        int size = 100 + (i ? throb * i : 0);
        struct oval oval = { 0, BELLY_HEIGHT, belly[i].half_width * size / 100,
                             belly[i].half_height * size / 100 };
        draw_oval(oval, belly[i].color, 255);
    }
}

void face_draw(const struct paint *body)
{
    int blush = ui_clamp(pose_joint(BLUSH) * 5 / 512, 0, 255);

    draw_belly();
    for (int side = -1; side <= 1; side += 2) {
        struct oval cheek = { side * CHEEK_AROUND, CHEEK_HEIGHT, DEGREES(8),
                              70 };
        draw_oval(cheek, blush_color, blush);
        draw_eye(side * EYE_AROUND, body->ink);
    }
    draw_mouth(body->ink);
}
