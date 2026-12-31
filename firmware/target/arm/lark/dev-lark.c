/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Lark development builds (LARK_DEV, from the board's own switch; the shared
 * part is devlog.h): the run
 * config and the log ring sit in a RAM block that a reset into download
 * mode keeps (LARK_DEV_BLOCK). */
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "system.h"
#include "kernel.h"
#include "rbversion.h"
#include "powermgmt.h"
#include "button.h"
#include "rtc.h"
#include "timer.h"
#include "devlog.h"
#include "crc32.h"
#include "lcd.h"
#include "dev-lark.h"
#include "capture-lark.h"
#include "gpio-lark.h"
#include "lcd-tengsen.h"
#include "button-tengsen.h"
#include "boot-lark.h"
#include "core_alloc.h"
#include "load_code.h"
#include "../kernel/thread-internal.h"
#include "regs/cortex-m/cm_scb.h"
#include "regs/cortex-m/cm_systick.h"

/* Layout shared with arb (targets/ts17/devblock.py) */
#define CFG_MAGIC   0x43445354  /* "TSDC": written by the host before a run */
#define LOG_MAGIC   0x474c5354  /* "TSLG" */
#define CRUMB_MAGIC 0x43545354  /* "TSTC" */
#define LOG_OFFSET  0x200
#define BLOCK_BYTES 0x1000
#define CFG_TEXT_BYTES (LOG_OFFSET - 4)
#define RING_BYTES  (BLOCK_BYTES - LOG_OFFSET - sizeof(struct dev_log) - \
                     sizeof(struct dev_crumb))

struct dev_cfg {
    uint32_t magic;
    char text[CFG_TEXT_BYTES];  /* "key=value" lines (devlog.h, dev_shell.c) */
};

struct dev_log {
    uint32_t magic;
    uint32_t total;             /* bytes ever written; the ring keeps the last */
    uint32_t size;
    uint32_t reserved;
    char ring[];
};

/* Rewritten by every tick, at the block's end: after a hang (the recovery
 * watchdog's reset, no return line) it says where the last tick found
 * the CPU */
struct dev_crumb {
    uint32_t magic;
    uint32_t tick;
    uint32_t pc, lr;            /* the running thread's, from its exception frame */
    uint32_t in_handler;        /* the tick preempted another handler */
};

#define CFG ((volatile struct dev_cfg *)LARK_DEV_BLOCK)
#define LOG ((struct dev_log *)(LARK_DEV_BLOCK + LOG_OFFSET))
#define CRUMB ((volatile struct dev_crumb *)(LARK_DEV_BLOCK + BLOCK_BYTES - \
                                             sizeof(struct dev_crumb)))

/* Without a host config (booted by the boot chain, not arb) a dev build
 * still returns to download mode, so the host gets it back after a cold
 * boot (soak). A build for hands-on use sets 0: off the cable the return
 * reads as a crash. Any return waits for USB power: on battery there is no
 * host, and its reset would be a normal boot (system-lark.c). */
#ifndef LARK_DEFAULT_RETURN_S
#define LARK_DEFAULT_RETURN_S 90
#endif
/* In the image for the host: whether a cold boot (an alarm's wake from
 * power-off, say) comes back by itself */
const volatile unsigned lark_dev_default_return_s = LARK_DEFAULT_RETURN_S;

static char run_config[CFG_TEXT_BYTES + 1];
static uint32_t return_ticks;
static bool trace_on_return;

bool dev_config(const char *key, char *buf, size_t size)
{
    return devlog_config_find(run_config, sizeof run_config, key, buf, size);
}

void lark_dev_init(void)
{
    /* Take the host's config once, so a later boot without one (a reboot
     * during a run) does not reuse it */
    bool host = CFG->magic == CFG_MAGIC;
    if (host)
        memcpy(run_config, (const char *)CFG->text, CFG_TEXT_BYTES);
    CFG->magic = 0;

    /* A boot without one keeps the log so far */
    if (host || LOG->magic != LOG_MAGIC || LOG->size != RING_BYTES) {
        LOG->magic = LOG_MAGIC;
        LOG->total = 0;
        LOG->size = RING_BYTES;
    }
    devlog_init(&LOG->total, LOG->ring, RING_BYTES);

    char v[12];
    unsigned return_s = host ? 0 : lark_dev_default_return_s;
    if (dev_config("return", v, sizeof v))
        return_s = atoi(v);
    return_ticks = return_s * HZ;
    trace_on_return = dev_config("trace", v, sizeof v) && strcmp(v, "0");
    dev_log("Rockbox %s on " MODEL_NAME "; return after %u s%s", RBVERSION, return_s,
            host ? "" : " (no host config)");
}

