/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806: the PMU start-up set-up, order and values per Y4-F-0021
 * firmware steps, then Y4-F-0100's later set-up with Y4-F-0102's output 6).
 * The boot loader's normal boot writes no PMU register (Y4-F-0098), so
 * without this the outputs stay as reset leaves them. Run once from
 * system_init(), before any driver. Writes whose value the facts do not give
 * are left out (TODO(yp4) below). A failed bridge access or a poll that
 * times out ends the set-up there and is reported.
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#include <stdbool.h>
#include <stdint.h>

#include <string.h>
#include "config.h"
#include "system.h"
#include "mmio-sl6801.h"
#include "pmu-yp3.h"
#include "pmu-setup-yp4.h"
#include "board-sl6806.h"
#ifdef YP3_DEV
#include "devlog.h"
#endif

#define PMU_POLL_BUDGET   64u       /* bridge polls per access (capped) */
#define REG_POLLS         20000u    /* ours: bound per register poll ... */
#define REG_POLL_US       50u       /* ... of 50 us: 1 s */

#define SYSCTRL_40        0x40000040u

/* Output enable register and bits (Y4-F-0099) */
#define PMU_OUT_ENABLE    PMU_REG_RAILS   /* its bits are not the SL6801's */
#define OUT3_EN           (1u << 1)
#define OUT4_EN           (1u << 2)
#define OUT5_EN           (1u << 3)
#define OUT6_EN           (1u << 4)
#define PMU_OUT6_LEVEL    0x7a
#define OUT6_LEVEL_KEEP   0xe0
#define OUT6_3100MV       0x19

static bool failed;
static int failed_step;

static void fail(int step)
{
    if (!failed) {
        failed = true;
        failed_step = step;
    }
}

static uint8_t pmu_get(uint8_t idx, int step)
{
    uint8_t v = 0;
    if (!failed && !yp3_pmu_read(idx, PMU_POLL_BUDGET, &v))
        fail(step);
    return v;
}

static void pmu_put(uint8_t idx, uint8_t v, int step)
{
    if (!failed && !yp3_pmu_write(idx, v, PMU_POLL_BUDGET))
        fail(step);
}

/* PMU[idx] = (old & keep) | set */
static void pmu_rmw(uint8_t idx, uint8_t keep, uint8_t set, int step)
{
    uint8_t v = pmu_get(idx, step);
    pmu_put(idx, (v & keep) | set, step);
}

/* Wait for (REG(reg) & bit) == want; bounded */
static void wait_bit(uint32_t reg, uint32_t bit, bool want, int step)
{
    for (unsigned i = 0; !failed && i < REG_POLLS; i++) {
        if (!!(REG(reg) & bit) == want)
            return;
        sl6801_udelay(REG_POLL_US);
    }
    fail(step);
}

static void reg_rmw(uint32_t reg, uint32_t keep, uint32_t set)
{
    if (!failed)
        REG(reg) = (REG(reg) & keep) | set;
}

/* Y4-F-0021 step 9: the chip's core supply onto its other regulator */
static void core_supply_a(void)
{
    wait_bit(REGULATOR, REGULATOR_BUSY, false, 9);
    reg_rmw(REGULATOR, ~0u, REGULATOR_B19);
    wait_bit(REGULATOR, REGULATOR_B29, true, 9);
    wait_bit(REGULATOR, REGULATOR_BUSY, false, 9);
    reg_rmw(REGULATOR, ~REGULATOR_B16, 0);
    wait_bit(REGULATOR, REGULATOR_B25, false, 9);
    reg_rmw(PMU_PORT_A4, ~PORT_A4_BIT4, 0);
}

static void regulator_field(uint32_t mask, unsigned shift, uint32_t code,
                            int step)
{
    wait_bit(REGULATOR, REGULATOR_BUSY, false, step);
    reg_rmw(REGULATOR, ~mask, code << shift);
    sl6801_udelay(3000);    /* ROM 0xbc44(3), Y4-F-0100; unit taken as ms */
}

