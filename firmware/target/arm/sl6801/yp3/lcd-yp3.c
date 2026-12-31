/* SPDX-License-Identifier: GPL-2.0-or-later */
/* YP3 LCD: 128x160 panel on the SL6801 LCD controller: a GC9106 on the
 * YP3, an ST7735-type panel on the power-switch boards (board-yp3.h); on
 * the YP3-T28M (its own build) a 240x320 ST7789-family panel on the same
 * bus (F-0243). The
 * framebuffer is byte-swapped RGB565 (the controller shifts out the low byte
 * first, the panel wants the high byte first), so updates DMA it unchanged
 * into the controller FIFO. Cold init sends the panel's init command
 * stream; commands use PIO. */
#include "config.h"
#include "lcd.h"
#include "events.h"
#include "system.h"
#include "kernel.h"
#include "irq-yp3.h"
#include "backlight.h"
#include "lcd-yp3.h"
#include "lcd-regs-yp3.h"
#include "dev-yp3.h"
#include "gpio-yp3.h"
#include "board-yp3.h"
#include "adc.h"
#include "adc-yp3.h"
#ifdef HAVE_LCD_VSCROLL
#include "lcd-vscroll.h"
#endif

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "crc32.h"

/* ---- LCD controller ------------------------------------------------------
 * The registers the SL6806's has too are in lcd-regs-yp3.h. Register roles
 * from stock firmware's controller init and transfer routines. */

#define LCDC            LCDC_BASE
/* Used when board config byte 2 is 0: four 4-bit fields from board config
 * bytes 3..6 ([15:12], [11:8], [7:4], [3:0]); the YP3 config has them all
 * zero. Field roles unknown (guessed: bus timing). */
#define LCD_MODE0_CONFIG (LCDC + 0x00u)
/* LCD_IF_MODE bit 0 = board config byte 2, which picks which of two config
 * words is filled in (0: LCD_MODE0_CONFIG, 1: +0x04 and fields of +0x20).
 * The YP3 uses 0; what the two modes are is unknown. */
#define LCD_IF_MODE_SELECT (1u << 0)
/* DMA routing. For a DMA write, bits 21:20 are cleared and bit 19 set; a
 * DMA read uses bits 5:4 clear and bit 3 set. These look like per-direction
 * DMA request controls; the individual bits are not
 * decoded. */
#define LCD_DMA_CFG     (LCDC + 0x10u)
#define LCD_DMA_CFG_TX_MASK  (3u << 20)
#define LCD_DMA_CFG_TX_SET   (1u << 19)
/* LCD_CONTROL. Values per transfer shape: no command and no data
 * 0xe, data only 0xa, command only 0x6, command + data 0x2 (all writes);
 * reads leave bit 1 clear; bits 9:8 = command bytes - 1. Bit 0 starts the
 * transfer. A PIO data transfer clears only bits 3:1. */
#define LCD_CTRL_NO_DATA    (1u << 2)   /* transfer has no data phase */
#define LCD_CTRL_NO_COMMAND (1u << 3)   /* transfer has no command phase */
#define LCD_CTRL_KIND_MASK  (7u << 1)   /* the three bits above */
#define LCD_CTRL_CMD_BYTES_MASK (3u << 8) /* command bytes - 1; 0 = one byte */
/* Pin select words: written with these constants after the pad setup;
 * per-field meaning unknown. */
#define LCD_PIN_SEL_LO  (LCDC + 0x40u)
#define LCD_PIN_SEL_HI  (LCDC + 0x44u)
#define LCD_PIN_SEL_LO_VALUE 0xabf1ffffu
#define LCD_PIN_SEL_HI_VALUE 0x58764029u
/* ORed into the GPIO pin-enable mask during LCD bring-up; which bit
 * enables which pad is unknown. */
#define LCD_PIN_ENABLE_BITS 0xffd0u

/* Controller words for the three transfer shapes used here. */
#define LCD_CTRL_PIO_COMMAND \
    (LCD_CTRL_START | LCD_CTRL_WRITE | LCD_CTRL_NO_DATA)
#define LCD_CTRL_DATA \
    (LCD_CTRL_START | LCD_CTRL_WRITE | LCD_CTRL_NO_COMMAND)

/* ---- panel commands -----------------------------------------------------
 * Standard MIPI DCS commands. */
#define DCS_SOFT_RESET  0x01u
#define DCS_SLEEP_IN    0x10u
#define DCS_SLEEP_OUT   0x11u   /* panel needs 120 ms before the next sleep */
#define DCS_INVERT_OFF  0x20u
#define DCS_INVERT_ON   0x21u
#define DCS_DISPLAY_OFF 0x28u
#define DCS_DISPLAY_ON  0x29u
#define DCS_COLUMN_SET  0x2au   /* x start, x end: 16 bits each, high byte
                                   first */
#define DCS_ROW_SET     0x2bu   /* y start, y end */
#define DCS_MEMORY_WRITE 0x2cu  /* pixel data follows */
#define DCS_TEAR_ON     0x35u   /* tearing-effect output on; data = mode */
#define DCS_MADCTL      0x36u   /* memory access control (scan order,
                                   RGB/BGR) */
#define DCS_PIXEL_FORMAT 0x3au  /* data 0x05 = 16 bits/pixel */
#define DCS_TEAR_SCANLINE 0x44u
#ifdef YP3_VARIANT_T28M
/* T28M: 00, the panel's own scan order, RGB (stock firmware's rotation 0,
 * F-0243) */
#define MADCTL_FINAL    0x00u
#else
/* MADCTL: row and column order reversed (DCS bits MY|MX), i.e. the image
 * turned 180 degrees; the switch boards' panels also take BGR order. */
#define MADCTL_FINAL    (yp3_board_switch() ? 0xc8u : 0xc0u)
#endif
/* GalaxyCore commands. GC9106 datasheet: FEh/EFh = "Inter Register
 * Enable 1/2". `fe fe ef` is sent at the start of the init (standard
 * DCS commands such as 21/36/3a and 10/11 still follow, so it is not a
 * separate command page). 0xff is undocumented: `fe ff` is sent before
 * 35 44 11 and after the sleep commands; role unknown. */
#define GC_INTER_REG_EN1 0xfeu
#define GC_INTER_REG_EN2 0xefu
#define GC_CMD_FF        0xffu

/* ---- general DMA channel for the pixel push -----------------------------
 * Channels 0/1 serve the LCD. Memory to the LCD FIFO (the LCD request on
 * the destination side), 32-bit source reads into 16-bit FIFO writes: width
 * codes 1 in bits 9:8 and 2 in bits 21:20. */
#define DMA_CHANNEL     0u
#define DMA_IRQ         DMA_CH_IRQ(DMA_CHANNEL)
#define DMA_CONTROL     DMA_CH_CONTROL(DMA_CHANNEL)
#define DMA_SOURCE      DMA_CH_SOURCE(DMA_CHANNEL)
#define DMA_DEST        DMA_CH_DEST(DMA_CHANNEL)
#define DMA_COUNT       DMA_CH_COUNT(DMA_CHANNEL)
#define DMA_INTMASK     DMA_CH_INTMASK(DMA_CHANNEL)
#define DMA_STATUS      DMA_CH_STATUS(DMA_CHANNEL)
#define DMA_CONFIG      (DMA_CFG_SRC_MEM | DMA_CFG_BIT7 | DMA_CFG_WIDTH_9_8(1) | \
                         DMA_CFG_DST_REQ(DMA_REQ_LCD) | DMA_CFG_BIT19 | \
                         DMA_CFG_WIDTH_21_20(DMA_WIDTH_32))
/* Count top byte for the LCD (from stock firmware); meaning unknown. */
#define LCD_DMA_COUNT_TOP 0x31u
#define DMA_CHUNK       4096u   /* largest LCD transfer */
#define STAGING_ROWS    2       /* of a palette framebuffer, per transfer */

/* ---- timeouts and delays (bounded polls) ---- */
#define DMA_POLLS       1000000u /* LCD DONE polls after a DMA chunk */
#define COLD_POLLS      1000000u /* status polls and delay-counter samples */
/* The free-running counter (SL6801_COUNTER_*) runs at 1 MHz; a delay unit is
 * 1000 counts (1 ms). */
#define COUNTER_TICKS_PER_MS 1000u
#define PUSH_POLLS      10000u   /* status polls in the pixel push */

#ifdef YP3_VARIANT_T28M
/* The T28M's windows start at column 0, row 0 (F-0243) */
#define COLUMN_OFFSET   0u
#define ROW_OFFSET      0u
#else
/* On the YP3 the 128x160 image sits at column 2, row 1 of the panel's
 * memory, so window coordinates are shifted by these. */
#define COLUMN_OFFSET   (yp3_board_st7735() ? 0u : 2u)
#define ROW_OFFSET      (yp3_board_st7735() ? 0u : 1u)
#endif

/* Panel timing (Rockbox ticks). */
#define PANEL_SLEEP_SETTLE (HZ * 12 / 100) /* 120 ms around sleep in/out */
#define PANEL_ON_SETTLE    (HZ / 20)       /* ~3 frames after display-on */

#ifdef YP3_VARIANT_T28M
/* The T28M: the LCD clock divided by 3 (F-0243, as the YP3-A's in F-0233);
 * after the reset pulse 120 ms; after the first fill 10 ms (stock
 * firmware's). The ST7789S datasheet asks 5 ms after a reset before any
 * command, 120 ms before a sleep-out. */
#define LCD_CLOCK_DIV       3u
#define RESET_WAIT_MS       120u
#define RESET_PIN           PIN_LCD_RESET
#define OPEN_WAIT_MS        10u
#else
#define LCD_CLOCK_DIV       6u
#define RESET_WAIT_MS       (yp3_board() == YP3_BOARD_YP3A ? 120 : 50)
#define RESET_PIN           (yp3_board() == YP3_BOARD_YP3A2 ? \
                             PIN_LCD_RESET_YP3A2 : PIN_LCD_RESET)
#define OPEN_WAIT_MS        100
#endif
/* TODO(cleanup): no frame sync on any board but for the T28M's scrolled
 * rows (scroll_start()). The YP3-A and the T28M have a panel sync input on
 * GPIO1.19 that stock firmware waits for after each frame (F-0227,
 * F-0243; the T28M's init turns its TE output on); other updates here may
 * tear. */

enum { LCD_UNINIT = 0, LCD_READY, LCD_FAILED };

extern struct frame_buffer_t lcd_framebuffer_default;
#ifdef HAVE_LCD_PALETTE
#define SCREEN_PIXELS NULL      /* packed: read with lcd_read_row() */
#else
#define SCREEN_PIXELS ((const fb_data *)lcd_framebuffer_default.fb_ptr)
#endif

