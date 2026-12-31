/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Jayden Milne */
/* The start behind YP3_LAYOUT_12000's boot loader, which leaves the chip as
 * the ROM has it: CPU and bus at 24 MHz, PLL2 off, the flash at 1.6 MHz, a
 * UART and its interrupt running (F-0342). Nothing of that is relied on:
 * devices, clocks and the flash controller are set to what the other
 * players' boot loader leaves (F-0241), whatever they are found in, so that
 * all that follows starts as there. Called by recovery-entry-yp3.S from the
 * copied prefix, on its stack, IRQs masked, before any XIP fetch: no
 * globals, no calls outside the prefix, and no wait without an end. The
 * words found go to EARLY_FOUND. */
#include <stdbool.h>
#include <stdint.h>
#include "config.h"
#include "cpu.h"
#include "mmio-sl6801.h"
#include "pmu-yp3.h"
#include "recovery-yp3.h"

#define EARLY __attribute__((section(".init.yp3_early_recovery"), noinline))

/* 1 MHz counter's clock, 24 MHz / 24 */
#define CLK_COUNTER         0x40080100u
#define CLK_COUNTER_1MHZ    0x1701u
#define CLK_ROOT_BIT12      (1u << 12)  /* clear: "24 MHz" is the crystal */
/* The gates the boot loader leaves on, ids 0x45 (the counter's, taken to be)
 * and 0x46; every other one is a device's or the second core's */
#define GATES2_BOOT         0x60u
#define GATE_SETTLE_US      5u
#define PLL2_LOCK_US        5000u       /* a guess, far over what it takes */
#define DIVIDER_US          1000u
#define NOR_COLD            (CLK_SEL_2B_DIV(9) | CLK_SEL_2B_GATE)

/* Until BITS of REG read VALUE, or US are over. The counter may stand still:
 * also ends after so many reads, which take longer than US at any clock. */
static EARLY bool wait_bits(uint32_t reg, uint32_t bits, uint32_t value, uint32_t us)
{
    uint32_t t = REG(SL6801_COUNTER_LO);
    for (uint32_t i = 0; i < us * 200u; i++) {
        if ((REG(reg) & bits) == value)
            return true;
        if (REG(SL6801_COUNTER_LO) - t >= us)
            break;
    }
    return (REG(reg) & bits) == value;
}

static EARLY void spin(uint32_t us)
{
    wait_bits(SL6801_COUNTER_LO, 0, 1, us);     /* never so */
}

static EARLY void set_divider(uint32_t reg, uint32_t clear, uint32_t set,
                              uint32_t busy)
{
    REG(reg) = (REG(reg) & ~clear) | set;
    spin(15);
    wait_bits(reg, busy, 0, DIVIDER_US);
}

/* Keeps the words found, before the first write; then the counter, and every
 * device off that was left running: DMA into our RAM above all. */
EARLY void yp3_early_devices(void)
{
    struct yp3_boot_found *f = EARLY_FOUND;

    f->done = 0;
    f->clk08 = REG(CLK_PLL2 + 8);
    f->pll2 = REG(CLK_PLL2);
    f->root = REG(CLK_ROOT);
    f->cpu = REG(CLK_CPU);
    f->ahb = REG(CLK_AHB);
    f->nor_clock = REG(CLK_SEL_2B);
    f->counter = REG(CLK_COUNTER);
    for (unsigned i = 0; i < 3; i++)
        f->gates[i] = REG(CLK_GATE_ACK_BASE + 4 * i);
    f->timing[0] = REG(MEM_TIMING_A);
    f->timing[1] = REG(MEM_TIMING_B);
    f->nor_control = REG(SPI_NOR_BASE + SPI_NOR_CONTROL);
    f->nor_read = REG(SPI_NOR_BASE + SPI_NOR_XIP_READ);
    f->nor_map = REG(SPI_NOR_BASE + SPI_NOR_XIP_MAP);

    REG(CLK_ROOT) = f->root & ~CLK_ROOT_BIT12;
    REG(CLK_COUNTER) = CLK_COUNTER_1MHZ;
    for (unsigned i = 0; i < 3; i++) {
        REG(CLK_GATE_ACK_BASE + 4 * i) = i == 2 ? f->gates[2] & GATES2_BOOT : 0;
        REG(CLK_GATE_REQ_BASE + 4 * i) = i == 2 ? f->gates[2] & GATES2_BOOT : 0;
    }
    spin(GATE_SETTLE_US);
    REG(CLK_GATE_REQ_BASE + 8) = GATES2_BOOT;
    REG(CLK_GATE_ACK_BASE + 8) = GATES2_BOOT;
    wait_bits(CLK_GATE_ACK_BASE + 8, GATES2_BOOT, GATES2_BOOT, DIVIDER_US);
}