void dev_feed(void)
{
#ifdef LARK_RECOVERY_WATCHDOG
    lark_watchdog_feed();
#endif
}

void dev_return(void)
{
    return_ticks = current_tick + 1;    /* the tick logs and resets */
}

extern struct frame_buffer_t lcd_framebuffer_default;

/* The last log lines before a return: when, and the framebuffer as memory
 * holds it (the cache written back, PSRAM read through its uncached view).
 * arb checks its read after the return against the CRC (CRC-32/MPEG-2), so
 * a return that spoils RAM shows there. */
static void log_return(void)
{
    const uint32_t size = LCD_FBWIDTH * LCD_FBHEIGHT * sizeof(fb_data);
    const void *fb = lcd_framebuffer_default.fb_ptr;

    dev_log("returning to download mode at tick %ld", current_tick);
#ifdef LARK_FAILSAFE
    /* a failsafe build (one under test) boots normally unasked */
    if (LARK_PMU_DET & LARK_PMU_DET_DC5V)
        lark_next_boot_download_mode();
#endif
    commit_dcache();
    dev_log("fb crc %08lx at %08lx, %lu bytes",
            (unsigned long)crc_32((const void *)lark_dma_address(fb), size, 0xffffffff),
            (unsigned long)(uintptr_t)fb, (unsigned long)size);
}

void dev_return_now(void)
{
    log_return();
    system_reboot();
    while (1);              /* system_reboot() is not declared noreturn */
}

/* The plugin or codec loaded at BUF (its header first, linked there): a
 * thread's frames in it are resolved with the module's ELF. Its bss, with
 * a plugin's thread stacks, lies within too, so an odd data word there can
 * pass for a frame. */
static bool module_address(const unsigned char *buf, size_t size, uint32_t addr)
{
    const struct lc_header *h = (const struct lc_header *)buf;
    return h->load_addr == buf && h->end_addr > buf && h->end_addr <= buf + size &&
           addr >= (uintptr_t)(h + 1) && addr < (uintptr_t)h->end_addr;
}

bool dev_code_address(uint32_t addr)
{
    extern unsigned char pluginbuf[], codecbuf[];
    return (addr >= LARK_XIP_BASE && addr < LARK_XIP_BASE + LARK_XIP_SIZE) ||
           (addr >= LARK_RAM0_BASE && addr < LARK_RAM0_BASE + LARK_RAM0_SIZE) ||
           module_address(pluginbuf, PLUGIN_BUFFER_SIZE, addr) ||
           module_address(codecbuf, CODEC_SIZE, addr);
}

/* Only the last tick's: the crumb */
unsigned dev_trace_copy(uint32_t *out, unsigned n)
{
    if (!n || CRUMB->magic != CRUMB_MAGIC)
        return 0;
    out[0] = CRUMB->pc;
    return 1;
}

/* The tick count and SysTick's progress through the current tick, which
 * counts the CPU clock down (system-lark.c) */
uint32_t dev_usec(void)
{
    long tick;
    uint32_t left;
    do {
        tick = current_tick;
        left = reg_readf(CM_SYSTICK_CVR, VALUE);
    } while (tick != current_tick);
    uint32_t per_tick = reg_readf(CM_SYSTICK_RVR, VALUE) + 1;
    return tick * (1000000 / HZ) +
           (per_tick - 1 - left) / (per_tick / (1000000 / HZ));
}

void dev_target_boot(void)
{
}

static volatile unsigned long timer_calls;

static void timer_count(void)
{
    timer_calls++;
}

/* The plugin timer's callbacks per second over S s, from one tick edge to
 * another */
static void timer_measure(long hz, long s)
{
    long t = current_tick;
    while (current_tick == t);
    unsigned long calls = timer_calls;
    t = current_tick;
    sleep(s * HZ);
    long now = current_tick;
    while (current_tick == now);
    calls = timer_calls - calls;
    long ticks = current_tick - t;
    dev_log("timer %ld Hz: %lu callbacks in %ld ticks, %lu.%03lu per s",
            hz, calls, ticks, calls * HZ / ticks,
            (unsigned long)((unsigned long long)calls * HZ * 1000 / ticks % 1000));
}