static uint8_t lcd_state;

#if !defined(YP3_VARIANT_A) && !defined(YP3_VARIANT_S) && \
    !defined(YP3_VARIANT_T28M)
enum yp3_board yp3_board_id = YP3_BOARD_YP3;
#endif
/* Once the panel is up, updates from threads sleep on the DMA completion
 * interrupt instead of polling; the mutex keeps threads (UI, scroll) from
 * interleaving transfers while one sleeps. Polling remains for IRQs off. */
static bool dma_irq_mode;
static struct semaphore dma_sem;
static struct mutex lcd_mtx;

bool yp3_lcd_ready(void)
{
    return lcd_state == LCD_READY;
}

/* ---- pixel push (SRAM resident) ---------------------------------------- */

#define LCD_RAMCODE __attribute__((section(".icode"), noinline))

static LCD_RAMCODE int push_wait(uint32_t mask, uint32_t wanted)
{
    for (uint32_t polls = 0; polls < PUSH_POLLS; ++polls)
        if ((REG(LCD_STATUS) & mask) == wanted)
            return 0;
    return -1;
}

static LCD_RAMCODE int push_command(uint32_t value)
{
    /* Command byte, wait idle, start (one command byte, no data), wait
     * done, ack. */
    REG(LCD_COMMAND) = value;
    if (push_wait(LCD_STATUS_BUSY, 0))
        return -1;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                        ~(LCD_CTRL_CMD_BYTES_MASK | LCD_CTRL_KIND_MASK))
                       | LCD_CTRL_PIO_COMMAND;
    if (push_wait(LCD_STATUS_DONE, LCD_STATUS_DONE))
        return -1;
    REG(LCD_STATUS) = LCD_STATUS_DONE;
    return 0;
}

static LCD_RAMCODE int push_data(uint32_t value, uint32_t bytes)
{
    /* Stage data and count (count-1) before waiting idle, then start a
     * data-only write. */
    REG(LCD_DATA) = value;
    REG(LCD_COUNT) = bytes - 1u;
    if (push_wait(LCD_STATUS_BUSY, 0))
        return -1;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) & ~LCD_CTRL_KIND_MASK) | LCD_CTRL_DATA;
    if (push_wait(LCD_STATUS_DONE, LCD_STATUS_DONE))
        return -1;
    REG(LCD_STATUS) = LCD_STATUS_DONE;
    return 0;
}

static LCD_RAMCODE int push_window(uint32_t x, uint32_t y,
                                   uint32_t width, uint32_t height)
{
#ifdef YP3_VARIANT_T28M
    /* Coordinates are 16-bit, high byte first (F-0243): rows reach 319 */
    const uint32_t x1 = x + width - 1u, y1 = y + height - 1u;
    if (push_command(DCS_COLUMN_SET) ||
        push_data(x >> 8, 1) || push_data(x & 0xffu, 1) ||
        push_data(x1 >> 8, 1) || push_data(x1 & 0xffu, 1) ||
        push_command(DCS_ROW_SET) ||
        push_data(y >> 8, 1) || push_data(y & 0xffu, 1) ||
        push_data(y1 >> 8, 1) || push_data(y1 & 0xffu, 1) ||
        push_command(DCS_MEMORY_WRITE))
        return -1;
    return 0;
#else
    /* Coordinates are 16-bit, high byte first; all fit in the low byte, so
     * each high byte is 0. */
    if (push_command(DCS_COLUMN_SET) ||
        push_data(0, 1) || push_data(x + COLUMN_OFFSET, 1) ||
        push_data(0, 1) || push_data(x + width - 1u + COLUMN_OFFSET, 1) ||
        push_command(DCS_ROW_SET) ||
        push_data(0, 1) || push_data(y + ROW_OFFSET, 1) ||
        push_data(0, 1) || push_data(y + height - 1u + ROW_OFFSET, 1) ||
        push_command(DCS_MEMORY_WRITE))
        return -1;
    return 0;
#endif
}

/* Send bytes (multiple of 4, at most DMA_CHUNK) from src through DMA as
 * one controller data transfer (no command bytes). */
#ifdef HAVE_LCD_PALETTE
static LCD_RAMCODE int push_dma_start(const void *src, uint32_t bytes)
#else
static LCD_RAMCODE int push_dma(const void *src, uint32_t bytes)
#endif
{
    /* Count, wait idle, route the FIFO to DMA, start the DMA channel
     * (status cleared first), then start a data-only write. */
    REG(LCD_COMMAND) = 0;
    REG(LCD_COUNT) = bytes - 1u;
    if (push_wait(LCD_STATUS_BUSY, 0))
        return -1;
    REG(LCD_DMA_CFG) =
        (REG(LCD_DMA_CFG) & ~LCD_DMA_CFG_TX_MASK) | LCD_DMA_CFG_TX_SET;
    REG(DMA_STATUS) = REG(DMA_STATUS);
    REG(DMA_SOURCE) = (uint32_t)(uintptr_t)src;
    REG(DMA_DEST) = LCD_DATA;
    REG(DMA_COUNT) = (REG(DMA_COUNT) & ~DMA_COUNT_BYTES_MASK) | bytes;
    REG(DMA_CONTROL) =
        (REG(DMA_CONTROL) & ~DMA_CONTROL_BIT29) | DMA_CONTROL_ENABLE;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                        ~(LCD_CTRL_CMD_BYTES_MASK | LCD_CTRL_KIND_MASK))
                       | LCD_CTRL_DATA;
#ifdef HAVE_LCD_PALETTE
    return 0;
}

/* until what push_dma_start() began is sent */
static LCD_RAMCODE int push_dma_wait(void)
{
#endif
#ifndef HAVE_LCD_PALETTE
    /* The semaphore only lets the thread sleep; LCD DONE below is what
     * proves the transfer finished (a stale release just shortens a sleep). */
    if (dma_irq_mode && irq_enabled() && get_interrupt_number() == 0)
        semaphore_wait(&dma_sem, HZ / 10);
#endif
    uint32_t polls = 0;
    while (!(REG(LCD_STATUS) & LCD_STATUS_DONE))
        if (++polls > DMA_POLLS)
            return -1;
    REG(LCD_STATUS) = LCD_STATUS_DONE;
    REG(DMA_STATUS) = REG(DMA_STATUS);
    return 0;
}

#ifdef HAVE_LCD_PALETTE
/* A few rows are turned into the panel's colours while the DMA sends the
 * ones before them, by the DMA's interrupt for a thread's screen. The thread
 * sleeps once every SLEEP_ROWS: a sleep can last as long as a codec's frame,
 * so one for each few rows held a screen up for half a second beside HE-AAC,
 * but without any a codec that is behind doesn't catch up between screens. */
#define SLEEP_ROWS      16
static fb_data staging[2][STAGING_ROWS * LCD_WIDTH] __attribute__((aligned(4)));
static struct {
    int32_t top, bottom;        /* rows not staged yet */
    int32_t rows;               /* staged, sent next */
    int turn;                   /* in this buffer */
    volatile bool sending;
    volatile bool failed;
} strips;

static LCD_RAMCODE void strips_stage(void)
{
    fb_data *p = staging[strips.turn];
    strips.rows = MIN(strips.bottom - strips.top, STAGING_ROWS);
    for (int32_t i = 0; i < strips.rows; i++, p += LCD_WIDTH)
        lcd_read_row(0, strips.top++, LCD_WIDTH, p);
}

static LCD_RAMCODE int strips_send(void)
{
    int r = push_dma_start(staging[strips.turn],
                           (uint32_t)strips.rows * LCD_WIDTH * sizeof(fb_data));
    strips.turn ^= 1;
    strips_stage();
    return r;
}

static LCD_RAMCODE void strips_irq(void)
{
    if (push_dma_wait())        /* the last words leave the controller */
        strips.failed = true;
    else if (strips.rows > 0) {
        if (!strips_send())
            return;
        strips.failed = true;
    }
    strips.sending = false;
    semaphore_release(&dma_sem);
}

static int strips_push(int32_t top, int32_t bottom)
{
    const bool wait = !dma_irq_mode || !irq_enabled() ||
        get_interrupt_number() != 0;
    if (wait)
        strips.sending = false;     /* a panic's screen, amid a thread's */
    strips.top = top;
    strips.bottom = bottom;
    strips.turn = 0;
    strips_stage();
    if (wait) {
        int r = 0;
        while (!r && strips.rows > 0)
            r = strips_send() || push_dma_wait();
        return r ? -1 : 0;
    }
    semaphore_wait(&dma_sem, TIMEOUT_NOBLOCK);      /* a stale release */
    /* Only this channel's interrupt waits, not the sound's: strips_send()
     * also turns the next rows into colours */
    yp3_irq_disable(DMA_IRQ);
    __asm__ volatile("dsb\n\tisb" ::: "memory");
    strips.failed = false;
    strips.sending = true;
    if (strips_send()) {
        strips.sending = false;
        strips.failed = true;
    }
    yp3_irq_enable(DMA_IRQ);
    while (strips.sending)
        if (semaphore_wait(&dma_sem, HZ) == OBJ_WAIT_TIMEDOUT && strips.sending) {
            strips.sending = false;
            strips.failed = true;
        }
    return strips.failed ? -1 : 0;
}
#endif

static void dma_irq(void)
{
    uint32_t status = REG(DMA_STATUS);
    REG(DMA_STATUS) = status;
    if (!(status & DMA_STATUS_COMPLETE))
        return;
#ifdef HAVE_LCD_PALETTE
    if (strips.sending)
        strips_irq();
#else
    semaphore_release(&dma_sem);
#endif
}

/* Channel setup: disable, clear status, load the config, the
 * count top byte and the interrupt mask. Each transfer then sets the
 * addresses and length (push_dma). */
static int dma_setup(void)
{
    if (!sl6801_clock_gate_enable(CLK_GATE_ID_DMA))
        return -1;
    REG(DMA_CONTROL) = REG(DMA_CONTROL) & ~DMA_CONTROL_ENABLE;
    REG(DMA_STATUS) = REG(DMA_STATUS);
    REG(DMA_CONTROL) = (REG(DMA_CONTROL) & ~DMA_CONFIG_MASK) | DMA_CONFIG;
    REG(DMA_COUNT) = (REG(DMA_COUNT) & ~DMA_COUNT_TOP(0xffu)) |
                     DMA_COUNT_TOP(LCD_DMA_COUNT_TOP);
    REG(DMA_INTMASK) = (REG(DMA_INTMASK) & DMA_INTMASK_KEEP) | DMA_INTMASK_SET;
    return 0;
}

#if LCD_DEPTH == 1
/* Push rows [top, bottom) at full width, widened to the panel's RGB565 a
 * few rows at a time: set pixels white, clear ones black. A framebuffer
 * byte is eight rows of one column, the top row in bit 0. */
