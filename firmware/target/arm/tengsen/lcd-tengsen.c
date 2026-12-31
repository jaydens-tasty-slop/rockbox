/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The Tengsen players' LCD: a DCS-command panel on the Lark SoC's MCU-bus LCD
 * controller, 8-bit bus, RGB565, wired the same on the TS17 and the TS28
 * (Lark fact L-F-0028): reset GPIO5, TE GPIO35. Commands go by CPU writes,
 * frames by DMA. Each player's panel set-up is its own (lcd-tengsen.h).
 */
#include "config.h"
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include <string.h>
#include "gpio-lark.h"
#include "devlog.h"
#include "lcd-tengsen.h"
#ifdef HAVE_LCD_VSCROLL
#include "lcd-vscroll.h"
#endif

#define TE_TIMEOUT_US   30000       /* over the slower panel's frame (the TS28's) and a blank */
#define TE_WAIT         (HZ * 4 / 100)  /* the same in ticks: 30 ms at the least */
#define TE_POLL_US      5
#define PANEL_BUS_MODE  0x3013      /* function 0x13, pad 0x30: L-F-0028 */
#define PANEL_CS_MODE   0x3813      /* PIN_LCD_CS: pad 0x38 (L-F-0028) */
#define PANEL_BUS_TIMING 0x020202   /* LARK_LCD_CPU_CLK, stock's (fields not decoded): L-F-0028 */
#define LCD_CLK_HZ      64000000
#define LCD_DMA_CH      LARK_DMA_CH_LCD
#define FRAME_TIMEOUT_US 50000
#define FRAME_TIMEOUT    (HZ / 20)   /* the same, for a thread that yields */
#define SLEEP_SETTLE    (HZ * 12 / 100)     /* 120 ms around sleep in and out */
#define SHOW_SETTLE     (HZ / 20)           /* display-on to the picture showing */

static const uint8_t bus_pins[] = {
    PIN_LCD_CTL0, PIN_LCD_CTL1, PIN_LCD_CTL2, PIN_LCD_D0, PIN_LCD_D1, PIN_LCD_D2,
    PIN_LCD_D3, PIN_LCD_D4, PIN_LCD_D5, PIN_LCD_D6, PIN_LCD_D7,
};

/* Frames and the sleep commands take turns on the bus */
static struct mutex lcd_mtx;
static bool lcd_on = true;
static long slept_tick;
static long shown_tick;      /* the last display-on */

/* A full frame waiting for TE (start_window_at_te()) */
static struct {
    volatile bool armed;
    int x, y, width, height;
    uint32_t src;           /* its pixels (a DMA address), LCD_WIDTH apart */
} te_frame;
static struct semaphore te_started;
#ifdef HAVE_LCD_VSCROLL
/* The panel's vertical scroll (lcd_vscroll()): screen rows [top, top + rows)
 * show its memory turned by off rows, so it keeps screen row y at
 * top + (y - top + off) % rows. A new first row goes out at a TE edge, in the
 * blank before the refresh that shows it, and right behind it the rows it
 * brings in, before the scan is there: they wait for the edge as a copy
 * (send_buf), one run of the panel's memory after the other. A window of half
 * the screen and more sends all of it, unturned again.
 *
 * The panel's last row never scrolls: the TE comes as the last row of its
 * memory has been shown, so if that one scrolls the edge isn't the blank's any
 * more (the TS28's: at line 273 with 50 rows scrolled, 323 without). It goes
 * out with each step instead. */
static struct {
    struct lcd_vscroll at;
    int band_top, band_rows;    /* a step's incoming rows, not sent yet (0: none) */
    bool whole;                 /* a step was lost: send all */
    struct vs_run { int at, rows; } run[3]; /* the copy's, in the panel's memory:
                                 * a band that wraps there, the last row */
    int runs;                   /* those after the first, not sent yet */
    /* What goes out at the edge */
    uint8_t area[6], first[2];
    bool send_area;
    volatile bool send_first;
} vs;
#endif

/* Standard (MIPI DCS) commands */
#define DCS_SLPIN   0x10
#define DCS_SLPOUT  0x11
#define DCS_DISPOFF 0x28
#define DCS_DISPON  0x29
#define DCS_CASET   0x2a
#define DCS_RASET   0x2b
#define DCS_RAMWR   0x2c
#ifdef HAVE_LCD_INVERT
#define DCS_INVOFF  0x20
#define DCS_INVON   0x21
static bool lcd_inverted;
#endif

/* SLEEP_SETTLE: CAN_SLEEP, a thread, yields; otherwise it busy-waits */
static void settle(bool can_sleep)
{
    if (can_sleep)
        sleep(SLEEP_SETTLE + 1);
    else
        udelay(SLEEP_SETTLE * (1000000 / HZ));
}

static void cpu_select(uint32_t sel)
{
    LARK_LCD_CPU_CTL = (LARK_LCD_CPU_CTL & ~LARK_LCD_CPU_SEL_MASK) | sel;
}

