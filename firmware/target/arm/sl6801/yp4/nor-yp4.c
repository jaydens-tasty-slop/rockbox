/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806 quad I/O XIP when the early stub had to keep single-line reads
 * because the flash's QE bit (status register 2 bit 1) was clear: set QE
 * through the ROM's NOR commands, keeping status register 1 as read
 * (Y4-F-0019, Y4-F-0043), then the NOR pads and the quad read word,
 * checked through XIP and undone if the check fails. Runs from SRAM: no
 * XIP fetch while a NOR command runs or the read mode changes.
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#include "config.h"
#include <stdbool.h>
#include <stdint.h>
#include "sl6801.h"
#include "mmio-sl6801.h"

/* ROM 0x8850(state, index): one command of the ROM's NOR table, with the
 * ROM's NOR state block; the data length at state +0x34, the data through
 * the buffer pointer at +0x3c. */
#define ROM_NOR_STATE       0x0080093cu
#define STATE_LENGTH        (0x34 / 4)
#define STATE_BUFFER        (0x3c / 4)
/* the ROM's table: write enable 0x06, read status 1 0x05, write status
 * 0x01 (status 1 then 2), read status 2 0x35 */
#define NOR_WRITE_ENABLE    12
#define NOR_READ_STATUS1    15
#define NOR_WRITE_STATUS    16
#define NOR_READ_STATUS2    19
#define SR2_QE              0x02
#define QE_POLL_US          100000u     /* our bound on the write */
#define QE_SETTLE_US        20000u      /* stock's wait once QE reads set */

#define RAM_CODE __attribute__((section(".data.yp4_nor_quad"), noinline))

/* .data in SRAM (crt0 has just copied it) and its load image in flash */
extern uint32_t _databegin[], _dataend[];
extern const uint32_t _datacopy[];

/* whether XIP reads the load image as crt0 copied it */
RAM_CODE static bool xip_reads_right(void)
{
    uint32_t words = (uint32_t)(_dataend - _databegin);
    const volatile uint32_t *flash = _datacopy;
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t at = i * (words - 1) / 3;
        if (flash[at] != _databegin[at])
            return false;
    }
    return true;
}

RAM_CODE static void nor_command(unsigned index, uint32_t length,
                                 uint8_t *buf)
{
    volatile uint32_t *state = (volatile uint32_t *)ROM_NOR_STATE;
    uint32_t len = state[STATE_LENGTH], ptr = state[STATE_BUFFER];
    state[STATE_LENGTH] = length;
    state[STATE_BUFFER] = (uint32_t)buf;
    ((void (*)(volatile uint32_t *, unsigned))ROM_NOR_COMMAND)(state, index);
    state[STATE_LENGTH] = len;
    state[STATE_BUFFER] = ptr;
}

RAM_CODE static bool qe_set(void)
{
    uint8_t status[2];
    nor_command(NOR_READ_STATUS2, 1, &status[1]);
    if (status[1] & SR2_QE)
        return true;
    nor_command(NOR_READ_STATUS1, 1, &status[0]);
    status[1] |= SR2_QE;
    nor_command(NOR_WRITE_ENABLE, 0, status);
    nor_command(NOR_WRITE_STATUS, 2, status);
    uint32_t start = REG(SL6801_COUNTER_LO);
    do {
        uint8_t sr2 = 0;
        nor_command(NOR_READ_STATUS2, 1, &sr2);
        if (sr2 & SR2_QE) {
            start = REG(SL6801_COUNTER_LO);
            while (REG(SL6801_COUNTER_LO) - start < QE_SETTLE_US)
                ;
            return true;
        }
    } while (REG(SL6801_COUNTER_LO) - start < QE_POLL_US);
    return false;
}

/* Stock's +0x00 for its 64 MHz NOR clock, set before the clock rises
 * (Y4-F-0147): reads go wrong at 64 MHz with bit 6 clear (Y4-F-0145); what
 * the bit does is not shown (Y4-F-0146). From SRAM, IRQs masked: it
 * changes the controller under XIP. */
