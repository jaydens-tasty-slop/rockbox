/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806 power-off as Y4-F-0124 gives it, in its order with the YP4's
 * values, with every poll bounded (the fact sets no bound). It moves the NOR
 * clock and gates the main PLL, so it runs from SRAM (ICODE_ATTR), as do
 * the PMU accessors and sl6801_udelay on this chip (PMU_CODE).
 * The caller has masked interrupts and holds the PMU (power-yp4.c). If the
 * PMU does not cut power the CPU waits for interrupt with every interrupt
 * disabled: the recovery watchdog, when armed, resets it.
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#include <stdbool.h>
#include <stdint.h>
#include "config.h"
#include "system.h"
#include "pmu-yp3.h"
#include "mmio-sl6801.h"
#include "sl6801.h"
#include "pads-sl6806.h"
#include "pmu-setup-yp4.h"
#include "poweroff-yp4.h"
#include "regs/cortex-m/cm_systick.h"

/* The ROM's routines (sl6801.h), as Y4-F-0124 names them */
#define CALL1(a, x)     ((void (*)(uint32_t))(a))(x)
#define CALL2(a, x, y)  ((void (*)(uint32_t, uint32_t))(a))(x, y)

#define PMU_POLLS_OFF       64          /* each PMU access's own poll */
#define WAIT_POLLS          1000000u    /* each register wait */

/* Words of the PMU block the sequence alone writes, by address (roles not
 * known) */
#define PMU_PORT_60         (PMU_BASE + 0x60)
#define EVENT_B0            (PMU_BASE + 0xb0)
#define EVENT_B8            (PMU_BASE + 0xb8)
#define EVENT_D0            (PMU_BASE + 0xd0)

#ifdef YP3_DEV
volatile uint32_t *yp4_poweroff_mark;
#define MARK(step) do { if (yp4_poweroff_mark) *yp4_poweroff_mark = \
    YP4_OFF_MARK_TAG | (REG(EVENT_D0) & 0xffu) << 8 | (step); } while (0)
#else
#define MARK(step) do { } while (0)
#endif

static const uint8_t clocks_off_d[] ICONST_ATTR = {
    0x11, 0x41, 0x12, 0x13, 0x14, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d,
    0x1e, 0x1f, 0x20,
};
static const uint8_t clocks_off_g[] ICONST_ATTR = { 0x29, 0x08, 0x09, 0x26 };

static ICODE_ATTR bool wait_bits(uint32_t reg, uint32_t mask, uint32_t want)
{
    for (uint32_t i = 0; i < WAIT_POLLS; i++)
        if ((REG(reg) & mask) == want)
            return true;
    return false;
}

static ICODE_ATTR void pmu_rmw(uint8_t reg, uint8_t clear, uint8_t set)
{
    uint8_t v;
    if (yp3_pmu_read(reg, PMU_POLLS_OFF, &v))
        yp3_pmu_write(reg, (v & ~clear) | set, PMU_POLLS_OFF);
}