static void panel_command(uint8_t cmd, const uint8_t *param, int len)
{
    uint32_t saved = LARK_LCD_CPU_CTL;

    cpu_select(LARK_LCD_CPU_CMD);
    LARK_LCD_DATA = cmd;
    LARK_LCD_CPU_CTL |= LARK_LCD_CPU_LATCH;
    if (len) {
        cpu_select(LARK_LCD_CPU_PARAM);
        while (len--)
            LARK_LCD_DATA = *param++;
        LARK_LCD_CPU_CTL |= LARK_LCD_CPU_LATCH;
    }
    LARK_LCD_CPU_CTL = saved;
}

static void panel_window(int x, int y, int width, int height)
{
    const int x1 = x + width - 1, y1 = y + height - 1;
    const uint8_t cols[4] = { x >> 8, x & 0xff, x1 >> 8, x1 & 0xff };
    const uint8_t rows[4] = { y >> 8, y & 0xff, y1 >> 8, y1 & 0xff };
    panel_command(DCS_CASET, cols, 4);
    panel_command(DCS_RASET, rows, 4);
    panel_command(DCS_RAMWR, NULL, 0);
}

static void panel_fill(fb_data colour)
{
    uint32_t saved = LARK_LCD_CPU_CTL;
    panel_window(0, 0, LCD_WIDTH, LCD_HEIGHT);
    cpu_select(LARK_LCD_CPU_PIXEL);
    for (int i = 0; i < LCD_WIDTH * LCD_HEIGHT; i++)
        LARK_LCD_DATA = colour;
    LARK_LCD_CPU_CTL = saved;
}

static void controller_init(void)
{
    lark_module_start(LARK_MODULE_LCD);
    LARK_CLK_LCD = ((LARK_PLL_HZ + LCD_CLK_HZ - 1) / LCD_CLK_HZ - 1) | LARK_CLK_LCD_ON;

    lark_pin_mode(LARK_PAD_LCD, PIN_LCD_CS, PANEL_CS_MODE);
    for (unsigned i = 0; i < ARRAYLEN(bus_pins); i++)
        lark_pin_mode(LARK_PAD_LCD, bus_pins[i], PANEL_BUS_MODE);
    lark_gpio_input(LARK_PAD_LCD, PIN_TE);
    /* TE's rising edge latched; it has a handler only while a frame waits */
    lark_gpio_latch(LARK_PAD_LCD, PIN_TE, LARK_PIN_EDGE_RISING);

    LARK_LCD_CPU_CTL = LARK_LCD_CPU_INIT;
    LARK_LCD_CPU_CLK = PANEL_BUS_TIMING;
    LARK_LCD_CTL = LARK_LCD_CTL_MCU_RGB565;

    lark_module_clock(LARK_MODULE_DMA, true);
}

void lcd_init_device(void)
{
    mutex_init(&lcd_mtx);
    semaphore_init(&te_started, 1, 0);
    controller_init();

    /* Reset: commands only 120 ms after it ends (the worst case for DCS
     * panels: the panel was awake) */
    lark_gpio_output(LARK_PAD_LCD, PIN_PANEL_RESET, false);
    udelay(10000);
    lark_gpio_set(LARK_PAD_LCD, PIN_PANEL_RESET, true);
    udelay(120000);

    /* The player's set-up, its sleep-out where its panel wants it */
    for (const uint8_t *p = lcd_panel_init; *p; p += 2 + p[1]) {
        panel_command(p[0], p + 2, p[1]);
        if (p[0] == DCS_SLPOUT)
            settle(false);
    }

    /* The panel keeps its memory while powered: clear it before it shows */
    panel_fill(0);
    panel_command(DCS_DISPON, NULL, 0);
#ifdef TENGSEN_SLOW_DISPLAY_ON
    settle(false);      /* the UI's first frame no sooner (panel_wake) */
#endif
    shown_tick = current_tick;
}

extern struct frame_buffer_t lcd_framebuffer_default;

static uint32_t dma_saved_ctl;     /* LARK_LCD_CPU_CTL before the frame */
static bool dma_open;              /* started, not closed yet */

/* The window's pixels, after panel_window(), by DMA: HEIGHT lines of WIDTH
 * pixels from SRC on (a DMA address), LCD_WIDTH apart. SRC must be word
 * aligned and WIDTH even. A full TS17 frame takes ~3.2 ms, the panel bus's
 * pace. */
