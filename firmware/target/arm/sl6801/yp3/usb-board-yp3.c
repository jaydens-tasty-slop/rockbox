/* SPDX-License-Identifier: GPL-2.0-or-later */
/* USB board bring-up. Applies the difference between Rockbox's running state
 * and the boot ROM's working USB state (measured 2026-10-17): PMU rails 7 and
 * 0xf, clock gate 35, selector 18, 0x40000000 bits 0/6, PHY pins GPIO1.22/23
 * and the controller mode word. The ROM's own sequence also reprograms PLL2
 * and the CPU/bus dividers; USB works at our clocks, so those steps are left
 * out. */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "power.h"
#include "usb_drv.h"
#include "usb-target.h"
#include "usb-regs-yp3.h"
#include "pmu-yp3.h"
#if SL6801_CHIP != 6806
#include "gpio-yp3.h"
#else
#include "pads-sl6806.h"
#endif
#include "irq-yp3.h"
#include "dev-yp3.h"
#include "mmio-sl6801.h"


/* Settling after the gate, standing in for the ~2000-NOP wait in the ROM's
 * sequence. */
#define USB_GATE_SETTLE_US 20u

/* The supplies (PMU_USB_RAIL_*) are in pmu-yp3.h. */
#define PMU_POLL_BUDGET         64u     /* bridge busy polls per transfer */
#define PMU_SETTLE_US           50u     /* settle after each write */
/* Retries, one tick apart, to take the PMU bridge (the power thread may
 * hold it) before giving up. */
#define PMU_LOCK_ATTEMPTS       100

/* Bits of SYS_REG_00 (sl6801.h) the ROM's USB mode sets, bit 0 first. */
#define SYS_REG_00_BIT0         (1u << 0)
#define SYS_REG_00_BIT6         (1u << 6)

/* Controller registers used here besides USB_REG_POWER (sl6801.h): the
 * vendor mode word USB_MODE_WORD, whose bit 12 is set before
 * waiting ~50 ms. Bit 12 may select device mode; that is
 * unverified. */
#define USB_MODE_BIT12          (1u << 12)
#define USB_MODE_SETTLE_US      50000u

/* Waits applied by yp3_usb_board_controller_stage(): ~3 ms after SOFTCONN
 * is dropped, ~2 ms after the endpoint flushes. */
#define USB_DISCONNECT_SETTLE_US 3000u
#define USB_FLUSH_SETTLE_US      2000u


static bool prepared;



#if SL6801_CHIP == 6806
/* SL6806: the ROM's own download-mode set-up, its high-speed path, which
 * links at full speed with the controller's high-speed enable cleared:
 * clock 0x47 (bit 16 of 0x4008001c) on, 0x40000000 bits 2, 6 and 0
 * cleared, the PHY pads at cfg 0x790, vendor words +0x310,
 * +0x334 and +0x314 bit 0 set. It leaves 0x40000024, the full-speed clock
 * and +0x300 alone: after a start that changed those, the ROM's USB did not
 * come back from a watchdog reset. */
#define SYS_REG_00_BIT2         (1u << 2)
#define USB_HS_CLOCK            0x4008001c
#define USB_HS_CLOCK_ON         (1u << 16)
#define USB_PAD_CFG             0x790u
#define USB_REG_310             (USB_BASE + 0x310)
#define USB_REG_314             (USB_BASE + 0x314)
#define USB_REG_334             (USB_BASE + 0x334)
#define USB_REG_ON              (1u << 0)
#define USB_POWER_HSENAB        0x20u
#else
static bool pmu_rmw(uint8_t index, uint8_t keep, uint8_t value)
{
    uint8_t v;
    if (!yp3_pmu_read(index, PMU_POLL_BUDGET, &v) ||
        !yp3_pmu_write(index, (v & keep) | value, PMU_POLL_BUDGET))
        return false;
    sl6801_udelay(PMU_SETTLE_US);
    return true;
}

#endif

#if SL6801_CHIP == 6806
/* A watchdog reset keeps the USB words outside the CPU. The first prepare()
 * keeps what the boot left in the words the set-up changes, and
 * yp3_usb_board_restore_boot() puts that back before any return to the
 * ROM, in the ROM's own exit order. */
#define USB_DETACH_US           3000u   /* the host sees the detach first */
/* The controller's vendor words changed, in the order they are written back */
static const uint16_t usb_words[] = { 0x310, 0x314, 0x334 };
static struct {
    bool saved;
    uint8_t power;
    uint32_t sys00, hs_clock;
    uint32_t words[ARRAYLEN(usb_words)];
} boot_state;

static void usb_pads(uint32_t cfg)
{
    static const uint8_t pads[] = { PAD_USB_0, PAD_USB_1 };
    for (unsigned i = 0; i < sizeof pads; i++)
        ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_DESC(pads[i], cfg));
}

