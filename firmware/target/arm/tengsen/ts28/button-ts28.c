/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * TS28 keys: five on the ladder and the on/off key (button-tengsen.c reads
 * them; Lark fact L-F-0031, levels measured 2026-11-18). The touch panel's
 * controller: a FocalTech FT5x06-family part (GUESS) at 0x38 on the
 * board's I2C bus (Lark facts L-F-0032, L-F-0033). Its ID registers read
 * chip 0x00, firmware 0x00, vendor 0x62 (FocalTech's own parts give vendor
 * 0x11): a compatible part (GUESS).
 *
 * Reports are in panel pixels, upright (taps at the corners and a drag,
 * 2026-11-18). The part pulses INT low for a report, too briefly for a tick
 * to see it reliably (taps went missing): INT's falling edge is latched, and
 * its interrupt wakes a thread that reads the report over I2C (not possible
 * from an interrupt). While a touch is down and the part falls quiet, the
 * button tick wakes the thread too, so a missed lift still ends it.
 */
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "system.h"
#include "button.h"
#include "touchscreen.h"
#include "kernel.h"
#include "devlog.h"
#include "gpio-lark.h"
#include "i2c-lark.h"
#include "i2c-tengsen.h"
#include "button-tengsen.h"

#define TOUCH_ADDR          0x38
#define TOUCH_INT_PAD       0x800   /* a pull-up (inferred; L-F-0032). Stock also sets
                                     * bit 5, meaning unknown: edges latch without it */
/* The reset and start-up are ours, and work on the TS28 (touch up at every
 * boot). Stock's are shorter (L-F-0057): 20 ms low, then 5 ms before the
 * interrupt is enabled */
#define TOUCH_RESET_US      5000    /* low this long */
#define TOUCH_START         (HZ * 3 / 10)   /* then the bus quiet (touch_reset()) */
#define TOUCH_REPORT        0x02    /* points, X high, X low, Y high, Y low */
#define TOUCH_POWER_MODE    0xa5
#define TOUCH_HIBERNATE     0x03    /* woken by a reset (L-F-0033) */
#define TOUCH_QUIET         (HZ / 20)   /* GUESS: over the part's report period */

static struct semaphore touch_wake;
/* twice the default: the touch trace's buffers and dev_log()'s formatting
 * peaked at 90% of 1 KiB (`mem`, a hands session's gestures) */
static long touch_stack[2 * DEFAULT_STACK_SIZE / sizeof(long)];
static volatile bool touch_down;
static volatile uint32_t touch_xy;  /* the last report's X << 16 | Y, raw */
static volatile long touch_report_tick;

/* REG on: the part's register pointer, then a read */
static int touch_read(uint8_t reg, uint8_t *buf, int len)
{
    int r = lark_i2c_write(TENGSEN_I2C_BUS, TOUCH_ADDR, &reg, 1);
    return r < 0 ? r : lark_i2c_read(TENGSEN_I2C_BUS, TOUCH_ADDR, buf, len);
}

/* Measured steps: Back 0x0000, Play 0x083c, M 0x1084, Vol- 0x18f4,
 * Vol+ 0x2140, none 0x31b8..0x31c8; limits halfway between. Two keys
 * together read as the lower one. */
const struct tengsen_ladder_step tengsen_ladder[] =
{
    { 0x0400, BUTTON_BACK },
    { 0x0c60, BUTTON_PLAY },
    { 0x14b0, BUTTON_MENU },
    { 0x1d10, BUTTON_VOL_DOWN },
    { 0x2970, BUTTON_VOL_UP },
};
const unsigned tengsen_ladder_steps = ARRAYLEN(tengsen_ladder);

/* The bus quiet while the part starts: in its first moments it disturbs
 * it (the tuner's chip ID read, right after the boot's reset, failed with
 * a bus error one boot in six; none in 16 that waited). The part's own
 * first read waits too. */
static void touch_reset(void)
{
    lark_i2c_quiet(TENGSEN_I2C_BUS, TOUCH_START + 1);
    lark_gpio_output(LARK_PAD_KEYS, PIN_TOUCH_RESET, false);
    udelay(TOUCH_RESET_US);
    lark_gpio_set(LARK_PAD_KEYS, PIN_TOUCH_RESET, true);
}

