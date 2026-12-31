/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Jayden Milne */
/* The YP3-M800's front keys: a touch key chip (touchkeys-yp3.c) */
#ifndef TOUCHKEYS_YP3_H
#define TOUCHKEYS_YP3_H

#include <stdint.h>

/* Sets up the bus and the chip; from a thread, takes 0.15 s */
void touchkeys_init(void);
/* The key touched, from the button tick */
uint32_t touchkeys_read(void);

/* The tuner is on the same bus: a thread takes the bus for each transfer to
 * it (fmradio-i2c-yp3.c) and gives it back without a yield in between. Taking
 * it ends the poll under way first, 0.5 ms at most. */
void touchkeys_bus_take(void);
void touchkeys_bus_give(void);

#endif