/* timer HZ [S]: S (10) s at HZ from timer_register(), then at 2 HZ through
 * timer_set_period() */
static bool sh_timer(char *arg)
{
    char *end;
    long hz = strtol(arg, &end, 10);
    long s = *end ? strtol(end, NULL, 10) : 10;
    if (hz <= 0 || hz > 50000 || s <= 0 || s > 60)
        return false;
    if (!timer_register(1, NULL, TIMER_FREQ / hz, timer_count)) {
        dev_log("timer: in use");
        return true;
    }
    timer_measure(hz, s);
    timer_set_period(TIMER_FREQ / (2 * hz));
    timer_measure(2 * hz, s);
    timer_unregister();
    return true;
}

/* cpuflip S [yield]: switch the CPU between its normal and boosted rates
 * for S s, once a tick (yield: as often as the other threads allow), then
 * back to what the boost count asks for. A stress test of the switch under
 * whatever else runs (a hang that stopped the tick was once seen). */
static bool sh_cpuflip(char *arg)
{
    char *end;
    long s = strtol(arg, &end, 10);
    bool fast = !strcmp(end, " yield");
    if (s <= 0 || s > 3600 || (*end && !fast))
        return false;
    long until = current_tick + s * HZ;
    unsigned long n = 0;
    while (TIME_BEFORE(current_tick, until)) {
        set_cpu_frequency(n++ & 1 ? CPUFREQ_NORMAL : CPUFREQ_MAX);
        if (fast)
            yield();
        else
            sleep(1);
    }
    set_cpu_frequency(get_cpu_boost_counter() ? CPUFREQ_MAX : CPUFREQ_NORMAL);
    dev_log("cpuflip: %lu switches in %ld s", n, s);
    return true;
}

/* gfx: what UI animations can afford. Rates for half a frame (76800
 * bytes) between the heap (PSRAM, cached) and the SRAM blocks no code uses
 * (RAM3, and RAM1 where the framebuffer is not), at the normal clock and
 * boosted: copies, fills, and a 3/4 horizontal scale (a cube face's). */
#define GFX_BYTES (LCD_WIDTH * LCD_HEIGHT / 2 * (int)sizeof(fb_data))

static void gfx_scale(const fb_data *src, fb_data *dst)
{
    const uint32_t du = (4 << 16) / 3;
    for (int y = 0; y < LCD_HEIGHT / 2; y++) {
        const fb_data *s = src + y * LCD_WIDTH;
        fb_data *d = dst + y * LCD_WIDTH;
        uint32_t u = 0;
        for (int x = 0; x < LCD_WIDTH * 3 / 4; x++, u += du)
            d[x] = s[u >> 16];
    }
}

/* Microseconds for OP (0 copy, 1 fill, 2 scale) from A to B, over half a
 * second from a tick's edge */
static unsigned long gfx_us(int op, void *a, void *b)
{
    long start = current_tick + 1;
    while (TIME_BEFORE(current_tick, start))
        ;
    unsigned long n = 0;
    while (TIME_BEFORE(current_tick, start + HZ / 2)) {
        if (op == 0)
            memcpy(b, a, GFX_BYTES);
        else if (op == 1)
            memset(b, 0x5a, GFX_BYTES);
        else
            gfx_scale(a, b);
        n++;
        yield();
    }
    return 500000ul / n;
}

/* The block at BASE holds what is written (some SRAM needs its clock) */
static bool gfx_ram_ok(uint32_t *base)
{
    for (int i = 0; i < GFX_BYTES / 4; i += 997)
        base[i] = 0xa5a5a5a5u ^ i;
    for (int i = 0; i < GFX_BYTES / 4; i += 997)
        if (base[i] != (0xa5a5a5a5u ^ i))
            return false;
    return true;
}

