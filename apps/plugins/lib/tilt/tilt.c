/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "tilt.h"
#include "saved.h"
#include "lib/direction_keys.h"

#define SETTINGS_FILE    "tilt.dat"
#define SETTINGS_VERSION 1

/* Kept in smoothed[] in 1/16 of a thousandth: a quarter of the way to each
 * new reading, which takes the hand's tremble out and lags by 60 ms */
#define FINER     16
#define SMOOTHING 4

/* The sensor isn't there after this many failed reads in a row: soon at the
 * start, later only when it has been silent for a while */
#define NEVER_ANSWERED 10
#define FELL_SILENT    (2 * TILT_HZ)

/* Shaking is what is left of the readings without the slow part. Moving the
 * player to steer stays under 300. */
#define SHAKE_STARTS 550
#define SHAKE_ENDS   200

/* A key tilts by so much, and gets there in a fifth of a second */
#define KEY_LEAN  DEGREES(16)
#define KEY_SPEED (KEY_LEAN * 5 / TILT_HZ)
/* and a finger dragged over a third of the screen */
#define FULL_DRAG (LCD_WIDTH / 3)
#define KEY_GRAVITY 1000

static struct tilt_settings settings;
static struct vector smoothed;          /* the sensor's axes, finer */
static struct vector level = { 0, 0, 1000 };    /* the screen's axes */
static int unanswered;
static bool had_reading;                /* ever */

static int agitation;
static bool is_shaking, shaken;

/* ---- the sensor ---- */

static bool read_sensor(struct vector *reading)
{
#ifdef HAVE_ACCELEROMETER
    return rb->accelerometer_read(&reading->x, &reading->y, &reading->z);
#else
    (void)reading;
    return false;
#endif
}

static int smooth(int before, int reading)
{
    return before + (reading * FINER - before) / SMOOTHING;
}

static void note_shaking(const struct vector *reading)
{
    int jolt = abs(reading->x - smoothed.x / FINER) +
               abs(reading->y - smoothed.y / FINER) +
               abs(reading->z - smoothed.z / FINER);

    agitation += (jolt - agitation) / 8;
    if (!is_shaking && agitation > SHAKE_STARTS)
        is_shaking = shaken = true;
    else if (is_shaking && agitation < SHAKE_ENDS)
        is_shaking = false;
}

static void update_sensor(void)
{
    struct vector reading;

    if (!read_sensor(&reading)) {       /* the last one still holds */
        unanswered = MIN(unanswered + 1, FELL_SILENT);
        return;
    }
    unanswered = 0;
    if (!had_reading) {
        had_reading = true;
        smoothed = (struct vector){ reading.x * FINER, reading.y * FINER,
                                    reading.z * FINER };
    }
    note_shaking(&reading);
    smoothed.x = smooth(smoothed.x, reading.x);
    smoothed.y = smooth(smoothed.y, reading.y);
    smoothed.z = smooth(smoothed.z, reading.z);
}

struct vector tilt_raw(void)
{
    return (struct vector){ smoothed.x / FINER, smoothed.y / FINER,
                            smoothed.z / FINER };
}

struct vector tilt_vector(void)
{
    struct vector raw = tilt_raw();
    int x = settings.swap_axes ? raw.y : raw.x;
    int y = settings.swap_axes ? raw.x : raw.y;

    return (struct vector){
        settings.flip_x ? -x : x,
        settings.flip_y ? -y : y,
        settings.flip_z ? -raw.z : raw.z,
    };
}

bool tilt_has_sensor(void)
{
    return unanswered < (had_reading ? FELL_SILENT : NEVER_ANSWERED);
}

bool tilt_by_keys(void)
{
    return settings.steer_with_keys || !tilt_has_sensor();
}

bool tilt_was_shaken(void)
{
    bool was = shaken;

    shaken = false;
    return was;
}

/* ---- keys and a finger ---- */

static struct lean dragged;             /* what a finger asks for */
static bool is_dragging;
static struct lean by_hand;             /* what keys and finger give */
static struct lean pointed = { 0, 1 };  /* the way the last key pointed */

static struct lean keys_held(void)
{
    int keys = rb->button_status();

#ifdef HAVE_TOUCHSCREEN
    if (keys & BUTTON_TOUCHSCREEN)
        keys = 0;                       /* a grid cell can read as a key */
#endif
    return (struct lean){
        !!(keys & RIGHT_KEY) - !!(keys & LEFT_KEY),
        !!(keys & DOWN_KEY) - !!(keys & UP_KEY),
    };
}

static void update_by_hand(void)
{
    struct lean keys = keys_held();
    struct lean wanted = { keys.x * KEY_LEAN, keys.y * KEY_LEAN };

    if (keys.x || keys.y)
        pointed = keys;
    if (is_dragging)
        wanted = dragged;
    by_hand.x = approach(by_hand.x, wanted.x, KEY_SPEED);
    by_hand.y = approach(by_hand.y, wanted.y, KEY_SPEED);
}

static int drag_lean(int pixels)
{
    return ui_clamp(pixels, -FULL_DRAG, FULL_DRAG) * (2 * KEY_LEAN) / FULL_DRAG;
}

bool tilt_event(const struct ui_event *event)
{
    switch (event->type) {
    case UI_KEY_UP:
    case UI_KEY_DOWN:
    case UI_KEY_LEFT:
    case UI_KEY_RIGHT:
        break;                          /* keys_held() reads them */
    case UI_TOUCH_DRAG:
        is_dragging = true;
        dragged.x = drag_lean(event->x - event->start_x);
        dragged.y = drag_lean(event->y - event->start_y);
        break;
    case UI_TOUCH_UP:
        is_dragging = false;
        break;
    default:
        return false;
    }
    ui_redraw_rect((struct rect){ 0, 0, 0, 0 });    /* nothing has changed */
    return true;
}

/* ---- the lean ---- */

/* Two turns: the right side down, about the screen's long axis, and the
 * bottom down, about its short one. They don't disturb each other even when
 * the player is held steeply. */
static struct lean lean_of(struct vector v)
{
    struct polar upright = to_polar(v.z, v.y);

    return (struct lean){ to_polar(upright.length, -v.x).angle,
                          upright.angle };
}

void tilt_level_now(void)
{
    level = tilt_vector();
    by_hand = (struct lean){ 0, 0 };
    is_dragging = false;
}

struct lean tilt_lean(void)
{
    struct lean now, then;

    if (tilt_by_keys())
        return by_hand;
    now = lean_of(tilt_vector());
    then = lean_of(level);
    return (struct lean){ now.x - then.x + by_hand.x,
                          wrap_angle(now.y - then.y) + by_hand.y };
}

struct lean tilt_gravity(void)
{
    struct vector v = tilt_vector();

    if (tilt_by_keys())
        return (struct lean){ pointed.x * KEY_GRAVITY,
                              pointed.y * KEY_GRAVITY };
    return (struct lean){ -v.x, v.y };
}

void tilt_update(void)
{
    update_sensor();
    update_by_hand();
}

/* ---- settings ---- */

const struct tilt_settings *tilt_settings(void)
{
    return &settings;
}

void tilt_change_settings(struct tilt_settings changed)
{
    settings = changed;
    tilt_level_now();
    saved_write(SETTINGS_FILE, SETTINGS_VERSION, &settings, sizeof(settings));
}

void tilt_start(void)
{
    saved_read(SETTINGS_FILE, SETTINGS_VERSION, &settings, sizeof(settings));
    tilt_update();
    tilt_level_now();
}
