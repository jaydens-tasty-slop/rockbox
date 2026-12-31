/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "config.h"
#include "system.h"
#if CONFIG_TUNER
#include "fmradio_i2c.h"
#endif
#include "kernel.h"
#include "tick.h"
#include "cpu.h"
#include "timer.h"
#include "nvic-arm.h"
#include "gpio-lark.h"
#include "regs/cortex-m/cm_systick.h"
#include "boot-lark.h"
#ifdef HAVE_STUCK_UI_TRIP
#include "button.h"
#endif
#ifdef LARK_DEV
#include "devlog.h"
#include "dev-lark.h"
#endif

/* SysTick counts the processor clock. It runs from system_init() so that
 * udelay() works early; tick_start() adds the interrupt. Its reload follows
 * the CPU's rate (set_cpu_frequency()). */
#define SYSTICK_PER_MS (FREQ / 1000)

static void systick_set_period(void)
{
    reg_writef(CM_SYSTICK_RVR, VALUE(SYSTICK_PER_MS * (1000 / HZ) - 1));
}

static void systick_reload(void)
{
    systick_set_period();
    reg_writef(CM_SYSTICK_CVR, VALUE(0));
}

/* USB download mode by hand (on/off held at power-on with USB power in) is
 * the rescue stub's (rescue-lark.S), ahead of everything here. */
static bool download_mode_asked;

void lark_next_boot_download_mode(void)
{
    download_mode_asked = true;
    LARK_BOOT_MODE = LARK_BOOT_ADFU;
}

/* Where a reset lands, the watchdog's after a hang or system_reboot()'s:
 * USB download mode while USB power is in, where a host can reach it. On
 * battery a normal boot, as download mode has no timeout and would sit
 * there unseen, screen off, until the cell is flat. Asked for by hand:
 * download mode either way. Every tick, from system_init() on (the rescue
 * stub sets the word). A failsafe build never goes there unasked: a
 * normal boot, which the running mark turns into a power-off. */
static void boot_mode_update(void)
{
#ifdef LARK_FAILSAFE
    LARK_BOOT_MODE = download_mode_asked ? LARK_BOOT_ADFU : 0;
#else
    LARK_BOOT_MODE = download_mode_asked || (LARK_PMU_DET & LARK_PMU_DET_DC5V) ?
                     LARK_BOOT_ADFU : 0;
#endif
}

#ifdef LARK_FAILSAFE
#ifndef LARK_RECOVERY_WATCHDOG
#error "LARK_FAILSAFE: hangs and panics end through the recovery watchdog"
#endif
/* A failsafe (release) build powers off when anything goes wrong, rather
 * than sit in download mode or reboot into the same fault. A run leaves
 * its mark in SRAM block 4, which nothing else uses (lark.h); every
 * deliberate end, power_off() and system_reboot(), wipes it first. Found
 * at the next boot, it means the run ended in a reset nobody asked for:
 * the watchdog's, after a hang, a fault or a panic left alone. That boot
 * powers off before anything else, and the next press of on/off boots as
 * usual. Any other unasked reset while running (the PMU's long-press one)
 * ends the same way. */
#define MARK        ((volatile uint32_t *)LARK_FAILSAFE_MARK)
#define MARK_MAGIC  0x52554e53u     /* "SNUR" */

void lark_failsafe_clear(void)
{
    MARK[0] = 0;
    MARK[1] = 0;
}

/* From crt0 once the watchdog is armed: registers and the stack only */
void lark_failsafe_boot(void)
{
    if (MARK[0] == MARK_MAGIC && MARK[1] == ~MARK_MAGIC) {
        lark_failsafe_clear();
        lark_power_cut();
    }
    MARK[0] = MARK_MAGIC;
    MARK[1] = ~MARK_MAGIC;
}
#endif

void system_init(void)
{
    boot_mode_update();
    systick_reload();
    reg_writef(CM_SYSTICK_CSR, CLKSOURCE(BV_CM_SYSTICK_CSR_CLKSOURCE_CPU), ENABLE(1));
#ifdef LARK_WINDOW_NOR
    lark_remap(LARK_REMAP_WINDOW, LARK_WINDOW_BASE, LARK_WINDOW_NOR);
#endif
#ifdef LARK_DEV
    lark_dev_init();
#endif
#if CONFIG_TUNER
    fmradio_i2c_init();
#endif
}

void tick_start(unsigned int interval_in_ms)
{
    (void)interval_in_ms;           /* 1000 / HZ, as systick_reload() has it */
    systick_reload();
    reg_writef(CM_SYSTICK_CSR, TICKINT(1));
}

