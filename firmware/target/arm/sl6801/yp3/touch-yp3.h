/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The YP3-T28M's touch panel (touch-yp3.c) */
#ifndef TOUCH_YP3_H
#define TOUCH_YP3_H

#include <stdint.h>

#define TOUCH_ADDR          (0x15 << 1)     /* as fmradio_i2c_*() take it */
/* The report (F-0244), at register 0: byte 2 the number of points (0:
 * none); byte 3 the event (bits 7:6) and X bits 11:8; byte 4 X bits 7:0;
 * byte 5 Y bits 11:8; byte 6 Y bits 7:0. Stock firmware reads 9 bytes;
 * bytes 7 and 8 are not used, so the read stops after byte 6. */
#define TOUCH_REPORT        0x00
#define TOUCH_REPORT_LEN    7

/* From the I2C driver, with interrupts off or from the tick: a report read
 * at USEC (sl6801_us()), NULL if the chip did not answer */
void yp3_touch_report(const uint8_t *rep, uint32_t usec);

/* The chip's reset pad and its polling thread; once, from
 * button_init_device() */
void yp3_touch_init(void);
/* From the button tick: BUTTON_TOUCHSCREEN while touched, with the point
 * in DATA (touchscreen_to_pixels()); 0 when not */
int yp3_touch_buttons(int *data);

#endif
