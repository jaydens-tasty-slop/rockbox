/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Jayden Milne */
/* Touch keys of the YP3-B27: a capacitive key chip at 7-bit address 0x2c on
 * the tuner's I2C bus (F-0334). The register list is written once at
 * the start. The poll (write 0x31, then read two bytes in a new transfer) runs
 * from the button tick, one bus command per tick, and never waits there. The
 * second byte read has a bit for each key; exactly one bit set is a key.
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "button-target.h"
#include "mmio-sl6801.h"
#include "dev-yp3.h"
#include "fmradio_i2c.h"
#include "i2c-yp3.h"
#include "touchkeys-yp3.h"

#define KEYS_REG        0x31u

static bool keys_ready;
static uint8_t map;                 /* the last keys read, 0 if that failed */

/* ---- the start ---- */

/* The chip's register list, in stock firmware's order (F-0334) */
static const uint8_t chip_init[][3] = {
    { 0x01, 0x00, 0x80 }, { 0x02, 0x10, 0x00 }, { 0x03, 0x00, 0x7f },
    { 0x07, 0x00, 0x08 }, { 0x08, 0x00, 0x08 }, { 0x09, 0x00, 0x08 },
    { 0x0a, 0x00, 0x08 }, { 0x0b, 0x00, 0x08 }, { 0x0c, 0x00, 0x08 },
    { 0x0d, 0x00, 0x08 }, { 0x0e, 0x00, 0x08 },
    { 0x13, 0x00, 0x08 }, { 0x14, 0x00, 0x08 }, { 0x15, 0x00, 0x08 },
    { 0x16, 0x00, 0x08 }, { 0x17, 0x00, 0x08 }, { 0x18, 0x00, 0x08 },
    { 0x19, 0x00, 0x08 }, { 0x1a, 0x00, 0x08 },
    { 0x21, 0x00, 0xff }, { 0x20, 0x00, 0x00 }, { 0x27, 0x03, 0x01 },
    { 0x28, 0x00, 0x0c }, { 0x31, 0x00, 0x0c },
};
static const uint8_t chip_reset[3] = { 0x01, 0x80, 0x00 };  /* a guess */

static bool chip_write(const uint8_t *reg)
{
    return fmradio_i2c_write(TOUCHKEYS_ADDRESS, reg, 3) == 0;
}

#define TRIES 5     /* our bound */

void touchkeys_init(void)
{
    bool ok = false;
    for (unsigned i = 0; i < TRIES && !ok; i++) {
        uint8_t byte;
        if (!yp3_i2c_open_keys())
            continue;
        /* A restart that cut a poll short can leave the chip driving the bus:
         * a read clocks it out of its byte */
        if (i)
            fmradio_i2c_read(TOUCHKEYS_ADDRESS, &byte, 1);
        sleep(HZ / 20);                     /* 50 ms */
        ok = chip_write(chip_reset);
    }
    sleep(HZ / 10);                         /* 100 ms */
    for (unsigned n = 0; ok && n < ARRAYLEN(chip_init); n++)
        ok = chip_write(chip_init[n]);
    dev_log("touch keys: %s", ok ? "open" : "FAILED");
    keys_ready = ok;
}

/* ---- the poll, from the button tick ---- */

/* Menu and Back are a game controller's buttons, which every screen and plugin
 * knows (keymap-pad.c): Home and B. All seven were pressed on another player
 * with this chip (F-0360), none on a YP3-B27 yet. */
static const uint32_t key_buttons[8] = {
    [0] = BUTTON_DOWN, [1] = BUTTON_LEFT, [2] = BUTTON_UP,
    [3] = BUTTON_SELECT, [4] = BUTTON_RIGHT, [5] = BUTTON_PAD_HOME,
    [6] = BUTTON_PAD_B,
};

static uint32_t touched(void)
{
    return map && !(map & (map - 1)) ? key_buttons[__builtin_ctz(map)] : 0;
}

/* The poll's steps, one bus command each */
enum step {
    W_ADDR, W_REG, R_ADDR, R_BYTE1, R_BYTE2, STOP_AFTER_NACK, NSTEPS,
};
static const uint8_t step_cmd[NSTEPS] = {
    [W_ADDR] = CMD_START, [W_REG] = CMD_STOP, [R_ADDR] = CMD_START,
    [R_BYTE1] = CMD_READ, [R_BYTE2] = CMD_READ | CMD_NACK | CMD_STOP,
    [STOP_AFTER_NACK] = CMD_STOP,
};
static const uint8_t step_tx[NSTEPS] = {
    [W_ADDR] = TOUCHKEYS_ADDRESS, [W_REG] = KEYS_REG,
    [R_ADDR] = TOUCHKEYS_ADDRESS | 1,
};

#define CMD_TICKS   3       /* a command's bound before the poll restarts */
#define POLL_US     5000u   /* our bound: a poll takes 0.5 ms */

static enum step step = W_ADDR;
static bool step_issued;
static uint8_t step_ticks;
static volatile bool bus_taken;

static void restart(void)
{
    map = 0;                            /* no key held by a dead bus */
    step = W_ADDR;
    step_issued = false;
}

static void issue_step(void)
{
    if (step_tx[step])
        I2C(I2C_TX) = step_tx[step];
    I2C(I2C_CMD) = CMD_GO | step_cmd[step];
    step_issued = true;
    step_ticks = 0;
}

/* GO, START and STOP clear themselves when done */
static bool step_busy(void)
{
    return I2C(I2C_CMD) &
           (CMD_GO | (step_cmd[step] & (CMD_START | CMD_STOP)));
}

static bool nack_seen(void)
{
    if (!(I2C(I2C_STATUS) & STATUS_NACK))
        return false;
    I2C(I2C_STATUS) = STATUS_NACK;
    return true;
}

/* The step issued is done: takes what it brought and goes on to the next,
 * W_ADDR after a poll's last */
static void end_step(void)
{
    step_issued = false;
    switch (step) {
    case W_ADDR:
    case R_ADDR:
        step = nack_seen() ? STOP_AFTER_NACK : (enum step)(step + 1);
        break;
    case W_REG:
        if (nack_seen())
            restart();
        else
            step = R_ADDR;
        break;
    case R_BYTE1:
        (void)I2C(I2C_RX);              /* not used */
        step = R_BYTE2;
        break;
    case R_BYTE2:
        map = I2C(I2C_RX);
        step = W_ADDR;
        break;
    default:                            /* STOP_AFTER_NACK */
        restart();
        break;
    }
}

void touchkeys_bus_take(void)
{
    const uint32_t start = sl6801_us();
    bus_taken = true;                   /* from here the tick leaves it */
    membarrier();                       /* the poll's state is read after it */
    while (step_issued) {
        if (!step_busy()) {
            end_step();
            if (step != W_ADDR)
                issue_step();
        } else if (sl6801_us() - start > POLL_US) {
            restart();
        }
    }
}

void touchkeys_bus_give(void)
{
    membarrier();
    bus_taken = false;
}

uint32_t touchkeys_read(void)
{
    if (!keys_ready || bus_taken)
        return touched();
    if (step_issued) {
        if (step_busy()) {
            if (++step_ticks > CMD_TICKS)
                restart();              /* stuck: start the poll over */
            return touched();
        }
        end_step();
    }
    /* a command takes ~0.1 ms: one a tick reads the keys every 50 ms */
    issue_step();
    return touched();
}