static bool sh_gfx(char *arg)
{
    (void)arg;
    int h = core_alloc(2 * GFX_BYTES);
    if (h <= 0) {
        dev_log("gfx: no heap");
        return true;
    }
    core_pin(h);
    char *p = core_get_data(h);
    const uintptr_t fb = (uintptr_t)lcd_framebuffer_default.fb_ptr;
    void *ram1 = fb >= LARK_RAM1_BASE && fb < LARK_RAM1_BASE + LARK_RAM1_SIZE ?
                 NULL : (void *)LARK_RAM1_BASE;
    void *ram3 = gfx_ram_ok((uint32_t *)LARK_RAM3_BASE) ? (void *)LARK_RAM3_BASE : NULL;
    dev_log("gfx: %d bytes; heap %08lx, RAM1 %s, RAM3 %s", GFX_BYTES,
            (unsigned long)(uintptr_t)p, ram1 ? "free" : "the framebuffer's",
            ram3 ? "works" : "does not hold data");
    static const struct { const char *what; int op, a, b; } runs[] = {
        { "copy psram->psram", 0, 0, 1 }, { "copy psram->ram1", 0, 0, 2 },
        { "copy ram1->psram", 0, 2, 0 },  { "copy ram1->ram3", 0, 2, 3 },
        { "fill psram", 1, 0, 0 },        { "fill ram1", 1, 2, 2 },
        { "scale psram->ram1", 2, 0, 2 }, { "scale ram3->ram1", 2, 3, 2 },
        { "scale psram->psram", 2, 0, 1 },
    };
    void *at[] = { p, p + GFX_BYTES, ram1, ram3 };
    for (int boost = 0; boost < 2; boost++) {
        if (boost)
            cpu_boost(true);
        for (unsigned i = 0; i < ARRAYLEN(runs); i++) {
            void *a = at[runs[i].a], *b = at[runs[i].b];
            if (!a || !b)
                continue;
            unsigned long us = gfx_us(runs[i].op, a, b);
            dev_log("gfx %s MHz: %s %lu us (%lu MB/s)", boost ? "boosted" : "normal",
                    runs[i].what, us, (unsigned long)GFX_BYTES / us);
        }
        if (boost)
            cpu_boost(false);
    }
    core_free(h);
    return true;
}

/* reg ADDR [VALUE]: a peripheral register's word, or write one and read it
 * back. Peripheral space only (0x40000000-0x5fffffff), word aligned. */
static bool sh_reg(char *arg)
{
    char *end;
    unsigned long addr = strtoul(arg, &end, 16);
    if (end == arg || (*end && *end != ' ') || (addr & 3) ||
        addr < 0x40000000ul || addr > 0x5ffffffcul)
        return false;
    volatile uint32_t *reg = (volatile uint32_t *)addr;
    if (*end) {
        char *val = end + 1;
        unsigned long v = strtoul(val, &end, 16);
        if (end == val || *end)
            return false;
        uint32_t old = *reg;
        *reg = v;
        dev_log("reg %08lx: %08lx -> %08lx (read back %08lx)", addr,
                (unsigned long)old, v, (unsigned long)*reg);
    } else {
        dev_log("reg %08lx: %08lx", addr, (unsigned long)*reg);
    }
    return true;
}

/* panel CMD [BYTE...] (hex): one command and its parameters to the panel
 * (frame-rate experiments: sh=panel fd 06 08;panel b1 5f 12 01;panel fd fa fc) */
static bool sh_panel_read(char *arg)
{
    /* panel read CMD LEN [TIMING] (hex, decimal, hex) */
    char *end;
    const unsigned long cmd = strtoul(arg, &end, 16);
    const long len = strtol(end, &end, 10);
    const unsigned long timing = strtoul(end, NULL, 16);
    uint8_t b[8];
    char hex[3 * sizeof b + 1] = "";
    if (cmd > 0xff || len < 1 || len > (long)sizeof b)
        return false;
    lcd_dev_read(cmd, b, len, timing);
    for (int i = 0; i < len; i++)
        snprintf(hex + 3 * i, sizeof hex - 3 * i, " %02x", b[i]);
    dev_log("panel read %02lx, timing %08lx:%s", cmd, timing, hex);
    return true;
}

static bool sh_panel(char *arg)
{
    uint8_t b[17];
    int n = 0;
    if (!strncmp(arg, "read ", 5))
        return sh_panel_read(arg + 5);
    while (*arg && n < (int)sizeof b) {
        char *end;
        unsigned long v = strtoul(arg, &end, 16);
        if (end == arg || v > 0xff)
            return false;
        b[n++] = v;
        for (arg = end; *arg == ' '; arg++)
            ;
    }
    if (!n)
        return false;
    const unsigned long us = lcd_dev_command(b[0], b + 1, n - 1);
    dev_log("panel %02x, %d bytes; refresh %lu us (%lu.%lu Hz)", b[0], n - 1, us,
            us ? 1000000 / us : 0, us ? 10000000 / us % 10 : 0);
    return true;
}