#ifdef HAVE_DEVLOG
/* Dev: how many points the part tracks at once (touch_dev()). Reports are
 * counted by their number of points since the boot; while a trace runs,
 * each change of the number and each move of a point by TRACE_MOVE px or
 * more is logged with every point. In FocalTech's public register map the
 * points follow the count at 0x02 six bytes apart (the first at 0x03..0x06,
 * the second at 0x09..0x0c), ten at most: a report of two or more is read
 * again that far, raw each time the trace sees more points than before. */
#define TRACE_MOVE          16
#define TRACE_POINTS        10
#define TRACE_REPORT_LEN    (1 + 6 * TRACE_POINTS)  /* 0x02..0x3e */
static unsigned touch_counts[16];   /* reports by their points (0xff: 0) */
static volatile long trace_until;
static int trace_most;              /* this trace's most points */

static void touch_trace(const uint8_t *rep)
{
    static int last_n = -1, last[TRACE_POINTS][2];
    const int n = rep[0] == 0xff ? 0 : rep[0] & 0x0f;
    touch_counts[n]++;
    if (!TIME_BEFORE(current_tick, trace_until)) {
        last_n = -1;
        return;
    }
    uint8_t full[TRACE_REPORT_LEN] = { 0 };
    memcpy(full, rep, 5);
    if (n >= 2 && touch_read(TOUCH_REPORT, full, sizeof full) >= 0 && n > trace_most) {
        char hex[30 * 3 + 1];
        for (int at = 0; at < TRACE_REPORT_LEN; at += 30) {
            const int len = MIN(30, TRACE_REPORT_LEN - at);
            for (int i = 0; i < len; i++)
                snprintf(hex + 3 * i, 4, " %02x", full[at + i]);
            dev_log("touch: raw 0x%02x..0x%02x:%s", TOUCH_REPORT + at,
                    TOUCH_REPORT + at + len - 1, hex);
        }
    }
    if (n > trace_most)
        trace_most = n;
    const int shown = MIN(n, TRACE_POINTS);
    int pt[TRACE_POINTS][2];
    for (int i = 0; i < shown; i++) {
        const uint8_t *p = &full[1 + 6 * i];
        pt[i][0] = (p[0] & 0x0f) << 8 | p[1];
        pt[i][1] = (p[2] & 0x0f) << 8 | p[3];
    }
    bool moved = n != last_n;
    for (int i = 0; i < shown; i++)
        moved |= abs(pt[i][0] - last[i][0]) >= TRACE_MOVE ||
                 abs(pt[i][1] - last[i][1]) >= TRACE_MOVE;
    if (!moved)
        return;
    char pts[TRACE_POINTS * 20 + 1];
    int at = 0;
    for (int i = 0; i < shown; i++)  /* x,y (its event, its id: the high bits) */
        at += snprintf(pts + at, sizeof pts - at, " %d,%d(%02x %02x)",
                       pt[i][0], pt[i][1], full[1 + 6 * i], full[3 + 6 * i]);
    pts[at] = '\0';
    dev_log("touch: %d (%02x):%s", n, full[0], n ? pts : " none");
    last_n = n;
    memcpy(last, pt, sizeof(pt[0]) * shown);
}

void tengsen_touch_dev(int seconds)
{
    if (seconds > 0) {
        trace_most = 1;
        trace_until = current_tick + seconds * HZ;
        dev_log("touch: tracing %d s: add fingers one at a time now", seconds);
        while (TIME_BEFORE(current_tick, trace_until))
            sleep(HZ / 10);
        dev_log("touch: this trace's most points %d", trace_most);
    }
    char counts[16 * 12 + 1];
    int at = 0, most = 0;
    for (int i = 0; i < (int)ARRAYLEN(touch_counts); i++)
        if (touch_counts[i]) {
            at += snprintf(counts + at, sizeof counts - at, " %d:%u", i, touch_counts[i]);
            most = i;
        }
    counts[at] = '\0';
    dev_log("touch: reports by points since the boot:%s, most %d", counts, most);
}
#endif /* HAVE_DEVLOG */

