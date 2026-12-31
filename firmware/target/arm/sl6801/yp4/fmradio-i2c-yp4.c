/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The FM tuner's board part, an RDA5807 kind at 7-bit address 0x10 on the
 * board's I2C bus (board-sl6806.h), driven by drivers/tuner/rda5802.c: the
 * order of its open and close is Y4-F-0229's. Its supply, PMU output 6, is on
 * only while the radio is, so the registers are written anew at each open
 * (RDA5802_SUPPLY_SWITCHED). On the D30 the camera has the same bus and
 * supply, at another voltage: never both at once. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "power.h"
#include "fmradio_i2c.h"
#include "sl6801.h"
#include "mmio-sl6801.h"
#include "board-sl6806.h"
#include "i2c-sl6806.h"
#include "pmu-setup-yp4.h"
#include "devlog.h"

/* The reference clock, out on PAD_TUNER_REFCLK; 12 MHz, the tuner told so
 * (CLK_MODE 1 in RDA5802_POWERCFG_INIT) */
#define REFCLK_CFG      0x2b0u
#define REFCLK_WORD     0x111u
#define CLOCK_REFCLK    0x1cu
#define PIN_RELEASED    0x780u

#define BUS             (sl6806_board.tuner_bus)
#define CALL(rom, x)    (((void (*)(uint32_t))(rom))(x))

static bool powered;

/* The bus opens with the supply, in tuner_power() */
void fmradio_i2c_init(void)
{
}

static bool tuner_open(void)
{
    const struct sl6806_board *b = &sl6806_board;
    if (!yp4_pmu_output6(true)) {
        dev_log("tuner: PMU output 6 not set");
        return false;
    }
    if (!sl6801_clock_gate_enable(b->tuner_block))
        return false;
    CALL(ROM_CLOCK_ON, b->tuner_clock);
    for (int i = 0; i < 2; i++)
        CALL(ROM_PIN_CONFIG, PIN_DESC(b->tuner_pins[i], b->tuner_pin_cfg));
    bool ok = sl6806_i2c_open(BUS, RATE_94KHZ);
    CALL(ROM_PIN_CONFIG, PIN_DESC(PAD_TUNER_REFCLK, REFCLK_CFG));
    REG(CLK_SEL_1C) = REFCLK_WORD;
    CALL(ROM_CLOCK_ON, CLOCK_REFCLK);
    sleep(HZ / 20 + 1);                 /* 50 ms */
    return ok;
}

static void tuner_close(void)
{
    const struct sl6806_board *b = &sl6806_board;
    static bool opened_before;
    CALL(ROM_CLOCK_OFF, b->tuner_clock);
    sl6801_clock_gate_disable(b->tuner_block);
    for (int i = 0; i < 2; i++)
        CALL(ROM_PIN_CONFIG, PIN_DESC(b->tuner_pins[i], PIN_RELEASED));
    CALL(ROM_PIN_CONFIG, PIN_DESC(PAD_TUNER_REFCLK, PIN_RELEASED));
    /* The first close ends the look for a tuner at start-up: the supply stays
     * as the start-up has it (Y4-F-0102, Y4-F-0110) */
    if ((opened_before || b->out6_off) && !yp4_pmu_output6(false))
        dev_log("tuner: PMU output 6 not off");
    opened_before = true;
    REG(CLK_SEL_1C) &= ~1u;
}

bool tuner_power(bool status)
{
    bool old = powered;
    if (status && !old) {
        powered = tuner_open();
        if (!powered)
            tuner_close();
    } else if (!status && old) {
        powered = false;                /* first: the RDS thread looks */
        tuner_close();
    }
    return old;
}

bool tuner_powered(void)
{
    return powered;
}

int fmradio_i2c_write(unsigned char address, const unsigned char *buf,
                      int count)
{
    if (!powered || !sl6806_i2c_start(BUS, address & ~1u))
        return -1;
    for (int i = 0; i < count; i++)
        if (!sl6806_i2c_command(BUS, i == count - 1 ? CMD_STOP : 0, buf[i]))
            return -1;
    return 0;
}

int fmradio_i2c_read(unsigned char address, unsigned char *buf, int count)
{
    if (powered && sl6806_i2c_start(BUS, address | 1u) &&
        sl6806_i2c_receive(BUS, buf, count))
        return 0;
    memset(buf, 0, count);      /* rda5802.c looks for its ID there */
    return -1;
}
