/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The Tengsen players' FM tuner: an RDA5807 (drivers/tuner/rda5802.c; the
 * TS17's chip ID 0x5808) on the board's I2C bus (i2c-tengsen.h), the same
 * on both (L-F-0040). Its 24 MHz reference comes from the SoC (LARK_CLKOUT)
 * and runs only while the radio is in use. Its audio comes back through
 * the ADC (capture-lark.c, audio-tengsen.c).
 */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "power.h"
#include "fmradio_i2c.h"
#include "i2c-lark.h"
#include "i2c-tengsen.h"
#include "devlog.h"

void fmradio_i2c_init(void)
{
    tengsen_i2c_init();
}

/* ADDRESS is the 8-bit form */
int fmradio_i2c_write(unsigned char address, const unsigned char *buf, int count)
{
    return lark_i2c_write(TENGSEN_I2C_BUS, address >> 1, buf, count);
}

int fmradio_i2c_read(unsigned char address, unsigned char *buf, int count)
{
    int rc = lark_i2c_read(TENGSEN_I2C_BUS, address >> 1, buf, count);
    if (rc < 0)     /* else unseen: rda5802.c ignores it */
        dev_log("fm: i2c read of %d failed (%d) at tick %ld", count, rc, current_tick);
    return rc;
}

bool tuner_power(bool status)
{
    bool old = tuner_powered();
    LARK_CLKOUT = (LARK_CLKOUT & ~LARK_CLKOUT_MASK) |
                  (status ? LARK_CLKOUT_24MHZ : 0);
    return old;
}

bool tuner_powered(void)
{
    return (LARK_CLKOUT & LARK_CLKOUT_MASK) != 0;
}
