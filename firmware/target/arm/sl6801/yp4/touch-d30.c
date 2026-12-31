/* SPDX-License-Identifier: GPL-2.0-or-later */
/* D30 touch panel: the device at 7-bit address 0x15 on I2C bus 1
 * (Y4-F-0202, Y4-F-0218), the bus driven as Y4-F-0137 gives it. A thread
 * reads its report every 20 ms, and every 10 ms while touched (a flick's
 * speed is read off these), 0.6 ms of bus time each, and the button tick
 * hands the latest point to Rockbox, so nothing waits in the tick; a touch
 * the thread hasn't read for TOUCH_STALE (starved by a plugin that never
 * yields) counts as lifted. It isn't read while the panel is off: the keys
 * wake it. The interrupt line (pin 45) is not used.
 *
 * GUESS, from public knowledge: the part is of Hynitron's CST816 family,
 * whose report has the finger count in byte 2, and which sleeps by itself
 * and then answers nothing until touched: no acknowledge is no touch.
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#include <stdbool.h>
#include <stdint.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "touchscreen.h"
#include "lcd.h"
#include "events.h"
#include "sl6801.h"
#include "mmio-sl6801.h"
#include "dev-yp3.h"
#include "board-sl6806.h"
#include "i2c-sl6806.h"

#define TOUCH_WRITE     (0x15u << 1)
#define TOUCH_READ      (TOUCH_WRITE | 1u)
/* The report: bytes 3 and 4 the event (bits 7:4) and X, 5 and 6 Y; X runs
 * along the panel's columns, Y along its rows (Y4-F-0218) */
#define TOUCH_REPORT    0x00u
#define TOUCH_REPORT_LEN 7
#define TOUCH_CHIP_ID   0xa7u           /* Y4-F-0202 */
#define EVENT_UP        4               /* 0 down, 8 held */

/* The pads: an output, the part's reset (low, by inference); the bus's two
 * with pull-ups (Y4-F-0202, Y4-F-0218) */
#define PIN_RUN         PIN_DESC(PAD_TOUCH_RESET, 0x0f0)
#define PIN_RESET       PIN_DESC(PAD_TOUCH_RESET, 0x0b0)
#define TOUCH_BUS_CFG   0x618u

#define START_TICKS     (HZ / 20)       /* 50 ms (Y4-F-0202) */
#ifdef TOUCH_REPORT_TICKS
#define POLL_TICKS      TOUCH_REPORT_TICKS
#else
#define POLL_TICKS      (HZ / 50)
#endif
#define TOUCH_STALE     (HZ / 4)

static volatile bool touch_down;
static volatile uint32_t touch_xy;      /* the last point: X << 16 | Y */
static volatile long touch_read_tick;   /* the thread's last read */
static volatile bool touch_off;         /* touchscreen_enable_device(false) */
static struct semaphore touch_wake;
#ifdef YP3_DEV
#define TOUCH_STACK_BYTES   2048        /* dev_log()'s line */
/* The run setting "touchlog" puts places in the log. Off by default: a
 * password typed on the screen could be read from them. */
static bool touch_log;
#else
#define TOUCH_STACK_BYTES   1024
#endif
static long touch_stack[TOUCH_STACK_BYTES / sizeof(long)];

/* The register pointer with a stop, then LEN bytes in a new transfer */
static bool touch_read(uint8_t reg, uint8_t *buf, int len)
{
    return sl6806_i2c_start(I2C1_BASE, TOUCH_WRITE) &&
           sl6806_i2c_command(I2C1_BASE, CMD_STOP, reg) &&
           sl6806_i2c_start(I2C1_BASE, TOUCH_READ) &&
           sl6806_i2c_receive(I2C1_BASE, buf, len);
}

/* Out of reset: low 10 ms, high 50 ms */
static void touch_reset(void)
{
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_RESET);
    sleep(HZ / 100 + 1);
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_RUN);
    sleep(HZ / 20 + 1);
}

static bool bus_open(void)
{
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(PIN_RUN);
    if (!sl6801_clock_gate_enable(CLK_GATE_ID_I2C1))
        return false;
    ((void (*)(uint32_t))ROM_CLOCK_ON)(CLOCK_I2C1);
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(
        PIN_DESC(PAD_TOUCH_BUS_0, TOUCH_BUS_CFG));
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(
        PIN_DESC(PAD_TOUCH_BUS_1, TOUCH_BUS_CFG));
    return sl6806_i2c_open(I2C1_BASE, RATE_188KHZ);
}

