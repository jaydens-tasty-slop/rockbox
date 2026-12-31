/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806 power: the battery voltage, the charger and power-off (the early
 * entry sets the recovery reason, yp4/recovery-flags-yp4.c).
 * TODO(yp4): reset (PMU 0x20 bit 7). */
#include "config.h"
#include "system.h"
#include "power.h"
#include "powermgmt.h"
#include "kernel.h"
#include "recovery-yp3.h"
#include "pmu-yp3.h"
#include "dev-yp3.h"
#include "backlight-target.h"
#include "mmio-sl6801.h"
#include "sl6801.h"
#include "poweroff-yp4.h"
#include "model-yp4.h"
#include <string.h>

/* Battery voltage, stock's fresh conversion (Y4-F-0057): 0x47 = 1, wait for
 * 0x30 bit 0, 0x47 |= 0x10, read 0x2e, 0x47 = 0, 0x30 = 1 (clears the
 * done bit); 0x2e's scale is in pmu-yp3.h. */
#define PMU30_ADC_DONE          0x01    /* PMU_REG_EVENT30, Y4-F-0057 */
#define BATTERY_MV_INITIAL      3800    /* returned until the first reading */
#define ADC_DONE_TRIES          10      /* one tick each */
#define PMU_LOCK_TRIES          50      /* one tick each */

/* TODO(yp4): the YP4's own levels and curve (product.battery: a measured
 * discharge); until then the YP3's, whose PMU converts the same way. */
unsigned short battery_level_disksafe = 3400;
unsigned short battery_level_shutoff = 3350;
unsigned short percent_to_volt_discharge[11] =
{
    3350, 3551, 3690, 3791, 3834, 3860, 3890, 3976, 4006, 4021, 4075
};
unsigned short percent_to_volt_charge[11] =
{
    3650, 3742, 3877, 3940, 3983, 4011, 4068, 4125, 4153, 4181, 4224
};

static volatile int last_battery_mv;  /* for the charger, 0 until read */

static bool pmu_lock_wait(void)
{
    for (int i = 0; i < PMU_LOCK_TRIES; i++) {
        if (yp3_pmu_try_lock())
            return true;
        sleep(1);
    }
    return false;
}

/* The button tick reads the centre key over the same bridge, so a thread with
 * the lock is not to wait for its turn: each command yields, and beside an
 * app at work a reading took 300 ms, with every shorter press lost. Audio
 * short of data still goes first. */
static int locked_priority;

static bool pmu_lock_quick(void)
{
    if (!pmu_lock_wait())
        return false;
    locked_priority = thread_set_priority(thread_self(), PRIORITY_BUFFERING);
    return true;
}

static void pmu_unlock_quick(void)
{
    int priority = locked_priority;

    yp3_pmu_unlock();
    thread_set_priority(thread_self(), priority);
}

/* Returns mv when nothing was read. */
static int battery_sample(int mv)
{
    uint8_t done = 0, raw;
    bool ok;

    if (!pmu_lock_quick())
        return mv;
    ok = yp3_pmu_write(PMU_REG_47, PMU47_MEASURE_ON, PMU_POLLS);
    for (int i = 0; ok && i < ADC_DONE_TRIES; i++) {
        ok = yp3_pmu_read(PMU_REG_EVENT30, PMU_POLLS, &done);
        if (done & PMU30_ADC_DONE)
            break;
        sleep(1);
    }
    if (ok && (done & PMU30_ADC_DONE) &&
        yp3_pmu_write(PMU_REG_47, PMU47_MEASURE_ON | PMU47_BATTERY_MEASURE,
                      PMU_POLLS) &&
        yp3_pmu_read(PMU_REG_BATTERY, PMU_POLLS, &raw))
        mv = BATTERY_MV_BASE +
             (raw & PMU2E_BATTERY_MASK) * BATTERY_UV_PER_STEP / 1000;
    yp3_pmu_write(PMU_REG_47, 0, PMU_POLLS);
    yp3_pmu_write(PMU_REG_EVENT30, PMU30_ADC_DONE, PMU_POLLS);
    pmu_unlock_quick();
    return mv;
}

int _battery_voltage(void)
{
    static int last_mv = BATTERY_MV_INITIAL;
    last_mv = battery_sample(last_mv);
    last_battery_mv = last_mv;
#ifdef YP3_DEV
    static unsigned calls;
    if (calls++ % 60u == 0)     /* the first, then about once a minute */
        dev_log("battery %d mV", last_mv);
#endif
    return last_mv;
}