static void dma_start(uint32_t src, int width, int height)
{
    const int line_bytes = width * sizeof(fb_data);

    dma_saved_ctl = LARK_LCD_CPU_CTL;
    dma_open = true;
    LARK_LCD_PENDING = LARK_LCD_PENDING;
    LARK_LCD_CPU_CTL = (LARK_LCD_CPU_CTL & ~LARK_LCD_CPU_SRC_MASK) |
                       LARK_LCD_CPU_SRC_DMA;
    LARK_LCD_CPU_CTL &= ~LARK_LCD_CPU_FMT_MASK;

    LARK_DMA_LINE_COUNT = height;
    LARK_DMA_LINE_BYTES = line_bytes;
    LARK_DMA_LINE_STRIDE = LCD_WIDTH * sizeof(fb_data);
    LARK_DMA_LEN(LCD_DMA_CH) = line_bytes * height;
    LARK_DMA_SRC(LCD_DMA_CH) = src;
    LARK_DMA_DST(LCD_DMA_CH) = (uintptr_t)&LARK_LCD_DATA;
    LARK_DMA_CTL(LCD_DMA_CH) = LARK_DMA_CTL_LINES |
                               LARK_DMA_CTL_TO_SLOT(LARK_DMA_SLOT_LCD);
    LARK_DMA_START(LCD_DMA_CH) = LARK_DMA_GO;
    LARK_LCD_DISP_SIZE = (height - 1) << 16 | (width - 1);
    LARK_LCD_CPU_CTL = (LARK_LCD_CPU_CTL & ~LARK_LCD_CPU_HALFWORD) |
                       LARK_LCD_CPU_GO;
}

/* A frame's DMA done or stopped: its flags cleared (PEND: the LCD's as read),
 * the bus's settings back */
static void dma_close(uint32_t pend)
{
    LARK_LCD_PENDING = pend;
    LARK_DMA_PEND = LARK_DMA_DONE(LCD_DMA_CH) | LARK_DMA_HALF(LCD_DMA_CH);
    /* All of it: with the DMA source's bit 30 left set, the next window's
     * commands reached the panel as pixels (lark.h) */
    LARK_LCD_CPU_CTL = dma_saved_ctl;
    dma_open = false;
}

/* The frame's end. CAN_YIELD: a thread, which lets the others run meanwhile
 * (a game that draws with no pause of its own starved them all: cgl's
 * Ball Tour); otherwise the CPU waits (a panic screen). */
static void dma_finish(int width, int height, bool can_yield)
{
    uint32_t pend = 0;
    long end = current_tick + FRAME_TIMEOUT;
    for (int us = 0; us < FRAME_TIMEOUT_US; ) {
        pend = LARK_LCD_PENDING;
        if (pend & LARK_LCD_PEND_DONE)
            break;
        if (can_yield) {
            if (TIME_AFTER(current_tick, end))
                break;
            yield();
        } else {
            udelay(10);
            us += 10;
        }
    }
    if (!(pend & LARK_LCD_PEND_DONE)) {
        LARK_DMA_START(LCD_DMA_CH) = 0;
        dev_log("lcd: frame timed out, %d x %d", width, height);
    }
    dma_close(pend);
}

/* A framebuffer in PSRAM (the TS28's) goes to the panel through the uncached
 * view (L-F-0023, lark_dma_address()), once commit_window() has had the
 * cache write the window back; one in SRAM (the TS17's) goes as it is, and
 * its commit does nothing. */
static const fb_data *window_first(int x, int y)
{
    return (const fb_data *)lcd_framebuffer_default.fb_ptr + y * LCD_WIDTH + x;
}

static void commit_window(int x, int y, int width, int height)
{
    commit_dcache_range(window_first(x, y),
                        ((height - 1) * LCD_WIDTH + width) * sizeof(fb_data));
}

/* The window's commands and the start of its pixels' DMA from SRC (a DMA
 * address) */
static void start_window_from(int x, int y, int width, int height, uint32_t src)
{
    panel_window(x, y, width, height);
    dma_start(src, width, height);
}

static void start_window(int x, int y, int width, int height)
{
    start_window_from(x, y, width, height, lark_dma_address(window_first(x, y)));
}

#ifdef HAVE_LCD_VSCROLL
/* The scroll's new place, if one waits, ahead of the pixels that belong to it */
static void vs_edge(void)
{
    if (!vs.send_first)
        return;
    if (vs.send_area)
        panel_command(DCS_VSCROLL_AREA, vs.area, sizeof vs.area);
    panel_command(DCS_VSCROLL_START, vs.first, sizeof vs.first);
    vs.send_area = vs.send_first = false;
}
#endif

/* The window that waited for the TE */
static FORCE_INLINE void start_te_window(void)
{
#ifdef HAVE_LCD_VSCROLL
    if (!te_frame.height)       /* only the edge was waited for */
        return;
    vs_edge();
#endif
    start_window_from(te_frame.x, te_frame.y, te_frame.width, te_frame.height,
                      te_frame.src);
}

/* The start of the panel's vertical blank: TE going high (measured with a
 * timing probe, in git at 62880761: the TS17's is high ~3.6 ms of a
 * ~16.6 ms frame, the TS28's a 65 us pulse every 20.4 ms). A frame written
 * from there stays ahead of the scan (the TS17's takes ~3.9 ms), one
 * written any time tears where it overtakes it. A blank already begun may be
 * too far gone, so a frame waits for the next: up to a blank and a frame.
 *
 * From a thread, GPIO35's edge latch (rising, lark.h) interrupts at the
 * edge, and the interrupt starts the frame while the thread sleeps: no CPU
 * spent waiting, and the start is not held up by threads that run long.
 * (The GPIO interrupt is shared: gpio-lark.c.) */
