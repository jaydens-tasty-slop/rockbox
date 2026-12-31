/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Jayden Milne */
/* I2C controller 0 (fmradio-i2c-yp3.c): the tuner's bus, and the touch key
 * chip's on the YP3-M800 (touchkeys-yp3.c). */
#ifndef I2C_YP3_H
#define I2C_YP3_H

#include <stdbool.h>
#include <stdint.h>
#include "mmio-sl6801.h"

#define I2C(o)      REG(I2C0_BASE + (o))
#define I2C_CTRL    0x00u
#define I2C_CMD     0x04u
#define I2C_TX      0x08u
#define I2C_RX      0x0cu
#define I2C_STATUS  0x10u
#define CMD_GO      0x80000000u
#define CMD_START   0x01u
#define CMD_READ    0x02u
#define CMD_NACK    0x04u
#define CMD_STOP    0x08u
#define STATUS_NACK 0x8000u

#define TOUCHKEYS_ADDRESS 0x58u     /* the touch key chip's, 0x2c << 1 */

/* Opens the bus again as the YP3-M800 has it. fmradio_i2c_init() runs before
 * the board is known. */
bool yp3_i2c_open_keys(void);
/* Whether a touch key chip answers. For the board's choice, before the chip or
 * the tuner is used; the bus is the tuner's again after it. */
bool yp3_i2c_keys_answer(void);

#endif
