/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef I2C_TENGSEN_H
#define I2C_TENGSEN_H

/* The Tengsen boards' I2C bus: the Lark's first controller on GPIO24 and
 * GPIO25 (Lark facts L-F-0032, L-F-0040). The FM tuner is on it, and on the
 * TS28 the touch panel too. */
#define TENGSEN_I2C_BUS 0

/* Its pins and controller; the first call does it, later ones nothing.
 * Thread context. */
void tengsen_i2c_init(void);

#endif /* I2C_TENGSEN_H */