/* The cable and the charger, polled by the power thread (usb_detect() runs
 * in the tick and cannot wait for the PMU bridge). VBUS: PMU[0x2a] bit 2
 * (Y4-F-0057's GUESS, as the port reads it since 12/11). At a start with the
 * cable in and each time it comes in (events: bit 3 in, bit 4 out), the
 * battery is read with the charger off: from CHARGE_RESTART_MV up it is full,
 * as long as the cable stays in. Below, it is charged until the "battery
 * full" event (PMU[0x30] bit 1, Y4-F-0126), CHARGE_STOP_MV or
 * CHARGE_LIMIT_TICKS; the voltage at which the charger ends by itself is not
 * known (Y4-F-0240). Each poll compares PMU[0x17] bit 2 with what is wanted,
 * so a failed bridge access is made good by the next. This thread owns
 * PMU[0x30] but bit 0 (the battery conversion's, read under the same lock). */
#define POWER_POLL_BUDGET       8
/* PMU_REG_CHARGE's and PMU_REG_EVENT30's bits are the SL6801's (pmu-yp3.h;
 * Y4-F-0057, Y4-F-0126), and: */
#define PMU30_CHARGE_IN         0x08
#define PMU30_CHARGE_OUT        0x10
#define PMU30_CHARGER_EVENTS \
    (PMU30_CHARGE_FULL | PMU30_CHARGE_IN | PMU30_CHARGE_OUT)
#define CHARGE_RESTART_MV       4152    /* Y4-F-0057 */
/* A safety net, read while charging, as the YP3's */
#define CHARGE_STOP_MV          4250
/* Twice the time the current takes for the capacity: it falls towards the end,
 * and the player may use some of it. PMU[0x16]: 5 mA steps (Y4-F-0057) */
#define CHARGE_MA               (((SL6806_CHARGE_CURRENT_REG & 0x7f) + 1) * 5)
#define CHARGE_LIMIT_TICKS      (2L * SL6806_CELL_MAH * 3600 / CHARGE_MA * HZ)
#define CHARGE_REST_TICKS       (5 * HZ)    /* charger off, then the reading */

static volatile bool vbus_present;
static volatile bool charging = true;   /* maybe, until the bit is read */
#ifdef YP3_DEV
/* TODO(cleanup): dev "charge=off" holds the charger off, for unattended
 * runs until a whole charge has been seen to end at "full" */
static bool dev_charge_off;
#define CHARGE_HELD (dev_charge_off || sl6806_other_model())
#else
#define CHARGE_HELD sl6806_other_model()
#endif
static long power_stack[0x400 / sizeof(long)];

bool yp4_vbus_present(void)
{
    return vbus_present;
}

unsigned int power_input_status(void)
{
    return vbus_present ? POWER_INPUT_USB_CHARGER : POWER_INPUT_NONE;
}

bool charging_state(void)
{
    return vbus_present && charging;
}

static volatile bool charger_ended;

/* PMU[0x17] bit 2 as WANTED; the caller holds the PMU lock. */
static void set_charging(bool want)
{
    uint8_t v;
    if (charger_ended)
        want = false;
    if (!yp3_pmu_read(PMU_REG_CHARGE, POWER_POLL_BUDGET, &v))
        return;
    if (want != (bool)(v & PMU17_CHARGE_ENABLE)) {
        v = want ? (v | PMU17_CHARGE_ENABLE) : (v & ~PMU17_CHARGE_ENABLE);
        if (!yp3_pmu_write(PMU_REG_CHARGE, v, POWER_POLL_BUDGET))
            return;
        dev_log("charging %s (%d mV)", want ? "on" : "off", last_battery_mv);
    }
    charging = want;
}

/* The charger off before the watchdog's reset, for good: nothing in download
 * mode ends a charge, and whether the PMU does is not known (Y4-F-0240).
 * From a crash, with interrupts masked, or the tick of a player that hangs.
 * FORCE: also with the PMU's lock taken, whose holder must not go on then:
 * its write could get this one's value. True once the bit reads clear. */