static inline uint32_t keep_bits(uint32_t now, uint32_t boot, uint32_t mask)
{
    return (now & ~mask) | (boot & mask);
}

void yp3_usb_board_restore_boot(void)
{
    if (!boot_state.saved)
        return;                 /* USB never started: nothing changed */
    REG8(USB_BASE + USB_REG_POWER) &= ~USB_POWER_SOFTCONN;
    sl6801_udelay(USB_DETACH_US);
    yp3_usb_board_irq_enable(false);
    if (sl6801_clock_gate_enable(CLK_GATE_ID_USB)) {
        for (unsigned i = 0; i < ARRAYLEN(usb_words); i++)
            REG(USB_BASE + usb_words[i]) = boot_state.words[i];
        REG8(USB_BASE + USB_REG_POWER) = boot_state.power;
    }
    sl6801_clock_gate_disable(CLK_GATE_ID_USB);
    REG(SYS_REG_00) = keep_bits(REG(SYS_REG_00), boot_state.sys00,
                                SYS_REG_00_BIT0);
    REG(SYS_REG_00) = keep_bits(REG(SYS_REG_00), boot_state.sys00,
                                SYS_REG_00_BIT6);
    REG(SYS_REG_00) = keep_bits(REG(SYS_REG_00), boot_state.sys00,
                                SYS_REG_00_BIT2);
    REG(USB_HS_CLOCK) = keep_bits(REG(USB_HS_CLOCK), boot_state.hs_clock,
                                  USB_HS_CLOCK_ON);
}
#endif

static void ICODE_ATTR usb_isr(void)
{
#ifdef YP3_DEV
    uint32_t t0 = REG(SL6801_COUNTER_LO);
    usb_drv_int();
    uint32_t us = REG(SL6801_COUNTER_LO) - t0;
    yp3_usb_stats.isr_us += us;
    if (us > yp3_usb_stats.isr_max_us)
        yp3_usb_stats.isr_max_us = us;
#else
    usb_drv_int();
#endif
}

bool yp3_usb_board_prepare(void)
{
    if (prepared)
        return true;

#if SL6801_CHIP == 6806
    /* The ROM's order: the block's gate, its clock, 0x40000000 bits 2 and 6
     * cleared, the PHY pads, bit 0 cleared, then +0x310 bit 0 and the
     * ROM's 50 ms wait. */
    if (!boot_state.saved) {
        boot_state.sys00 = REG(SYS_REG_00);
        boot_state.hs_clock = REG(USB_HS_CLOCK);
    }
    if (!sl6801_clock_gate_enable(CLK_GATE_ID_USB))
        return false;
    sl6801_udelay(USB_GATE_SETTLE_US);
    if (!boot_state.saved) {
        boot_state.power = REG8(USB_BASE + USB_REG_POWER);
        for (unsigned i = 0; i < ARRAYLEN(usb_words); i++)
            boot_state.words[i] = REG(USB_BASE + usb_words[i]);
        boot_state.saved = true;
#ifdef YP3_DEV
        /* TODO(cleanup): against the same words in the ROM's USB mode */
        dev_log("usb boot: sys00 %08lx clock %08lx power %02x",
                (unsigned long)boot_state.sys00,
                (unsigned long)boot_state.hs_clock, boot_state.power);
        for (unsigned i = 0; i < ARRAYLEN(usb_words); i++)
            dev_log("usb boot: +%03x %08lx", usb_words[i],
                    (unsigned long)boot_state.words[i]);
#endif
    }
    REG(USB_HS_CLOCK) |= USB_HS_CLOCK_ON;
    REG(SYS_REG_00) &= ~SYS_REG_00_BIT2;
    REG(SYS_REG_00) &= ~SYS_REG_00_BIT6;
    usb_pads(USB_PAD_CFG);
    REG(SYS_REG_00) &= ~SYS_REG_00_BIT0;
    REG(USB_REG_310) |= USB_REG_ON;
    sl6801_udelay(USB_MODE_SETTLE_US);
#else
    /* Supply rails as the ROM's USB mode sets them (see PMU_USB_RAIL_*).
     * Without them the PHY never attaches (2026-10-18). */
    for (int i = 0; !yp3_pmu_try_lock(); i++) {
        if (i > PMU_LOCK_ATTEMPTS)
            return false;
        sleep(1);
    }
    bool ok =
        pmu_rmw(PMU_USB_RAIL_A, PMU_USB_RAIL_A_KEEP, PMU_USB_RAIL_A_STEP1) &&
        pmu_rmw(PMU_USB_RAIL_A, PMU_USB_RAIL_A_KEEP, PMU_USB_RAIL_A_STEP2) &&
        pmu_rmw(PMU_USB_RAIL_A, PMU_USB_RAIL_A_KEEP, PMU_USB_RAIL_A_STEP3) &&
        pmu_rmw(PMU_USB_RAIL_B, PMU_USB_RAIL_B_KEEP, PMU_USB_RAIL_B_VALUE);
    yp3_pmu_unlock();
    if (!ok)
        return false;

    /* Clock gate 35 (request + ack), then selector 18 (0x12). */
    if (!sl6801_clock_gate_enable(CLK_GATE_ID_USB))
        return false;
    sl6801_udelay(USB_GATE_SETTLE_US);
    REG(CLK_SEL_12) |= CLK_SEL_ENABLE;

    /* Then the system bits and the PHY pads, in the ROM's order. */
    REG(SYS_REG_00) |= SYS_REG_00_BIT0;
    REG(SYS_REG_00) |= SYS_REG_00_BIT6;
    yp3_pin_config(PIN_OWNER_USB, PIN_USB_1_23);
    yp3_pin_config(PIN_OWNER_USB, PIN_USB_1_22);

    REG(USB_MODE_WORD) |= USB_MODE_BIT12;
    sl6801_udelay(USB_MODE_SETTLE_US);

#endif
    yp3_irq_install(USB_IRQ, usb_isr);
    yp3_irq_priority(USB_IRQ, USB_IRQ_PRIO);
    yp3_irq_install(USB_DMA_IRQ, yp3_usb_drv_dma_int);
    yp3_irq_priority(USB_DMA_IRQ, USB_IRQ_PRIO);
    dev_log("usb board: power=%02x mode=%08lx gate=%08lx",
                YP3_USB_READ8(USB_REG_POWER),
                (unsigned long)REG(USB_MODE_WORD),
                (unsigned long)REG(CLK_GATE_ACK(CLK_GATE_ID_USB)));
    prepared = true;
    return true;
}

