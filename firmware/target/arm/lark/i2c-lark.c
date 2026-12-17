/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * Lark I2C masters (registers in lark.h): plain transfers, polled. The
 * controller sends the address byte from the TX FIFO, then DATCNT data
 * bytes, which the CPU keeps the FIFOs supplied with.
 */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "gpio-lark.h"
#include "i2c-lark.h"

#define BUSES       2
#define CLOCK_HZ    LARK_CLK32M_HZ
#define MAX_BYTES   255
#define TIMEOUT     (HZ / 20 + 1)   /* 255 bytes at 100 kHz take 23 ms */

#define I2C(bus, reg) LARK_REG(LARK_I2C_BASE(bus) + LARK_I2C_##reg)

static struct mutex bus_mtx[BUSES];
static long quiet_until[BUSES];

void lark_i2c_init(int bus, unsigned long hz)
{
    mutex_init(&bus_mtx[bus]);
    lark_module_start(LARK_MODULE_I2C(bus));
    I2C(bus, CLKDIV) = (CLOCK_HZ + 16 * hz - 1) / (16 * hz);
}

static int transfer(int bus, int addr, bool read, uint8_t *buf, int len)
{
    if (len < 1 || len > MAX_BYTES)
        return -1;

    mutex_lock(&bus_mtx[bus]);
    const long quiet = quiet_until[bus] - current_tick;
    if (quiet > 0)
        sleep(quiet);
    I2C(bus, CTL) = 0;
    I2C(bus, STAT) = LARK_I2C_STAT_CLEAR;
    I2C(bus, FIFOCTL) = LARK_I2C_FIFOCTL_RESET;
    while (I2C(bus, FIFOCTL) & LARK_I2C_FIFOCTL_RESET)
        ;
    I2C(bus, CTL) = LARK_I2C_CTL_MASTER;
    I2C(bus, DATCNT) = len;
    I2C(bus, TX) = addr << 1 | read;

    int sent = 0, got = 0, rc = 0;
    if (!read)
        while (sent < len && !(I2C(bus, FIFOSTAT) & LARK_I2C_FS_TX_FULL))
            I2C(bus, TX) = buf[sent++];
    I2C(bus, FIFOCTL) = 0;
    I2C(bus, CMD) = LARK_I2C_CMD_XFER;

    const uint32_t done = LARK_I2C_FS_DONE | (read ? 0 : LARK_I2C_FS_TX_DONE);
    long end = current_tick + TIMEOUT;
    for (;;) {
        uint32_t fs = I2C(bus, FIFOSTAT);
        if (fs & LARK_I2C_FS_NACK) {
            rc = -2;
            break;
        }
        if (I2C(bus, STAT) & LARK_I2C_STAT_BUSERR) {
            rc = -3;
            break;
        }
        if (read) {
            if (!(fs & LARK_I2C_FS_RX_EMPTY) && got < len) {
                buf[got++] = I2C(bus, RX);
                continue;
            }
        } else if (sent < len && !(fs & LARK_I2C_FS_TX_FULL)) {
            I2C(bus, TX) = buf[sent++];
            continue;
        }
        if ((fs & done) == done && (!read || got == len))
            break;
        if (TIME_AFTER(current_tick, end)) {
            rc = -4;
            break;
        }
    }
    I2C(bus, CTL) = 0;
    mutex_unlock(&bus_mtx[bus]);
    return rc;
}

void lark_i2c_quiet(int bus, long ticks)
{
    mutex_lock(&bus_mtx[bus]);
    quiet_until[bus] = current_tick + ticks;
    mutex_unlock(&bus_mtx[bus]);
}

int lark_i2c_write(int bus, int addr, const uint8_t *buf, int len)
{
    return transfer(bus, addr, false, (uint8_t *)buf, len);
}

int lark_i2c_read(int bus, int addr, uint8_t *buf, int len)
{
    return transfer(bus, addr, true, buf, len);
}
