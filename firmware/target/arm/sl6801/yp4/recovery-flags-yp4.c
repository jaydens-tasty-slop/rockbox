/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806: arms the recovery return for the copied early entry
 * (recovery-entry-yp3.S), which owns a private stack in the FIRM prefix.
 * Runs before .data/.bss exist and before XIP, IRQs masked: no globals, no
 * calls outside the prefix but the ROM's watchdog start.
 * 1. Boot reason 7: after a reset the boot loader clears it and enters its
 *    download mode (Y4-F-0003). Reason = ((PMU[0x13] & 3) << 1) |
 *    (PMU[0x14] & 1); PMU[0x14] bit 0 is set first, so the reason never
 *    reads 6 (SD update) on the way, nor when only half set.
 * 2. Only then the watchdog, in reset mode through the ROM: it resets the
 *    chip 16 s after the last feed (recovery-hw-yp3.S feeds it), and the
 *    reset keeps SRAM and stops the watchdog (Y4-F-0041, measured Y4-F-0049,
 *    Y4-F-0050).
 * With YP3_WATCHDOG_POWEROFF the boot reason stays 0: the reset starts the
 * firmware, which powers off (yp3_power_off_after_hang()). */
#include <stdint.h>
#include "config.h"
#include "cpu.h"
#include "pmu-yp3.h"
#include "recovery-yp3.h"

#define EARLY __attribute__((section(".init.yp3_early_recovery"), noinline))

extern uint32_t yp3_early_recovery_read32(uint32_t);
extern void yp3_early_recovery_write32(uint32_t, uint32_t);

#ifndef YP3_WATCHDOG_POWEROFF
/* Bridge polls (the bridge: sl6801.h, Y4-F-0004, which sets no limit).
 * The 1 MHz counter is not known to run at the FIRM call, so polls are
 * spaced by a spin and bounded by count (ours: a few us each). */
#define BRIDGE_POLLS        20000
#define BRIDGE_POLL_SPIN    200

static EARLY void poll_spin(void)
{
    for (volatile unsigned i = 0; i < BRIDGE_POLL_SPIN; ++i)
        ;
}

/* One PMU bridge read or write of register reg; 0 on any unexpected state */
static EARLY int transfer(uint32_t reg, int writing, uint32_t *value)
{
    uint32_t command = (writing ? PMU_BRIDGE_CMD_WRITE : PMU_BRIDGE_CMD_READ) |
                       (reg << PMU_BRIDGE_CMD_INDEX_SHIFT);
    if ((yp3_early_recovery_read32(PMU_BRIDGE_CMD) & PMU_BRIDGE_START) ||
        (yp3_early_recovery_read32(PMU_BRIDGE_STATUS) &
         PMU_BRIDGE_STATUS_ERROR))
        return 0;
    if (writing)
        yp3_early_recovery_write32(PMU_BRIDGE_WDATA, *value & 0xffu);
    yp3_early_recovery_write32(PMU_BRIDGE_CMD, command);
    yp3_early_recovery_write32(PMU_BRIDGE_CMD, command | PMU_BRIDGE_START);
    for (unsigned polls = 0; polls < BRIDGE_POLLS; ++polls) {
        if (yp3_early_recovery_read32(PMU_BRIDGE_CMD) & PMU_BRIDGE_START) {
            poll_spin();
            continue;
        }
        if (!writing)
            *value = yp3_early_recovery_read32(PMU_BRIDGE_RDATA) & 0xffu;
        return !(yp3_early_recovery_read32(PMU_BRIDGE_STATUS) &
                 PMU_BRIDGE_STATUS_ERROR);
    }
    return 0;
}

/* PMU[reg] |= bits (read-modify-write), read back; 1 when set */
static EARLY int set_bits(uint32_t reg, uint32_t bits)
{
    uint32_t value;
    if (!transfer(reg, 0, &value))
        return 0;
    uint32_t want = value | bits;
    value = want;
    return transfer(reg, 1, &value) && transfer(reg, 0, &value) &&
           value == want;
}
#endif

EARLY int yp4_early_recovery_arm(void)
{
#ifndef YP3_WATCHDOG_POWEROFF
    if (!set_bits(PMU_REG_REASON_LO, PMU_REASON_LO_BIT) ||
        !set_bits(PMU_REG_REASON_HI, PMU_REASON_HI_BITS))
        return 0;
#endif
    yp3_early_recovery_write32(PMU_D8,
        yp3_early_recovery_read32(PMU_D8) & ~PMU_D8_BIT1);
    uint32_t selector =
        ((yp3_early_recovery_read32(WDT_SELECTOR_A) << 8) &
         WDT_SELECTOR_A_MASK) |
        (yp3_early_recovery_read32(WDT_SELECTOR_B) & WDT_SELECTOR_B_MASK);
    ((uint32_t (*)(uint32_t, uint32_t, uint32_t))ROM_WDT_START)(
        WDT_MODE_RESET, selector, WDT_CODE_16S);
    return 1;
}