/* After the stack has stopped (unplug): the controller's clock selector
 * and gate go off; the next prepare() turns them on again. The PMU values
 * (PMU7 may be a shared supply), the 0x40000000 bits and
 * the pads stay as set: their other users are unknown. */
void yp3_usb_board_release(void)
{
    if (!prepared)
        return;
    yp3_usb_board_irq_enable(false);
#if SL6801_CHIP == 6806
    REG(USB_HS_CLOCK) &= ~USB_HS_CLOCK_ON;
#else
    REG(CLK_SEL_12) &= ~CLK_SEL_ENABLE;
#endif
    sl6801_clock_gate_disable(CLK_GATE_ID_USB);
    prepared = false;
}

void yp3_usb_board_controller_stage(enum yp3_usb_controller_stage stage)
{
#if SL6801_CHIP == 6806
    /* The ROM's: high-speed enable off before the endpoint set-up (a 12M
     * link), +0x334 then +0x314 bit 0 just before the connect */
    if (stage == YP3_USB_CONTROLLER_DISCONNECTED)
        REG8(USB_BASE + USB_REG_POWER) &= ~USB_POWER_HSENAB;
    else {
        REG(USB_REG_334) |= USB_REG_ON;
        REG(USB_REG_314) |= USB_REG_ON;
    }
#endif
    sl6801_udelay(stage == YP3_USB_CONTROLLER_DISCONNECTED ?
           USB_DISCONNECT_SETTLE_US : USB_FLUSH_SETTLE_US);
}

/* External power (PMU[0x2a] bit 2, cached by the power thread) is the only
 * cable indication. Near full charge it reads absent for a moment (the
 * YP3-S at 4188 mV, 2026-12-18: one reading, under 0.7 s), which ended mass
 * storage mid-transfer and lost the host's mount: once seen, the cable
 * counts as out only after VBUS_OUT_TICKS without power. */
#define VBUS_OUT_TICKS  (2 * HZ)

static inline bool vbus_reading(void)
{
#if SL6801_CHIP == 6806
    return yp4_vbus_present();
#else
    return power_input_present();
#endif
}

bool yp3_usb_board_vbus_valid(void)
{
    static bool valid;
    static long last_present;
    if (vbus_reading()) {
        valid = true;
        last_present = current_tick;
    } else if (valid && TIME_AFTER(current_tick, last_present + VBUS_OUT_TICKS))
        valid = false;
    return valid;
}

void yp3_usb_board_irq_enable(bool enable)
{
    const uint32_t bits = NVIC_BIT(USB_IRQ) | NVIC_BIT(USB_DMA_IRQ);
    if (enable) {
        REG(NVIC_ICPR(USB_IRQ)) = bits;
        REG(NVIC_ISER(USB_IRQ)) = bits;
    } else {
        REG(NVIC_ICER(USB_IRQ)) = bits;
    }
}