static void firmware_setup(void)        /* Y4-F-0021, firmware steps */
{
    /* 1 */
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_DESC(PAD_PMU_0, 0x100));
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_DESC(PAD_PMU_1, 0x108));
    /* 2 */
    REG(PMU_IF_CTRL) |= 1u << 31;
    wait_bit(PMU_IF_CTRL, 1u << 31, false, 2);
    /* 3 */
    REG(PMU_IF_CTRL) = 0x1b001;
    REG(PMU_IF_CFG) = 0x0d177e;
    pmu_rmw(0x21, 0xff, 0x01, 4);
    pmu_put(0x0a, 0x38, 5);
    pmu_put(0x07, 30, 6);               /* output 0 = 1200 mV */
    pmu_rmw(0x0f, 0xff, 0x3c, 7);
    pmu_rmw(0x79, 0xe0, 0, 8);          /* output 5's field 0 */
    core_supply_a();
    pmu_rmw(0x06, 0xc1, 0x04, 10);
    pmu_rmw(0x38, (uint8_t)~0x40, 0, 11);
    pmu_rmw(0x08, 0xf1, 0x04, 12);
    pmu_rmw(0x09, 0x1c, 0x20, 13);
    pmu_rmw(0x70, 0xc1, 0x04, 14);
    pmu_rmw(0x38, (uint8_t)~0x80, 0, 15);
    pmu_rmw(0x72, 0xf1, 0x04, 16);
    pmu_rmw(0x73, 0x1c, 0x20, 17);
    pmu_rmw(0x0a, (uint8_t)~0x04, 0, 18);
    pmu_rmw(0x0c, (uint8_t)~0x40, 0, 19);
    pmu_rmw(0x74, (uint8_t)~0x04, 0, 20);
    pmu_rmw(0x76, (uint8_t)~0x40, 0, 21);
}

/* Output 4 on (Y4-F-0099); code 0xa0 = 3300 mV */
static void output4_on_3300(void)
{
    pmu_rmw(0x1b, 0xff, 0x80, 106);
    pmu_rmw(0x03, 0x5d, 0xa0, 106);
    pmu_rmw(PMU_OUT_ENABLE, 0xff, OUT4_EN, 106);
    if (!failed)
        sl6801_udelay(2000);
    pmu_rmw(0x1b, (uint8_t)~0x80, 0, 106);
}

static void later_setup_1_3(void)       /* Y4-F-0100 steps 1-3 */
{
    /* 1 */
    pmu_rmw(0x03, 0xe7, 0x08, 101);
    /* 2: power-path writes with values */
    pmu_rmw(0x74, 0xff, 0x38, 102);
    pmu_rmw(0x01, (uint8_t)~0x40, 0, 102);
    pmu_put(0x10, 0x15, 102);
    /* TODO(yp4): step 2's PMU 0x17 and 0x00 (no values in the facts) */
    /* 3: chip regulator word: bits 4:0 = 1, bits 12:8 = 31 */
    regulator_field(0x1fu, 0, 1, 103);
    regulator_field(0x1fu, 8, 31, 103);
    /* TODO(yp4): 0x400f70a0 bits 19:16 = "a stored value" (not given) */
    reg_rmw(REGULATOR, ~0u, REGULATOR_B16);
    wait_bit(REGULATOR, REGULATOR_B25, true, 103);
    reg_rmw(REGULATOR, ~REGULATOR_B19, 0);
    wait_bit(REGULATOR, REGULATOR_B29, false, 103);
    reg_rmw(REGULATOR, ~0u, REGULATOR_B13);
    reg_rmw(PMU_PORT_A4, ~0u, PORT_A4_BIT4);
}

static void rails(void)                 /* Y4-F-0100 steps 4-7: outputs 3-5 */
{
    /* 4: output 5 off */
    pmu_rmw(PMU_OUT_ENABLE, (uint8_t)~OUT5_EN, 0, 104);
    /* 5: output 3 = 3300 mV, on */
    pmu_rmw(0x0e, 0xf0, 0x0d, 105);
    pmu_rmw(PMU_OUT_ENABLE, 0xff, OUT3_EN, 105);
    /* 6: output 4 = 3300 mV, on */
    output4_on_3300();
    /* 7: output 5 = 3100 mV, on */
    pmu_rmw(0x79, 0xe0, 0x19, 107);
    pmu_rmw(PMU_OUT_ENABLE, 0xff, OUT5_EN, 107);
}

static void later_setup_8_12(void)      /* Y4-F-0100 steps 8-12 */
{
    /* 8: the unconditional step's writes with values */
    pmu_rmw(0x70, (uint8_t)~0x01, 0, 108);          /* output 1 off */
    pmu_put(0x80, 0x03, 108);
    pmu_put(0x81, 0x70, 108);
    pmu_put(0x82, 0x0a, 108);
    pmu_put(0x7e, 0x00, 108);
    pmu_put(0x7f, 0x00, 108);
    reg_rmw(SYSCTRL_40, ~0u, 4);
    /* TODO(yp4): step 8 without values: PMU 0x24, 0x26, 0x11, 0x1b, 0x20,
     * 0x22, 0x2f, 0x19, 0x1a, 0x4b, 0x00; 0x400f70a4 bits 0, 1, 3, 4, 6:5,
     * 12, 13; 0x400f70ac; 0x40000080..0x4000009c. 0x400f70bc = 0x8020 is
     * left to the watchdog arm (recovery-flags-yp4.c writes that port). */
    /* 9 */
    pmu_rmw(0x16, 0xff, 0x80, 109);
    /* 10 */
    pmu_put(0x07, 30, 110);
    /* 11: output 1 = 1100 mV (Y4-F-0100's rule for 192 MHz) */
    pmu_put(0x71, 25, 111);
    /* 12: output 1 on */
    pmu_rmw(0x70, 0xff, 0x01, 112);
}

