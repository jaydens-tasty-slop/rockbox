/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef LARK_SYSTEM_TARGET_H
#define LARK_SYSTEM_TARGET_H

#include "system-arm.h"
#include "cpucache-armv7m.h"    /* PSRAM's write-back cache: system-lark.c */
#include <stdint.h>

/* The plugin timer (Timer 1) counts at this rate */
#define TIMER_FREQ LARK_TIMER_HZ

/* Busy-wait on SysTick, which runs from system_init() on. */
void udelay(uint32_t us);
uint32_t lark_usec(void);

/* Watchdog: feed it, or leave it hungry so the reset follows within one
 * period (~11 s). */
void lark_watchdog_feed(void);
/* The thread whose runs let the tick feed it (LARK_RECOVERY_WATCHDOG);
 * once threads can be created */
void lark_heartbeat_start(void);

/* eFuse word N (0 if they cannot be read), and COUNT <= 32 bits from bit
 * OFFSET on, counting from word 0's bit 0 */
uint32_t lark_efuse_word(int n);
uint32_t lark_efuse_bits(unsigned int offset, unsigned int count);

/* Point remap entry ENTRY's virtual base VIRT at device OFFSET (NOR, or
 * PSRAM for LARK_REMAP_PSRAM). Runs from SRAM: see system-lark.c. */
void lark_remap(int entry, uint32_t virt, uint32_t offset);

/* LEN bytes of NOR from OFFSET on as the CPU reads them (decoded, see
 * stockfs-lark.c), through a window onto the target's LARK_WINDOW_NOR
 * (mapped by system_init()); NULL if they are not all inside it */
const void *lark_nor_window(uint32_t offset, uint32_t len);

/* Just before power-off: arm the wake-up alarm if it is on (rtc-lark.c) */
void lark_rtc_poweroff(void);

/* DMA bypasses the PSRAM cache: it reaches PSRAM through the uncached view
 * (the caller writes the cache back or discards it around the transfer),
 * SRAM as it is. Storage buffers are cache-line aligned for it. */
#define STORAGE_WANTS_ALIGN

static inline uint32_t lark_dma_address(const void *addr)
{
    uintptr_t a = (uintptr_t)addr;
    if (a - LARK_PSRAM_BASE < LARK_PSRAM_SIZE)
        a += LARK_PSRAM_UNCACHED - LARK_PSRAM_BASE;
    return a;
}

#ifdef HAVE_THREAD_CPU_ACCOUNTING
/* core_sleep() that also counts the time spent in WFI, for the dev shell's
 * `load` (system-arm-micro.h leaves it to the target). By SysTick alone, whose
 * interrupt ends each sleep within a tick: the tick count stands still while
 * interrupts are off */
extern unsigned long lark_idle_us;
static inline void core_sleep(void)
{
    volatile uint32_t *const rvr = (volatile uint32_t *)0xe000e014;
    volatile uint32_t *const cvr = (volatile uint32_t *)0xe000e018;
    uint32_t t0 = *cvr;
    asm volatile ("wfi");
    uint32_t t1 = *cvr, reload = *rvr + 1;
    lark_idle_us += (t1 <= t0 ? t0 - t1 : t0 + reload - t1) /
                    (reload / 10000);     /* counts a us: a tick is 10 ms */
    enable_irq();
}
#endif

#endif /* LARK_SYSTEM_TARGET_H */
