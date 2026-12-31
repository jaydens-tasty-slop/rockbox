/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The SL6806's I2C controllers (Y4-F-0137): the rates, the clocks and the
 * transfers that wait; the registers are in i2c-regs-yp3.h
 * (i2c-sl6806.c: the D30's touch on bus 1; the tuner on the D30's bus 0, the
 * YP4's and M7's bus 1). touchkeys-m7.c (bus 0) steps its own from the
 * button tick.
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#ifndef I2C_SL6806_H
#define I2C_SL6806_H

#include <stdbool.h>
#include <stdint.h>
#include "i2c-regs-yp3.h"

/* 24 MHz / 2^(n + 1): the smallest n at or below the rate asked for
 * (Y4-F-0108) */
#define RATE_94KHZ      7u
#define RATE_188KHZ     6u

#define CLOCK_I2C0      0x3au
#define CLOCK_I2C1      0x17u   /* Y4-F-0199 */

/* Thread context; BASE is a controller's. The block and its clock are on.
 * The controller's reset and rate; false: it never came out of the reset */
bool sl6806_i2c_open(uint32_t base, unsigned rate);
/* One command: CMD_* bits and, but for a read, the byte to send. False: not
 * acknowledged, or it never ended */
bool sl6806_i2c_command(uint32_t base, uint32_t bits, uint8_t tx);
/* A start with the address byte; a stop follows an address nobody answers */
bool sl6806_i2c_start(uint32_t base, uint8_t address);
/* LEN bytes after a start with a read address, the last with the stop */
bool sl6806_i2c_receive(uint32_t base, uint8_t *buf, int len);

#endif