bool sl6806_charger_end(bool force)
{
    uint8_t v;
    bool off = false;
    charger_ended = true;
    if (!yp3_pmu_try_lock() && !force)
        return false;
    for (int i = 0; i < 4 && !off; i++) {
        if (!yp3_pmu_read(PMU_REG_CHARGE, PMU_POLLS, &v))
            continue;
        off = !(v & PMU17_CHARGE_ENABLE);
        if (!off)
            yp3_pmu_write(PMU_REG_CHARGE, v & ~PMU17_CHARGE_ENABLE, PMU_POLLS);
    }
    yp3_pmu_unlock();
    if (off)
        charging = false;
    return off;
}

/* Stock's charger set-up (Y4-F-0127), in its order, each register
 * (old & keep) | set: 0x16 = 0x9d, 150 mA (bit 7, 5 mA steps, from
 * Y4-F-0100's step 9; n = 29); 0x14 = 0x34 (stock's 4250 and 3300 codes);
 * 0x15 = 0x84; 0x13 bits 7:3 = 0x28; 0x17 bit 4 set, bits 3 and 0 clear;
 * 0x1c bits 7:5, 4:3, 1:0 = 1, 0, 3; 0x47 bit 0. One change from stock:
 * 0x14 bit 0, the boot reason's bit 0 (Y4-F-0003), is kept where stock's
 * whole-register write clears it. Measured 12/16: the PMU already holds
 * these values but 0x15 (Y4-F-0128). The caller holds the PMU lock. */
static const struct { uint8_t reg, keep, set; } charger_regs[] = {
    { 0x16, 0x00, SL6806_CHARGE_CURRENT_REG },
    { 0x14, 0x01, 0x34 },
    { 0x15, 0x00, 0x84 },
    { 0x13, 0x07, 0x28 },
    { 0x17, 0xe6, 0x10 },
    { 0x1c, 0x04, 0x23 },
    { 0x47, 0xff, 0x01 },
};

static bool charger_setup(void)
{
    for (unsigned i = 0; i < ARRAYLEN(charger_regs); i++) {
        uint8_t v;
        if (!yp3_pmu_read(charger_regs[i].reg, POWER_POLL_BUDGET, &v))
            return false;
        uint8_t want = (v & charger_regs[i].keep) | charger_regs[i].set;
        if (want != v) {
            dev_log("charger set-up: pmu %02x %02x -> %02x",
                    charger_regs[i].reg, v, want);
            if (!yp3_pmu_write(charger_regs[i].reg, want, POWER_POLL_BUDGET))
                return false;
        }
    }
    return true;
}

/* The battery with the charger off, 0 until it has been read */
static int rested_mv(void)
{
    static long off_since;
    static bool resting;
    if (charging || !resting) {
        off_since = current_tick;
        resting = true;
    }
    if (charging || TIME_BEFORE(current_tick, off_since + CHARGE_REST_TICKS))
        return 0;
    resting = false;
    return battery_sample(0);
}

static void power_poll(void)
{
    static bool set_up;             /* the charger's registers are written */
    static enum { JUDGE, CHARGE, FULL } state;
    static long charged_ticks, last_tick;
    uint8_t status, events = 0;
    bool was_present = vbus_present;
    int mv = 0;
    /* what the last poll left: it charges only in CHARGE */
    if (state == JUDGE && vbus_present)
        mv = rested_mv();
    /* Waits: the key's status read (button-yp4.c) has the lock every third
     * tick, and a single try per sleep(HZ / 2), 51 ticks, could meet it
     * every time */
    if (!pmu_lock_quick())
        return;
    if (!set_up && !sl6806_other_model())
        set_up = charger_setup();
    /* a failed read keeps the last state */
    if (yp3_pmu_read(PMU_REG_POWER_STATUS, POWER_POLL_BUDGET, &status))
        vbus_present = status & PMU2A_EXT_POWER;
    if (yp3_pmu_read(PMU_REG_EVENT30, POWER_POLL_BUDGET, &events) &&
        (events & PMU30_CHARGER_EVENTS))
        yp3_pmu_write(PMU_REG_EVENT30, events & PMU30_CHARGER_EVENTS,
                      POWER_POLL_BUDGET);
    if (state == CHARGE)
        charged_ticks += current_tick - last_tick;
    last_tick = current_tick;
    if (!vbus_present || !was_present ||
        (events & (PMU30_CHARGE_IN | PMU30_CHARGE_OUT))) {
        /* events alone: a short dropout, the charge's time goes on */
        if (!vbus_present)
            charged_ticks = 0;
        state = JUDGE;
    } else if (state == JUDGE && mv) {
        state = mv < CHARGE_RESTART_MV && charged_ticks < CHARGE_LIMIT_TICKS ?
                CHARGE : FULL;
        dev_log("battery %d mV with the charger off: %s", mv,
                state == CHARGE ? "to charge" : "full");
    } else if (state == CHARGE &&
               ((events & PMU30_CHARGE_FULL) ||
                last_battery_mv >= CHARGE_STOP_MV ||
                charged_ticks >= CHARGE_LIMIT_TICKS)) {
        dev_log("charged for %ld s, event %02x", charged_ticks / HZ,
                events & PMU30_CHARGE_FULL);
        state = FULL;
    }
    set_charging(state == CHARGE && !CHARGE_HELD);
    pmu_unlock_quick();
}

