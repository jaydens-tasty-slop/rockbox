/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "config.h"
#include "system.h"
#include "gpio-lark.h"
#include "i2c-lark.h"
#include "i2c-tengsen.h"

#define BUS_HZ          100000
#define PIN_MODE_I2C    0x3808      /* function 8, pad 0x38: L-F-0032, L-F-0040 */

void tengsen_i2c_init(void)
{
    static bool done;
    if (done)
        return;
    done = true;
    lark_pin_mode(LARK_PAD_I2C, PIN_I2C_0, PIN_MODE_I2C);
    lark_pin_mode(LARK_PAD_I2C, PIN_I2C_1, PIN_MODE_I2C);
    lark_i2c_init(TENGSEN_I2C_BUS, BUS_HZ);
}
