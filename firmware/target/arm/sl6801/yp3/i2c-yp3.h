/* SPDX-License-Identifier: GPL-2.0-or-later */
/* I2C controller 0, the FM tuner's bus (fmradio-i2c-yp3.c). On the
 * YP3-T28M the touch chip shares it (F-0244): each fmradio_i2c_*()
 * transfer holds the bus lock, and a user whose transfers or waits must
 * not interleave with the other's holds it around them (recursive). */
#ifndef I2C_YP3_H
#define I2C_YP3_H

#ifdef YP3_VARIANT_T28M
#include <stdbool.h>
void yp3_i2c_lock(void);
void yp3_i2c_unlock(void);
/* The touch chip's report, given to yp3_touch_report() (touch-yp3.h). A
 * thread's: reads one, yielding meanwhile. The tick's: takes the one under
 * way further, then starts one if DUE and no thread has the bus (true: it
 * did), for 0.6 ms at most. */
void yp3_i2c_touch_read(void);
bool yp3_i2c_touch_tick(bool due);
#endif

#endif