static void power_thread(void)
{
#ifdef YP3_DEV
    char v[4];
    dev_charge_off = dev_config("charge", v, sizeof v) && !strcmp(v, "off");
#endif
    for (;;) {
        power_poll();
        sleep(HZ / 2);
    }
}

void power_init(void)
{
    create_thread(power_thread, power_stack, sizeof power_stack, 0, "power"
                  IF_PRIO(, PRIORITY_BACKGROUND) IF_COP(, CPU));
#ifdef YP3_RECOVERY_WATCHDOG
    /* first target hook after kernel_init(): threads can be created */
    yp3_recovery_heartbeat_start();
#endif
    if (sl6806_other_model()) {
        enable_irq();
        sl6806_other_model_run();
    }
}

#if defined(YP3_DEV) && defined(YP4_REAL_POWEROFF)
/* TODO(cleanup): Y4-F-0158's measurement 2 and Y4-F-0160's reads, after
 * the watchdog stop, just before the sequence; read only */
#define CHIP_WORD(off)  REG(PMU_BASE + (off))
static void log_off_state(const uint32_t wdt_before[3])
{
    static const uint8_t regs[] = { 0x21, 0x30, 0x31, 0x4a };
    uint8_t p[sizeof regs];
    for (unsigned i = 0; i < sizeof regs; i++) {
        p[i] = 0xee;                /* read failed */
        yp3_pmu_read(regs[i], PMU_POLLS, &p[i]);
    }
    dev_log("off state: 70a4 %08lx 70ac %08lx 70bc %08lx 70d0 %08lx "
            "70d4 %08lx 70e8 %08lx 70ec %08lx",
            (unsigned long)CHIP_WORD(0xa4), (unsigned long)CHIP_WORD(0xac),
            (unsigned long)CHIP_WORD(0xbc), (unsigned long)CHIP_WORD(0xd0),
            (unsigned long)CHIP_WORD(0xd4), (unsigned long)CHIP_WORD(0xe8),
            (unsigned long)CHIP_WORD(0xec));
    dev_log("off state: 7080 %08lx 70d8 %08lx; wdt 14 18 1c %08lx %08lx "
            "%08lx, after the stop %08lx %08lx %08lx",
            (unsigned long)CHIP_WORD(0x80), (unsigned long)CHIP_WORD(0xd8),
            (unsigned long)wdt_before[0], (unsigned long)wdt_before[1],
            (unsigned long)wdt_before[2],
            (unsigned long)REG(WDT_BASE + 0x14), (unsigned long)REG(WDT_BASE + 0x18),
            (unsigned long)REG(WDT_BASE + 0x1c));
    dev_log("off state: pmu 21 30 31 4a: %02x %02x %02x %02x",
            p[0], p[1], p[2], p[3]);
}
#endif

/* A reset by the watchdog, which the ROM starts anew with 0.5 s instead of
 * 16: into what the boot reason says, the firmware with 0 */
static void __attribute__((noreturn)) watchdog_restart(void)
{
    REG(PMU_D8) &= ~PMU_D8_BIT1;
    ((void (*)(uint32_t, uint32_t, uint32_t))ROM_WDT_START)(WDT_MODE_RESET,
        ((REG(WDT_SELECTOR_A) << 8) & WDT_SELECTOR_A_MASK) |
        (REG(WDT_SELECTOR_B) & WDT_SELECTOR_B_MASK), WDT_CODE_HALF_S);
    yp3_recovery_park();
}