#define WIDE_ROWS 4
static LCD_RAMCODE int push_rows(const fb_data *fb, int32_t top,
                                 int32_t bottom)
{
    static uint16_t wide[WIDE_ROWS * LCD_WIDTH] __attribute__((aligned(4)));
    if (top < 0) top = 0;
    if (bottom > LCD_HEIGHT) bottom = LCD_HEIGHT;
    if (top >= bottom)
        return 0;
    if (push_window(0, (uint32_t)top, LCD_WIDTH, (uint32_t)(bottom - top)))
        return -1;
    while (top < bottom) {
        uint16_t *p = wide;
        for (int i = 0; i < WIDE_ROWS && top < bottom; ++i, ++top) {
            const fb_data *row = fb + LCD_WIDTH * (top >> 3);
            for (int x = 0; x < LCD_WIDTH; ++x)
                *p++ = (row[x] >> (top & 7)) & 1 ? 0xffff : 0;
        }
        if (push_dma(wide, (uint32_t)(p - wide) * sizeof(*p)))
            return -1;
    }
    return 0;
}
#else
/* Push rows [top, bottom) at full width: the rows are contiguous in the
 * framebuffer, so the whole band goes out in DMA_CHUNK transfers. */
#ifdef HAVE_LCD_VSCROLL
/* They go to the panel's rows from AT on (where lcd_vscroll() keeps them). */
static LCD_RAMCODE int push_rows_at(const fb_data *fb, int32_t top,
                                    int32_t bottom, int32_t at)
#else
static LCD_RAMCODE int push_rows(const fb_data *fb, int32_t top,
                                 int32_t bottom)
#endif
{
    if (top < 0) top = 0;
    if (bottom > LCD_HEIGHT) bottom = LCD_HEIGHT;
    if (top >= bottom)
        return 0;
#ifndef HAVE_LCD_VSCROLL
    const int32_t at = top;
#endif
    if (push_window(0, (uint32_t)at, LCD_WIDTH, (uint32_t)(bottom - top)))
        return -1;
#ifdef HAVE_LCD_PALETTE
    (void)fb;
    while (top < bottom) {
        const int32_t end = MIN(top + SLEEP_ROWS, bottom);
        if (strips_push(top, end))
            return -1;
        top = end;
    }
    return 0;
#else
    const uint8_t *p = (const uint8_t *)(fb + LCD_WIDTH * top);
    uint32_t left = (uint32_t)(bottom - top) * LCD_WIDTH * sizeof(fb_data);
    while (left) {
        uint32_t n = left < DMA_CHUNK ? left : DMA_CHUNK;
        if (push_dma(p, n))
            return -1;
        p += n;
        left -= n;
    }
    return 0;
#endif
}
#endif

#ifdef HAVE_LCD_VSCROLL
/* Columns [x, x + width) of rows [top, bottom) to the panel's rows from AT
 * on, a word at a time: a strip the DMA's whole rows would make a screen
 * (the scrollbar beside a scrolled list). x and width even. */
static LCD_RAMCODE int push_columns_at(const fb_data *fb, int32_t x,
                                       int32_t width, int32_t top,
                                       int32_t bottom, int32_t at)
{
    if (push_window((uint32_t)x, (uint32_t)at, (uint32_t)width,
                    (uint32_t)(bottom - top)))
        return -1;
    for (int32_t y = top; y < bottom; y++) {
#ifdef HAVE_LCD_PALETTE
        (void)fb;
        uint32_t p[LCD_WIDTH / 4 / 2 + 2];      /* update_rect's narrowest */
        lcd_read_row(x, y, width, (fb_data *)p);
#else
        const uint32_t *p = (const uint32_t *)(fb + LCD_WIDTH * y + x);
#endif
        for (int32_t i = 0; i < width / 2; i++)
            if (push_data(p[i], 4))
                return -1;
    }
    return 0;
}

/* The panel's vertical scroll (lcd_vscroll()). What the panel is still to be
 * told goes with the next push, so that the rows a scroll brought in follow
 * it at once. */
static struct lcd_vscroll vs;

/* The panel's tearing-effect output (its init's 35 00: high through each
 * vertical blank, about 1 ms of a 17 ms refresh) on GPIO1.19, which stock
 * firmware waits for after a frame (F-0243). A new first row sent once a
 * blank had begun showed a refresh late, the rows sent after it at once:
 * for a refresh they stood where the old first row puts them (a list's
 * spring back flashed its incoming rows at the list's other end). So the
 * first row goes in ahead of a blank, and the rows it brings in right after
 * the blank begins, before the refresh reaches them. A thread yields until
 * shortly before the blank (from the refresh period, measured) and polls
 * the pin from there: a yield that comes back late only costs a refresh.
 * An interrupt can hide a blank or show it late (Bluetooth's sound is encoded
 * in the tick, up to a few ms): only edges seen as they came count for phase
 * and period, and a hidden one is taken as come when it was due. */
#define TE_EARLY_US  2000u      /* polled ahead of a blank */
#define TE_FRESH_US  100000u    /* an older phase is polled for again */
#define TE_SEARCH_US 40000u     /* a refresh, at most */
#define TE_BLANK_US  3000u      /* a blank, at most */
#define TE_REST_US   2000000u   /* no pulses: no sync for this long */
#define TE_REFRESH_US 17000u    /* a refresh, to within a quarter */
#define TE_EXACT_US  100u       /* two looks at the pin further apart: an
                                   interrupt came between */
#define TE_LATE_US   1000u      /* a blank not seen so long after it was due
                                   was hidden */
#define TE_HIDDEN    8          /* so many in a row: the phase is searched again */

static uint32_t te_seen;        /* sl6801_us() at the last edge caught */
static uint32_t te_period;      /* us from blank to blank; 0: not known */
static uint32_t te_failed;      /* sl6801_us() at the last search failed */
static int te_hidden;           /* blanks in a row that were not seen */

static bool te_high(void)
{
    return REG(YP3_PIN_INPUT(PIN_LCD_TE)) & YP3_PIN_BIT(PIN_LCD_TE);
}

/* Poll for the pin going high from low, for at most LIMIT us; EXACT: no
 * interrupt came between the last two looks */
static bool te_rise(uint32_t limit, uint32_t *at, bool *exact)
{
    bool last = te_high();
    const uint32_t t0 = sl6801_us();
    uint32_t before = t0;
    for (;;) {
        const bool high = te_high();
        const uint32_t now = sl6801_us();
        if (high && !last) {
            *at = now;
            *exact = now - before <= TE_EXACT_US;
            return true;
        }
        last = high;
        before = now;
        if (now - t0 > limit)
            return false;
    }
}

/* The refresh period and phase, from two exact edges with at most a few
 * blanks between them */
static bool te_find(void)
{
    const uint32_t t0 = sl6801_us();
    uint32_t first = 0, at;
    bool exact, one = false;
    te_hidden = 0;
    while (sl6801_us() - t0 < 3 * TE_SEARCH_US &&
           te_rise(TE_SEARCH_US, &at, &exact)) {
        if (!exact)
            continue;
        const uint32_t n = (at - first + TE_REFRESH_US / 2) / TE_REFRESH_US;
        if (one && n) {
            const uint32_t period = (at - first) / n;
            if (period > TE_REFRESH_US * 3 / 4 && period < TE_REFRESH_US * 5 / 4) {
                te_period = period;
                te_seen = at;
                return true;
            }
        }
        first = at;
        one = true;
    }
    te_period = 0;
    te_failed = sl6801_us();
    return false;
}

/* A blank's start caught at AT: the phase, and the period nudged */
static void te_caught(uint32_t at)
{
    const uint32_t n = (at - te_seen + te_period / 2) / te_period;
    if (n >= 1 && n <= 8) {
        const uint32_t period = (at - te_seen) / n;
        if (period > te_period * 7 / 8 && period < te_period * 9 / 8)
            te_period = (te_period * 3 + period) / 4;
    }
    te_seen = at;
}

static int push_param(const uint8_t *param, int len)
{
    while (len-- > 0)
        if (push_data(*param++, 1))
            return -1;
    return 0;
}

/* Show the scroll's first row first from the next refresh on, and return
 * when that refresh's blank begins (in a thread: a panic's update, with
 * interrupts off, sends the row at once) */
static int scroll_start(void)
{
    uint8_t first[2];
    lcd_vscroll_start(&vs, first, 0);
    const bool want = dma_irq_mode && irq_enabled() &&
        get_interrupt_number() == 0 &&
        (te_period || (sl6801_us() - te_failed > TE_REST_US && te_find()));
    bool sync = want;
    uint32_t limit = te_period + TE_EARLY_US;   /* the phase not known: any blank */
    if (sync) {
        uint32_t now = sl6801_us();
        if (now - te_seen < TE_FRESH_US) {
            uint32_t left = te_period - (now - te_seen) % te_period;
            while (left > TE_EARLY_US) {
                yield();
                now = sl6801_us();
                left = te_period - (now - te_seen) % te_period;
            }
            limit = left + TE_LATE_US;
        }
        /* out of a blank: one under way may have taken its row already */
        while (te_high() && sl6801_us() - now <= TE_BLANK_US)
            ;
        sync = !te_high();
    }
    if (push_command(DCS_VSCROLL_START) || push_param(first, sizeof first))
        return -1;
    uint32_t edge;
    bool exact;
    if (sync && te_rise(limit, &edge, &exact)) {
        if (exact)
            te_caught(edge);
        te_hidden = 0;
    } else if (want && (!sync || ++te_hidden >= TE_HIDDEN)) {
        /* no pulses, or none where they were due: a search, at once if they
         * were only hidden */
        te_failed = sl6801_us() - (sync ? TE_REST_US + 1 : 0);
        te_period = 0;
    }
    return 0;
}

/* Columns [x, x + width) of screen rows [top, bottom) where the panel
 * keeps them: rows outside the area as they are, the area's in one or two
 * runs (its frame memory wraps) */
static int push_mapped(const fb_data *fb, int32_t x, int32_t width,
                       int32_t top, int32_t bottom)
{
    if (vs.area_new) {
        uint8_t area[6];
        lcd_vscroll_area(&vs, area, 0, LCD_HEIGHT);
        if (push_command(DCS_VSCROLL_AREA) || push_param(area, sizeof area))
            return -1;
        x = 0, width = LCD_WIDTH, top = 0, bottom = LCD_HEIGHT;
    }
    if (vs.first_new) {
        if (scroll_start())
            return -1;
        vs.area_new = vs.first_new = false;
    }
    if (top < 0) top = 0;
    if (bottom > LCD_HEIGHT) bottom = LCD_HEIGHT;
    while (top < bottom) {
        int rows = bottom - top;
        const int32_t at = lcd_vscroll_place(&vs, top, &rows);
        const int32_t end = top + rows;
        if (width == LCD_WIDTH ? push_rows_at(fb, top, end, at)
                               : push_columns_at(fb, x, width, top, end, at))
            return -1;
        top = end;
    }
    return 0;
}