#ifdef LARK_RECOVERY_WATCHDOG
/* The tick feeds the watchdog only while a thread at the UI's priority gets
 * to run: one that never yields starves it, the feeds stop, and the
 * watchdog resets the player into download mode, where the dev log tells
 * where the last tick found the CPU (dev-lark.c). Without this, a spinning
 * thread hung the player with the watchdog fed.
 * Slow but progressing work (file system, metadata scans) yields within the
 * limit. */
#define HEARTBEAT_LIMIT (20 * HZ)
static volatile long heartbeat_tick;    /* 0: not started yet */
static long heartbeat_stack[DEFAULT_STACK_SIZE / sizeof(long)];

static void heartbeat_thread(void)
{
    for (;;) {
        heartbeat_tick = current_tick;
        sleep(HZ);
    }
}

void lark_heartbeat_start(void)
{
    create_thread(heartbeat_thread, heartbeat_stack, sizeof heartbeat_stack, 0,
                  "heartbeat" IF_PRIO(, PRIORITY_USER_INTERFACE) IF_COP(, CPU));
}

static void watchdog_tick(void)
{
    if (heartbeat_tick && current_tick - heartbeat_tick > HEARTBEAT_LIMIT) {
#ifdef LARK_DEV
        static bool logged;
        if (!logged) {
            logged = true;
            dev_log("HANG: no heartbeat for %ld s, watchdog feeds stopped",
                    (current_tick - heartbeat_tick) / HZ);
        }
#endif
        return;
    }
#ifdef HAVE_STUCK_UI_TRIP
    /* A deadlock leaves the heartbeat running: a key press nothing served
     * for long stops the feeds as well */
    long stuck = button_ui_stuck();
    if (stuck) {
#ifdef LARK_DEV
        static bool stuck_logged;
        if (!stuck_logged) {
            stuck_logged = true;
            dev_log("STUCK UI: a press unserved for %ld s, watchdog feeds stopped",
                    stuck);
        }
#endif
        return;
    }
#endif
    lark_watchdog_feed();
}
#endif

void systick_handler(void)
{
    boot_mode_update();
#ifdef LARK_RECOVERY_WATCHDOG
    watchdog_tick();
#endif
    call_tick_tasks();
#ifdef LARK_DEV
    lark_dev_tick();
#endif
}

/* LEFT SysTick counts, on registers alone (set_cpu_frequency()'s switch) */
static inline __attribute__((always_inline)) void systick_wait(uint32_t left)
{
    uint32_t reload = reg_readf(CM_SYSTICK_RVR, VALUE) + 1;
    uint32_t last = reg_readf(CM_SYSTICK_CVR, VALUE);

    while (left) {
        uint32_t now = reg_readf(CM_SYSTICK_CVR, VALUE);
        uint32_t step = now <= last ? last - now : last + reload - now;
        if (step >= left)
            break;
        left -= step;
        last = now;
    }
}

/* Microseconds since boot, from the tick count and SysTick's place in the
 * tick; wraps after ~71 minutes, so for differences only */
uint32_t lark_usec(void)
{
    long tick;
    uint32_t reload, now;
    do {
        tick = current_tick;
        reload = reg_readf(CM_SYSTICK_RVR, VALUE) + 1;
        now = reg_readf(CM_SYSTICK_CVR, VALUE);
    } while (tick != current_tick);
    /* a rate change shortens the reload before the count reloads */
    now = MIN(now, reload - 1);
    return (uint32_t)tick * (1000000 / HZ) + (reload - 1 - now) / (reload / (1000000 / HZ));
}

void udelay(uint32_t us)
{
    /* Per us, not per ms: us * SYSTICK_PER_MS passed 32 bits beyond ~44 ms
     * (both rates are whole MHz) */
    systick_wait(us * (FREQ / 1000000));
}

#ifdef HAVE_ADJUSTABLE_CPU_FREQ
/* The CPU's rates: a divider of the PLL, the core voltage stock uses for
 * it (normal: mbrec's, which stock's table puts below 96 MHz but which
 * every boot runs at) and PSRAM's delay chain for that voltage. The
 * config's rates must be what the dividers make. */
