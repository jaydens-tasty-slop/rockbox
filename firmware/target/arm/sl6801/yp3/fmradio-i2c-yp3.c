/* SPDX-License-Identifier: GPL-2.0-or-later */
/* I2C to the RDA58xx FM tuner controller 0
 * at 0x40089000, SCL/SDA on GPIO1.13/1.11, 12 MHz reference from clock 0x1c
 * on GPIO3.11. Every poll is bounded. The registers: i2c-regs-yp3.h.
 * On the YP3-T28M the touch chip shares the bus (F-0244): the set-up here
 * is the bus's, before either is used, and each transfer holds the bus
 * lock (i2c-yp3.h).
 */
#include "config.h"
#include "system.h"
#include "fmradio_i2c.h"
#include "gpio-yp3.h"
#include "i2c-regs-yp3.h"
#include "power.h"
#include "mmio-sl6801.h"
#ifdef YP3_VARIANT_T28M
#include "kernel.h"
#include "i2c-yp3.h"
#include "touch-yp3.h"
#endif

#define I2C(o)      REG(I2C0_BASE + (o))
/* Controller reset writes this to the status register: bit 15 clears a stale NACK; bit 14's role is unknown. */
#define STATUS_RESET_CLEAR 0xc000u
/* Bus clock = 24 MHz >> (n + 1); n = 8 gives 46.9 kHz. */
#define CTRL_DIV_MASK 0xfu
/* 24 MHz / 2^(n+1): 8 is ~47 kHz; 6 (~190 kHz, the tuner takes
 * 400) cut the RDS poll from 6.4% to 2.5% CPU */
#define CTRL_DIV_190KHZ 6u
#ifdef YP3_VARIANT_T28M
/* The T28M: its touch chip answers at this too (500 reads and 2 minutes
 * beside a playing track without an error, also at divider 5; stock firmware
 * runs the bus at 8), and the button tick can read a report. The wait after
 * the set-up is stock's 50 ms (F-0244). */
#define T28M_I2C_DIV    6
#define CTRL_DIV        CTRL_DIV_190KHZ
#define SETUP_DELAY_US  50000u
#else
#define CTRL_DIV        CTRL_DIV_190KHZ
/* Delay between the I2C setup and the reference clock: 100 ms (purpose not
 * established). */
#define SETUP_DELAY_US 100000u
#endif
#define POLLS       100000u       /* bound on every busy poll */
#define REFCLK_SOURCE 2u        /* 12 MHz: CLK_SEL_1C in sl6801.h */

#ifdef YP3_VARIANT_T28M
/* A command's bound in time: a byte takes ~190 us at ~47 kHz */
#define CMD_TIMEOUT_US 10000u

/* The T28M polls its touch chip on this bus (touch-yp3.c): a thread with
 * interrupts on yields while a command runs, so the ~2 ms of a report
 * goes to the other threads (the bus lock keeps the transfer whole). The
 * bound is checked before the last look at the busy bits: a long yield
 * past it still sees a finished command. */
static bool i2c_wait(uint32_t busy)
{
    const bool may_yield = irq_enabled() && is_thread_context();
    const uint32_t start = sl6801_us();
    while (1) {
        const bool late = sl6801_us() - start > CMD_TIMEOUT_US;
        if (!(I2C(I2C_CMD) & busy))
            return true;
        if (late)
            return false;
        if (may_yield)
            yield();
    }
}
#endif

/* GO, START and STOP self-clear when done; READ and NACK stay set. */
static bool i2c_cmd(uint32_t cmd)
{
    uint32_t busy = CMD_GO | (cmd & (CMD_START | CMD_STOP));
    I2C(I2C_CMD) = CMD_GO | cmd;
#ifdef YP3_VARIANT_T28M
    return i2c_wait(busy);
#else
    for (unsigned i = 0; i < POLLS; i++)
        if (!(I2C(I2C_CMD) & busy))
            return true;
    return false;
#endif
}

/* Address phase; on NACK clear the flag and send STOP. */
static bool i2c_start(unsigned char address)
{
    I2C(I2C_TX) = address;
    if (!i2c_cmd(CMD_START))
        return false;
    if (I2C(I2C_STATUS) & STATUS_NACK) {
        I2C(I2C_STATUS) = STATUS_NACK;
        i2c_cmd(CMD_STOP);
        return false;
    }
    return true;
}