static void output6(void)       /* 3100 mV; on (Y4-F-0102), D30 off (Y4-F-0110) */
{
    bool off = sl6806_board.out6_off;
#ifdef YP3_DEV
    /* TODO(cleanup): "out6=1" keeps it on where the board turns it off, to
     * find what it feeds */
    char v[4];
    if (dev_config("out6", v, sizeof v))
        off = false;
#endif
    pmu_rmw(PMU_OUT6_LEVEL, OUT6_LEVEL_KEEP, OUT6_3100MV, 113);
    if (off)
        pmu_rmw(PMU_OUT_ENABLE, (uint8_t)~OUT6_EN, 0, 113);
    else
        pmu_rmw(PMU_OUT_ENABLE, 0xff, OUT6_EN, 113);
}

#ifdef YP3_DEV
static void log_outputs(const char *tag)
{
    static const uint8_t regs[] = { 0x03, 0x06, 0x07, 0x0d, 0x0e, 0x0f,
                                    0x2c, 0x70, 0x71, 0x79, 0x7a };
    char line[11 * 3 + 1];
    char *p = line;
    for (unsigned i = 0; i < sizeof regs; i++) {
        uint8_t v = 0xee;           /* read failed */
        yp3_pmu_read(regs[i], PMU_POLL_BUDGET, &v);
        static const char hex[] = "0123456789abcdef";
        *p++ = hex[v >> 4];
        *p++ = hex[v & 15];
        *p++ = ' ';
    }
    p[-1] = 0;
    dev_log("pmu %s 03 06 07 0d 0e 0f 2c 70 71 79 7a: %s", tag, line);
}
#endif

#ifdef YP3_DEV
/* TODO(cleanup): the PMU's start and stop reasons (Y4-F-0118; Y4-F-0158's
 * measurement 3). Read only: 0x29 is not written back (write-1-to-clear by
 * inference), so its bits accumulate across starts. */
static void log_reasons(void)
{
    static const uint8_t regs[] = { 0x27, 0x28, 0x29, 0x2d };
    uint8_t v[sizeof regs];
    for (unsigned i = 0; i < sizeof regs; i++) {
        v[i] = 0xee;                /* read failed */
        yp3_pmu_read(regs[i], PMU_POLL_BUDGET, &v[i]);
    }
    dev_log("pmu reasons 27 28 29 2d: %02x %02x %02x %02x",
            v[0], v[1], v[2], v[3]);
}
#endif

void yp4_pmu_setup(void)
{
    char v[8];
#ifdef YP3_DEV
    /* TODO(cleanup): unconditional once proven on hardware */
    bool run = dev_config("pmusetup", v, sizeof v);
    /* "rails": only outputs 3-6 (Y4-F-0100 steps 4-7, Y4-F-0102), for a
     * first run that leaves the core supplies as they are */
    bool rails_only = run && !strcmp(v, "rails");
#else
    const bool run = true;
    const bool rails_only = false;
    (void)v;
#endif
    if (!yp3_pmu_try_lock())
        return;
#ifdef YP3_DEV
    log_reasons();
    log_outputs("before");
#endif
    if (rails_only) {
        rails();
        output6();
    } else if (run) {
        firmware_setup();
        later_setup_1_3();
        rails();
        later_setup_8_12();
        output6();
    } else if (sl6806_board.out6_off) {
        output6();      /* download mode, or a crash with the radio on, left
                         * it on */
    }
#ifdef YP3_DEV
    log_outputs(!run ? "after(off)" : failed ? "FAILED" : "after");
    if (failed)
        dev_log("pmu setup failed at step %d", failed_step);
#endif
    yp3_pmu_unlock();
}

#if CONFIG_TUNER
#include "kernel.h"

/* A field's write, read back */
static bool put_field(uint8_t reg, uint8_t keep, uint8_t set)
{
    uint8_t v;
    return yp3_pmu_read(reg, PMU_POLL_BUDGET, &v) &&
           yp3_pmu_write(reg, (v & keep) | set, PMU_POLL_BUDGET) &&
           yp3_pmu_read(reg, PMU_POLL_BUDGET, &v) &&
           (v & (uint8_t)~keep) == set;
}

bool yp4_pmu_output6(bool on)
{
    while (!yp3_pmu_try_lock())
        sleep(1);
    bool ok = on ? put_field(PMU_OUT6_LEVEL, OUT6_LEVEL_KEEP, OUT6_3100MV) &&
                   put_field(PMU_OUT_ENABLE, (uint8_t)~OUT6_EN, OUT6_EN)
                 : put_field(PMU_OUT_ENABLE, (uint8_t)~OUT6_EN, 0);
#ifdef YP3_DEV
    log_outputs(on ? "out6 on" : "out6 off");
#endif
    yp3_pmu_unlock();
    return ok;
}
#endif
