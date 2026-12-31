/* SPDX-License-Identifier: GPL-2.0-or-later */
/* M7 touch keys: a capacitive key chip at 7-bit address 0x2c on I2C bus 0
 * (Y4-F-0108), its transfers as Y4-F-0137 gives them. The open and the
 * chip's register list run once at init; the poll (write 0x31 with a stop,
 * then read two bytes in a new transfer) runs from the button tick, one
 * bus command per tick, never waiting there. The second byte read is a
 * bitmap of the chip's channels; exactly one bit set is a key.
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "button-target.h"
#include "sl6801.h"
#include "mmio-sl6801.h"
#include "dev-yp3.h"
#include "board-sl6806.h"
#include "i2c-sl6806.h"

#define I2C(off)        REG(I2C0_BASE + (off))

#define CHIP_WRITE      0x58u   /* 0x2c << 1 */
#define CHIP_READ       0x59u
#define CHIP_KEYS_REG   0x31u

#define I2C_PIN_CFG     0x118u  /* Y4-F-0108 */

#define POLLS           100000u /* bound on each wait at init */
#define CMD_TICKS       3       /* a tick command's bound before the poll restarts */

static bool keys_ready;

/* The poll's steps, one bus command each; each waits for the bits its
 * command clears when done (Y4-F-0137) */
enum step {
    W_ADDR, W_REG, R_ADDR, R_BYTE1, R_BYTE2, STOP_AFTER_NACK, NSTEPS,
};
static const uint32_t step_cmd[NSTEPS] = {
    [W_ADDR] = CMD_GO | CMD_START,
    [W_REG] = CMD_GO | CMD_STOP,
    [R_ADDR] = CMD_GO | CMD_START,
    [R_BYTE1] = CMD_GO | CMD_READ,
    [R_BYTE2] = CMD_GO | CMD_READ | CMD_NACK | CMD_STOP,
    [STOP_AFTER_NACK] = CMD_GO | CMD_STOP,
};
static const uint8_t step_tx[NSTEPS] = {
    [W_ADDR] = CHIP_WRITE, [W_REG] = CHIP_KEYS_REG, [R_ADDR] = CHIP_READ,
    [STOP_AFTER_NACK] = CHIP_WRITE,
};

static uint32_t busy_bits(uint32_t cmd)
{
    return CMD_GO | (cmd & (CMD_START | CMD_STOP));
}

static void issue(uint32_t cmd, uint8_t tx, bool send)
{
    if (send)
        I2C(I2C_TX) = tx;
    I2C(I2C_CMD) = cmd;
}

static bool nack_seen(void)
{
    if (!(I2C(I2C_STATUS) & STATUS_NACK))
        return false;
    I2C(I2C_STATUS) = STATUS_NACK;
    return true;
}

/* ---- init: blocking transfers ---- */

static bool wait_cmd(uint32_t cmd)
{
    for (uint32_t i = 0; i < POLLS; ++i)
        if (!(I2C(I2C_CMD) & busy_bits(cmd)))
            return true;
    return false;
}

/* The 3-byte register write (Y4-F-0137): an address NACK sends a stop; a
 * data NACK ends it with none */
static bool chip_write(uint8_t reg, uint8_t d1, uint8_t d2)
{
    issue(CMD_GO | CMD_START, CHIP_WRITE, true);
    if (!wait_cmd(CMD_GO | CMD_START))
        return false;
    if (nack_seen()) {
        issue(CMD_GO | CMD_STOP, CHIP_WRITE, true);
        wait_cmd(CMD_GO | CMD_STOP);
        return false;
    }
    const uint8_t b[3] = { reg, d1, d2 };
    for (int i = 0; i < 3; ++i) {
        uint32_t cmd = CMD_GO | (i == 2 ? CMD_STOP : 0);
        issue(cmd, b[i], true);
        if (!wait_cmd(cmd) || nack_seen())
            return false;
    }
    return true;
}

/* The chip's register list (Y4-F-0108), its order */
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

/* The bus open (Y4-F-0137): reset, status, rate */
static bool bus_open(void)
{
    I2C(I2C_CTRL) |= 0x80000000u;
    bool reset = false;
    for (uint32_t i = 0; i < POLLS && !reset; ++i)
        reset = !(I2C(I2C_CTRL) & 0x80000000u);
    I2C(I2C_STATUS) = 0xc000u;
    I2C(I2C_CTRL) = (I2C(I2C_CTRL) & ~0xfu) | RATE_94KHZ;
    return reset;
}