RAM_CODE void yp4_nor_control_64(void)
{
    REG(SPI_NOR_BASE + SPI_NOR_CONTROL) = 0x41u;
    __asm__ volatile("dsb\n\tisb" ::: "memory");
}

/* Called from crt0 with IRQs masked, before the NOR clock moves. */
RAM_CODE void yp4_nor_quad_init(void)
{
    uint32_t read = REG(SPI_NOR_BASE + SPI_NOR_XIP_READ);
    uint32_t map = REG(SPI_NOR_BASE + SPI_NOR_XIP_MAP);
    if (read == XIP_READ_QUAD || !xip_reads_right())
        return;
    bool qe = qe_set();
    /* the ROM's commands may leave their own XIP words */
    REG(SPI_NOR_BASE + SPI_NOR_XIP_READ) = read;
    REG(SPI_NOR_BASE + SPI_NOR_XIP_MAP) = map;
    __asm__ volatile("dsb\n\tisb" ::: "memory");
    if (!qe)
        return;
    uint32_t pads = REG(NOR_PAD_MUX);
    REG(NOR_PAD_MUX) = (pads & NOR_PAD_MUX_KEEP) | NOR_PAD_MUX_FUNC2;
    REG(SPI_NOR_BASE + SPI_NOR_XIP_READ) = XIP_READ_QUAD;
    __asm__ volatile("dsb\n\tisb" ::: "memory");
    if (!xip_reads_right()) {
        REG(SPI_NOR_BASE + SPI_NOR_XIP_READ) = read;
        REG(NOR_PAD_MUX) = pads;
        __asm__ volatile("dsb\n\tisb" ::: "memory");
    }
}

#ifdef YP3_DEV
#include <string.h>
#include "system.h"
#include "kernel.h"
#include "devlog.h"
#include "board-sl6806.h"

extern uint32_t yp3_nor_clock32_set(uint32_t expected);

/* +0x00 and the NOR clock word, from SRAM; false (and undone) if XIP
 * then reads the .data load image wrong */
RAM_CODE static bool xip_setup(uint32_t control, uint32_t clock)
{
    uint32_t old_control = REG(SPI_NOR_BASE + SPI_NOR_CONTROL);
    uint32_t old_clock = REG(CLK_SEL_2B);
    REG(SPI_NOR_BASE + SPI_NOR_CONTROL) = control;
    __asm__ volatile("dsb\n\tisb" ::: "memory");
    if (clock != (old_clock & 0xf31u))
        yp3_nor_clock32_set((old_clock & ~0xf31u) | clock);
    if (xip_reads_right())
        return true;
    REG(SPI_NOR_BASE + SPI_NOR_CONTROL) = old_control;
    __asm__ volatile("dsb\n\tisb" ::: "memory");
    if (clock != (old_clock & 0xf31u))
        yp3_nor_clock32_set(old_clock);
    return false;
}

/* TODO(cleanup): "norstress=N[,D]": the whole 4 MiB through XIP, summed per
 * 64 KiB block at stock's 48 MHz option (384/8 with 0x41, Y4-F-0147: the
 * reference), then N passes at
 * stock's +0x00 = 0x41 and 384 MHz / D (default 6: stock's 64 MHz,
 * Y4-F-0147) with interrupts on (code fetches at that rate too), then the
 * reference again after the restore */
#define STRESS_BLOCKS 64u
#define STRESS_WORDS  (64u * 1024u / 4u)

RAM_CODE static uint32_t block_sum(const volatile uint32_t *p)
{
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < STRESS_WORDS; ++i)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

static uint16_t stress_bad[STRESS_BLOCKS];   /* per block, over the passes */

static unsigned stress_pass(const uint32_t *ref, uint32_t *got)
{
    unsigned bad = 0;
    for (unsigned b = 0; b < STRESS_BLOCKS; ++b) {
        got[b] = block_sum((const volatile uint32_t *)
                           (SL6801_XIP_BASE + b * STRESS_WORDS * 4u));
        if (ref && got[b] != ref[b]) {
            bad++;
            stress_bad[b]++;
        }
    }
    return bad;
}