#ifdef HAVE_LCD_PHOTO
/* The photo (lcd.h). The panel keeps its colours for as long as nobody sends
 * other pixels there, so an update leaves out the bands that hold them and
 * whose pixels in the framebuffer are still the photo's: SUM tells. */
#define PHOTO_BANDS 32
static struct {
    int16_t x, y, width, height;    /* on the screen; x and width even */
    uint32_t sum[PHOTO_BANDS];
    uint32_t shown;                 /* a bit for each band in full colour */
    int coming;                     /* the band whose rows are on their way */
} lcd_photo;        /* arb reads it, by this name */

static uint32_t photo_sum(int band)
{
    const int last = MIN((band + 1) * LCD_PHOTO_BAND, lcd_photo.height);
    uint32_t sum = 0;
    for (int row = band * LCD_PHOTO_BAND; row < last; row++) {
        const uint8_t *p = (const uint8_t *)lcd_framebuffer_default.data +
            (lcd_photo.y + row) * LCD_FBWIDTH + lcd_photo.x / 2;
        int n = lcd_photo.width / 2;
        for (; n >= 4; n -= 4, p += 4)
            sum = (sum ^ load_le32(p)) * 16777619u;
        for (; n > 0; n--)
            sum = (sum ^ *p++) * 16777619u;
    }
    return sum;
}

/* push_mapped() without the photo's bands on the panel */
static int push_area(const fb_data *fb, int32_t x, int32_t width,
                     int32_t top, int32_t bottom)
{
    const int32_t left = lcd_photo.x, right = lcd_photo.x + lcd_photo.width;
    if (vs.first_new) {
        lcd_photo.shown = 0;        /* its rows move, or are sent again */
        lcd_photo.coming = -1;
    }
    if (x >= right || x + width <= left)
        return push_mapped(fb, x, width, top, bottom);
    while (top < bottom) {
        int32_t end = bottom;
        bool keep = false;
        if (top < lcd_photo.y)
            end = MIN(end, lcd_photo.y);
        else if (top < lcd_photo.y + lcd_photo.height) {
            const int band = (top - lcd_photo.y) / LCD_PHOTO_BAND;
            end = MIN(end, lcd_photo.y + MIN((band + 1) * LCD_PHOTO_BAND,
                                             lcd_photo.height));
            keep = (lcd_photo.shown & 1u << band) &&
                   photo_sum(band) == lcd_photo.sum[band];
            if (!keep) {
                lcd_photo.shown &= ~(1u << band);
                if (lcd_photo.coming == band)
                    lcd_photo.coming = -1;
            }
        }
        if (!keep) {
            if (push_mapped(fb, x, width, top, end))
                return -1;
        } else {
            /* what is beside it, no wider than push_columns_at() takes */
            for (int32_t a = x, n; a < x + width; a += n) {
                if (a >= left && a < right) {
                    n = right - a;
                    continue;
                }
                n = MIN((a < left ? MIN(left, x + width) : x + width) - a,
                        LCD_WIDTH / 4);
                if (push_mapped(fb, a, n, top, end))
                    return -1;
            }
        }
        top = end;
    }
    return 0;
}
#else
#define push_area push_mapped
#endif

static int push_rows(const fb_data *fb, int32_t top, int32_t bottom)
{
    return push_area(fb, 0, LCD_WIDTH, top, bottom);
}
#endif /* HAVE_LCD_VSCROLL */

/* ---- cold init --------------------------------------------------------- */

/* Board pad setup for the LCD. */
static const uint32_t lcd_pins[] = {
    PIN_LCD_BUS_1_18, PIN_LCD_BUS_3_1, PIN_LCD_BUS_3_2, PIN_LCD_BUS_3_3,
    PIN_LCD_1_5, PIN_LCD_1_4, PIN_LCD_1_3, PIN_LCD_1_2, PIN_LCD_1_1,
    PIN_LCD_1_0,
    PIN_LCD_BUS_3_10, PIN_LCD_RESET,
};

struct command_data {
    uint8_t command;
    uint8_t length;
    uint8_t bytes[16];
    uint8_t wait_ms;            /* after the command and its data */
};

/* GC9106 init table, sent after `fe fe ef` (panel_init); values from stock
 * firmware. lcd_command() inserts INVON before MADCTL and reorders the tail
 * (see there). The a3..b6 and f0/f1 entries
 * are GalaxyCore vendor registers; their roles are not documented here
 * (f0/f1 have the shape of gamma curves). */
static const struct command_data init_data[] = {
    {0xaf, 1, {0x80}, 0},
    {0xb3, 1, {0x03}, 0},
    {0xb6, 1, {0x11}, 0},
    {0xac, 1, {0x1a}, 0},
    {0xa3, 1, {0x11}, 0},
    {DCS_MADCTL, 1, {0xd0}, 0},        /* MY|MX|ML; replaced by MADCTL_FINAL */
    {DCS_PIXEL_FORMAT, 1, {0x05}, 0},  /* 16 bits/pixel (RGB565) */
    {0xb4, 1, {0x21}, 0},
    {0xf0, 14, {0x31,0x4c,0x24,0x58,0xa8,0x26,0x28,
                 0x00,0x2c,0x0c,0x0c,0x15,0x15,0x0f}, 0},
    {0xf1, 14, {0x0e,0x2d,0x24,0x3e,0x99,0x12,0x13,
                 0x00,0x0a,0x0d,0x0d,0x14,0x13,0x0f}, 0},
    {DCS_TEAR_ON, 1, {0x00}, 0},       /* mode 0 */
    {DCS_TEAR_SCANLINE, 1, {0x00}, 0},
};

#ifndef YP3_VARIANT_T28M
/* The switch boards' ST7735-type panels: DCS plus the panel's frame-rate,
 * power and gamma registers (b1..c5, e0/e1; the YP3-A's also f0/f4).
 * Values and waits from stock firmware. */
static const struct command_data init_yp3s[] = {
    {DCS_SOFT_RESET, 0, {0}, 120},
    {DCS_SLEEP_OUT, 0, {0}, 240},
    {0xb1, 3, {0x05, 0x3c, 0x3c}, 0},
    {0xb4, 1, {0x02}, 0},
    {0xb4, 1, {0x03}, 0},
    {0xc0, 3, {0x28, 0x08, 0x84}, 0},
    {0xc1, 1, {0xc0}, 0},
    {0xc2, 2, {0x0d, 0x00}, 0},
    {0xc3, 2, {0x8d, 0x2a}, 0},
    {0xc4, 2, {0x8d, 0xee}, 0},
    {0xc5, 1, {0x16}, 0},
    {0xe0, 16, {0x04,0x22,0x07,0x0a,0x2e,0x30,0x25,0x2a,
                0x28,0x26,0x2e,0x3a,0x00,0x01,0x03,0x13}, 0},
    {0xe1, 16, {0x04,0x16,0x06,0x0d,0x2d,0x26,0x23,0x27,
                0x27,0x25,0x2d,0x3b,0x00,0x01,0x04,0x13}, 0},
    {DCS_PIXEL_FORMAT, 1, {0x05}, 0},   /* 16 bits/pixel (RGB565) */
    {DCS_DISPLAY_ON, 0, {0}, 0},
    {DCS_MADCTL, 1, {0xc8}, 0},
    {DCS_COLUMN_SET, 4, {0x00, 0x00, 0x00, LCD_WIDTH - 1}, 0},
    {DCS_ROW_SET, 4, {0x00, 0x00, 0x00, LCD_HEIGHT - 1}, 0},
    {DCS_MEMORY_WRITE, 0, {0}, 0},
    {DCS_MADCTL, 1, {0xc8}, 0},
};

static const struct command_data init_yp3a[] = {
    {DCS_SOFT_RESET, 0, {0}, 120},
    {DCS_SLEEP_OUT, 0, {0}, 240},
    {0xf0, 1, {0x11}, 0},
    {0xf4, 3, {0xca, 0x78, 0x64}, 0},
    {0xb1, 3, {0x01, 0x08, 0x05}, 0},
    {0xb2, 3, {0x01, 0x08, 0x05}, 0},
    {0xb3, 6, {0x01, 0x08, 0x05, 0x01, 0x08, 0x05}, 0},
    {0xb4, 1, {0x02}, 0},
    {0xb4, 1, {0x03}, 0},
    {0xc0, 3, {0x28, 0x08, 0x04}, 0},
    {0xc1, 1, {0xc0}, 0},
    {0xc2, 2, {0x0d, 0x00}, 0},
    {0xc3, 2, {0x8d, 0x2a}, 0},
    {0xc4, 2, {0x8d, 0xee}, 0},
    {0xc5, 1, {0x07}, 0},
    {0xe0, 16, {0x04,0x22,0x07,0x0a,0x2e,0x30,0x25,0x2a,
                0x28,0x26,0x2e,0x3a,0x00,0x01,0x03,0x13}, 0},
    {0xe1, 16, {0x04,0x16,0x06,0x0d,0x2d,0x26,0x23,0x27,
                0x27,0x25,0x2d,0x3b,0x00,0x01,0x04,0x13}, 0},
    {DCS_PIXEL_FORMAT, 1, {0x05}, 0},
    {DCS_DISPLAY_ON, 0, {0}, 0},
    {DCS_MADCTL, 1, {0xc8}, 0},
    {DCS_COLUMN_SET, 4, {0x00, 0x00, 0x00, LCD_WIDTH - 1}, 0},
    {DCS_ROW_SET, 4, {0x00, 0x00, 0x00, LCD_HEIGHT - 1}, 0},
    {DCS_MEMORY_WRITE, 0, {0}, 200},
    {DCS_MADCTL, 1, {0xc8}, 0},
};