#ifdef HAVE_LCD_VSCROLL_SWITCH
static bool sh_vscroll(char *arg)
{
    /* vscroll 0|1|2: lists drawn whole, moved with the panel's own scroll, or
     * that at 60 Hz (lcd.h); the frames moved since the last look */
    extern int lcd_dev_moved;
    if (*arg)
        lcd_vscroll_set_way(atoi(arg));
    dev_log("vscroll: %d, %d moved frames", lcd_vscroll_way, lcd_dev_moved);
    lcd_dev_moved = 0;
    return true;
}
#endif

static bool sh_fmmon(char *arg)
{
    /* fmmon: the capture's counts, in the YP3's fields */
    (void)arg;
    struct lark_capture_counts c;
    lark_capture_counts(&c);
    dev_log("fmmon: periods=%u consumed=%u over=%u under=%u",
            c.periods, c.consumed, c.over, c.under);
    return true;
}

#ifdef HAVE_TOUCHSCREEN
static bool sh_touch(char *arg)
{
    /* touch [S]: the touch part's reports by number of points; S: trace
     * them for S seconds first (how many fingers does it track at once?) */
    tengsen_touch_dev(atoi(arg));
    return true;
}

#ifdef TOUCHSCREEN_POINTS
static bool sh_points(char *arg)
{
    /* points S: record S seconds of touchscreen_read_points() from the
     * button tick's context (fingers, or a key script's @X:Y&X2:Y2);
     * points: what it saw */
    tengsen_points_dev(atoi(arg));
    return true;
}
#endif
#endif

#ifdef HAVE_THREAD_CPU_ACCOUNTING
/* CPU time per thread: switch_thread() charges the time since its last call
 * to the thread it leaves (slot MAXTHREADS: the scheduler with its idle
 * loop). Interrupts count for the thread they interrupted. */
unsigned long lark_idle_us;
static unsigned long thread_us[MAXTHREADS + 1], account_t0;

void thread_cpu_account(int slot)
{
    unsigned long now = lark_usec();
    thread_us[slot < 0 ? MAXTHREADS : slot] += now - account_t0;
    account_t0 = now;
}

static bool sh_load(char *arg)
{
    /* load [S]: idle (WFI) and each thread's share, from 0.5 %, of S (2) s;
     * its lines as the YP3's */
    static unsigned long before[MAXTHREADS + 1];
    const int secs = *arg ? atoi(arg) : 2;
    if (secs <= 0)
        return false;
    memcpy(before, thread_us, sizeof before);
    unsigned long idle = lark_idle_us, all = lark_usec();
    sleep(secs * HZ);
    all = lark_usec() - all;
    idle = lark_idle_us - idle;
    const unsigned long mil = all / 1000;
    dev_log("load %lu ms: idle %lu.%lu%% at %ld MHz", mil,
            idle / mil / 10, idle / mil % 10, cpu_frequency / 1000000);
    for (int i = 0; i <= MAXTHREADS; i++) {
        unsigned long us = thread_us[i] - before[i];
        if (i == MAXTHREADS)
            us -= idle;
        if (us / mil < 5)
            continue;
        const char *name = i == MAXTHREADS ? "(scheduler)" :
                           __thread_slot_entry(i)->name;
        dev_log("  %-12s %2lu.%lu%%", name ? name : "?",
                us / mil / 10, us / mil % 10);
    }
    return true;
}
#endif

static const struct dev_cmd cmds[] = {
#ifdef HAVE_THREAD_CPU_ACCOUNTING
    { "load",      sh_load,       "load [S]" },
#endif
    { "reg",       sh_reg,        "reg ADDR [VALUE] (hex)" },
    { "timer",     sh_timer,      "timer HZ [S]" },
    { "cpuflip",   sh_cpuflip,    "cpuflip S [yield]" },
    { "gfx",       sh_gfx,        "gfx" },
    { "panel",     sh_panel,      "panel CMD [BYTE...] | read CMD LEN [TIMING] (hex)" },
#ifdef HAVE_LCD_VSCROLL_SWITCH
    { "vscroll",   sh_vscroll,    "vscroll [0|1|2]" },
#endif
    { "fmmon",     sh_fmmon,      "fmmon" },
#ifdef HAVE_TOUCHSCREEN
    { "touch",     sh_touch,      "touch [S]" },
#ifdef TOUCHSCREEN_POINTS
    { "points",    sh_points,     "points [S]" },
#endif
#endif
};

const struct dev_cmd *dev_target_cmd(size_t i)
{
    return i < ARRAYLEN(cmds) ? &cmds[i] : NULL;
}