#define NORMAL_DIV  1                   /* /2 */
#define MAX_DIV     LARK_SYSCLK_DIV_2_3
_Static_assert(LARK_SYSCLK_HZ(NORMAL_DIV) == CPUFREQ_NORMAL &&
               CPUFREQ_NORMAL == CPU_FREQ && CPUFREQ_NORMAL <= LARK_SYSCLK_FAST_HZ,
               "CPUFREQ_NORMAL: the boot rate, PLL / (NORMAL_DIV + 1)");
_Static_assert(LARK_SYSCLK_HZ(MAX_DIV) == CPUFREQ_MAX &&
               CPUFREQ_MAX > LARK_SYSCLK_FAST_HZ,
               "CPUFREQ_MAX: the PLL through MAX_DIV, FAST set");

static const struct cpu_level {
    long hz;
    uint32_t sysclk, vdd, delay;
} cpu_levels[] = {
    { CPUFREQ_NORMAL, LARK_SYSCLK_DIV(NORMAL_DIV) | LARK_SYSCLK_PLL,
      LARK_VDD_MV(1050), LARK_PSRAM_DELAY_AB(7, 8) },
    { CPUFREQ_MAX, LARK_SYSCLK_DIV(MAX_DIV) | LARK_SYSCLK_PLL | LARK_SYSCLK_FAST,
      LARK_VDD_MV(1200), LARK_PSRAM_DELAY_AB(11, 11) },
};

/* The switch, from SRAM on registers alone: nothing in PSRAM may be
 * touched until both the voltage and the delay chain suit the new rate,
 * and the threads that boost (audio, buffering) have their stacks there;
 * nor is NOR fetched while the clock changes. VDD_DELAY: the level's
 * voltage and delay chain (their fields do not overlap); SETTLE: SysTick
 * counts for 1 us at the old rate (at a lower new one it waits longer). */
static void ICODE_ATTR __attribute__((noinline))
cpu_level_switch(uint32_t vdd_delay, uint32_t sysclk, uint32_t settle, bool up)
{
    uint32_t vdd = vdd_delay & LARK_VDD_MASK;
    uint32_t delay = vdd_delay & LARK_PSRAM_DELAY_MASK;
    if (up) {
        LARK_VDD = (LARK_VDD & ~LARK_VDD_MASK) | vdd;
        systick_wait(settle * LARK_VDD_SETTLE_US);
        LARK_PSRAM_DELAY = (LARK_PSRAM_DELAY & ~LARK_PSRAM_DELAY_MASK) | delay;
        systick_wait(settle);
    }
    LARK_SYSCLK = (LARK_SYSCLK & ~LARK_SYSCLK_MASK) | sysclk;
    if (!up) {
        LARK_PSRAM_DELAY = (LARK_PSRAM_DELAY & ~LARK_PSRAM_DELAY_MASK) | delay;
        systick_wait(settle);
        LARK_VDD = (LARK_VDD & ~LARK_VDD_MASK) | vdd;
        systick_wait(settle * LARK_VDD_SETTLE_US);
    }
}

void set_cpu_frequency(long frequency)
{
    const struct cpu_level *to = &cpu_levels[frequency >= CPUFREQ_MAX];
    if (to->hz == cpu_frequency)
        return;

    int irq = disable_irq_save();
    cpu_level_switch(to->vdd | to->delay, to->sysclk, FREQ / 1000000,
                     to->hz > cpu_frequency);
    cpu_frequency = to->hz;
    /* The new period from the next tick on. Not the count: clearing it
     * restarted the period, so switches closer than a tick apart starved
     * the tick (and the watchdog's feed) for as long as they went on. */
    systick_set_period();
    restore_irq(irq);
}
#endif

void lark_watchdog_feed(void)
{
    uint32_t v = LARK_WDT_CTL;
    if (v & LARK_WDT_ENABLE)
        LARK_WDT_CTL = (v & (LARK_WDT_ENABLE | LARK_WDT_PERIOD_MASK)) | LARK_WDT_FEED;
}

/* The words through the eFuse block's registers once the boot ROM has
 * loaded them; never word 1 (L-F-0025, L-F-0026; L-F-0055 for shipped
 * code). The read key unlocks them within a few microseconds; a few tries
 * cover a slow one. */
#define EFUSE_KEY_TRIES 5
#define EFUSE_KEY_US    2

