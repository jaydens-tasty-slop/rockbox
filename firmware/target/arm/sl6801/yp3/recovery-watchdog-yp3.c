/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "recovery-yp3.h"
#include "dev-yp3.h"
#ifdef HAVE_STUCK_UI_TRIP
#include "button.h"
#endif

/* The copied early entry armed the ~16 s hardware watchdog (and in dev
 * builds PMU reason 7) before anything else ran. Feed it once a second from
 * the kernel tick, but only while the heartbeat thread keeps running: a
 * fault/panic masks IRQs (the tick stops), and a thread that never yields
 * starves the heartbeat (it runs at the UI/playback priority), so either
 * resets the player: into ROM USB, or with YP3_WATCHDOG_POWEROFF into a
 * power-off. A deadlock where everything sleeps is caught only by its
 * signs: a key press nothing serves (HAVE_STUCK_UI_TRIP). */
/* slow but progressing work (FS, metadata scans) can take >8 s */
#define HEARTBEAT_LIMIT (20 * HZ)
static volatile long heartbeat_tick;
static long heartbeat_stack[DEFAULT_STACK_SIZE / sizeof(long)];

static void heartbeat_thread(void)
{
    for (;;) {
        heartbeat_tick = current_tick;
        sleep(HZ);
    }
}

#if SL6801_CHIP == 6806
/* Once a second after the last feed: the reset comes 16 s after that, and
 * nothing after it ends a charge. A thread that holds the PMU's lock gets
 * half of that to let go; one that hangs with it never does. */
static void end_charger(void)
{
    static unsigned tries;
    static bool ended;
    if (!ended)
        ended = sl6806_charger_end(++tries > 8);
}
#endif

static void watchdog_tick(void)
{
    static unsigned ticks;
    if (++ticks < HZ)
        return;
    ticks = 0;
#ifdef YP3_DEV
    /* Development loop: stop feeding after the configured time. */
    if (yp3_dev_return_seconds &&
        current_tick > (long)yp3_dev_return_seconds * HZ) {
        static bool logged;
        if (!logged) {
            logged = true;
            dev_log("dev return: watchdog feeds stopped at tick %ld",
                    current_tick);
            yp3_usb_drop_softconn();
#if SL6801_CHIP == 6806
            sl6806_backlight_dark();
#endif
        }
#if SL6801_CHIP == 6806
        end_charger();
#endif
        return;
    }
#ifdef DEV_SHELL_SILENCE
    /* "silence=N": back to download mode N s after the last shell command,
     * for a run with no return time whose shell or USB is lost */
    if (yp3_dev_silence_seconds &&
        current_tick - yp3_dev_heard_tick > (long)yp3_dev_silence_seconds * HZ) {
        dev_log("dev return: no shell command for %u s", yp3_dev_silence_seconds);
        yp3_dev_return_seconds = 1;
    }
#endif
#endif
    if (heartbeat_tick && current_tick - heartbeat_tick > HEARTBEAT_LIMIT) {
#ifdef YP3_DEV
        static bool logged;
        if (!logged) {
            logged = true;
            dev_log("HANG: heartbeat %ld s old, watchdog feeds stopped",
                        (current_tick - heartbeat_tick) / HZ);
        }
#endif
#if SL6801_CHIP == 6806
        /* as the dev return does: the ROM's USB needs it after the reset */
        static bool usb_dropped;
        if (!usb_dropped) {
            usb_dropped = true;
            yp3_usb_drop_softconn();
        }
        end_charger();
#endif
        return;
    }
#ifdef HAVE_STUCK_UI_TRIP
    /* A deadlock leaves the heartbeat running: a key press nothing served
     * for long stops the feeds as well */
    long stuck = button_ui_stuck();
    if (stuck) {
#ifdef YP3_DEV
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
#if SL6801_CHIP == 6806 && defined(YP3_WATCHDOG_POWEROFF)
    if (current_tick > 600 * HZ)
        yp3_recovery_clear_off_tries();     /* this start works */
#endif
    yp3_recovery_watchdog_refresh();
}

void yp3_recovery_watchdog_start(void)
{
    yp3_recovery_watchdog_refresh();
    tick_add_task(watchdog_tick);
}

/* Once threads can be created (kernel up). */
void yp3_recovery_heartbeat_start(void)
{
    create_thread(heartbeat_thread, heartbeat_stack, sizeof heartbeat_stack,
                  0, "heartbeat" IF_PRIO(, PRIORITY_USER_INTERFACE)
                  IF_COP(, CPU));
}

#ifdef YP3_WATCHDOG_POWEROFF
/* Run marker in the watchdog-retained SRAM (app.lds .yp3_retained): set
 * while the firmware runs, cleared by system_reboot() and power_off().
 * SRAM survives a watchdog reset but not a power-on or a PMU software
 * reset; PMU[0x27] reads 0x41 after either reset, so
 * it does not tell them apart. */
#define RUN_MAGIC 0x4e555259u   /* bytes "YRUN" */
#if SL6801_CHIP == 6806
/* Beside it the switch-offs that ended in a reset, and that count's inverse */
#define OFF_TRIES 2
static volatile uint32_t run_marker[4]
#else
static volatile uint32_t run_marker[2]
#endif
    __attribute__((section(".noinit.yp3_run_marker"), used, aligned(8)));
_Static_assert(sizeof run_marker == YP3_RUN_MARKER_BYTES, "retained SRAM");

void yp3_recovery_clear_run_marker(void)
{
    run_marker[0] = run_marker[1] = 0;
}

#if SL6801_CHIP == 6806
void yp3_recovery_clear_off_tries(void)
{
    run_marker[OFF_TRIES] = run_marker[OFF_TRIES + 1] = 0;
}

/* A switch-off begins. True once three in a row didn't take the power: a player
 * that crashes at every start must not go round until its cell is empty. */
bool yp3_recovery_off_fails(void)
{
    uint32_t n = run_marker[OFF_TRIES];
    n = run_marker[OFF_TRIES + 1] == ~n ? n + 1 : 1;
    run_marker[OFF_TRIES] = n;
    run_marker[OFF_TRIES + 1] = ~n;
    return n > 3;
}
#endif

void yp3_recovery_check_watchdog_reset(void)
{
    if (run_marker[0] == RUN_MAGIC && run_marker[1] == ~RUN_MAGIC)
        yp3_power_off_after_hang();
    run_marker[0] = RUN_MAGIC;
    run_marker[1] = ~RUN_MAGIC;
}
#endif