/* A restart that cut the poll in a read can leave the chip driving the
 * bus (seen on the M7: the first write after such a restart failed). The
 * I2C bus clear: a read with NACK and stop clocks it out of its byte. */
static void bus_clear(void)
{
    const uint32_t cmd = CMD_GO | CMD_READ | CMD_NACK | CMD_STOP;
    issue(cmd, 0, false);
    wait_cmd(cmd);
    (void)I2C(I2C_RX);
    I2C(I2C_STATUS) = 0xc000u;
}

#define BUS_CLEARS 2    /* our bound */

void m7_touchkeys_init(void)
{
    if (!sl6801_clock_gate_enable(CLK_GATE_ID_I2C0))
        return;
    ((void (*)(uint32_t))ROM_CLOCK_ON)(CLOCK_I2C0);
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(
        PIN_DESC(PAD_TOUCHKEYS_0, I2C_PIN_CFG));
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(
        PIN_DESC(PAD_TOUCHKEYS_1, I2C_PIN_CFG));
    bool reset = bus_open();
    sleep(HZ / 20);                     /* 50 ms */
    bool ok = reset && chip_write(0x01, 0x80, 0x00);
    int clears = 0;
    while (reset && !ok && clears < BUS_CLEARS) {
        ++clears;
        reset = bus_open();
        bus_clear();
        ok = reset && chip_write(0x01, 0x80, 0x00);
    }
    sleep(HZ / 10);                     /* 100 ms */
    unsigned n = 0;
    for (; ok && n < sizeof chip_init / sizeof chip_init[0]; ++n)
        ok = chip_write(chip_init[n][0], chip_init[n][1], chip_init[n][2]);
    dev_log("touch keys: %s (reset %d, bus clears %d, %u writes)",
            ok ? "open" : "FAILED", reset, clears, n);
    keys_ready = ok;
}

/* ---- the poll, from the button tick ---- */

/* The chip's channels (Y4-F-0108): bit 0 F, 1 left, 2 E, 3 G, 4 right,
 * 5 A, 6 B. A and B as the YP4's (board-yp4.c); E, F and G as the key
 * session named them (12/18): E up, G centre, F down. */
static const uint16_t channel_buttons[8] = {
    [0] = BUTTON_DOWN, [1] = BUTTON_LEFT, [2] = BUTTON_UP,
    [3] = BUTTON_SELECT, [4] = BUTTON_RIGHT, [5] = BUTTON_MENU,
    [6] = BUTTON_BACK,
};

#ifdef YP3_DEV
static uint8_t raw_map;                 /* the last bitmap read */
uint8_t m7_touchkeys_raw(void)
{
    return raw_map;
}
#endif

static enum step step = W_ADDR;
static bool step_issued;
static uint8_t step_ticks;
static uint32_t buttons;

static void restart(void)
{
    step = W_ADDR;
    step_issued = false;
}

static void issue_step(void)
{
    issue(step_cmd[step], step_tx[step],
          step == W_ADDR || step == W_REG || step == R_ADDR ||
          step == STOP_AFTER_NACK);
    step_issued = true;
    step_ticks = 0;
}

uint32_t m7_touchkeys_read(void)
{
    if (!keys_ready)
        return 0;
    if (!step_issued) {
        issue_step();
        return buttons;
    }
    if (I2C(I2C_CMD) & busy_bits(step_cmd[step])) {
        if (++step_ticks > CMD_TICKS) {
            buttons = 0;                /* no key held by a dead bus */
            restart();                  /* stuck: start the poll over */
        }
        return buttons;
    }
    step_issued = false;
    switch (step) {
    case W_ADDR:
    case R_ADDR:
        step = nack_seen() ? STOP_AFTER_NACK : (enum step)(step + 1);
        break;
    case W_REG:
        if (nack_seen()) {              /* no read; no key */
            buttons = 0;
            step = W_ADDR;
        } else {
            step = R_ADDR;
        }
        break;
    case R_BYTE1:
        (void)I2C(I2C_RX);              /* not used (Y4-F-0108) */
        step = R_BYTE2;
        break;
    case R_BYTE2: {
        /* bit 7 is no channel: alone or with another, no key */
        uint8_t map = I2C(I2C_RX);
#ifdef YP3_DEV
        raw_map = map;
#endif
        buttons = (map && !(map & (map - 1))) ?
                  channel_buttons[__builtin_ctz(map)] : 0;
        step = W_ADDR;
        break;
    }
    default:                            /* STOP_AFTER_NACK */
        buttons = 0;
        step = W_ADDR;
        break;
    }
    /* a command takes ~0.1 ms: one a tick reads the keys every 50 ms */
    issue_step();
    return buttons;
}
