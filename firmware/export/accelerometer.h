/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A three-axis motion sensor (HAVE_ACCELEROMETER) */
#ifndef ACCELEROMETER_H
#define ACCELEROMETER_H

#include <stdbool.h>

/* The acceleration in thousandths of g, axes as the user sees the screen:
 * x to the right, y up, z out of the glass. A player lying on its back
 * reads about 0, 0, 1000. False: no sensor, or a failed read. Threads
 * only: it may wait on the bus. */
bool accelerometer_read(int *x, int *y, int *z);

#endif
