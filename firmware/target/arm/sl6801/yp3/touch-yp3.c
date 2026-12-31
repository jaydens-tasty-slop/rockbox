/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YP3-T28M touch panel: a CST726 at I2C address 0x15 on the FM tuner's bus
 * (I2C controller 0, set up by fmradio_i2c_init() before either is used),
 * its reset on GPIO1.6, no interrupt line in use (F-0244). A thread reads
 * the chip's report every 20 ms (stock firmware's period), and every tick
 * while a finger is down: read so seldom, the same flick was estimated at
 * half to one and a half times its speed (at 50 kHz a report takes ~2 ms,
 * too long for one tick; the bus yields meanwhile). The
 * button tick hands the latest point to Rockbox (button-yp3.c). Threads
 * are not preempted: a codec's frame or a redraw kept the thread waiting
 * for tens of ms, and a quick swipe's first report came from halfway up
 * the screen. So once a report is overdue the tick reads it, a part per
 * tick if the bus is slow (yp3_i2c_touch_tick()). A touch not read for
 * TOUCH_STALE all the same counts as lifted.
 * While the panel sleeps (lcd_sleep(), a while after the backlight went
 * off) nothing is read, so a touch then wakes nothing: the keys wake the
 * screen, and its wake (LCD_EVENT_ACTIVATION) restarts the reads. Reports
 * are in panel
 * pixels and go to the UI unchanged, no swap, mirror or scaling (stock
 * firmware's handling); GUESS: X runs along the panel's columns and Y
 * along its rows with its 36 = 00 scan (not measured). */
#include "config.h"
#include <stdbool.h>
#include <stdint.h>
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "touchscreen.h"
#include "lcd.h"
#include "events.h"
#include "fmradio_i2c.h"
#include "gpio-yp3.h"
#include "i2c-yp3.h"
#include "touch-yp3.h"
#include "dev-yp3.h"

/* Registers (F-0244); the report is in touch-yp3.h */
#define EVENT_UP            1               /* a report's: 0 down, 2 held */
#define EVENT_NONE          3               /* the state stays (F-0250) */
#define TOUCH_CHIP_ID       0xa8            /* 1 byte */
#define TOUCH_VERSION       0xa6            /* 2 bytes: firmware version */
#define TOUCH_POWER_MODE    0xa5
#define TOUCH_SLEEP         0x03            /* woken by the reset pulse alone */

/* Stock firmware's values (F-0244): the reset pulse, low 30 ms then
 * 200 ms before the first read; the poll period; a report past the panel
 * is a release, one on it is clamped to these. */
#define RESET_LOW_TICKS     (HZ * 30 / 1000 + 1)
#define RESET_START_TICKS   (HZ * 200 / 1000 + 1)
#define POLL_TICKS          (finger_down() ? 1 : TOUCH_REPORT_TICKS)
#define X_LAST              239
#define Y_LAST              319
#define X_MIN               2
#define X_MAX               236
#define Y_MIN               2
#define Y_MAX               316
#define TOUCH_STALE         (HZ / 4)

static volatile bool touch_down;
static volatile uint32_t touch_xy;          /* the last point: X << 16 | Y */
static volatile long touch_read_tick;       /* the last read */
static volatile long touch_due;             /* past this the tick reads */
static volatile bool polling;               /* the chip is up, its reports wanted */
static volatile bool sleep_wanted;          /* touchscreen_enable_device() */
static bool asleep;
/* touchscreen_enable_device(true), and the panel's wake */
static struct semaphore touch_wake;

static bool finger_down(void)
{
#ifdef YP3_DEV
    int x, y;
    if (dev_held_touch(&x, &y))     /* a key script's loads the bus as one does */
        return true;
#endif
    return touch_down;
}

/* I2C transfers and the tick's interrupt frames; dev builds' dev_log()
 * takes a 256-byte line more. TODO(cleanup): size from the OS stacks
 * screen on hardware. */
#ifdef YP3_DEV
#define TOUCH_STACK_BYTES   2048
/* The run setting "touchlog" puts places in the log. Off by default: a
 * password typed on the screen could be read from them. */
static bool touch_log;
#else
#define TOUCH_STACK_BYTES   1024
#endif
static long touch_stack[TOUCH_STACK_BYTES / sizeof(long)];

#ifdef YP3_DEV
/* REG's register pointer, then LEN bytes: two transactions, the read
 * skipped if the first is not acknowledged */
static int touch_read(uint8_t reg, uint8_t *buf, int len)
{
    yp3_i2c_lock();
    int r = fmradio_i2c_write(TOUCH_ADDR, &reg, 1);
    if (r == 0)
        r = fmradio_i2c_read(TOUCH_ADDR, buf, len);
    yp3_i2c_unlock();
    return r;
}
#endif

/* The reset pulse and the chip's start-up, with the bus held: no tuner
 * transfer while the chip starts */
static void touch_reset(void)
{
    yp3_i2c_lock();
    yp3_pin_write(PIN_OWNER_KEYS, PIN_TOUCH_RESET, false);
    sleep(RESET_LOW_TICKS);
    yp3_pin_write(PIN_OWNER_KEYS, PIN_TOUCH_RESET, true);
    sleep(RESET_START_TICKS);
    yp3_i2c_unlock();
}

void yp3_touch_report(const uint8_t *rep, uint32_t usec)
{
    bool down = false;
    int x = 0, y = 0;
    if (!polling)
        return;             /* the panel slept meanwhile */
#ifdef YP3_DEV
    if (!rep)
        dev_log("touch: no report from the bus");
#endif
    if (rep && rep[2] != 0) {
        int event = rep[3] >> 6;
        x = (rep[3] & 0x0f) << 8 | rep[4];
        y = (rep[5] & 0x0f) << 8 | rep[6];
        /* on the panel: down, held, up; event 3 moves the point and keeps
         * the state the last report left (F-0250) */
        if (x <= X_LAST && y <= Y_LAST)
            down = event == EVENT_NONE ? touch_down : event != EVENT_UP;
    }
#ifdef YP3_DEV
    if (touch_log && down != touch_down)
        dev_log("touch %s at %d,%d", down ? "down" : "up", x, y);
#endif
    if (down) {
        x = MIN(MAX(x, X_MIN), X_MAX);
        y = MIN(MAX(y, Y_MIN), Y_MAX);
        touch_xy = (uint32_t)x << 16 | y;
#ifdef HAVE_TOUCH_FLING
        touchscreen_track(x, y, usec, !touch_down);
#endif
    }
#ifdef HAVE_TOUCH_FLING
    else if (touch_down)
        touchscreen_track_end(usec);
#endif
    touch_read_tick = current_tick;
    touch_down = down;
}

static void touch_thread(void)
{
    touch_reset();
#ifdef YP3_DEV
    uint8_t id = 0, version[2] = { 0, 0 };
    int r = touch_read(TOUCH_CHIP_ID, &id, 1);
    if (r == 0)
        r = touch_read(TOUCH_VERSION, version, sizeof version);
    dev_log("touch: %s, chip id %02x, version %02x %02x",
            r ? "no answer" : "up", id, version[0], version[1]);
    char v[4];
    touch_log = dev_config("touchlog", v, sizeof v);
#endif
    while (1) {
        if (sleep_wanted != asleep) {
            polling = false;
            if (sleep_wanted) {
                static const uint8_t cmd[] = { TOUCH_POWER_MODE, TOUCH_SLEEP };
                fmradio_i2c_write(TOUCH_ADDR, cmd, sizeof cmd);
                touch_down = false;
            } else {
                touch_reset();
            }
            asleep = !asleep;
        } else if (asleep || !lcd_active()) {
            polling = false;
            touch_down = false;     /* a touch held as the panel slept */
            semaphore_wait(&touch_wake, TIMEOUT_BLOCK);
        } else {
            /* the next read is due POLL_TICKS on, the tick's one later */
            touch_due = current_tick + POLL_TICKS;
            polling = true;
            yp3_i2c_touch_read();
            sleep(POLL_TICKS - 1);      /* wakes on the tick after them */
        }
    }
}

static void touch_lcd_wake(unsigned short id, void *data)
{
    (void)id;
    (void)data;
    semaphore_release(&touch_wake);
}

void yp3_touch_init(void)
{
    yp3_pin_config(PIN_OWNER_KEYS, PIN_TOUCH_RESET);    /* high: running */
    semaphore_init(&touch_wake, 1, 0);
    add_event(LCD_EVENT_ACTIVATION, touch_lcd_wake);
    create_thread(touch_thread, touch_stack, sizeof touch_stack, 0, "touch"
                  IF_PRIO(, PRIORITY_SYSTEM) IF_COP(, CPU));
}

/* Off: the chip sleeps (nothing is read, the screen stays released); on:
 * the reset pulse wakes it. The thread does both. */
void touchscreen_enable_device(bool en)
{
    sleep_wanted = !en;
    if (en)
        semaphore_release(&touch_wake);
}

/* The touch now, raw: the last report's point, or a key script's in dev
 * builds (*held). From the button tick and touchscreen_read_points(). */
static bool touch_now(int *x, int *y, bool *held)
{
    bool down = touch_down;
    /* Unread this long (a thread that holds the bus and gets no CPU), it
     * counts as lifted, or it would repeat for good; a finger still down is
     * pressed again once a report is read */
    if (down && TIME_AFTER(current_tick, touch_read_tick + TOUCH_STALE))
        down = false;
    uint32_t xy = touch_xy;
    *x = xy >> 16;
    *y = xy & 0xffff;
    *held = false;
#ifdef YP3_DEV
    *held = dev_held_touch(x, y);               /* a key script's (devlog.h) */
    if (*held)
        down = true;
#endif
    return down;
}

int yp3_touch_buttons(int *data)
{
    int x, y;
    bool held;
    const bool due = polling && lcd_active() &&
                     TIME_AFTER(current_tick, touch_due);
    if (yp3_i2c_touch_tick(due))    /* the next, if the thread stays away */
        touch_due = current_tick + POLL_TICKS - 1;
    const bool down = touch_now(&x, &y, &held);
#if defined(YP3_DEV) && defined(HAVE_TOUCH_FLING)
    static bool scripted;
    if (held)
        touchscreen_track(x, y, lcd_usec(), !scripted);
    else if (scripted)
        touchscreen_track_end(lcd_usec());
    scripted = held;
#else
    (void)held;
#endif
    return down ? touchscreen_to_pixels(x, y, data) : 0;
}

#ifdef TOUCHSCREEN_POINTS
/* The one point the chip's report holds (F-0244), as the tick reports it */
int touchscreen_read_points_device(struct touch_point *pts, int max)
{
    int x, y;
    bool held;
    if (max < 1 || !touch_now(&x, &y, &held))
        return 0;
    pts[0] = (struct touch_point){ .x = x, .y = y, .id = 0 };
    return 1;
}
#endif