uint32_t lark_efuse_word(int n)
{
    if (!(LARK_EFUSE_CTL & LARK_EFUSE_LOADED))
        return 0;                   /* loading them is the boot ROM's job */

    int old = disable_irq_save();
    uint32_t clken = LARK_CLKEN0;
    LARK_CLKEN0 = clken | LARK_CLKEN0_EFUSE;
    udelay(1);
    bool readable = false;
    for (int i = 0; i < EFUSE_KEY_TRIES && !readable; i++) {
        LARK_EFUSE_KEY = LARK_EFUSE_KEY_READ;
        udelay(EFUSE_KEY_US);
        readable = LARK_EFUSE_CTL & LARK_EFUSE_READABLE;
    }
    uint32_t word = readable ? LARK_EFUSE_WORD(n) : 0;
    if (!(clken & LARK_CLKEN0_EFUSE))
        LARK_CLKEN0 &= ~LARK_CLKEN0_EFUSE;
    restore_irq(old);
    return word;
}

uint32_t lark_efuse_bits(unsigned int offset, unsigned int count)
{
    unsigned int shift = offset % 32;
    uint64_t v = lark_efuse_word(offset / 32);
    if (shift + count > 32)
        v |= (uint64_t)lark_efuse_word(offset / 32 + 1) << 32;
    return (v >> shift) & ((1ull << count) - 1);
}

/* A remap entry changes only while the XIP controller fetches no code:
 * this runs from SRAM with interrupts off, and drops every cached line
 * afterwards. Changing entry 2 from code running in place corrupted the
 * code that ran next, in some layouts every boot (the Bluetooth thread
 * then looped in lark_stock_file() with a garbage length, 2026-11-05). */
__attribute__((section(".icode"), noinline))
void lark_remap(int entry, uint32_t virt, uint32_t offset)
{
    int irq = disable_irq_save();
    __asm__ volatile("dsb\n\tisb" ::: "memory");
    LARK_REMAP_VIRT(entry) = 0;
    LARK_REMAP_OFFS(entry) = offset;
    LARK_REMAP_VIRT(entry) = virt | LARK_REMAP_ON;
    __asm__ volatile("dsb" ::: "memory");
    LARK_XIP_CACHE_INV = LARK_XIP_CACHE_INV_GO;
    while (LARK_XIP_CACHE_INV & LARK_XIP_CACHE_INV_GO)
        ;
    restore_irq(irq);
}

#ifdef LARK_WINDOW_NOR
const void *lark_nor_window(uint32_t offset, uint32_t len)
{
    if (offset < LARK_WINDOW_NOR || len > LARK_WINDOW_SIZE ||
        offset - LARK_WINDOW_NOR > LARK_WINDOW_SIZE - len)
        return NULL;
    return (const void *)(LARK_WINDOW_BASE + offset - LARK_WINDOW_NOR);
}
#endif

/* The watchdog's shortest period code resets at once, into download mode or
 * a normal boot (boot_mode_update()). Asked for, so no failsafe power-off
 * follows. */
void system_reboot(void)
{
    disable_irq();
#ifdef LARK_FAILSAFE
    lark_failsafe_clear();
#endif
    LARK_WDT_CTL = LARK_WDT_ENABLE | LARK_WDT_PERIOD(LARK_WDT_RESET_NOW);
    while (1);
}

#ifdef HAVE_REBOOT_RECOVERY
/* USB download mode on the host's request (usb.c), as the debug menu's
 * entry does it: a flasher gets in without the key chord */
void system_reboot_recovery(void)
{
    lark_next_boot_download_mode();
    system_reboot();
}
#endif

void system_exception_wait(void)
{
#if !defined(LARK_DEV) || defined(LARK_FAILSAFE)
    /* The panic stays up until on/off is pressed (let go first if it was
     * held). An armed recovery watchdog, unfed with interrupts off, resets
     * the player first. */
    while (LARK_PMU_KEY & LARK_PMU_KEY_ONOFF);
    while (!(LARK_PMU_KEY & LARK_PMU_KEY_ONOFF));
#ifdef LARK_FAILSAFE
    /* Then off, as after the watchdog's reset (lark_failsafe_boot()). The
     * key is let go first: held, it would wake the player at once. */
    while (LARK_PMU_KEY & LARK_PMU_KEY_ONOFF);
    lark_failsafe_clear();
    lark_power_cut();
#endif
    /* Still on: panicf() reboots */
#endif
}

int system_memory_guard(int newmode)
{
    (void)newmode;
    return 0;
}

/* PSRAM's write-back cache. Other memory is uncached: SRAM, and NOR whose
 * XIP cache only ever holds flash contents. */
static void psram_cache_cmd(uint32_t cmd)
{
    LARK_PSRAM_CACHE_OP = cmd;
    while (LARK_PSRAM_CACHE_OP & LARK_PSRAM_CACHE_GO);
}

