/* SPDX-License-Identifier: GPL-2.0-or-later */
/* How the player is held, for the tilt apps.
 *
 * Directions are the screen's, and they are the way a marble on the glass
 * would roll: x to the right, y down the screen (towards the user). The
 * settings are one set for all the apps, since they say how the sensor sits
 * in the case. */
#ifndef TILT_H
#define TILT_H

#include "lib/ui/ui.h"
#include "angle.h"

/* How often a second an app calls tilt_update(), once for each step of its
 * own; the sensor has no more to give than that */
#define TILT_HZ 50

struct tilt_settings {
    uint8_t swap_axes;          /* the sensor's x is the screen's y */
    uint8_t flip_x, flip_y, flip_z;
    uint8_t steer_with_keys;    /* though there is a sensor */
};

struct vector { int x, y, z; };         /* thousandths of g */
struct lean { int x, y; };              /* hundredths of a degree */

/* Loads the settings; before anything else here */
void tilt_start(void);
/* Read the sensor once and smooth it. Only from the app's own steps: it may
 * wait on the sensor's bus for a millisecond. */
void tilt_update(void);

/* How far it is tilted from the way it was held at tilt_level_now(). The
 * direction keys, or a finger that drags, tilt it too: they are all there is
 * without a sensor. */
struct lean tilt_lean(void);
void tilt_level_now(void);

/* Where things fall, whatever is called level: gravity along the glass, up
 * to 1000 when the player stands on its edge. With keys, the way the last
 * one pointed. */
struct lean tilt_gravity(void);

/* It was shaken since the last call */
bool tilt_was_shaken(void);

/* false: it has never answered, or not for the last two seconds */
bool tilt_has_sensor(void);
/* The keys steer: the user wants it so, or there is no sensor */
bool tilt_by_keys(void);

/* Give a screen's events to it while the app steers: true for the direction
 * keys and for a finger that drags */
bool tilt_event(const struct ui_event *event);

/* ---- for the set-up screen and the spirit level ---- */

/* The last reading, smoothed: the sensor's own axes, and the screen's */
struct vector tilt_raw(void);
struct vector tilt_vector(void);

const struct tilt_settings *tilt_settings(void);
/* Puts them in use and saves them for all the apps */
void tilt_change_settings(struct tilt_settings changed);

#endif