static void touch_thread(void)
{
#ifdef HAVE_DEVLOG
    uint8_t id[3] = { 0 };      /* chip (0xa3), firmware (0xa6), vendor (0xa8) */
    int r = touch_read(0xa3, &id[0], 1);
    if (r >= 0)
        r = touch_read(0xa6, &id[1], 1);
    if (r >= 0)
        r = touch_read(0xa8, &id[2], 1);
    dev_log("touch: %s, id %02x fw %02x vendor %02x", r < 0 ? "no answer" : "up",
            id[0], id[1], id[2]);
    unsigned reports = 0;       /* in this touch, or idle ones since the last */
    long since = current_tick;
#endif
    while (1) {
        uint8_t rep[5];
        semaphore_wait(&touch_wake, TIMEOUT_BLOCK);
        if (touch_read(TOUCH_REPORT, rep, sizeof rep) < 0)
            continue;
        touch_report_tick = current_tick;
#ifdef HAVE_DEVLOG
        touch_trace(rep);
#endif
        /* points: 0, and 0xff from some parts, for none */
        bool down = (rep[0] & 0x0f) != 0 && rep[0] != 0xff;
        if (down) {
            const int x = (rep[1] & 0x0f) << 8 | rep[2];
            const int y = touchscreen_finger_y((rep[3] & 0x0f) << 8 | rep[4]);
            touch_xy = (uint32_t)x << 16 | y;
#ifdef HAVE_TOUCH_FLING
            touchscreen_track(x, y, lark_usec(), !touch_down);
#endif
        }
#ifdef HAVE_TOUCH_FLING
        else if (touch_down)
            touchscreen_track_end(lark_usec());
#endif
#ifdef HAVE_DEVLOG
        if (down != touch_down) {
            dev_log("touch %s at %lu,%lu after %u reports in %ld ticks",
                    down ? "down" : "up", (unsigned long)(touch_xy >> 16),
                    (unsigned long)(touch_xy & 0xffff), reports, current_tick - since);
            reports = 0;
            since = current_tick;
        }
        reports++;
#endif
        touch_down = down;
    }
}

static void touch_int(void)
{
    semaphore_release(&touch_wake);
}

void button_init_device(void)
{
    tengsen_ladder_init();
    tengsen_i2c_init();
    lark_gpio_input(LARK_PAD_KEYS, PIN_TOUCH_INT);
    lark_pin_mode(LARK_PAD_KEYS, PIN_TOUCH_INT, TOUCH_INT_PAD);
    lark_gpio_latch(LARK_PAD_KEYS, PIN_TOUCH_INT, LARK_PIN_EDGE_FALLING);
    touch_reset();
    semaphore_init(&touch_wake, 1, 0);
    create_thread(touch_thread, touch_stack, sizeof touch_stack, 0, "touch"
                  IF_PRIO(, PRIORITY_SYSTEM) IF_COP(, CPU));
    lark_gpio_irq(LARK_PAD_KEYS, PIN_TOUCH_INT, touch_int);
    lark_gpio_input(LARK_PAD_KEYS, PIN_PHONES);
}

/* Polled by the button tick, which debounces it */
bool headphones_inserted(void)
{
    return !lark_gpio_get(PIN_PHONES);
}

int tengsen_board_keys(void)
{
    return 0;
}

/* Off: the part hibernates; on: a reset wakes it */
void touchscreen_enable_device(bool en)
{
    if (en) {
        touch_reset();
    } else {
        static const uint8_t hibernate[] = { TOUCH_POWER_MODE, TOUCH_HIBERNATE };
        lark_i2c_write(TENGSEN_I2C_BUS, TOUCH_ADDR, hibernate, sizeof hibernate);
        touch_down = false;
    }
}

/* From the button tick. DATA: a touch's position (touchscreen.c) */
int button_read_device(int *data)
{
    int buttons = tengsen_read_keys();
    bool down = touch_down;
    if (down && TIME_AFTER(current_tick, touch_report_tick + TOUCH_QUIET))
        semaphore_release(&touch_wake);
    uint32_t xy = touch_xy;
    int x = xy >> 16, y = xy & 0xffff;
#ifdef LARK_DEV
    const bool held = dev_held_touch(&x, &y);   /* a key script's (devlog.h) */
    if (held)
        down = true;
#ifdef HAVE_TOUCH_FLING
    static bool scripted;
    if (held)
        touchscreen_track(x, y, lark_usec(), !scripted);
    else if (scripted)
        touchscreen_track_end(lark_usec());
    scripted = held;
#endif
#endif
    if (down)
        buttons |= touchscreen_to_pixels(x, y, data);
    return buttons;
}