static void psram_cache_lines(uintptr_t a, uintptr_t end, uint32_t ops)
{
    if (a < LARK_PSRAM_BASE)
        a = LARK_PSRAM_BASE;
    if (end > LARK_PSRAM_BASE + LARK_PSRAM_SIZE)
        end = LARK_PSRAM_BASE + LARK_PSRAM_SIZE;
    for (a &= ~(uintptr_t)(CACHEALIGN_SIZE - 1); a < end; a += CACHEALIGN_SIZE)
        psram_cache_cmd((a - LARK_PSRAM_BASE) | ops |
                        LARK_PSRAM_CACHE_LINE | LARK_PSRAM_CACHE_GO);
}

void commit_dcache(void)
{
    psram_cache_cmd(LARK_PSRAM_CACHE_WB | LARK_PSRAM_CACHE_GO);
}

void commit_discard_dcache(void)
{
    psram_cache_cmd(LARK_PSRAM_CACHE_WB | LARK_PSRAM_CACHE_INV | LARK_PSRAM_CACHE_GO);
}

void commit_discard_idcache(void)
{
    commit_discard_dcache();
    asm volatile ("dsb\n\tisb" ::: "memory");
}

void commit_dcache_range(const void *base, unsigned int size)
{
    uintptr_t a = (uintptr_t)base;
    psram_cache_lines(a, a + size, LARK_PSRAM_CACHE_WB);
}

void commit_discard_dcache_range(const void *base, unsigned int size)
{
    uintptr_t a = (uintptr_t)base;
    psram_cache_lines(a, a + size, LARK_PSRAM_CACHE_WB | LARK_PSRAM_CACHE_INV);
}

/* Partial lines at either end are written back first, so data beside the
 * range survives. */
void discard_dcache_range(const void *base, unsigned int size)
{
    uintptr_t a = (uintptr_t)base, end = a + size;
    const uintptr_t mask = CACHEALIGN_SIZE - 1;
    if (a & mask)
        psram_cache_lines(a, a + 1, LARK_PSRAM_CACHE_WB | LARK_PSRAM_CACHE_INV);
    if (end & mask)
        psram_cache_lines(end - 1, end, LARK_PSRAM_CACHE_WB | LARK_PSRAM_CACHE_INV);
    psram_cache_lines(a, end, LARK_PSRAM_CACHE_INV);
}

bool dbg_ports(void)
{
    return false;
}

bool dbg_hw_info(void)
{
    return false;
}

void i2c_init(void)
{
}

/* Plugin timer: Timer 1 reloads by itself, so periods are exact; the
 * interrupt only acknowledges. A period from timer_set() takes over at the
 * next interrupt, which restarts the count with it. Timer 1's clock is
 * shared with the watchdog's block, so it is only ever switched on, never
 * reset. */
static long timer_cycles;
static bool timer_new_period;

static void timer1_restart(void)
{
    LARK_TIMER1_CTL = LARK_TIMER_CTL_STOP;
    udelay(1);
    LARK_TIMER1_LOAD = timer_cycles;
    LARK_TIMER1_CTL = LARK_TIMER_CTL_PERIODIC;
}

void timer1_irq_handler(void)
{
    if (timer_new_period) {
        timer_new_period = false;
        timer1_restart();
    } else {
        LARK_TIMER1_CTL = LARK_TIMER_CTL_PERIODIC | LARK_TIMER_CTL_EXPIRED;
    }
    if (pfn_timer != NULL)
        pfn_timer();
}

bool timer_set(long cycles, bool start)
{
    if (cycles <= 0)
        return false;
    int old = disable_irq_save();
    if (start && pfn_unregister != NULL) {
        pfn_unregister();
        pfn_unregister = NULL;
    }
    timer_cycles = cycles;
    timer_new_period = true;
    restore_irq(old);
    return true;
}

bool timer_start(void)
{
    int old = disable_irq_save();
    lark_module_clock(LARK_MODULE_TIMER, true);
    LARK_CLK_TIMER1 = 0;
    timer_new_period = false;
    timer1_restart();
    nvic_enable_irq(LARK_IRQ_TIMER1);
    restore_irq(old);
    return true;
}

void timer_stop(void)
{
    int old = disable_irq_save();
    nvic_disable_irq(LARK_IRQ_TIMER1);
    LARK_TIMER1_CTL = LARK_TIMER_CTL_STOP;
    nvic_clear_pending_irq(LARK_IRQ_TIMER1);
    restore_irq(old);
}