ICODE_ATTR void yp4_poweroff_sequence(void)
{
    MARK(1);
    /* 1-2. the key time's short code (1000 ms); output 4's code bits */
    pmu_rmw(0x24, 0x03, 0x00);
    pmu_rmw(0x03, 0x00, 0xa2);
    MARK(2);

    /* 3. (a) SysTick off; (b) interrupts are masked by the caller */
    reg_var(CM_SYSTICK_CSR) &= ~3u;
    /* (c) the regulator word */
    wait_bits(REGULATOR, REGULATOR_BUSY, 0);
    REG(REGULATOR) |= REGULATOR_B19;
    wait_bits(REGULATOR, REGULATOR_B29, REGULATOR_B29);
    wait_bits(REGULATOR, REGULATOR_BUSY, 0);
    REG(REGULATOR) &= ~REGULATOR_B16;
    wait_bits(REGULATOR, REGULATOR_B25, 0);
    REG(PMU_PORT_A4) &= ~PORT_A4_BIT4;
    MARK(3);
    /* (d) clocks off */
    for (unsigned i = 0; i < sizeof clocks_off_d; i++)
        CALL1(ROM_CLOCK_OFF, clocks_off_d[i]);
    MARK(4);
    /* (e) CPU, bus and NOR clocks to source 10 */
    CALL2(ROM_CLOCK_SOURCE, 3, 10);
    CALL2(ROM_CLOCK_SOURCE, 6, 10);
    CALL2(ROM_CLOCK_SOURCE, 0x2b, 10);
    CALL1(ROM_LOOP_DELAY, 5);
    MARK(5);
    /* (f) dividers 1 */
    for (uint32_t id = 3; id <= 6; id++)
        CALL2(ROM_CLOCK_DIVIDER, id, 1);
    CALL1(ROM_LOOP_DELAY, 5);
    MARK(6);
    /* (g) */
    for (unsigned i = 0; i < sizeof clocks_off_g; i++)
        CALL1(ROM_CLOCK_OFF, clocks_off_g[i]);
    CALL1(ROM_LOOP_DELAY, 5);
    MARK(7);
    /* (h) the main PLL and clock 0 */
    CALL1(ROM_CLOCK_OFF, 2);
    CALL1(ROM_CLOCK_OFF, 0);
    CALL1(ROM_LOOP_DELAY, 5);
    MARK(8);
    /* (i) */
    CALL1(ROM_PIN_CONFIG, PIN_DESC(PAD_OFF_69, PAD_IN_PULLUP));
    REG(PMU_PORT_60) = 1;
    REG(PMU_D8) &= ~6u;
    MARK(9);

    /* 4. PMU[0x00] bits 7:6 */
    pmu_rmw(0x00, 0xc0, 0x00);
    MARK(10);

    /* 5. every interrupt disabled and its pending bit cleared (stock also
     * saves the enable words, for a resume this never makes) */
    for (unsigned i = 0; i < NVIC_WORDS; i++) {
        REG(NVIC_ICER_BASE + 4 * i) = 0xffffffffu;
        REG(NVIC_ICPR_BASE + 4 * i) = 0xffffffffu;
    }
    MARK(11);

    /* 6. the slow clock measurement's word */
    if (REG(PMU_SLOW_MEASURE) & PMU_SLOW_MEASURE_START) {
        REG(PMU_SLOW_MEASURE) &= ~PMU_SLOW_MEASURE_START;
        CALL1(ROM_US_DELAY, 200);
    }
    REG(PMU_SLOW_MEASURE) = 0xfffa4e20u;
    MARK(12);

    /* 7. */
    pmu_rmw(0x0c, 0x00, 0x40);
    pmu_rmw(0x76, 0x00, 0x40);
    pmu_rmw(0x0a, 0x00, 0x04);
    pmu_rmw(0x74, 0x00, 0x04);
    MARK(13);

    /* 8. the PMU event words, from PMU[0x21] */
    uint8_t p = 0;
    yp3_pmu_read(0x21, PMU_POLLS_OFF, &p);
    REG(EVENT_B0) = ((uint32_t)(p | 3) << 8) | 0x21;
    REG(EVENT_D0) &= ~(1u << 4);
    REG(EVENT_D0) |= 1u << 0;
    REG(EVENT_B8) = ((uint32_t)(p & 0xe3) << 24) |
                    ((uint32_t)((p & 0xe7) | 0x04) << 16) | 0x21;
    MARK(14);

    /* 9. the YP4's variant (Y4-F-0011): then the PMU interface off */
    pmu_rmw(0x00, 0x00, 0x08);
    MARK(15);
    REG(PMU_IF_CTRL) &= ~1u;
    wait_bits(PMU_IF_CTRL, 1u, 0);
    REG(PMU_IF_CFG) &= ~0xffu;
    wait_bits(PMU_IF_CFG, 0xffu, 0);
    REG(EVENT_D0) |= 1u << 3;
    MARK(16);
    /* 17: bit 6 came; 18: its wait ran out */
    if (wait_bits(EVENT_D0, 1u << 6, 1u << 6))
        MARK(17);
    else
        MARK(18);

    /* 10. */
    for (;;)
        __asm__ volatile("wfi");
}