static void te_edge(void)
{
    if (te_frame.armed) {
        te_frame.armed = false;
        lark_gpio_irq(LARK_PAD_LCD, PIN_TE, NULL);
        start_te_window();
        semaphore_release(&te_started);
    }
}

/* The window starts at TE's next rising edge (the interrupt starts it) */
static void arm_window_at_te(int x, int y, int width, int height, uint32_t src)
{
#ifdef HAVE_LCD_VSCROLL_SWITCH
    if (height)
        lcd_dev_place_sent();
#endif
    te_frame.x = x;
    te_frame.y = y;
    te_frame.width = width;
    te_frame.height = height;
    te_frame.src = src;
    int old = disable_irq_save();
    lark_gpio_clear(PIN_TE);
    te_frame.armed = true;
    lark_gpio_irq(LARK_PAD_LCD, PIN_TE, te_edge);
    restore_irq(old);
}

/* From a thread: the armed window started, or at once if there was no edge
 * in TE_WAIT (a panel not yet refreshing) */
static void wait_window_started(void)
{
    if (semaphore_wait(&te_started, TE_WAIT) == OBJ_WAIT_SUCCEEDED)
        return;
    int old = disable_irq_save();
    bool started = !te_frame.armed;     /* between the timeout and here */
    te_frame.armed = false;
    lark_gpio_irq(LARK_PAD_LCD, PIN_TE, NULL);
    restore_irq(old);
    if (started) {
        semaphore_wait(&te_started, TIMEOUT_NOBLOCK);   /* its release */
        return;
    }
#ifdef HAVE_DEVLOG
    static int warned;
    if (warned < 16) {      /* each one, the first few */
        dev_log("lcd: no TE edge in %d ticks at tick %ld (%dx%d)", TE_WAIT,
                current_tick, te_frame.width, te_frame.height);
        warned++;
    }
#endif
    start_te_window();
}

#ifndef TENGSEN_SEND_BUFFER
static void start_window_at_te(int x, int y, int width, int height, uint32_t src)
{
    arm_window_at_te(x, y, width, height, src);
    wait_window_started();
}
#endif

/* Interrupts off (a panic screen): TE's level, polled */
static void wait_vblank(void)
{
    int us = 0;

    while (lark_gpio_get(PIN_TE) && us < TE_TIMEOUT_US) {
        udelay(TE_POLL_US);
        us += TE_POLL_US;
    }
    while (!lark_gpio_get(PIN_TE) && us < TE_TIMEOUT_US) {
        udelay(TE_POLL_US);
        us += TE_POLL_US;
    }
#ifdef HAVE_DEVLOG
    static bool warned;
    if (us >= TE_TIMEOUT_US && !warned) {
        dev_log("lcd: no TE edge in %d us", TE_TIMEOUT_US);
        warned = true;
    }
#endif
}

#ifdef TENGSEN_SEND_BUFFER
/* Big windows go from a copy (the TS28's PSRAM framebuffer): the copy, and
 * the TE interrupt starting its DMA, let the thread draw the next frame
 * while this one waits for its edge and goes out (~14.4 ms) rather than
 * wait for both: a list's ~11 ms draw then missed every other refresh. One
 * send at a time; anything else on the panel's bus settles it first. */
static fb_data send_buf[LCD_WIDTH * LCD_HEIGHT] __attribute__((aligned(32)));
static struct {
    bool pending;                       /* armed or going */
    int width, height;
} send;

/* The pending send started and done. CAN_YIELD: as dma_finish()'s; without
 * it (a panic screen) a send the TE didn't start yet is dropped */
static void send_settle(bool can_yield)
{
    if (!send.pending)
        return;
    send.pending = false;
    if (can_yield) {
        wait_window_started();
    } else if (te_frame.armed) {
        te_frame.armed = false;
        lark_gpio_irq(LARK_PAD_LCD, PIN_TE, NULL);
#ifdef HAVE_LCD_VSCROLL
        vs.runs = 0;
        vs.whole = true;
        vs.at.area_new = vs.at.area_new || vs.send_area;
#endif
        return;
    }
    dma_finish(send.width, send.height, can_yield);
#ifdef HAVE_LCD_VSCROLL
    for (int i = 1, from = vs.run[0].rows; i < vs.runs; i++) {
        start_window_from(0, vs.run[i].at, LCD_WIDTH, vs.run[i].rows,
                          lark_dma_address(send_buf + from * LCD_WIDTH));
        dma_finish(LCD_WIDTH, vs.run[i].rows, can_yield);
        from += vs.run[i].rows;
    }
    vs.runs = 0;
#endif
}