static void touch_poll(void)
{
    uint8_t rep[TOUCH_REPORT_LEN];
    bool down = false;
    int x = 0, y = 0;
    if (touch_read(TOUCH_REPORT, rep, sizeof rep) && (rep[2] & 0x0f)) {
        x = (rep[3] & 0x0f) << 8 | rep[4];
        y = (rep[5] & 0x0f) << 8 | rep[6];
        down = (rep[3] >> 4) != EVENT_UP && x < LCD_WIDTH && y < LCD_HEIGHT;
#ifdef YP3_DEV
        /* TODO(cleanup): the report's bytes, until its format is proven */
        if (touch_log && !touch_down)
            dev_log("touch report %02x %02x %02x %02x %02x %02x %02x", rep[0],
                    rep[1], rep[2], rep[3], rep[4], rep[5], rep[6]);
#endif
    }
#ifdef YP3_DEV
    if (touch_log && down != touch_down)
        dev_log("touch %s at %d,%d", down ? "down" : "up", x, y);
#endif
    if (down)
        touch_xy = (uint32_t)x << 16 | y;
#ifdef HAVE_TOUCH_FLING
    if (down)
        touchscreen_track(x, y, lcd_usec(), !touch_down);
    else if (touch_down)
        touchscreen_track_end(lcd_usec());
#endif
    touch_read_tick = current_tick;     /* first: the tick reads them alone */
    touch_down = down;
}

static void touch_thread(void)
{
    sleep(START_TICKS);
    touch_reset();
    uint8_t id = 0;
    bool ok = touch_read(TOUCH_CHIP_ID, &id, 1);
    dev_log("touch: %s, chip id %02x", ok ? "up" : "no answer", id);
    (void)ok;
    while (1) {
        if (touch_off || !lcd_active()) {
            touch_down = false;         /* a touch held as the panel slept */
            /* Not told to sleep (0x03 to 0xe5, Y4-F-0218): the one time it
             * was, no reset on pin 48 got an answer from it again. */
            while (touch_off || !lcd_active())
                semaphore_wait(&touch_wake, TIMEOUT_BLOCK);
            touch_reset();
        } else {
            touch_poll();
            sleep(touch_down ? 0 : POLL_TICKS - 1);     /* and the rest of this tick */
        }
    }
}

static void touch_lcd_wake(unsigned short id, void *data)
{
    (void)id;
    (void)data;
    semaphore_release(&touch_wake);
}

void d30_touch_init(void)
{
    if (!bus_open()) {
        dev_log("touch: the bus did not open");
        return;
    }
#ifdef YP3_DEV
    char v[4];
    touch_log = dev_config("touchlog", v, sizeof v);
#endif
    semaphore_init(&touch_wake, 1, 0);
    add_event(LCD_EVENT_ACTIVATION, touch_lcd_wake);
    create_thread(touch_thread, touch_stack, sizeof touch_stack, 0, "touch"
                  IF_PRIO(, PRIORITY_SYSTEM) IF_COP(, CPU));
}

/* Off: nothing is read and the screen stays released */
void touchscreen_enable_device(bool en)
{
    touch_off = !en;
    if (en)
        semaphore_release(&touch_wake);
}

/* The touch now, raw: the thread's last point, or a key script's in dev
 * builds */
static bool touch_now(int *x, int *y, bool *scripted)
{
    bool down = touch_down &&
                !TIME_AFTER(current_tick, touch_read_tick + TOUCH_STALE);
    uint32_t xy = touch_xy;
    *x = xy >> 16;
    *y = xy & 0xffff;
    *scripted = false;
#ifdef YP3_DEV
    *scripted = dev_held_touch(x, y);
    if (*scripted)
        down = true;
#endif
    return down;
}

int d30_touch_buttons(int *data)
{
    int x, y;
    bool scripted;
    const bool down = touch_now(&x, &y, &scripted);
#if defined(YP3_DEV) && defined(HAVE_TOUCH_FLING)
    static bool tracked;
    if (scripted)
        touchscreen_track(x, y, lcd_usec(), !tracked);
    else if (tracked)
        touchscreen_track_end(lcd_usec());
    tracked = scripted;
#endif
    return down ? touchscreen_to_pixels(x, y, data) : 0;
}

int touchscreen_read_points_device(struct touch_point *pts, int max)
{
    int x, y;
    bool scripted;
    if (max < 1 || !touch_now(&x, &y, &scripted))
        return 0;
    pts[0] = (struct touch_point){ .x = x, .y = y, .id = 0 };
    return 1;
}