/* The YP3-A2's (F-0325): RGB order and inversion on, unlike the two above */
static const struct command_data init_yp3a2[] = {
    {DCS_SLEEP_OUT, 0, {0}, 120},
    {0xb1, 3, {0x05, 0x3c, 0x3c}, 0},
    {0xb2, 3, {0x05, 0x3c, 0x3c}, 0},
    {0xb3, 6, {0x05, 0x3c, 0x3c, 0x05, 0x3c, 0x3c}, 0},
    {0xb4, 1, {0x03}, 0},
    {0xc0, 3, {0xa4, 0x04, 0x84}, 0},
    {0xc1, 1, {0xc4}, 0},
    {0xc2, 2, {0x0d, 0x00}, 0},
    {0xc3, 2, {0x8d, 0x2a}, 0},
    {0xc4, 2, {0x8d, 0xee}, 0},
    {0xc5, 1, {0x04}, 0},
    {0xe0, 16, {0x07,0x18,0x0c,0x17,0x3b,0x35,0x2b,0x2e,
                0x2b,0x29,0x2f,0x39,0x00,0x02,0x00,0x10}, 0},
    {0xe1, 16, {0x05,0x15,0x0e,0x19,0x39,0x33,0x2d,0x30,
                0x2e,0x29,0x32,0x3e,0x00,0x01,0x05,0x10}, 0},
    {DCS_COLUMN_SET, 4, {0x00, 0x00, 0x00, LCD_WIDTH - 1}, 0},
    {DCS_ROW_SET, 4, {0x00, 0x00, 0x00, LCD_HEIGHT - 1}, 0},
    {DCS_TEAR_ON, 1, {0x00}, 0},
    {DCS_PIXEL_FORMAT, 1, {0x05}, 0},
    {DCS_MADCTL, 1, {0xc0}, 0},
    {DCS_INVERT_ON, 0, {0}, 0},
    {DCS_DISPLAY_ON, 0, {0}, 0},
    {DCS_MEMORY_WRITE, 0, {0}, 0},
    {DCS_MADCTL, 1, {0xc0}, 0},
};
#else
/* The T28M's ST7789-family panel (F-0243): stock firmware's list, in its
 * order, with its 120 ms after sleep-out; no software reset and no
 * inversion (21). The tearing-effect output goes on last (35: vertical
 * blank only), then 36 once more. 3A 05: RGB565. */
static const struct command_data init_t28m[] = {
    {DCS_SLEEP_OUT, 0, {0}, 120},
    {DCS_MADCTL, 1, {0x00}, 0},
    {DCS_PIXEL_FORMAT, 1, {0x05}, 0},
    {0xb2, 5, {0x0c, 0x0c, 0x00, 0x33, 0x33}, 0},
    {0xb7, 1, {0x35}, 0},
    {0xbb, 1, {0x2b}, 0},
    {0xc0, 1, {0x2c}, 0},
    {0xc2, 1, {0x01}, 0},
    {0xc3, 1, {0x11}, 0},
    {0xc4, 1, {0x20}, 0},
    {0xc6, 1, {0x0f}, 0},
    {0xd0, 2, {0xa4, 0xa1}, 0},
    {0xe0, 14, {0xd0,0x00,0x05,0x0e,0x15,0x0d,0x37,
                0x43,0x47,0x09,0x15,0x12,0x16,0x19}, 0},
    {0xe1, 14, {0xd0,0x00,0x05,0x0d,0x0c,0x06,0x2d,
                0x44,0x40,0x0e,0x1c,0x18,0x16,0x19}, 0},
    {DCS_DISPLAY_ON, 0, {0}, 0},
    {DCS_TEAR_ON, 1, {0x00}, 0},
    {DCS_MADCTL, 1, {MADCTL_FINAL}, 0},
};
#endif

/* Progress of the tail reordering in lcd_command()/lcd_data(). */
enum {
    TAIL_PENDING = 0,   /* TEAR_ON not seen yet */
    TAIL_TEAR_ON,       /* TEAR_ON held back; its data byte is captured */
    TAIL_SCANLINE,      /* TEAR_SCANLINE held back; data byte captured */
    TAIL_SENT,          /* reordered tail sent; drop the table's ff/11 */
    TAIL_DONE,          /* table's own sleep-out dropped */
};

struct cold_ctx {
    uint32_t inversion_command_sent;    /* INVON already inserted */
    uint32_t captured_tail_stage;       /* TAIL_* */
    uint8_t captured_35_data;           /* TEAR_ON data byte */
    uint8_t captured_44_data;           /* TEAR_SCANLINE data byte */
};

static uint32_t rmw(uintptr_t a, uint32_t clear, uint32_t set)
{
    uint32_t value = (REG(a) & ~clear) | set;
    REG(a) = value;
    return value;
}

/* Coherent 64-bit read of the 1 MHz counter: high, low, high again; a
 * changed high word means the low word wrapped in between, so retry once. */
static int counter_read(uint64_t *value)
{
    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        uint32_t hi0 = REG(SL6801_COUNTER_HI);
        uint32_t lo = REG(SL6801_COUNTER_LO);
        uint32_t hi1 = REG(SL6801_COUNTER_HI);
        if (hi0 == hi1) {
            *value = ((uint64_t)hi1 << 32) | lo;
            return 1;
        }
    }
    return 0;
}

/* Wait `units` ms. Busy-waits on the 1 MHz counter;
 * returns nonzero if the counter never advances far enough within
 * COLD_POLLS samples. Once the panel is up and a thread is calling, it
 * sleeps instead. */
static int delay_units(uint32_t units)
{
    uint64_t start, now;
    uint64_t ticks = (uint64_t)COUNTER_TICKS_PER_MS * units;

    if (lcd_state == LCD_READY && irq_enabled() &&
        get_interrupt_number() == 0) {
        /* panel restart on wake: let audio run */
        sleep(units * HZ / 1000 + 1);
        return 0;
    }

    if (!counter_read(&start))
        return 1;
    for (uint32_t polls = 0; polls < COLD_POLLS; ++polls)
        if (counter_read(&now) && now - start >= ticks)
            return 0;
    return 1;
}

static int wait_lcd(uint32_t mask, uint32_t wanted)
{
    for (uint32_t i = 0; i < COLD_POLLS; ++i)
        if ((REG(LCD_STATUS) & mask) == wanted)
            return 0;
    return 1;
}

static int lcd_command_raw(uint8_t value)
{
    /* FIFO, idle, START, DONE, final ACK (as push_command). */
    REG(LCD_COMMAND) = value;
    if (wait_lcd(LCD_STATUS_BUSY, 0))
        return 1;
    rmw(LCD_CONTROL, LCD_CTRL_CMD_BYTES_MASK | LCD_CTRL_KIND_MASK,
        LCD_CTRL_PIO_COMMAND);
    if (wait_lcd(LCD_STATUS_DONE, LCD_STATUS_DONE))
        return 1;
    REG(LCD_STATUS) = LCD_STATUS_DONE;
    return 0;
}

static int lcd_data_raw(uint8_t value)
{
    /* Stage both fields before waiting idle; no leading ACK. One byte:
     * count register 0. */
    REG(LCD_DATA) = value;
    REG(LCD_COUNT) = 0;
    if (wait_lcd(LCD_STATUS_BUSY, 0))
        return 1;
    rmw(LCD_CONTROL, LCD_CTRL_KIND_MASK, LCD_CTRL_DATA);
    if (wait_lcd(LCD_STATUS_DONE, LCD_STATUS_DONE))
        return 1;
    REG(LCD_STATUS) = LCD_STATUS_DONE;
    return 0;
}

static int lcd_command(struct cold_ctx *c, uint8_t value)
{
    /* The init table puts 35/44 (TEAR_ON/TEAR_SCANLINE) before panel_init's
     * fe ff 11; the byte stream sent is fe, ff, 35, 44, 11. Hold back the
     * table's 35/44 and their data, send that stream when the table's fe
     * arrives, then drop the table's own ff and 11. */
    if (c->captured_tail_stage == TAIL_TEAR_ON && value == DCS_TEAR_SCANLINE) {
        c->captured_tail_stage = TAIL_SCANLINE;
        return 0;
    }
    if (c->captured_tail_stage == TAIL_SCANLINE && value == GC_INTER_REG_EN1) {
        if (lcd_command_raw(GC_INTER_REG_EN1) || lcd_command_raw(GC_CMD_FF) ||
            lcd_command_raw(DCS_TEAR_ON) ||
            lcd_data_raw(c->captured_35_data) ||
            lcd_command_raw(DCS_TEAR_SCANLINE) ||
            lcd_data_raw(c->captured_44_data) ||
            lcd_command_raw(DCS_SLEEP_OUT)) return 1;
        c->captured_tail_stage = TAIL_SENT;
        return 0;
    }
    if (c->captured_tail_stage == TAIL_SENT &&
        (value == GC_CMD_FF || value == DCS_SLEEP_OUT)) {
        if (value == DCS_SLEEP_OUT) c->captured_tail_stage = TAIL_DONE;
        return 0;
    }
    if (value == DCS_TEAR_ON && c->inversion_command_sent) {
        c->captured_tail_stage = TAIL_TEAR_ON;
        return 0;
    }
    /* A standalone 0x21 goes out between A3 and 36 (this panel needs
     * inversion on to show RGB565 values as themselves). */
    if (value == DCS_MADCTL && !c->inversion_command_sent) {
        if (lcd_command_raw(DCS_INVERT_ON)) return 1;
        c->inversion_command_sent = 1;
    }
    return lcd_command_raw(value);
}

static int lcd_data(struct cold_ctx *c, uint8_t value)
{
    if (c->captured_tail_stage == TAIL_TEAR_ON) {
        c->captured_35_data = value;
        return 0;
    }
    if (c->captured_tail_stage == TAIL_SCANLINE) {
        c->captured_44_data = value;
        return 0;
    }
    return lcd_data_raw(value);
}

static int panel_init(struct cold_ctx *c)
{
    /* fe fe ef (inter register enable) goes out before the table. */
    if (lcd_command(c, GC_INTER_REG_EN1) || lcd_command(c, GC_INTER_REG_EN1) ||
        lcd_command(c, GC_INTER_REG_EN2))
        return 1;
    for (unsigned i = 0; i < sizeof(init_data) / sizeof(init_data[0]); ++i) {
        if (lcd_command(c, init_data[i].command)) return 1;
        for (unsigned j = 0; j < init_data[i].length; ++j)
            if (lcd_data(c, init_data[i].bytes[j])) return 1;
    }
    if (lcd_command(c, GC_INTER_REG_EN1) || lcd_command(c, GC_CMD_FF) ||
        lcd_command(c, DCS_SLEEP_OUT))
        return 1;
    /* The panel needs 120 ms after sleep-out. */
    if (delay_units(120)) return 1;
    if (lcd_command(c, DCS_DISPLAY_ON) || lcd_command(c, DCS_MEMORY_WRITE))
        return 1;
    return 0;
}

static int send_table(const struct command_data *t, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) {
        if (lcd_command_raw(t[i].command)) return 1;
        for (unsigned j = 0; j < t[i].length; ++j)
            if (lcd_data_raw(t[i].bytes[j])) return 1;
        if (t[i].wait_ms && delay_units(t[i].wait_ms)) return 1;
    }
    return 0;
}
#define TABLE(t) (t), sizeof(t) / sizeof((t)[0])