#ifdef YP4_REAL_POWEROFF
#ifdef YP3_WATCHDOG_POWEROFF
static void wait_dark(bool unplug) __attribute__((noreturn));
#endif

/* Y4-F-0124's power-off, on battery only */
static void __attribute__((noreturn)) switch_off(void)
{
    backlight_hw_off();
    /* the holder may sleep in battery_sample: let it finish */
    if (irq_enabled() && is_thread_context())
        pmu_lock_wait();
    else
        yp3_pmu_try_lock();
    /* The boot reason to 0 (it reads 7 while the recovery return is
     * armed), in the boot loader's order (Y4-F-0057): PMU[0x13] bits
     * 1:0, then PMU[0x14] bit 0. A power-key start then boots the
     * firmware, not download mode; if power fails to drop the
     * watchdog's reset boots the firmware too, which arms it again. */
    uint8_t v;
    if (yp3_pmu_read(PMU_REG_REASON_HI, PMU_POLLS, &v))
        yp3_pmu_write(PMU_REG_REASON_HI, v & ~PMU_REASON_HI_BITS, PMU_POLLS);
    if (yp3_pmu_read(PMU_REG_REASON_LO, PMU_POLLS, &v))
        yp3_pmu_write(PMU_REG_REASON_LO, v & ~PMU_REASON_LO_BIT, PMU_POLLS);
    disable_irq();
#ifdef YP3_WATCHDOG_POWEROFF
    /* Should power not drop, the reset that follows starts the player as
     * usual: with the marker it would come back here, over and over */
    yp3_recovery_clear_run_marker();
    if (yp3_recovery_off_fails())
        wait_dark(false);
#endif
#ifdef YP3_DEV
    const uint32_t wdt_before[3] = { REG(WDT_BASE + 0x14),
        REG(WDT_BASE + 0x18), REG(WDT_BASE + 0x1c) };
#endif
#ifdef YP3_RECOVERY_WATCHDOG
    /* The recovery watchdog off first (Y4-F-0006):
     * its reset would restart the chip if the power drops late
     * (Y4-F-0153's note (b), Y4-F-0010) */
    ((void (*)(void))ROM_WDT_STOP)();
#endif
#ifdef YP3_DEV
    log_off_state(wdt_before);
    yp4_poweroff_mark = yp4_dev_warm_mark();
    *yp4_poweroff_mark = YP4_OFF_MARK_TAG;      /* step 0 */
#endif
    yp4_poweroff_sequence();
    yp3_recovery_park();
}
#endif

#ifdef YP3_WATCHDOG_POWEROFF
/* No power-off with USB power in (Y4-F-0125). The player waits instead, dark,
 * the charger off, until that power goes, then powers off; the power key
 * (the YP4's centre) starts it. The run marker stays set and the watchdog
 * is fed: should this hang, the next start comes back here.
 * On battery (UNPLUG false) after three switch-offs that failed: there until
 * the key or USB power starts the player. */
#define OFF_POLL_US     20000
static void __attribute__((noreturn)) wait_dark(bool unplug)
{
    uint8_t v;
    bool up = false;                /* the key that led here let go */
    disable_irq();
    backlight_hw_off();
    sl6806_backlight_dark();
    yp3_usb_drop_softconn();
    sl6806_charger_end(true);
    for (;;) {
        yp3_recovery_watchdog_refresh();
        sl6801_udelay(OFF_POLL_US);
        if (!yp3_pmu_read(PMU_REG_POWER_STATUS, PMU_POLLS, &v))
            continue;
        if (unplug && !(v & PMU2A_EXT_POWER))
            switch_off();
        if (!unplug && (v & PMU2A_EXT_POWER))
            system_reboot();
        if (!(v & PMU2A_KEY_DOWN))
            up = true;
        else if (up)
            system_reboot();
    }
}

/* From system_init(), after a crash, a hang or a dead interrupt */
void yp3_power_off_after_hang(void)
{
    uint8_t v;
    /* off when it can't be read: a player on USB then only starts again */
    if (yp3_pmu_read(PMU_REG_POWER_STATUS, PMU_POLLS, &v) &&
        (v & PMU2A_EXT_POWER))
        wait_dark(true);
    switch_off();
}
#endif

