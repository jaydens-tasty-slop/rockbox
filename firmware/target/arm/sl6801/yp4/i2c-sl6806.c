/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The SL6806's I2C controllers (Y4-F-0137), transfers that wait for each
 * byte. A transfer has no yield in it, so threads need no lock on a bus. */
#include "config.h"
#include "system.h"
#include "mmio-sl6801.h"
#include "i2c-sl6806.h"

#define I2C(off)        REG(base + (off))
#define RESET_POLLS     100000u
#define CMD_TIMEOUT_US  1000u           /* our bound; a byte takes ~50-100 us */

bool sl6806_i2c_open(uint32_t base, unsigned rate)
{
    I2C(I2C_CTRL) |= CTRL_RESET;
    bool reset = false;
    for (uint32_t i = 0; i < RESET_POLLS && !reset; ++i)
        reset = !(I2C(I2C_CTRL) & CTRL_RESET);
    I2C(I2C_STATUS) = 0xc000u;
    I2C(I2C_CTRL) = (I2C(I2C_CTRL) & ~0xfu) | rate;
    return reset;
}

bool sl6806_i2c_command(uint32_t base, uint32_t bits, uint8_t tx)
{
    const uint32_t busy = CMD_GO | (bits & (CMD_START | CMD_STOP));
    uint32_t t0 = sl6801_us();
    if (!(bits & CMD_READ))
        I2C(I2C_TX) = tx;
    I2C(I2C_CMD) = CMD_GO | bits;
    while (I2C(I2C_CMD) & busy)
        if (sl6801_us() - t0 > CMD_TIMEOUT_US)
            return false;
    if ((bits & CMD_READ) || !(I2C(I2C_STATUS) & STATUS_NACK))
        return true;
    I2C(I2C_STATUS) = STATUS_NACK;
    return false;
}

bool sl6806_i2c_start(uint32_t base, uint8_t address)
{
    if (sl6806_i2c_command(base, CMD_START, address))
        return true;
    /* only an address NACK gets a stop */
    sl6806_i2c_command(base, CMD_STOP, address & ~1u);
    return false;
}

bool sl6806_i2c_receive(uint32_t base, uint8_t *buf, int len)
{
    for (int i = 0; i < len; i++) {
        if (!sl6806_i2c_command(base, CMD_READ |
                                (i == len - 1 ? CMD_NACK | CMD_STOP : 0), 0))
            return false;
        buf[i] = I2C(I2C_RX);
    }
    return true;
}
