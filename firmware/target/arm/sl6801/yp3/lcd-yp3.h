/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LCD_YP3_H
#define LCD_YP3_H

#include <stdbool.h>

/* True once lcd_init_device() has completed and no update has failed. */
bool yp3_lcd_ready(void);

/* PWM3 backlight cold setup (GPIO, clock gate, channel) and 25% duty.
 * Called once from lcd_init_device(). Returns 0 on success. */
int yp3_backlight_cold_setup(void);

#ifdef YP3_DEV
#include <stdint.h>
int yp3_lcd_read_probe(uint8_t command, uint32_t bytes, uint32_t *status,
                       uint32_t *words, int nwords);
#endif

#endif