/* Reset pulse and the full init table: from any panel state. */
static int panel_restart(struct cold_ctx *c)
{
    /* Panel reset pulse (low = reset): high 10, low 10, high 50 ms (the
     * YP3-A and the T28M 120 ms), then the init. */
    const uint32_t reset = RESET_PIN;
    yp3_pin_write(PIN_OWNER_LCD, reset, true);
    if (delay_units(10)) return 1;
    yp3_pin_write(PIN_OWNER_LCD, reset, false);
    if (delay_units(10)) return 1;
    yp3_pin_write(PIN_OWNER_LCD, reset, true);
    if (delay_units(RESET_WAIT_MS)) return 1;

#ifdef YP3_VARIANT_T28M
    if (yp3_board() == YP3_BOARD_T28M) return send_table(TABLE(init_t28m));
#else
    if (yp3_board() == YP3_BOARD_YP3A) return send_table(TABLE(init_yp3a));
    if (yp3_board() == YP3_BOARD_YP3S) return send_table(TABLE(init_yp3s));
    if (yp3_board() == YP3_BOARD_YP3A2) return send_table(TABLE(init_yp3a2));
#endif
    if (panel_init(c)) return 1;
    /* Final standalone 36=c0 orientation. */
    if (lcd_command_raw(DCS_MADCTL) || lcd_data_raw(MADCTL_FINAL)) return 1;
    return 0;
}

/* Controller config with the YP3 board values: mode 0, all mode-0 fields
 * zero; then the pin enables and pin selects. */
static void controller_config(void)
{
    rmw(LCD_IF_MODE, LCD_IF_MODE_SELECT, 0);
    REG(LCD_MODE0_CONFIG) = 0;
    rmw(GPIO_PIN_ENABLE, 0, LCD_PIN_ENABLE_BITS);
    REG(LCD_PIN_SEL_LO) = LCD_PIN_SEL_LO_VALUE;
    REG(LCD_PIN_SEL_HI) = LCD_PIN_SEL_HI_VALUE;
}

#if !defined(YP3_VARIANT_A) && !defined(YP3_VARIANT_S) && \
    !defined(YP3_VARIANT_T28M)
/* Board detection, before the panel's first start. The panels' ID
 * registers read nothing back on these boards (no read strobe).
 *
 * First the board flag an installer wrote (board_flag()), then the stock
 * partition table at flash 0xd000, which Rockbox never
 * writes: its firmware entry (from stock firmware) gives "FIRM", 0xe000,
 * then the stock firmware's length, which differs per board
 * (yp3_stock_firm_len()). */
/* Not listed: 0x178418, a later YP3 build that has also been found on a
 * YP3-A (the table keeps the length of the stock last installed): it is
 * measured. */
static const struct stock_firm {
    uint32_t len;
    enum yp3_board board;
    bool cell_unknown;      /* charges as a board no stock build names */
} stock_firm[] = {
    { 0x192b18u, YP3_BOARD_YP3 },
    { 0x192570u, YP3_BOARD_YP3 },      /* the Genai GN-408's stock */
    { 0x194880u, YP3_BOARD_YP3 },      /* 2.0.46, with a 0x500 boot header (below) */
    { 0x174190u, YP3_BOARD_YP3S },
    { 0x174270u, YP3_BOARD_YP3S },     /* the black YP3-S's stock */
    { 0x1713a8u, YP3_BOARD_YP3S },     /* a third YP3-S stock build */
    { 0x1b9550u, YP3_BOARD_YP3A },
    { 0x1b1a00u, YP3_BOARD_YP3A },     /* a YP3-A board in a YP3-S case */
    { 0x1b1b28u, YP3_BOARD_YP3A, true },   /* with micro-USB; its ladder idles
                                            * at 0xd87, below a YP3's */
    { 0x1b1d40u, YP3_BOARD_YP3A },     /* rockbox issue 56's, charge word too (F-0313) */
    { 0x17b6f8u, YP3_BOARD_YP3V },
    { 0x192868u, YP3_BOARD_YP3C },     /* rockbox issue 60's (F-0317) */
    { 0x194b40u, YP3_BOARD_YP3C, true },   /* a second YP3-C stock build */
    { 0x1cb8c0u, YP3_BOARD_YP3A2, true },   /* rockbox issue 65's (F-0324): its
                                            * stock charges at 200 */
};

/* Then, for a table not listed, the boot loader's header word at flash 0x1c
 * (from stock firmware, F-0257): 0x500 on the YP3-V, 0x400 on the other
 * boards. Not proof: a YP3 has come with 0x500 too (F-0316; listed above). */
#define BOOT_HEADER_1C      (*(const volatile uint32_t *)0xc0001cu) /* XIP */
#define BOOT_HEADER_1C_YP3V 0x500u

/* stock_firm[]'s entry for the table's FIRM length (*LEN, 0 without a FIRM
 * entry), or NULL. */
static const struct stock_firm *listed_stock(uint32_t *len)
{
    *len = yp3_stock_firm_len();
    for (unsigned i = 0; *len && i < sizeof stock_firm / sizeof stock_firm[0]; i++)
        if (stock_firm[i].len == *len)
            return &stock_firm[i];
    return NULL;
}

/* The installer's flag (board-flag-yp3.h), at flash 0x1FB000. It names the
 * board before anything else does: the table names the stock build last
 * installed, which can be another board's. */
#define BOARD_FLAG          ((const volatile uint8_t *)0xdfb000u)   /* XIP */
static const struct { char id[16]; enum yp3_board board; } flag_ids[] = {
    { "yp3",   YP3_BOARD_YP3 },
    { "yp3-s", YP3_BOARD_YP3S },
    { "yp3-a", YP3_BOARD_YP3A },
    { "yp3-v", YP3_BOARD_YP3V },
    { "yp3-c", YP3_BOARD_YP3C },
    { "yp3-a2", YP3_BOARD_YP3A2 },
};
#include "board-flag-yp3.h"

/* From the flash alone, before the panel's first start (so a refused cold
 * start still knows the board): the flag, else the list, else the YP3-V's
 * boot loader. A known stock build names the board when the list does
 * (the flag agreeing) or the flag was written from one; any other board
 * may be another model, so it charges at the family's lowest current
 * (power-yp3.c), as does one listed as cell_unknown, whatever its flag. */
static int flash_board = -1;
static uint32_t flash_len;
static bool flash_flag;
static unsigned flash_how;
static enum yp3_board_source board_source = YP3_SOURCE_MEASURED;
bool yp3_board_known;

static void board_from_flash(void)
{
    struct board_flag f;
    const struct stock_firm *stock = listed_stock(&flash_len);
    int listed = stock ? (int)stock->board : -1;
    int flag = board_flag(flash_len, &f);

    if (f.ignored && strcmp(f.ignored, "none"))
        dev_log("board flag ignored: %s (version %u, FIRM length %06lx, id %s)",
                f.ignored, f.version, (unsigned long)f.firm_len, f.id);
    flash_flag = flag >= 0;
    flash_how = flash_flag ? f.how : 0;
    flash_board = flash_flag ? flag : listed;
    board_source = flash_flag ? YP3_SOURCE_FLAG : YP3_SOURCE_STOCK;
    yp3_board_known = flash_flag ? flash_how == BOARD_FLAG_HOW_STOCK || flag == listed
                                 : listed >= 0;
    if (stock && stock->cell_unknown)
        yp3_board_known = false;
    if (flash_board < 0) {
        board_source = YP3_SOURCE_MEASURED;
        if (BOOT_HEADER_1C == BOOT_HEADER_1C_YP3V) {
            flash_board = YP3_BOARD_YP3V;
            board_source = YP3_SOURCE_BOOT;
        }
    }
    if (flash_board >= 0)
        yp3_board_id = flash_board;
}

void yp3_board_info(struct yp3_board_info *info)
{
    info->source = board_source;
    const struct stock_firm *stock = listed_stock(&info->table_len);
    info->listed = stock ? (int)stock->board : -1;
    board_flag(info->table_len, &info->flag);
}

/* An unknown table (another stock version) falls back to measurements
 * (2026-12-11), which a YP3 without a card defeats (its idle ladder then
 * reads as a switch board's):
 *  - the key ladder at idle: the YP3's sits at ~0xe74, the switch boards'
 *    near full scale (0xfe9..0xfff). A held key reads lower on every
 *    board; wait for idle, and take the YP3 if it never comes.
 *  - on a switch board, the panel's tearing-effect output: the YP3-A's
 *    module wires it (to GPIO1.19), a pulse a frame. So does the YP3's
 *    (2026-12-18: 6 edges in 50 ms), which is why a YP3 without a card
 *    comes up as a YP3-A here. */
#define LADDER_IDLE_MIN     0xd00u  /* below: a key is held */
#define LADDER_SWITCH_IDLE  0xfa0u  /* at or above: a switch board */
#define LADDER_WAIT_MS      1000u
#define TE_WATCH_US         50000u  /* the YP3-A's panel: 12 edges in 50 ms */
#define TE_EDGES            2u

static uint32_t ladder_idle(void)
{
    uint32_t raw = 0;
    adc_init();
    if (!yp3_adc_ready())
        return 0;
    for (unsigned ms = 0; ms <= LADDER_WAIT_MS; ms += 10) {
        sl6801_udelay(ms ? 10000 : 1000);
        raw = REG(ADC_KEY_SAMPLE) & 0xfffu;
        if (raw >= LADDER_IDLE_MIN)
            break;
    }
    return raw;
}

static unsigned te_edges(void)
{
    unsigned edges = 0;
    uint32_t last, t0;
    yp3_pin_config(PIN_OWNER_LCD, PIN_LCD_TE);
    sl6801_udelay(100);
    last = REG(YP3_PIN_INPUT(PIN_LCD_TE)) & YP3_PIN_BIT(PIN_LCD_TE);
    t0 = REG(SL6801_COUNTER_LO);
    while (REG(SL6801_COUNTER_LO) - t0 < TE_WATCH_US && edges < TE_EDGES) {
        uint32_t v = REG(YP3_PIN_INPUT(PIN_LCD_TE)) & YP3_PIN_BIT(PIN_LCD_TE);
        if (v != last)
            edges++;
        last = v;
    }
    return edges;
}

/* Sets yp3_board_id. Returns 1 on a panel error; *started says whether the
 * panel already runs with the detected board's set-up. */