/* The order is F-0241's: everything to 24 MHz, the fast memory timing before
 * the clock is raised, PLL2, the dividers, and only then their source. */
EARLY void yp3_early_clocks(void)
{
    /* Flash reads at 24 MHz / 9 until crt0 (yp3_nor_clock_init). Whole
     * words: unused bits may have been left set. */
    REG(CLK_SEL_2B) = NOR_COLD & ~CLK_SEL_2B_GATE;
    REG(CLK_SEL_2B) = NOR_COLD;

    REG(P_60) = 0;
    REG(CLK_CPU) = REG(CLK_CPU) & ~CLK_CPU_SRC_MASK;
    REG(CLK_AHB) = REG(CLK_AHB) & ~CLK_AHB_SRC_MASK;
    spin(5);
    REG(MEM_TIMING_A) = (REG(MEM_TIMING_A) & ~MEM_TIMING_A_FIELDS) | MEM_TIMING_A_FAST;
    REG(MEM_TIMING_B) = (REG(MEM_TIMING_B) & ~MEM_TIMING_B_FIELDS) | MEM_TIMING_B_FAST;

    REG(CLK_PLL2) = REG(CLK_PLL2) & ~CLK_PLL2_ENABLE;
    spin(5);
    REG(CLK_PLL2) = CLK_PLL2_COLD & ~CLK_PLL2_READY;
    /* Without the bit, on all the same: nothing here works without PLL2, and
     * if the CPU stops the watchdog resets it */
    if (!wait_bits(CLK_PLL2, CLK_PLL2_READY, CLK_PLL2_READY, PLL2_LOCK_US))
        EARLY_FOUND->done |= BOOT_PLL2_LATE;
    REG(CLK_ROOT) = CLK_ROOT_COLD;
    REG(PMU_D8) = REG(PMU_D8) & ~PMU_D8_BIT1;

    /* CPU 384 / 2 = 192 MHz, bus 384 / 12 = 32 MHz. The CPU has two more
     * dividers, 14:12 and 22:20, busy with them bit 30. */
    set_divider(CLK_CPU, CLK_CPU_DIV_MASK, 1u << CLK_CPU_DIV_SHIFT, CLK_CPU_BUSY);
    set_divider(CLK_CPU, 0x7000u, 0, 1u << 30);
    set_divider(CLK_CPU, 0x700000u, 0, 1u << 30);
    set_divider(CLK_AHB, CLK_AHB_DIV_MASK, 0xb0u, 1u << 31);
    spin(5);
    REG(CLK_CPU) = REG(CLK_CPU) | 1u;       /* from PLL2 */
    REG(CLK_AHB) = REG(CLK_AHB) | 1u;
}

/* Reads 256 of the image's bytes through the window and compares them with
 * the copy in SRAM: others each time, as the window may keep what it read. */
static EARLY bool window_reads(uint32_t at)
{
    __asm__ volatile("dsb\n\tisb" ::: "memory");
    for (uint32_t i = at; i < at + 256; i += 4)
        if (REG(SL6801_FLASH_BASE + i) != REG(SL6801_PREFIX_RAM + i))
            return false;
    return true;
}

/* The flash window from any state: quad reads, or if they fail (the flash's
 * QE bit clear, say) single ones, at the slow clock. False if none shows
 * this image: there is nothing to go on with then. */
EARLY bool yp3_early_window(void)
{
    const uint32_t nor = SPI_NOR_BASE;

    REG(nor + SPI_NOR_CONTROL) = 1;
    REG(nor + SPI_NOR_XIP_MAP) = SPI_NOR_XIP_MAP_ON;
    REG(NOR_PAD_MUX) = (REG(NOR_PAD_MUX) & NOR_PAD_MUX_KEEP) | NOR_PAD_MUX_FUNC2;
    REG(nor + SPI_NOR_XIP_READ) = XIP_READ_QUAD;
    if (window_reads(0))
        return true;
    EARLY_FOUND->done |= BOOT_SINGLE_READS;
    REG(nor + SPI_NOR_XIP_READ) = XIP_READ_SINGLE;
    return window_reads(256);
}