/* The copy goes through the uncached view: 5.2 ms a whole screen, where
 * the cached one's line fills and write-back took 9.3 ms (and with a list's
 * ~11 ms draw, more than a refresh). The buffer's lines leave the cache
 * once, first: a dirty one from the boot's zeroing would be written back
 * over a frame. */
static void send_window(int x, int y, int width, int height)
{
    static bool clean;
    if (!clean) {
        commit_discard_dcache_range(send_buf, sizeof send_buf);
        clean = true;
    }
    fb_data *to = (fb_data *)lark_dma_address(send_buf + y * LCD_WIDTH + x);
    const fb_data *from = window_first(x, y);
    for (int i = 0; i < height; i++)
        memcpy(to + i * LCD_WIDTH, from + i * LCD_WIDTH, width * sizeof(fb_data));
    arm_window_at_te(x, y, width, height, (uint32_t)to);
    send.pending = true;
    send.width = width;
    send.height = height;
}
#else
static inline void send_settle(bool can_yield) { (void)can_yield; }
#endif /* TENGSEN_SEND_BUFFER */

#ifdef HAVE_LCD_VSCROLL
/* The scroll as it is now goes out at the next edge that starts a window */
static void vs_turn(void)
{
    if (vs.at.area_new) {
        lcd_vscroll_area(&vs.at, vs.area, 0, LCD_HEIGHT);
        vs.send_area = true;
        vs.at.area_new = false;
    }
    lcd_vscroll_start(&vs.at, vs.first, 0);
    vs.send_first = true;
}

/* Unturned: the whole screen goes out with it */
static void vs_reset(void)
{
    vs.at.off = vs.band_rows = 0;
    vs.whole = false;
    vs_turn();
}

/* The next TE edge, from a thread */
static void wait_edge(void)
{
    arm_window_at_te(0, 0, 0, 0, 0);
    wait_window_started();
}

/* The copy of screen rows [y, y + height) behind the FROM rows already in it */
static int vs_copy(int from, int y, int height)
{
    memcpy((fb_data *)lark_dma_address(send_buf) + from * LCD_WIDTH, window_first(0, y),
           height * LCD_WIDTH * sizeof(fb_data));
    for (int rows; height > 0; y += rows, height -= rows, from += rows) {
        rows = height;
        vs.run[vs.runs].at = lcd_vscroll_place(&vs.at, y, &rows);
        vs.run[vs.runs++].rows = rows;
    }
    return from;
}

/* A step: its first row and the rows it brings in, at the next TE edge */
static void vs_send_band(void)
{
    const int end = vs.at.top + vs.at.rows;
    int y = vs.band_top, bottom = y + vs.band_rows;
    vs.band_rows = 0;
    vs.runs = 0;
    if (bottom > end)
        y -= bottom - end;      /* the last row's place takes one that moved up */
    const int rows = vs_copy(0, y, MIN(bottom, end) - y);
    if (end == LCD_HEIGHT - 1)
        vs_copy(rows, end, 1);
    vs_turn();
    arm_window_at_te(0, vs.run[0].at, LCD_WIDTH, vs.run[0].rows, lark_dma_address(send_buf));
    send.pending = true;
    send.width = LCD_WIDTH;
    send.height = vs.run[0].rows;
}
#endif

static void push_window(int x, int y, int width, int height, bool can_yield)
{
    send_settle(can_yield);
    /* a panic in another thread while a window went out here (dma_finish()'s
     * yield), or an animation's frame */
    if (!can_yield && dma_open)
        dma_finish(width, height, false);
#ifdef HAVE_LCD_VSCROLL
    if (vs.at.rows) {
        const bool band = vs.band_rows && can_yield && !vs.at.area_new && !vs.whole &&
            x == 0 && width == LCD_WIDTH && y == vs.band_top && height == vs.band_rows;
        if (band) {
            vs_send_band();
            send_settle(true);  /* all its runs: a list held still sends no more */
            return;
        }
        if (vs.at.area_new || vs.whole || vs.band_rows ||
            (vs.at.off && height >= LCD_HEIGHT / 2 && width >= LCD_WIDTH / 2)) {
            vs_reset();
            if (!can_yield)
                vs_edge();
            x = y = 0;
            width = LCD_WIDTH;
            height = LCD_HEIGHT;
        } else if (vs.at.off) {
            commit_window(x, y, width, height);
            while (height > 0) {
                int rows = height;
                const int at = lcd_vscroll_place(&vs.at, y, &rows);
                start_window_from(x, at, width, rows, lark_dma_address(window_first(x, y)));
                dma_finish(width, rows, can_yield);
                y += rows;
                height -= rows;
            }
            return;
        }
    }
#endif
#ifdef TENGSEN_SEND_BUFFER
    if (height >= LCD_HEIGHT / 2 && can_yield) {
        send_window(x, y, width, height);
        /* As dma_finish()'s yield: a draw slower than the send finds it
         * done and never waits, and a thread that redraws on every event
         * starved the others (a finger held on the video player's menu:
         * its repeats came faster than the redraw, the touch thread never
         * saw the lift, the watchdog's heartbeat stopped) */
        yield();
        return;
    }
#endif
    commit_window(x, y, width, height);     /* before the TE interrupt starts it */
    /* Small windows tear too little to see: they go at once */
    if (height < LCD_HEIGHT / 2) {
        start_window(x, y, width, height);
    }
#ifndef TENGSEN_SEND_BUFFER
    else if (can_yield) {
        start_window_at_te(x, y, width, height, lark_dma_address(window_first(x, y)));
    }
#endif
    else {
        wait_vblank();
        start_window(x, y, width, height);
    }
    dma_finish(width, height, can_yield);
}