void yp4_dev_nor_stress(int passes, int div)
{
    uint32_t fast = CLK_SEL_2B_DIV(div) | CLK_SEL_2B_SOURCE_PLL2 |
                    CLK_SEL_2B_GATE;
    static uint32_t ref[STRESS_BLOCKS], got[STRESS_BLOCKS];
    uint32_t control = REG(SPI_NOR_BASE + SPI_NOR_CONTROL);
    uint32_t clock = REG(CLK_SEL_2B) & 0xf31u;
    int level = disable_irq_save();
    bool ok = xip_setup(0x41, CLK_SEL_2B_DIV(8) | CLK_SEL_2B_SOURCE_PLL2 |
                              CLK_SEL_2B_GATE);
    restore_irq(level);
    if (!ok) {
        dev_log("norstress: 0x41 48 MHz read wrong, undone");
        return;
    }
    uint32_t t0 = sl6801_us();
    stress_pass(NULL, ref);
    dev_log("norstress: reference at +0x00 %08lx clock %08lx, %lu ms",
            (unsigned long)REG(SPI_NOR_BASE + SPI_NOR_CONTROL),
            (unsigned long)REG(CLK_SEL_2B),
            (unsigned long)(sl6801_us() - t0) / 1000);
    level = disable_irq_save();
    ok = xip_setup(0x41, fast);
    restore_irq(level);
    if (!ok) {
        level = disable_irq_save();
        xip_setup(control, clock);
        restore_irq(level);
        dev_log("norstress: 0x41 384/%d MHz read wrong, undone", div);
        return;
    }
    unsigned bad = 0, first_pass = 0, first_block = 0;
    memset(stress_bad, 0, sizeof stress_bad);
    t0 = sl6801_us();
    for (int n = 1; n <= passes; ++n) {
        unsigned b = stress_pass(ref, got);
        if (b && !bad) {
            first_pass = n;
            while (got[first_block] == ref[first_block])
                first_block++;
        }
        bad += b;
        sleep(1);           /* the heartbeat thread (the hang watch) */
    }
    uint32_t us = sl6801_us() - t0 - passes * 10000u;
    for (unsigned b = 0; b < STRESS_BLOCKS; ++b)
        if (stress_bad[b])
            dev_log("norstress: block %u (flash %06x) bad in %u passes", b,
                    b * STRESS_WORDS * 4u, stress_bad[b]);
    level = disable_irq_save();
    xip_setup(0x41, CLK_SEL_2B_DIV(8) | CLK_SEL_2B_SOURCE_PLL2 |
                    CLK_SEL_2B_GATE);
    restore_irq(level);
    unsigned again = stress_pass(ref, got);
    /* a block that changed at the running set-up too: its words, twice */
    for (unsigned b = 0; b < STRESS_BLOCKS; ++b) {
        if (got[b] == ref[b])
            continue;
        const volatile uint32_t *w = (const volatile uint32_t *)
                                     (SL6801_XIP_BASE + b * STRESS_WORDS * 4u);
        unsigned shown = 0, differ = 0;
        for (unsigned i = 0; i < STRESS_WORDS; ++i) {
            uint32_t x = w[i], y = w[i];
            if (x != y) {
                differ++;
                if (shown++ < 6)
                    dev_log("norstress: block %u +%05x reads %08lx then "
                            "%08lx", b, i * 4u, (unsigned long)x,
                            (unsigned long)y);
            }
        }
        dev_log("norstress: block %u: %u words read differently twice", b,
                differ);
    }
    level = disable_irq_save();
    xip_setup(control, clock);
    restore_irq(level);
    dev_log("norstress: %d passes (%d MiB) at 0x41 384/%d MHz, %lu ms "
            "each: %u bad blocks (first pass %u block %u); reference "
            "again: %u differ", passes, passes * 4, div,
            (unsigned long)us / 1000 /
            (passes ? passes : 1), bad, first_pass, first_block, again);
}
#endif
