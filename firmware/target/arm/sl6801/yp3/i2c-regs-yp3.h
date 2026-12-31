/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The I2C controllers, the same block on both chips (Y4-F-0137): I2C0_BASE,
 * on the SL6806 I2C1_BASE too.
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#ifndef I2C_REGS_YP3_H
#define I2C_REGS_YP3_H

/* Offsets */
#define I2C_CTRL        0x00u   /* bit 31 reset; bits 3:0 the rate n: 24 MHz /
                                 * 2^(n + 1) */
#define I2C_CMD         0x04u
#define I2C_TX          0x08u
#define I2C_RX          0x0cu
#define I2C_STATUS      0x10u

#define CTRL_RESET      0x80000000u     /* set to reset; 1 until done */
#define CMD_GO          0x80000000u     /* reads 1 until the command ends */
#define CMD_START       0x01u           /* with the address byte */
#define CMD_READ        0x02u
#define CMD_NACK        0x04u
#define CMD_STOP        0x08u
#define STATUS_NACK     0x8000u         /* write it back to clear */

#endif