/* Sleep-out, then the framebuffer and display-on. TENGSEN_SLOW_DISPLAY_ON
 * (the TS28's panel): display-on first, and the frame only a settling time
 * later. Written sooner (40 ms after, or before it), the panel sometimes
 * stays dark and gives no TE until a later write: a backlight test that
 * drew nothing for 10 s after the wake showed it 8 times in 8. The
 * backlight comes on after this (backlight-lark.c), so what the panel kept
 * doesn't show. CAN_SLEEP: a thread, which yields during the settling
 * times; otherwise it busy-waits. */
static void panel_wake(bool can_sleep)
{
    panel_command(DCS_SLPOUT, NULL, 0);
    settle(can_sleep);
#ifdef HAVE_LCD_INVERT
    /* a setting made while the panel slept */
    panel_command(lcd_inverted ? DCS_INVON : DCS_INVOFF, NULL, 0);
#endif
#ifdef TENGSEN_SLOW_DISPLAY_ON
    panel_command(DCS_DISPON, NULL, 0);
    settle(can_sleep);
#endif
    lcd_on = true;
    push_window(0, 0, LCD_WIDTH, LCD_HEIGHT, can_sleep);
    send_settle(can_sleep);
#ifndef TENGSEN_SLOW_DISPLAY_ON
    panel_command(DCS_DISPON, NULL, 0);     /* the frame in before display-on */
#endif
    shown_tick = current_tick;
}

#ifdef HAVE_DEVLOG
static volatile unsigned te_edges;
static volatile unsigned long te_first_us, te_last_us;

static void te_count(void)
{
    const unsigned long now = lark_usec();
    if (!te_edges++)
        te_first_us = now;
    te_last_us = now;
}

unsigned long lcd_dev_command(uint8_t cmd, const uint8_t *param, int len)
{
    mutex_lock(&lcd_mtx);
    send_settle(true);
    panel_command(cmd, param, len);
    te_edges = 0;
    int old = disable_irq_save();
    lark_gpio_clear(PIN_TE);
    lark_gpio_irq(LARK_PAD_LCD, PIN_TE, te_count);
    restore_irq(old);
    sleep(HZ / 5);
    lark_gpio_irq(LARK_PAD_LCD, PIN_TE, NULL);
    const unsigned n = te_edges;
    mutex_unlock(&lcd_mtx);
    return n > 1 ? (te_last_us - te_first_us) / (n - 1) : 0;
}

void lcd_dev_read(uint8_t cmd, uint8_t *out, int len, uint32_t timing)
{
    /* Lark fact L-F-0054: the command, then in data mode one 32-bit read of
     * the data register per byte (the read makes the strobe), each phase
     * latched; whether RD reaches the panel is not known */
    mutex_lock(&lcd_mtx);
    send_settle(true);
    const uint32_t saved = LARK_LCD_CPU_CTL, saved_timing = LARK_LCD_CPU_CLK;
    if (timing)
        LARK_LCD_CPU_CLK = timing;
    cpu_select(LARK_LCD_CPU_CMD);
    LARK_LCD_DATA = cmd;
    LARK_LCD_CPU_CTL |= LARK_LCD_CPU_LATCH;
    cpu_select(LARK_LCD_CPU_PARAM);
    for (int i = 0; i < len; i++)
        out[i] = LARK_LCD_DATA;
    LARK_LCD_CPU_CTL |= LARK_LCD_CPU_LATCH;
    LARK_LCD_CPU_CLK = saved_timing;
    LARK_LCD_CPU_CTL = saved;
    mutex_unlock(&lcd_mtx);
}
#endif

#ifdef HAVE_UI_TRANSITIONS
/* Animation frames (lcd.h): whole screens in PSRAM, each started by the TE
 * interrupt at the first edge at or after its time, in one DMA (~14.4 ms on
 * the TS28, inside its 20.4 ms refresh: no tearing). One goes out while the
 * next waits for its edge and the thread renders the one after: a thread
 * that runs long (a codec) delays neither a frame's start nor its lines,
 * only, at worst, a frame. */
static long hold_until;
static bool holding;
static struct {
    volatile uint32_t src;              /* the frame waiting (DMA address), 0: none */
    volatile unsigned long not_before;
    volatile bool sending;
    volatile unsigned long te_last;     /* the last edge seen, 0: none yet */
    volatile unsigned long te_period;   /* the refresh, averaged */
    volatile int overruns;              /* refreshes a frame's DMA outlasted */
} anim;
static struct semaphore anim_started;

