/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The simulator's motion sensor. The mouse tilts the player: its distance
 * from the middle of the screen is the angle, 45 degrees at the edges. Right
 * of the middle the right side is down, below it the bottom is. A key shakes
 * it, another takes the sensor away (button-sdl.c). */
#include <math.h>
#include "accelerometer.h"
#include "accelerometer-sdl.h"
#include "kernel.h"

#define FULL_TILT   (M_PI / 4)
#define SHAKE_MG    1800        /* added one way, then the other */
#define SHAKE_TICKS (HZ / 10)   /* each way */

/* The tangents of the angles to the right and towards the user */
static double right, forward;
static bool shaking, missing;

static double tangent(int position, int size)
{
    double from_middle = 2.0 * position / size - 1;

    return tan(fmax(-1, fmin(1, from_middle)) * FULL_TILT);
}

void sim_tilt(int x, int y)
{
    right = tangent(x, LCD_WIDTH);
    forward = tangent(y, LCD_HEIGHT);
}

void sim_shake(bool on)
{
    shaking = on;
}

void sim_accelerometer_toggle(void)
{
    missing = !missing;
}

bool accelerometer_read(int *x, int *y, int *z)
{
    double g = 1000 / sqrt(right * right + forward * forward + 1);

    if (missing)
        return false;
    *x = lrint(-right * g);
    *y = lrint(forward * g);
    *z = lrint(g);
    if (shaking)
        *x += current_tick / SHAKE_TICKS % 2 ? SHAKE_MG : -SHAKE_MG;
    return true;
}