/* False if init found the controller's clock gate dead: no bus access. */
static bool i2c_ready;

#ifdef YP3_VARIANT_T28M
/* The transfers; the T28M's fmradio_i2c_*() (below) hold the bus lock
 * around them */
static int i2c_write(unsigned char address, const unsigned char *buf,
                     int count)
#else
int fmradio_i2c_write(unsigned char address, const unsigned char *buf,
                      int count)
#endif
{
    if (!i2c_ready || !i2c_start(address & ~1))
        return -1;
    for (int i = 0; i < count; i++) {
        I2C(I2C_TX) = buf[i];
        if (!i2c_cmd(i == count - 1 ? CMD_STOP : 0))
            return -1;
        if (I2C(I2C_STATUS) & STATUS_NACK) {
            I2C(I2C_STATUS) = STATUS_NACK;
            i2c_cmd(CMD_STOP);
            return -1;
        }
    }
    return 0;
}

#ifdef YP3_VARIANT_T28M
static int i2c_read(unsigned char address, unsigned char *buf, int count)
#else
int fmradio_i2c_read(unsigned char address, unsigned char *buf, int count)
#endif
{
    if (!i2c_ready || !i2c_start(address | 1))
        return -1;
    for (int i = 0; i < count; i++) {
        uint32_t cmd = i == count - 1 ? CMD_READ | CMD_NACK | CMD_STOP
                                      : CMD_READ;
        if (!i2c_cmd(cmd))
            return -1;
        buf[i] = I2C(I2C_RX);
    }
    return 0;
}

#ifdef YP3_VARIANT_T28M
static struct mutex i2c_mtx;
static volatile uint8_t bus_users;  /* threads that hold the lock or wait for it */

/* The touch chip's report, one command at a time: START and the address,
 * the register pointer and STOP, START and the address to read, then the
 * bytes. Whoever comes by takes the next step once the controller is done
 * with the last: the thread that asked for it, one that wants the bus, or
 * the button tick, which so also ends a report whose thread waits for the
 * CPU. */
#define STEP_ADDR   1u      /* commands given */
#define STEP_REG    2u
#define STEP_READ   3u
#define STEP_LAST   (STEP_READ + TOUCH_REPORT_LEN)
#define STEP_ABORT  (STEP_LAST + 1)     /* the STOP after a NACK */

/* The tick waits for no command that would end later than this, which keeps
 * it at 0.6 ms with the report's end; a command's time: nine bits, and the
 * code around it from flash. A report takes the tick one or two turns at
 * divider 6, five at 8. */
#define TICK_US     500u
#define STEP_US     ((9u << (T28M_I2C_DIV + 1)) / 24 + 50)

/* One struct: each address the code needs is a slow fetch from flash */
static struct {
    uint32_t cmd_us;            /* the last command's start */
    uint32_t read_us;           /* the read's: the touch is from then */
    volatile uint8_t step;      /* 0: none under way */
    uint8_t buf[TOUCH_REPORT_LEN];
} report;

static void report_end(bool ok)
{
    report.step = 0;
    yp3_touch_report(ok ? report.buf : NULL, report.read_us);
}

/* Takes the next step, with interrupts off or from the tick; false while
 * the controller is busy with the last */
static bool report_next(void)
{
    const unsigned step = report.step;
    uint32_t cmd = CMD_READ;
    if (step && (I2C(I2C_CMD) & (CMD_GO | CMD_START | CMD_STOP))) {
        if (sl6801_us() - report.cmd_us <= CMD_TIMEOUT_US)
            return false;
        report_end(false);
        return true;
    }
    report.step = step + 1;
    if (step == STEP_ABORT) {
        report_end(false);
        return true;
    }
    if (step > STEP_READ) {
        report.buf[step - STEP_READ - 1] = I2C(I2C_RX);
        if (step == STEP_LAST) {
            report_end(true);
            return true;
        }
    } else if (step && (I2C(I2C_STATUS) & STATUS_NACK)) {
        I2C(I2C_STATUS) = STATUS_NACK;
        report.step = STEP_ABORT;
        cmd = CMD_STOP;
    } else if (step == STEP_ADDR) {
        I2C(I2C_TX) = TOUCH_REPORT;
        cmd = CMD_STOP;
    } else if (step != STEP_READ) {
        I2C(I2C_TX) = step ? TOUCH_ADDR | 1 : TOUCH_ADDR;
        cmd = CMD_START;
    }
    if (step == STEP_LAST - 1)
        cmd = CMD_READ | CMD_NACK | CMD_STOP;
    report.cmd_us = sl6801_us();
    if (step == STEP_REG)
        report.read_us = report.cmd_us;
    I2C(I2C_CMD) = CMD_GO | cmd;
    return true;
}