/* From the tick: the running thread's pc and lr from its exception frame
 * (threads run on PSP), then return addresses on its stack above it */
static void log_interrupted(void)
{
    const uint32_t *psp;
    char prefix[48];
    __asm__ volatile("mrs %0, psp" : "=r"(psp));
    snprintf(prefix, sizeof prefix, "interrupted: pc %08lx lr %08lx",
             (unsigned long)psp[6], (unsigned long)psp[5]);
    dev_log_returns(prefix, psp + 8, psp + 128, 8);
}

/* Faults. Unhandled they spin in UIE with the tick stopped, and the
 * recovery watchdog's reset then leaves no trace of them. Here: the fault
 * status and the faulting context's frame to the log, then the return. */
struct fault_frame {
    uint32_t r0, r1, r2, r3, r12, lr, pc, xpsr;
};

void lark_dev_fault(const struct fault_frame *f, uint32_t exc_return)
{
    uint32_t ipsr;
    __asm__ volatile("mrs %0, ipsr" : "=r"(ipsr));
    dev_log("FAULT %lu: pc %08lx lr %08lx xpsr %08lx sp %08lx; cfsr %08lx "
            "hfsr %08lx mmfar %08lx bfar %08lx; r0 %08lx r1 %08lx r2 %08lx "
            "r3 %08lx r12 %08lx", (unsigned long)(ipsr & 0x1ff),
            (unsigned long)f->pc, (unsigned long)f->lr, (unsigned long)f->xpsr,
            (unsigned long)(uintptr_t)f, (unsigned long)reg_read(CM_SCB_CFSR),
            (unsigned long)reg_read(CM_SCB_HFSR),
            (unsigned long)reg_read(CM_SCB_MMFAR),
            (unsigned long)reg_read(CM_SCB_BFAR), (unsigned long)f->r0,
            (unsigned long)f->r1, (unsigned long)f->r2, (unsigned long)f->r3,
            (unsigned long)f->r12);
    /* the frame is 8 words, 26 with the FPU's (EXC_RETURN bit 4 clear) */
    const uint32_t *sp = (const uint32_t *)(f + 1) + (exc_return & 0x10 ? 0 : 18);
    dev_log_returns("fault stack", sp, sp + 128, 10);
    dev_return_now();
}

/* The frame is on the stack the faulting code ran on: EXC_RETURN bit 2.
 * UIE comes here too (system-arm-micro.c). */
void __attribute__((naked)) lark_dev_fault_entry(void)
{
    __asm__ volatile(
        "tst    lr, #4      \n"
        "ite    eq          \n"
        "mrseq  r0, msp     \n"
        "mrsne  r0, psp     \n"
        "mov    r1, lr      \n"
        "b      lark_dev_fault\n");
}

void hardfault_handler(void) __attribute__((naked, alias("lark_dev_fault_entry")));
void memmanage_handler(void) __attribute__((naked, alias("lark_dev_fault_entry")));
void busfault_handler(void) __attribute__((naked, alias("lark_dev_fault_entry")));
void usagefault_handler(void) __attribute__((naked, alias("lark_dev_fault_entry")));

#define BATTERY_LOG_TICKS (30 * HZ)

void lark_dev_tick(void)
{
    const uint32_t *psp;
    __asm__ volatile("mrs %0, psp" : "=r"(psp));    /* threads run on PSP */
    CRUMB->magic = CRUMB_MAGIC;
    CRUMB->tick = current_tick;
    CRUMB->pc = psp[6];
    CRUMB->lr = psp[5];
    CRUMB->in_handler = !reg_readf(CM_SCB_ICSR, RETTOBASE);

    if (current_tick % BATTERY_LOG_TICKS == 0) {
        struct tm tm;
        rtc_read_datetime(&tm);
        dev_log("t %ld s: battery %d mV, %d%%; %04d-%02d-%02d %02d:%02d:%02d; "
                "%ld MHz",
                current_tick / HZ, battery_voltage(), battery_level(),
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
                tm.tm_hour, tm.tm_min, tm.tm_sec, FREQ / 1000000);
    }

    if (return_ticks && current_tick >= (long)return_ticks &&
        (LARK_PMU_DET & LARK_PMU_DET_DC5V)) {
        return_ticks = 0;
        log_return();
        if (trace_on_return) {
            log_interrupted();
            dev_thread_trace_all();
        }
        system_reboot();
    }
}