/* Power-off. With USB in, a build that may power off waits for the unplug;
 * any other parks in SRAM (system-sl6801.c), IRQs masked (Y4-F-0125): the
 * recovery watchdog returns the player to download mode, or without it the
 * user resets it.
 * TODO(cleanup): YP4_REAL_POWEROFF until a hands test proves the off and the
 * power key's wake; until then every build parks. */
void power_off(void)
{
#if CONFIG_TUNER
    if (irq_enabled() && is_thread_context())
        tuner_power(false);             /* PMU output 6 with it */
#endif
#ifdef YP3_DEV
    dev_poweroff_check();
    dev_log("power_off(): USB %s", vbus_present ? "in" : "out");
#endif
#ifdef YP3_WATCHDOG_POWEROFF
    /* the holder may sleep in battery_sample: let it finish */
    if (irq_enabled() && is_thread_context()) {
        pmu_lock_wait();
        disable_irq();
        yp3_pmu_unlock();
    }
    yp3_power_off_after_hang();
#else
#ifdef YP4_REAL_POWEROFF
    if (!vbus_present)
        switch_off();
#endif
    disable_irq();
    sl6806_charger_end(true);
    yp3_recovery_park();
#endif
}

#ifdef YP3_DEV
/* TODO(cleanup): the dev warm-restart test (dev-shell-yp4.c "warmboot"):
 * the boot reason to 0 as power_off() clears it, so the recovery
 * watchdog's reset (16 s on) boots the firmware with the chip not powered
 * down, as after the power-off sequence's restart (Y4-F-0154). With
 * sd_clock_off, first the SD clock off (clock 0x41, Y4-F-0059), as the
 * sequence's clocks-off step does. */
void yp4_dev_warm_restart(bool sd_clock_off)
{
    uint8_t v;
    if (sd_clock_off)
        ((void (*)(uint32_t))ROM_CLOCK_OFF)(0x41);
    pmu_lock_wait();
    if (yp3_pmu_read(PMU_REG_REASON_HI, PMU_POLLS, &v))
        yp3_pmu_write(PMU_REG_REASON_HI, v & ~PMU_REASON_HI_BITS, PMU_POLLS);
    if (yp3_pmu_read(PMU_REG_REASON_LO, PMU_POLLS, &v))
        yp3_pmu_write(PMU_REG_REASON_LO, v & ~PMU_REASON_LO_BIT, PMU_POLLS);
    yp3_pmu_unlock();
    yp3_recovery_park();
}
#endif

/* TODO(yp4): with a boot reason armed, as power_off(). */
void system_reboot(void)
{
#ifdef YP3_WATCHDOG_POWEROFF
    disable_irq();
    yp3_recovery_clear_run_marker();
    sl6806_charger_end(true);
    watchdog_restart();
#else
    power_off();
#endif
}

/* Into the boot loader's download mode: boot reason 7, PMU[0x14] bit 0 first
 * so that it never reads 6 (Y4-F-0003), then a reset by the watchdog, which
 * the ROM starts anew with 0.5 s instead of 16. The charger goes off first:
 * nothing in download mode ends a charge. */
void system_reboot_recovery(void)
{
    uint8_t v;
#if CONFIG_TUNER
    if (irq_enabled() && is_thread_context())
        tuner_power(false);             /* PMU output 6 with it */
#endif
    if (irq_enabled() && is_thread_context())
        pmu_lock_wait();
    else
        yp3_pmu_try_lock();
    disable_irq();
    set_charging(false);
    if (yp3_pmu_read(PMU_REG_REASON_LO, PMU_POLLS, &v))
        yp3_pmu_write(PMU_REG_REASON_LO, v | PMU_REASON_LO_BIT, PMU_POLLS);
    if (yp3_pmu_read(PMU_REG_REASON_HI, PMU_POLLS, &v))
        yp3_pmu_write(PMU_REG_REASON_HI, v | PMU_REASON_HI_BITS, PMU_POLLS);
    sl6806_backlight_dark();
#ifdef YP3_WATCHDOG_POWEROFF
    yp3_recovery_clear_run_marker();    /* the host may start the firmware */
#endif
    watchdog_restart();
}

/* A fault or panic: park in SRAM (system-sl6801.c) until the user resets
 * the player. */
void system_exception_wait(void)
{
    disable_irq();
    sl6806_charger_end(true);
    sl6806_backlight_dark();
    yp3_recovery_park();
}