void lcd_hold(long ticks)
{
    hold_until = current_tick + ticks;
    holding = ticks > 0;
}

bool lcd_held(void)
{
    return holding && TIME_BEFORE(current_tick, hold_until);
}
#endif /* HAVE_UI_TRANSITIONS */

#if defined(HAVE_UI_TRANSITIONS) || defined(HAVE_TOUCH_FLING)
/* The frames, the touch's reports and a list's coast are timed by it (lcd.h) */
unsigned long lcd_usec(void)
{
    return lark_usec();
}
#endif

#ifdef HAVE_UI_TRANSITIONS
static void anim_te(void)
{
    const unsigned long now = lark_usec();
    if (anim.te_last) {
        long gap = now - anim.te_last;
        if (gap > (long)anim.te_period * 3 / 4 && gap < (long)anim.te_period * 5 / 4)
            anim.te_period += (gap - (long)anim.te_period) / 8;
    }
    anim.te_last = now;
    if (!anim.src || (long)(now - anim.not_before) < 0)
        return;
    if (anim.sending) {
        uint32_t pend = LARK_LCD_PENDING;
        if (!(pend & LARK_LCD_PEND_DONE)) {
            anim.overruns++;            /* the last frame still goes */
            return;
        }
        dma_close(pend);
    }
#ifdef HAVE_LCD_VSCROLL
    vs_edge();
#endif
    start_window_from(0, 0, LCD_WIDTH, LCD_HEIGHT, anim.src);
    anim.src = 0;
    anim.sending = true;
    semaphore_release(&anim_started);
}

bool lcd_frames_begin(void)
{
    static bool ready;
    if (!ready) {
        semaphore_init(&anim_started, 1, 0);
        anim.te_period = lcd_panel_refresh_us;
        ready = true;
    }
    mutex_lock(&lcd_mtx);
    send_settle(true);                  /* its TE handler would be replaced */
    if (!lcd_on) {
        mutex_unlock(&lcd_mtx);
        return false;
    }
    while (semaphore_wait(&anim_started, TIMEOUT_NOBLOCK) == OBJ_WAIT_SUCCEEDED)
        ;
    anim.src = 0;
    anim.sending = false;
    anim.te_last = 0;
    anim.overruns = 0;
    int old = disable_irq_save();
    lark_gpio_clear(PIN_TE);
    lark_gpio_irq(LARK_PAD_LCD, PIN_TE, anim_te);
    restore_irq(old);
    return true;
}

/* The waiting frame started; one with no start three refreshes after its
 * time (no edge, or the frame before still going) is dropped */
static void wait_started(void)
{
    while (anim.src) {
        long us = (long)(anim.not_before - lark_usec()) + 3 * (long)anim.te_period;
        if (semaphore_wait(&anim_started, MAX(us, 0) / (1000000 / HZ) + 2) ==
            OBJ_WAIT_SUCCEEDED)
            continue;
        int old = disable_irq_save();
        if (anim.src) {
            anim.src = 0;
            dev_log("lcd: no TE for an animation frame");
        }
        restore_irq(old);
    }
}

/* The frame going out is sent */
static void wait_sent(void)
{
    const long end = current_tick + FRAME_TIMEOUT;
    while (anim.sending && !(LARK_LCD_PENDING & LARK_LCD_PEND_DONE) &&
           TIME_BEFORE(current_tick, end))
        yield();
}

void lcd_frame_show(const fb_data *frame, unsigned long not_before)
{
    commit_dcache_range(frame, LCD_WIDTH * LCD_HEIGHT * sizeof(fb_data));
    wait_started();
#ifdef HAVE_LCD_VSCROLL
    if (vs.at.off || vs.at.area_new || vs.band_rows || vs.whole)
        vs_reset();     /* with the run's first frame */
#endif
    int old = disable_irq_save();
    anim.not_before = not_before;
    anim.src = lark_dma_address(frame);
    restore_irq(old);
    wait_sent();        /* its buffer is the one the next frame renders into */
}

void lcd_te_phase(unsigned long *last, unsigned long *period)
{
    *last = anim.te_last;
    *period = anim.te_period;
}

int lcd_frames_end(void)
{
    wait_started();
    wait_sent();
    int old = disable_irq_save();
    lark_gpio_irq(LARK_PAD_LCD, PIN_TE, NULL);
    if (anim.sending) {
        uint32_t pend = LARK_LCD_PENDING;
        if (!(pend & LARK_LCD_PEND_DONE)) {
            LARK_DMA_START(LCD_DMA_CH) = 0;
            dev_log("lcd: animation frame timed out");
        }
        dma_close(pend);
        anim.sending = false;
    }
    restore_irq(old);
    mutex_unlock(&lcd_mtx);
    return anim.overruns;
}
#endif /* HAVE_UI_TRANSITIONS */