static int detect_board(struct cold_ctx *c, bool *started)
{
    uint32_t raw = 0;
    unsigned edges = 0;

    *started = false;
    if (flash_board < 0 && (raw = ladder_idle()) >= LADDER_SWITCH_IDLE) {
        /* Start as the YP3-S, then look for the YP3-A's TE pulses. */
        yp3_board_id = YP3_BOARD_YP3S;
        if (panel_restart(c) || lcd_command_raw(DCS_TEAR_ON) || lcd_data_raw(0))
            return 1;
        edges = te_edges();
        if (edges >= TE_EDGES)
            yp3_board_id = YP3_BOARD_YP3A;
        else
            *started = true;
    }
#ifdef YP3_DEV
    static const char *const names[] = { "YP3", "YP3-S", "YP3-A", "YP3-V",
                                        "YP3-C", "YP3-A2" };
    dev_log("board: %s (%s, how %u, %s by stock, stock firmware %06lx, boot "
            "header %03lx, key ladder %03lx, TE edges %u)", names[yp3_board_id],
            flash_flag ? "flag" : "no flag", flash_how,
            yp3_board_known ? "named" : "not named", (unsigned long)flash_len,
            (unsigned long)BOOT_HEADER_1C, (unsigned long)raw, edges);
#endif
    return 0;
}
#endif

static int cold_start(void)
{
    struct cold_ctx c = {0};

    /* Cold boot leaves clock source 8 disabled (CLK_ROOT == 0x51); it is
     * enabled below after the 0x5c gate is acknowledged. Refuse unless
     * CLK_ROOT is in its cold state (or a transfer is in flight). */
    if (REG(CLK_ROOT) != CLK_ROOT_COLD)
        return 1;
    if (REG(LCD_STATUS) & LCD_STATUS_BUSY) return 1;

    /* The key ladder pad must be analog before the LCD bus works (else
     * coloured noise; only its mux is set here, the full setup is what the
     * key ADC applies later anyway). */
    yp3_pin_config(PIN_OWNER_KEYS, PIN_KEY_LADDER);
    for (unsigned i = 0; i < sizeof lcd_pins / sizeof lcd_pins[0]; ++i)
        yp3_pin_config(PIN_OWNER_LCD, lcd_pins[i]);
#ifndef YP3_VARIANT_T28M
    if (yp3_board() == YP3_BOARD_YP3A2) {
        yp3_pin_config(PIN_OWNER_LCD, PIN_LCD_LOW_YP3A2);
        yp3_pin_config(PIN_OWNER_LCD, PIN_LCD_RESET_YP3A2);
    }
#endif

    if (!sl6801_clock_gate_enable(CLK_GATE_ID_LCD)) return 1;
    /* Enable source 8 (96 MHz), select it for selector 0x3f, divide by 6
     * (16 MHz LCD clock; the T28M 3, 32 MHz), then enable the selector. */
    rmw(CLK_ROOT, 0, CLK_ROOT_SOURCE8_ENABLE);
    rmw(CLK_SEL_3F, 0, CLK_SEL_3F_SOURCE8);
    rmw(CLK_SEL_3F, CLK_SEL_3F_DIV_MASK, CLK_SEL_3F_DIV(LCD_CLOCK_DIV));
    rmw(CLK_SEL_3F, 0, CLK_SEL_ENABLE);

    controller_config();
#if !defined(YP3_VARIANT_A) && !defined(YP3_VARIANT_S) && \
    !defined(YP3_VARIANT_T28M)
    bool started;
    if (detect_board(&c, &started))
        return 1;
    if (started)
        return 0;
#endif
    return panel_restart(&c);
}

/* Clear to black after reset and init, then wait 100 ms (the T28M 10 ms;
 * from stock firmware; need not established). */
static __attribute__((noinline)) int open_tail(void)
{
#ifdef HAVE_LCD_PALETTE
    memset(lcd_framebuffer_default.data, 0, FRAMEBUFFER_SIZE);
    if (dma_setup() || push_rows(SCREEN_PIXELS, 0, LCD_HEIGHT))
#else
    fb_data *fb = (fb_data *)lcd_framebuffer_default.fb_ptr;
    if (!fb)
        return 1;
    memset(fb, 0, FRAMEBUFFER_SIZE);
    if (dma_setup() || push_rows(fb, 0, LCD_HEIGHT))
#endif
        return 1;
    return delay_units(OPEN_WAIT_MS);
}

void lcd_init_device(void)
{
    if (lcd_state != LCD_UNINIT)
        return;

#if !defined(YP3_VARIANT_A) && !defined(YP3_VARIANT_S) && \
    !defined(YP3_VARIANT_T28M)
    board_from_flash();
#endif
    int err = cold_start();
    if (!err)
        err = open_tail();
    /* PWM3 backlight setup (25 % duty) happens with the panel bring-up. */
    if (!err)
        err = yp3_backlight_cold_setup();
    lcd_state = err ? LCD_FAILED : LCD_READY;
    if (!err) {
        semaphore_init(&dma_sem, 1, 0);
        mutex_init(&lcd_mtx);
        yp3_irq_install(DMA_IRQ, dma_irq);
        yp3_irq_clear(DMA_IRQ);
        yp3_irq_enable(DMA_IRQ);
        dma_irq_mode = true;
#ifdef HAVE_LCD_VSCROLL
        yp3_pin_config(PIN_OWNER_LCD, PIN_LCD_TE);
        te_find();
#endif
    }
}

/* ---- Rockbox API ------------------------------------------------------- */


static bool lcd_inverted;       /* lcd_set_invert_display, kept for wakes */

/* The YP3's panel shows RGB565 values as themselves with inversion on, the
 * YP3-A2's too; the switch boards' with it off, as the T28M's (stock
 * firmware sends no 21, F-0243). */
static uint32_t invert_command(bool inverted)
{
#ifdef YP3_VARIANT_T28M
    return inverted ? DCS_INVERT_ON : DCS_INVERT_OFF;
#else
    return inverted == yp3_board_switch() ? DCS_INVERT_ON : DCS_INVERT_OFF;
#endif
}

#ifdef HAVE_LCD_ENABLE
/* Off (lcd_sleep, a while after the backlight went off): display off and
 * asleep; on (backlight on): awake with the current frame, then the
 * backlight (the caller) comes on.
 *
 * Sleep and wake send `fe ef 10` / `fe ef 11`, then `fe ff`, as the init
 * table does before its own sleep-out: without the `fe ff`,
 * pixel pushes that raced the sleep
 * (lcd_on was checked outside the lock) could land in configuration
 * registers and leave the panel white until a reset. The panel needs
 * 120 ms between sleep-in and sleep-out, and 120 ms after sleep-out.
 *
 * The plain YP3 (gc_panel()) sleeps and wakes as its stock firmware does:
 * some units' panels came back white from the sequence above. Sleep is
 * `fe ef 10` alone; wake is `fe ef 11`, 10 ms, `11`, 150 ms, the frame,
 * and the backlight (the caller) 250 ms later. No display off/on, no
 * `fe ff`, no inversion unless it changed while asleep, and the
 * controller's clock and setup stay as they are. */
static bool lcd_on = true;
static long lcd_slept_tick;
static bool invert_pending;     /* changed while asleep: sent at the wake */

/* The plain YP3's GC9106, not the switch boards' or the T28M's panel */
static inline bool gc_panel(void)
{
#ifdef YP3_VARIANT_T28M
    return false;
#else
    return !yp3_board_st7735();
#endif
}

static int gc_panel_sleep(void)
{
    return push_command(GC_INTER_REG_EN1) || push_command(GC_INTER_REG_EN2) ||
           push_command(DCS_SLEEP_IN);
}

static int gc_panel_wake(void)
{
    if (push_command(GC_INTER_REG_EN1) || push_command(GC_INTER_REG_EN2) ||
        push_command(DCS_SLEEP_OUT))
        return 1;
    sleep(HZ / 100 + 1);                /* 10 ms */
    if (push_command(DCS_SLEEP_OUT))
        return 1;
    sleep(HZ * 15 / 100 + 1);           /* 150 ms */
    if (invert_pending && push_command(invert_command(lcd_inverted)))
        return 1;
    invert_pending = false;
    if (push_rows(SCREEN_PIXELS, 0, LCD_HEIGHT))
        return 1;
    sleep(HZ / 4);                      /* then the backlight */
    return 0;
}

/* Sleep in/out. GC9106: one command after `fe ef` (inter register enable
 * 1/2), then `fe ff`; the switch boards' panels take it plainly, the
 * T28M's too. The T28M's wake is stock firmware's: 11, 10 ms, 11, 10 ms
 * (F-0243; the datasheet asks 5 ms after 11). */
static int panel_page_command(uint8_t command)
{
#ifdef YP3_VARIANT_T28M
    if (command == DCS_SLEEP_OUT)
        return push_command(command) || delay_units(10) ||
               push_command(command) || delay_units(10);
    return push_command(command);
#else
    if (yp3_board_st7735())
        return push_command(command);
    return push_command(GC_INTER_REG_EN1) || push_command(GC_INTER_REG_EN2) ||
           push_command(command) ||
           push_command(GC_INTER_REG_EN1) || push_command(GC_CMD_FF);
#endif
}

void lcd_enable(bool on)
{
    if (on == lcd_on || lcd_state != LCD_READY)
        return;
    mutex_lock(&lcd_mtx);
    int err;
    if (on) {
        long since = current_tick - lcd_slept_tick;
        if (since < PANEL_SLEEP_SETTLE)
            sleep(PANEL_SLEEP_SETTLE - since + 1);
        if (gc_panel()) {
            err = gc_panel_wake();
            lcd_on = true;
            goto out;
        }
        err = !sl6801_clock_gate_enable(CLK_GATE_ID_LCD);
        if (!err) {
            /* The gate loses the controller's setup (white panel without) */
            controller_config();
            err = dma_setup();
        }
        err = err || panel_page_command(DCS_SLEEP_OUT) ||
              push_command(invert_command(lcd_inverted));
        if (!err) {
            sleep(PANEL_SLEEP_SETTLE + 1);
            err = push_rows(SCREEN_PIXELS,
                            0, LCD_HEIGHT) ||
                  push_command(DCS_DISPLAY_ON);
            /* display-on shows white until the panel has refreshed a few
             * times: keep the backlight off for ~3 frames */
            if (!err)
                sleep(PANEL_ON_SETTLE + 1);
        }
        lcd_on = true;
    } else {
        lcd_on = false;         /* no pushes from here (checked in the lock) */
#ifdef HAVE_LCD_PHOTO
        lcd_photo.shown = 0;    /* the wake sends the whole framebuffer */
#endif
        if (gc_panel()) {
            err = gc_panel_sleep();
            lcd_slept_tick = current_tick;
            goto out;
        }
        err = push_command(DCS_DISPLAY_OFF) ||
              panel_page_command(DCS_SLEEP_IN);
        lcd_slept_tick = current_tick;
        /* Nothing reaches the controller until the wake above re-enables
         * its clock and re-applies its setup (lost across the gate). */
        if (!err)
            sl6801_clock_gate_disable(CLK_GATE_ID_LCD);
    }
out:
    if (err)
        lcd_state = LCD_FAILED;
    mutex_unlock(&lcd_mtx);
    if (on)
        send_event(LCD_EVENT_ACTIVATION, NULL);
}

