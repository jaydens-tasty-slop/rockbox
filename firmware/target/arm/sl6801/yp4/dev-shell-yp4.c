/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The dev shell's target part (devlog.h): boot tasks, and the commands these
 * boards have of dev-shell-yp3.c's */
#include "config.h"
#include "devlog.h"
#include "kernel.h"
#include "thread.h"
#include "button.h"
#include "lcd.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "poweroff-yp4.h"
#if CONFIG_TUNER
#include "dev-fm-yp3.h"
#endif
#ifdef HAVE_BLUETOOTH
#include "bt-yp3.h"
#endif

#if defined(YP3_DEV)
extern void yp3_dev_thread_load(int secs);

/* TODO(cleanup): "offunplug=S": the power-off hands test: once USB is
 * out (a real unplug), S seconds later a clean shutdown (SYS_POWEROFF);
 * with USB in nothing happens */
extern bool yp4_vbus_present(void);
static int offunplug_after;
static long offunplug_stack[DEFAULT_STACK_SIZE / sizeof(long)];

static void offunplug_thread(void)
{
    while (yp4_vbus_present())
        sleep(HZ / 4);
    dev_log("offunplug: USB out, shutdown in %d s", offunplug_after);
    sleep(offunplug_after * HZ);
    if (yp4_vbus_present()) {
        dev_log("offunplug: USB back, no shutdown");
    } else {
        dev_log("offunplug: posting SYS_POWEROFF");
        button_queue_post(SYS_POWEROFF, 0);
    }
    thread_exit();
}

/* TODO(cleanup): "warmboot=S[,sdoff]": S s after boot, a restart into the
 * firmware without powering down (yp4_dev_warm_restart); the boot after it
 * sees the mark and does not restart again, so its own timed return ends
 * the run. */
#define WARM_MARK 0x4d524157u   /* bytes "WARM" */
extern void yp4_dev_warm_restart(bool sd_clock_off);
static int warm_after;
static bool warm_sd_off;
static long warm_stack[DEFAULT_STACK_SIZE / sizeof(long)];

static void warm_thread(void)
{
    sleep(warm_after * HZ);
    *yp4_dev_warm_mark() = WARM_MARK;
    dev_log("warmboot: restart%s; the watchdog resets in ~16 s",
            warm_sd_off ? ", SD clock off" : "");
    yp4_dev_warm_restart(warm_sd_off);
}
#endif

void dev_target_boot(void)
{
#if defined(YP3_DEV)
    char v[16];
#ifdef YP4_REAL_POWEROFF
    /* the power-off's progress mark (poweroff-yp4.h): where a run that
     * did not cut the power got to */
    volatile uint32_t *off = yp4_dev_warm_mark();
    if ((*off & 0xffff0000u) == YP4_OFF_MARK_TAG) {
        dev_log("power-off marks: the last step %lu, 0x400f70d0 low byte "
                "%02lx", (unsigned long)(*off & 0xffu),
                (unsigned long)((*off >> 8) & 0xffu));
        *off = 0;
    }
#endif
    if (dev_config("warmboot", v, sizeof v)) {
        volatile uint32_t *mark = yp4_dev_warm_mark();
        if (*mark == WARM_MARK) {
            *mark = 0;
            dev_log("warmboot: the restart's boot; no restart");
        } else {
            warm_after = atoi(v);
            warm_sd_off = strstr(v, "sdoff") != NULL;
            create_thread(warm_thread, warm_stack, sizeof warm_stack, 0,
                          "yp4 warm" IF_PRIO(, PRIORITY_USER_INTERFACE)
                          IF_COP(, CPU));
        }
    }
    if (dev_config("offunplug", v, sizeof v)) {
        offunplug_after = atoi(v);
        create_thread(offunplug_thread, offunplug_stack,
                      sizeof offunplug_stack, 0, "yp4 offunplug"
                      IF_PRIO(, PRIORITY_USER_INTERFACE) IF_COP(, CPU));
    }
#endif
}

#ifdef HAVE_BLUETOOTH
static bool sh_bt(char *arg)
{
    return bt_yp3_dev_cmd(arg);
}
#endif

#if defined(YP3_DEV)
static bool sh_load(char *arg)
{
    /* load [SECS]: idle (WFI) and per-thread shares of SECS (2) s */
    yp3_dev_thread_load(*arg ? atoi(arg) : 2);
    return true;
}
#endif

#ifdef HAVE_LCD_VSCROLL_SWITCH
extern int lcd_dev_moved;
extern void lcd_dev_te(int n), lcd_dev_scroll_test(int rows, int n);

static bool sh_vscroll(char *arg)
{
    /* vscroll 0|1: lists drawn whole, or moved with the panel's own scroll; the
     * frames moved since the last look */
    if (*arg)
        lcd_vscroll_set_way(atoi(arg));
    dev_log("vscroll: %d, %d moved frames", lcd_vscroll_way, lcd_dev_moved);
    lcd_dev_moved = 0;
    return true;
}

static bool sh_te(char *arg)
{
    lcd_dev_te(*arg ? MIN(atoi(arg), 1000) : 100);
    return true;
}

static bool sh_vstest(char *arg)
{
    const char *n = strchr(arg, ' ');
    lcd_dev_scroll_test(*arg ? atoi(arg) : 24, n ? MIN(atoi(n), 1200) : 300);
    return true;
}
#endif

static const struct dev_cmd cmds[] = {
#ifdef HAVE_LCD_VSCROLL_SWITCH
    { "vscroll",   sh_vscroll,     DEV_USAGE("vscroll [0|1]") },
    { "te",        sh_te,          DEV_USAGE("te [N] (the panel's refresh pulses)") },
    { "vstest",    sh_vstest,      DEV_USAGE("vstest [ROWS [STEPS]]") },
#endif
#if CONFIG_TUNER
    { "fm",        yp3_dev_fm,     DEV_USAGE("fm KHZ|off") },
    { "fmregs",    yp3_dev_fmregs, DEV_USAGE("fmregs") },
    { "fmgain",    yp3_dev_fmgain, DEV_USAGE("fmgain N") },
    { "fmmon",     yp3_dev_fmmon,  DEV_USAGE("fmmon") },
#endif
#ifdef HAVE_BLUETOOTH
    { "bt",        sh_bt,          DEV_USAGE("bt rf|sbc|ctrl|hci ...") },
#endif
#if defined(YP3_DEV)
    { "load",      sh_load,        DEV_USAGE("load [S]") },
#endif
    { NULL, NULL, NULL },   /* a build may have none */
};

const struct dev_cmd *dev_target_cmd(size_t i)
{
    return i < ARRAYLEN(cmds) - 1 ? &cmds[i] : NULL;
}