void lcd_update_rect(int x, int y, int width, int height)
{
    if (x < 0) { width += x; x = 0; }
    if (y < 0) { height += y; y = 0; }
    if (x + width > LCD_WIDTH)
        width = LCD_WIDTH - x;
    if (y + height > LCD_HEIGHT)
        height = LCD_HEIGHT - y;
    if (width <= 0 || height <= 0)
        return;

    /* Even x and width: each line starts on a word and is whole words */
    width += x & 1;
    x &= ~1;
    width = (width + 1) & ~1;

    /* No lock where a thread can't block (a panic screen) */
    bool lock = irq_enabled() && get_interrupt_number() == 0;
#ifdef HAVE_UI_TRANSITIONS
    if (lock && lcd_held())     /* a panic screen still shows */
        return;
#endif
    if (lock)
        mutex_lock(&lcd_mtx);
    if (lcd_on)
        push_window(x, y, width, height, lock);
    else if (!lock)
        panel_wake(false);      /* a panic: show it */
    if (lock)
        mutex_unlock(&lcd_mtx);
}

#ifdef HAVE_LCD_VSCROLL
void lcd_vscroll(int top, int height, int dy)
{
    if (!lcd_vscroll_fits(top, height, dy))
        return;
    if (dy == 0) {              /* a frame like the last: only its time */
        mutex_lock(&lcd_mtx);
        send_settle(true);
        if (lcd_on)
            wait_edge();
        mutex_unlock(&lcd_mtx);
        return;
    }
    lcd_vscroll_framebuffer(top, height, dy);
    mutex_lock(&lcd_mtx);
    if (vs.band_rows)
        vs.whole = true;        /* the step before never went out (lcd_held()) */
    const int rows = MIN(height, LCD_HEIGHT - 1 - top);
    if (top != vs.at.top || rows != vs.at.rows) {
        send_settle(true);      /* its rows are placed by the old area */
        vs.whole = vs.whole || vs.at.off;
    }
    lcd_vscroll_step(&vs.at, top, rows, dy);
    vs.band_top = dy > 0 ? top + height - dy : top;
    vs.band_rows = dy > 0 ? dy : -dy;
    mutex_unlock(&lcd_mtx);
}
#endif

#ifdef HAVE_LCD_VSCROLL_SWITCH
void lcd_vscroll_set_way(int way)
{
    mutex_lock(&lcd_mtx);
    send_settle(true);
    lcd_vscroll_way = way;
    for (const uint8_t *p = way == 2 ? lcd_panel_fast : lcd_panel_normal; *p;
         p += 2 + p[1])
        panel_command(p[0], p + 2, p[1]);
    mutex_unlock(&lcd_mtx);
}
#endif

void lcd_update(void)
{
    lcd_update_rect(0, 0, LCD_WIDTH, LCD_HEIGHT);
}

/* The panel sleeps a while after the backlight goes off; turning the
 * backlight on wakes it (backlight-lark.c), which takes ~0.25 s. */
void lcd_enable(bool on)
{
    if (on == lcd_on)
        return;
    mutex_lock(&lcd_mtx);
    if (on) {
        long since = current_tick - slept_tick;
        if (since < SLEEP_SETTLE)
            sleep(SLEEP_SETTLE - since + 1);
        panel_wake(true);
    } else {
        send_settle(true);
        lcd_on = false;
        panel_command(DCS_DISPOFF, NULL, 0);
        panel_command(DCS_SLPIN, NULL, 0);
        slept_tick = current_tick;
    }
    mutex_unlock(&lcd_mtx);
    dev_log("lcd: %s at tick %ld", on ? "awake" : "asleep", current_tick);
    if (on)
        send_event(LCD_EVENT_ACTIVATION, NULL);
}

#ifdef HAVE_LCD_INVERT
/* Settings' Invert: the panel's own inversion (MIPI DCS), sent between
 * frames; a sleeping panel gets it at its wake (panel_wake()) */
void lcd_set_invert_display(bool yesno)
{
    bool lock = irq_enabled() && get_interrupt_number() == 0;
    if (lock)
        mutex_lock(&lcd_mtx);
    lcd_inverted = yesno;
    if (lcd_on) {
        send_settle(lock);
        panel_command(yesno ? DCS_INVON : DCS_INVOFF, NULL, 0);
    }
    if (lock)
        mutex_unlock(&lcd_mtx);
}
#endif

/* For the backlight: right after display-on the panel is still white for a
 * frame or two (its pixels not yet driven), which a lit backlight shows */
void lcd_wait_shown(void)
{
    long left = shown_tick + SHOW_SETTLE - current_tick;
    if (left <= 0)
        return;
    if (irq_enabled() && get_interrupt_number() == 0)
        sleep(left);
    else
        udelay(left * (1000000 / HZ));     /* a panic screen */
}

bool lcd_active(void)
{
    return lcd_on;
}

void lcd_sleep(void)
{
    lcd_enable(false);
}

void lcd_awake(void)
{
    lcd_enable(true);
}