#ifdef HAVE_LCD_SLEEP
/* Called by the backlight thread a while after the backlight went off. */
void lcd_sleep(void)
{
    lcd_enable(false);
}

/* At shutdown, so the shutdown screen shows. */
void lcd_awake(void)
{
    lcd_enable(true);
}
#endif

bool lcd_active(void)
{
    return lcd_on;
}
#endif

static void update_rows(int top, int bottom)
{
    bool lock = dma_irq_mode && irq_enabled() && get_interrupt_number() == 0;
    if (lock)
        mutex_lock(&lcd_mtx);
    if (lcd_state == LCD_READY &&
#ifdef HAVE_LCD_ENABLE
        lcd_on &&               /* inside the lock: never into a sleeping
                                   panel */
#endif
        push_rows(SCREEN_PIXELS, top,
                  bottom))
        lcd_state = LCD_FAILED;
    if (lock)
        mutex_unlock(&lcd_mtx);
}

#ifdef HAVE_LCD_VSCROLL
/* Columns [x, x + width) of rows [top, bottom), as update_rows() */
static void update_columns(int x, int width, int top, int bottom)
{
    bool lock = dma_irq_mode && irq_enabled() && get_interrupt_number() == 0;
    if (lock)
        mutex_lock(&lcd_mtx);
    if (lcd_state == LCD_READY && lcd_on &&
        push_area(SCREEN_PIXELS, x, width,
                  top, bottom))
        lcd_state = LCD_FAILED;
    if (lock)
        mutex_unlock(&lcd_mtx);
}

void lcd_vscroll(int top, int height, int dy)
{
    if (dy == 0 || !lcd_vscroll_fits(top, height, dy))
        return;
    lcd_vscroll_framebuffer(top, height, dy);
    bool lock = dma_irq_mode && irq_enabled() && get_interrupt_number() == 0;
    if (lock)
        mutex_lock(&lcd_mtx);
#ifdef HAVE_LCD_PHOTO
    /* a list where the cover was: lcd_photo_next() would sum its rows at
     * every frame, which halved the frames; the next cover drawn is placed */
    if (top < lcd_photo.y + lcd_photo.height && top + height > lcd_photo.y)
        lcd_photo.width = lcd_photo.height = 0;
#endif
    lcd_vscroll_step(&vs, top, height, dy);
    if (lock)
        mutex_unlock(&lcd_mtx);
}
#endif

#ifdef HAVE_LCD_PHOTO
void lcd_photo_place(int x, int y, int width, int height)
{
    /* whole bytes of the framebuffer; the odd column out stays as it is there */
    const int left = MAX((x + 1) & ~1, 0);
    const int right = MIN(x + width, LCD_WIDTH) & ~1;
    mutex_lock(&lcd_mtx);
    const bool same = lcd_photo.x == left && lcd_photo.y == y &&
        lcd_photo.width == right - left && lcd_photo.height == height;
    lcd_photo.coming = -1;
    lcd_photo.x = left;
    lcd_photo.y = y;
    lcd_photo.width = right - left;
    lcd_photo.height = height;
    if (left >= right || y < 0 || height <= 0 || y + height > LCD_HEIGHT ||
        height > PHOTO_BANDS * LCD_PHOTO_BAND)
        lcd_photo.width = lcd_photo.height = 0;
    if (!same)
        lcd_photo.shown = 0;
    for (int band = 0; band * LCD_PHOTO_BAND < lcd_photo.height; band++) {
        const uint32_t sum = photo_sum(band);
        if (sum != lcd_photo.sum[band])
            lcd_photo.shown &= ~(1u << band);
        lcd_photo.sum[band] = sum;
    }
    mutex_unlock(&lcd_mtx);
}

int lcd_photo_next(int row)
{
    int found = -1;
    mutex_lock(&lcd_mtx);
    if (lcd_state == LCD_READY && lcd_on)
        for (int band = (row + LCD_PHOTO_BAND - 1) / LCD_PHOTO_BAND;
             found < 0 && band * LCD_PHOTO_BAND < lcd_photo.height; band++)
            if (!(lcd_photo.shown & 1u << band) &&
                photo_sum(band) == lcd_photo.sum[band])
                found = band * LCD_PHOTO_BAND;
    mutex_unlock(&lcd_mtx);
    return found;
}

void lcd_photo_rows(int x, int row, int width, int rows, const fb_data *pixels)
{
    const int band = row / LCD_PHOTO_BAND;
    int err = 0;
    mutex_lock(&lcd_mtx);
    if (lcd_state != LCD_READY || !lcd_on || row + rows > lcd_photo.height ||
        x > lcd_photo.x || x + width < lcd_photo.x + lcd_photo.width)
        goto out;
    if (vs.first_new) {
        /* the scroll first; push_area() sends nothing for no rows */
        lcd_photo.shown = 0;
        lcd_photo.coming = -1;
        err = push_mapped(SCREEN_PIXELS, 0, LCD_WIDTH, 0, 0);
    }
    if (row % LCD_PHOTO_BAND == 0)
        lcd_photo.coming = band;
    for (int i = 0; i < rows && !err && lcd_photo.coming == band; i++) {
        const unsigned char *p =
            (const unsigned char *)(pixels + width * i + lcd_photo.x - x);
        int one = 1;
        const int at = lcd_vscroll_place(&vs, lcd_photo.y + row + i, &one);
        err = push_window(lcd_photo.x, at, lcd_photo.width, 1);
        for (int n = lcd_photo.width / 2; n > 0 && !err; n--, p += 4)
            err = push_data(load_le32(p), 4);
    }
    if (!err && lcd_photo.coming == band &&
        (row + rows == lcd_photo.height ||
         (row + rows) % LCD_PHOTO_BAND == 0)) {
        lcd_photo.coming = -1;
        if (photo_sum(band) == lcd_photo.sum[band])
            lcd_photo.shown |= 1u << band;
        else    /* drawn over meanwhile */
            err = push_area(SCREEN_PIXELS, 0, LCD_WIDTH,
                            lcd_photo.y + band * LCD_PHOTO_BAND,
                            lcd_photo.y + row + rows);
    }
    if (err)
        lcd_state = LCD_FAILED;
out:
    mutex_unlock(&lcd_mtx);
}

unsigned lcd_photo_shown(void)
{
    return lcd_photo.shown;
}
#endif

void lcd_update_rect(int x, int y, int width, int height)
{
    if (lcd_state != LCD_READY || width <= 0 || height <= 0 ||
        x >= LCD_WIDTH || x + width <= 0)
        return;

#ifdef HAVE_LCD_VSCROLL
    /* a narrow strip a word at a time (from an even column, an even width) */
    if (width * 4 <= LCD_WIDTH) {
        int x1 = MIN(x + width, LCD_WIDTH);
        x = MAX(x, 0) & ~1;
        x1 = MIN((x1 + 1) & ~1, LCD_WIDTH);
        update_columns(x, x1 - x, y, y + height);
        return;
    }
#endif
    update_rows(y, y + height);
}

void lcd_update(void)
{
    if (lcd_state != LCD_READY)
        return;
#ifdef YP3_DEV
    static unsigned frames;
    uint32_t t0 = REG(SL6801_COUNTER_LO);
#endif
    update_rows(0, LCD_HEIGHT);
#ifdef YP3_DEV
    if (++frames <= 3)
        dev_log("lcd_update: full frame %lu us",
                    (unsigned long)(REG(SL6801_COUNTER_LO) - t0));
#endif
}

/* The YP3's panel inverts in hardware: INVON (0x21) is normal there.
 * While the panel sleeps (controller clock gated) the setting waits for
 * the wake. */
void lcd_set_invert_display(bool yesno)
{
    bool lock = dma_irq_mode && irq_enabled() && get_interrupt_number() == 0;
    if (lock)
        mutex_lock(&lcd_mtx);
    lcd_inverted = yesno;
#ifdef HAVE_LCD_ENABLE
    if (!lcd_on)
        invert_pending = true;
#endif
    if (lcd_state == LCD_READY &&
#ifdef HAVE_LCD_ENABLE
        lcd_on &&
#endif
        push_command(invert_command(yesno)))
        lcd_state = LCD_FAILED;
    if (lock)
        mutex_unlock(&lcd_mtx);
}

#ifdef YP3_DEV
/* Dev shell `lcdrd`: one command, then a read of `bytes` (1..16) from the
 * panel, for its ID registers (04h, DAh..DCh). A read is the command +
 * data shape with the write bit clear; where the controller puts the
 * bytes is not known, so the transmit FIFO word is read back `words`
 * times. Returns 0, or -1 (not ready, or no done). */
int yp3_lcd_read_probe(uint8_t command, uint32_t bytes, uint32_t *status,
                       uint32_t *words, int nwords)
{
    bool lock = dma_irq_mode && irq_enabled() && get_interrupt_number() == 0;
    int rc = -1;
    if (lock)
        mutex_lock(&lcd_mtx);
    if (lcd_state == LCD_READY && bytes >= 1 && bytes <= 16) {
        REG(LCD_COMMAND) = command;
        REG(LCD_COUNT) = bytes - 1u;
        if (!push_wait(LCD_STATUS_BUSY, 0)) {
            REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                                ~(LCD_CTRL_CMD_BYTES_MASK | LCD_CTRL_KIND_MASK))
                               | LCD_CTRL_START;
            rc = push_wait(LCD_STATUS_DONE, LCD_STATUS_DONE);
            *status = REG(LCD_STATUS);
            for (int i = 0; i < nwords; ++i)
                words[i] = REG(LCD_DATA);
            REG(LCD_STATUS) = LCD_STATUS_DONE;
        }
    }
    if (lock)
        mutex_unlock(&lcd_mtx);
    return rc;
}
#endif

#ifdef HAVE_TOUCH_FLING
/* The touch's reports and a list's coast are timed by it (lcd.h): the
 * SoC's 1 MHz counter */
unsigned long lcd_usec(void)
{
    return sl6801_us();
}
#endif

void lcd_set_contrast(int contrast) { (void)contrast; }
/* Greyscale/mono blitting (pluginlib) is not supported on this panel. */
void lcd_blit_mono(const unsigned char *p, int x, int y, int w, int h,
                   int stride)
{ (void)p; (void)x; (void)y; (void)w; (void)h; (void)stride; }
void lcd_blit_grey_phase(unsigned char *values, unsigned char *phases,
                         int x, int y, int w, int h, int stride)
{
    (void)values; (void)phases; (void)x; (void)y; (void)w; (void)h;
    (void)stride;
}