/* A thread's: to the end of the report under way, if there is one */
static void report_finish(void)
{
    while (report.step) {
        int oldlevel = disable_irq_save();
        const bool stepped = !report.step || report_next();
        restore_irq(oldlevel);
        if (!stepped)
            yield();
    }
}

void yp3_i2c_lock(void)
{
    bus_users++;            /* from here the tick starts no report */
    mutex_lock(&i2c_mtx);
    report_finish();        /* one it started */
}

void yp3_i2c_unlock(void)
{
    bus_users--;
    mutex_unlock(&i2c_mtx);
}

void yp3_i2c_touch_read(void)
{
    yp3_i2c_lock();
    int oldlevel = disable_irq_save();
    if (i2c_ready)
        report_next();
    restore_irq(oldlevel);
    yp3_i2c_unlock();       /* first: the tick may read the next meanwhile */
    report_finish();
}

bool yp3_i2c_touch_tick(bool due)
{
    const uint32_t start = sl6801_us();
    bool started = false;
    while (1) {
        if (!report.step) {
            if (!due || started || bus_users || !i2c_ready)
                return started;
            report_next();
            started = true;
        }
        if (!report_next() && sl6801_us() - start + STEP_US > TICK_US)
            return started;
    }
}

int fmradio_i2c_write(unsigned char address, const unsigned char *buf,
                      int count)
{
    yp3_i2c_lock();
    int r = i2c_write(address, buf, count);
    yp3_i2c_unlock();
    return r;
}

int fmradio_i2c_read(unsigned char address, unsigned char *buf, int count)
{
    yp3_i2c_lock();
    int r = i2c_read(address, buf, count);
    yp3_i2c_unlock();
    return r;
}
#endif

void fmradio_i2c_init(void)
{
#ifdef YP3_VARIANT_T28M
    mutex_init(&i2c_mtx);
#endif
    /* Clock gate 0x50 (request + ack), then clock 0x3a. */
    i2c_ready = sl6801_clock_gate_enable(CLK_GATE_ID_I2C0);
    if (!i2c_ready)
        return;
    REG(CLK_SEL_3A) |= CLK_SEL_ENABLE;
    yp3_pin_config(PIN_OWNER_TUNER, PIN_TUNER_SCL);
    yp3_pin_config(PIN_OWNER_TUNER, PIN_TUNER_SDA);
    I2C(I2C_CTRL) |= CTRL_RESET;
    for (unsigned i = 0; i < POLLS && (I2C(I2C_CTRL) & CTRL_RESET); i++)
        ;
    I2C(I2C_STATUS) = STATUS_RESET_CLEAR;
    I2C(I2C_CTRL) = (I2C(I2C_CTRL) & ~CTRL_DIV_MASK) | CTRL_DIV;
    sl6801_udelay(SETUP_DELAY_US);
    /* 12 MHz tuner reference: clock 0x1c, enable, out on
     * GPIO3.11; the tuner runs in 12 MHz mode (RDA5802_POWERCFG_INIT). */
    yp3_pin_config(PIN_OWNER_TUNER, PIN_TUNER_REFCLK);
    REG(CLK_SEL_1C) = (REG(CLK_SEL_1C) & ~CLK_SEL_1C_SOURCE_MASK) |
                      CLK_SEL_1C_SOURCE(REFCLK_SOURCE);
    tuner_power(true);
}

/* The reference clock runs only while the radio is in use. */
bool tuner_power(bool status)
{
    bool old = tuner_powered();
    if (status)
        REG(CLK_SEL_1C) |= CLK_SEL_ENABLE;
    else
        REG(CLK_SEL_1C) &= ~CLK_SEL_ENABLE;
    return old;
}

bool tuner_powered(void)
{
    return REG(CLK_SEL_1C) & CLK_SEL_ENABLE;
}
