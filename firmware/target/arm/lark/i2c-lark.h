/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef I2C_LARK_H
#define I2C_LARK_H

#include <stdint.h>

/* Bus N's controller, after the board has set its pins' functions */
void lark_i2c_init(int bus, unsigned long hz);

/* 7-bit ADDR; 1 to 255 bytes. 0 on success, negative on no ACK, a bus
 * error or a timeout. They busy-wait (after any quiet time), from thread
 * context. */
int lark_i2c_write(int bus, int addr, const uint8_t *buf, int len);
int lark_i2c_read(int bus, int addr, uint8_t *buf, int len);

/* No transfers for TICKS from now (later ones wait), after the one in
 * progress: a part on the bus starting up, from just before its reset */
void lark_i2c_quiet(int bus, long ticks);

#endif /* I2C_LARK_H */
