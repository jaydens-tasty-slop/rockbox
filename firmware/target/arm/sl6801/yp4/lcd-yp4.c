/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SL6806 LCD: the panel controller (LCDC_BASE) and the board's panel
 * (board-sl6806.h): the YP4's 240x296 GC9307-type panel on a serial bus,
 * the M7's 128x160 ST7735S on an 8-bit bus, the D30's 240x296 NV3030B on a
 * quad-SPI-style bus (lcd_quad). Commands go by PIO; frames by
 * general DMA channel 0 where the board says (the YP4, Y4-F-0148), else
 * by PIO too.
 *
 * Not from a datasheet (there is none): the warning in sl6801.h holds here. */
#include "config.h"
#include "lcd.h"
#include "events.h"
#include "system.h"
#include "kernel.h"
#include "sl6801.h"
#include "mmio-sl6801.h"
#include "dev-yp3.h"
#include "board-sl6806.h"
#include "irq-yp3.h"
#include "lcd-regs-yp3.h"
#include "recovery-yp3.h"
#include <stdbool.h>
#include <stdint.h>
#ifdef HAVE_LCD_VSCROLL
#include "lcd-vscroll.h"
#endif

#define LCDC            LCDC_BASE
#define LCD_TIMING      (LCDC + 0x00u)
#define LCD_AUX         (LCDC + 0x10u)
#define LCD_AUX_CLEAR   ((0x1ffu << 8) | (1u << 31) | (1u << 22) | (1u << 19))
#define LCD_AUX_BIT27   (1u << 27)      /* set while the panel is on (Y4-F-0092) */
#define LCD_STATUS_UPDATING 0x70000000u /* bits 30:28 */
#define LCD_STATUS_TE   (1u << 27)      /* the panel's refresh pulse came, write 1 to
                                           clear; LCD_AUX_BIT27 enables its interrupt
                                           (Y4-F-0242) */
#define LCD_CTRL_BIT17  (1u << 17)      /* quad bus: set for all but the
                                           pixels (Y4-F-0111) */
#define LCD_CTRL_BIT18  (1u << 18)      /* DMA frame transfer; quad bus: the
                                           command goes on after this transfer
                                           (chip select held, by inference) */
#define LCD_CTRL_CMD_LEN(n) (((n) - 1u) << 8)   /* bytes of +0x24 sent */
#define LCD_CTRL_CMD_LEN_MASK (3u << 8)
#define LCD_CTRL_ADDR_LEN(n) (((n) - 1u) << 10) /* bytes of +0x2c sent */
#define LCD_CTRL_ADDR_LEN_MASK (3u << 10)
#define LCD_CTRL_PIXEL_MASK (3u << 20)  /* pixel size; 0 for command and
                                           parameter bytes */
#define LCD_PHASE(n)    ((n) << 2)      /* 0: command, then read; 1: command
                                           byte; 2: data; 3 (quad bus):
                                           +0x24, +0x2c, then data */
#define LCD_ADDRESS     (LCDC + 0x2cu)  /* the quad bus's window (Y4-F-0111) */
#define LCD_DATA_IN     (LCDC + 0x34u)
#define LCD_PIN_MAP_LO  (LCDC + 0x40u)
#define LCD_PIN_MAP_HI  (LCDC + 0x44u)

/* The quad bus's first header byte; then 00, the command, 00 (Y4-F-0111) */
#define QUAD_COMMAND    0x02u
#define QUAD_PIXELS     0x32u

#define PIN_RESET_CFG   0xcbu

#define POLLS           100000u

/* Frames by general DMA channel 0 (Y4-F-0148): the channel word's fields
 * and values (bits 29, 25 and 24 clear; group A, the panel side by
 * inference, 32-bit with request 9; group B, memory, 16-bit, stepping, no
 * request), the count word's top fields 7 and 3, the end in the status
 * word's bit 1 (interrupt 60 at priority 8). Chunks of at most 0x10000
 * bytes. */
#define DMA_CH          0u
#define DMA_LINE        DMA_CH_IRQ(DMA_CH)
#define DMA_PANEL_FIELDS 0x233bf3bfu
#define DMA_PANEL_CONFIG (DMA_CFG_WIDTH_21_20(DMA_WIDTH_32) | \
                          DMA_CFG_DST_REQ(DMA_REQ_LCD) | DMA_CFG_WIDTH_9_8(1) | \
                          DMA_CFG_BIT7 | DMA_CFG_SRC_MEM)
#define DMA_COUNT_PANEL DMA_COUNT_TOP(0x73u)
#define DMA_CHUNK_MAX   0x10000u
#define DMA_POLL_US     500000u     /* our bound on a frame */

static bool lcd_ready;
#ifdef YP3_DEV
static bool dark;               /* "lcdoff": no panel this run */
#endif
static bool lcd_on = true;
static bool dma_on;                 /* frames by DMA */
static bool lcd_asleep;
#ifdef YP3_DEV
/* without "lit" in the run config the panel never leaves sleep: no 11 or 29,
 * so a read-back can prove the settings arrive before the panel is driven */
static bool held;
#else
#define held false
#endif
static struct mutex lcd_mtx;
extern struct frame_buffer_t lcd_framebuffer_default;

#ifdef HAVE_TOUCH_FLING
unsigned long lcd_usec(void)
{
    return REG(SL6801_COUNTER_LO);
}
#endif

static void delay_us(uint32_t us)
{
    uint32_t start = REG(SL6801_COUNTER_LO);
    for (uint32_t i = 0; i < 100u * us + 1000u; ++i)
        if (REG(SL6801_COUNTER_LO) - start >= us)
            return;
}

/* a sleep of at least MS: the current tick is part gone */
#define MS_TO_TICKS(ms) ((ms) * HZ / 1000 + 1)

static void delay_ms(uint32_t ms)
{
    delay_us(ms * 1000u);
}

/* The per-transfer steps run from SRAM (ICODE_ATTR): PIO sends each pixel
 * as a transfer of its own, and from uncached XIP one full frame took the
 * UI thread long enough to starve the codec (12/16) */
static int ICODE_ATTR wait_status(uint32_t mask, uint32_t wanted)
{
    for (uint32_t i = 0; i < POLLS; ++i)
        if ((REG(LCD_STATUS) & mask) == wanted)
            return 0;
#ifdef YP3_DEV
    static bool warned;
    if (!warned) {
        warned = true;
        dev_log("lcd: wait timeout, status %08lx",
                (unsigned long)REG(LCD_STATUS));
    }
#endif
    return -1;
}

/* The steps every transfer shares (Y4-F-0095): the clears before it starts */
static int ICODE_ATTR wait_idle(void)
{
    return wait_status(LCD_STATUS_BUSY, 0);
}

static void ICODE_ATTR clear_aux(void)
{
    REG(LCD_IF_MODE) &= ~(1u << 4);
    REG(LCD_AUX) &= ~(LCD_AUX_CLEAR);
}

/* Completion: wait for bit 31, write it back until it reads 0
 * (Y4-F-0095) */
static int ICODE_ATTR finish(void)
{
    if (wait_status(LCD_STATUS_DONE, LCD_STATUS_DONE))
        return -1;
    for (uint32_t i = 0; i < POLLS; ++i) {
        REG(LCD_STATUS) = LCD_STATUS_DONE;
        if (!(REG(LCD_STATUS) & LCD_STATUS_DONE))
            return 0;
    }
    return -1;
}

/* The quad bus (Y4-F-0111): a command in its 4-byte header. MORE:
 * parameters or pixels follow */
static int quad_command(uint8_t header, uint8_t c, bool more)
{
    if (wait_idle())
        return -1;
    clear_aux();
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) & ~(LCD_CTRL_BIT18 | LCD_CTRL_BIT17)) |
                       (more ? LCD_CTRL_BIT18 : 0) |
                       (header != QUAD_PIXELS ? LCD_CTRL_BIT17 : 0);
    REG(LCD_COMMAND) = header | ((uint32_t)c << 16);
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                        ~(LCD_CTRL_CMD_LEN_MASK | (3u << 2) |
                          LCD_CTRL_PIXEL_MASK)) |
                       LCD_CTRL_CMD_LEN(4) | LCD_PHASE(1) | LCD_CTRL_WRITE;
    REG(LCD_CONTROL) |= LCD_CTRL_START;
    return finish();
}

/* A command and its parameters, each a transfer of its own; bit 18 drops
 * before the last (Y4-F-0111) */
static int quad_cmd_data(uint8_t c, const uint8_t *p, int n)
{
    if (quad_command(QUAD_COMMAND, c, n > 0))
        return -1;
    for (int i = 0; i < n; ++i) {
        if (i == n - 1)
            REG(LCD_CONTROL) &= ~LCD_CTRL_BIT18;
        REG(LCD_DATA) = p[i];
        REG(LCD_COUNT) = 0;
        REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                            ~((3u << 2) | LCD_CTRL_PIXEL_MASK)) |
                           LCD_PHASE(2) | LCD_CTRL_WRITE;
        if (wait_idle())
            return -1;
        clear_aux();
        REG(LCD_CONTROL) |= LCD_CTRL_START;
        if (finish())
            return -1;
    }
    return 0;
}

/* 2A or 2B with its four bytes in one transfer, bits 21:20 at 0
 * (Y4-F-0111, Y4-F-0214); bit 18 at 0, as nothing follows it */
static int quad_window(uint8_t c, const uint8_t b[4])
{
    if (wait_idle())
        return -1;
    clear_aux();
    REG(LCD_COMMAND) = QUAD_COMMAND;
    REG(LCD_ADDRESS) = (uint32_t)c << 8;
    REG(LCD_COUNT) = 3;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                        ~(LCD_CTRL_CMD_LEN_MASK | LCD_CTRL_ADDR_LEN_MASK |
                          LCD_CTRL_PIXEL_MASK | LCD_CTRL_BIT18)) |
                       LCD_CTRL_CMD_LEN(1) | LCD_CTRL_ADDR_LEN(3) |
                       LCD_PHASE(3) | LCD_CTRL_BIT17 | LCD_CTRL_WRITE;
    REG(LCD_DATA) = b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) |
                    ((uint32_t)b[3] << 24);
    REG(LCD_CONTROL) |= LCD_CTRL_START;
    return finish();
}

/* 2C with the pixels' header, then +0x20 as their chunks want it */
static int quad_pixels(void)
{
    if (quad_command(QUAD_PIXELS, 0x2c, true))
        return -1;
    REG(LCD_CONTROL) &= ~(LCD_CTRL_CMD_LEN_MASK | LCD_CTRL_ADDR_LEN_MASK);
    REG(LCD_COMMAND) = QUAD_PIXELS;     /* not sent, by inference (Y4-F-0214) */
    REG(LCD_ADDRESS) = 0x2c;
    return 0;
}

/* Command byte (Y4-F-0095): wait, clears, +0x24, +0x20 bits 9:8 = 0,
 * 3:2 = 1, 21:20 = 0, start */
static int cmd(uint8_t c)
{
    if (sl6806_board.lcd_quad)
        return quad_cmd_data(c, NULL, 0);
    if (wait_idle())
        return -1;
    clear_aux();
    REG(LCD_COMMAND) = c;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                        ~((3u << 8) | (3u << 2) | LCD_CTRL_PIXEL_MASK)) |
                       LCD_PHASE(1);
    REG(LCD_CONTROL) |= LCD_CTRL_START;
    return finish();
}

/* Parameter transfer of n bytes (Y4-F-0095): value and count, +0x20 bits
 * 3:2 = 2, 21:20 = 0, bit 1 = 1 (and for pixels bit 18 = 0), the wait,
 * the clears, start. */
static int ICODE_ATTR param(uint32_t value, uint32_t n)
{
    REG(LCD_DATA) = value;
    REG(LCD_COUNT) = n - 1u;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                        ~((3u << 2) | LCD_CTRL_PIXEL_MASK | LCD_CTRL_BIT18)) |
                       LCD_PHASE(2) | LCD_CTRL_WRITE;
    if (wait_idle())
        return -1;
    clear_aux();
    REG(LCD_CONTROL) |= LCD_CTRL_START;
    return finish();
}

static int data(uint8_t value)
{
    return param(value, 1);
}

static int cmd_data(uint8_t c, const uint8_t *p, int n)
{
    if (sl6806_board.lcd_quad)
        return quad_cmd_data(c, p, n);
    int err = cmd(c);
    for (int i = 0; i < n && !err; ++i)
        err = data(p[i]);
    return err;
}

#ifdef YP3_DEV
/* A command, then a read of 4 bytes as one word: phase 0, count 4, from
 * +0x34 (Y4-F-0026). Which bytes of the word hold what is not shown. Not
 * for the quad bus, whose read format is not known (Y4-F-0214). */
static int read_word(uint8_t c, uint32_t *value)
{
    if (wait_idle())
        return -1;
    clear_aux();
    REG(LCD_COMMAND) = c;
    REG(LCD_COUNT) = 3;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                        ~((3u << 8) | (3u << 2) | LCD_CTRL_WRITE |
                          LCD_CTRL_PIXEL_MASK)) | LCD_PHASE(0);
    REG(LCD_CONTROL) |= LCD_CTRL_START;
    if (finish())
        return -1;
    *value = REG(LCD_DATA_IN);
    return 0;
}
#endif

static void pin_config(uint32_t desc)
{
    /* TODO(yp4): the pad registers directly, once their layout is proven */
    ((void (*)(uint32_t))ROM_PIN_CONFIG)(desc);
}

static void panel_reset(void)
{
    /* reset: high, 10 ms, low, 10 ms (D30: 20), high, 120 ms (Y4-F-0026,
     * Y4-F-0111) */
    const unsigned pin = sl6806_board.lcd_reset_pin;
    pin_config(PIN_DESC(pin, PIN_RESET_CFG | (1u << 6)));
    delay_ms(10);
    pin_config(PIN_DESC(pin, PIN_RESET_CFG & ~(1u << 6)));
    delay_ms(sl6806_board.lcd_reset_ms);
    pin_config(PIN_DESC(pin, PIN_RESET_CFG | (1u << 6)));
    delay_ms(120);
}

static int panel_init(void)
{
    panel_reset();
    /* the board's list (YP4: Y4-F-0026, Y4-F-0092; M7: Y4-F-0105; D30:
     * Y4-F-0111) */
    const uint8_t *p = sl6806_board.lcd_init;
    const uint8_t *end = p + sl6806_board.lcd_init_len;
    while (p < end) {
        uint8_t c = p[0], n = p[1] & ~LCD_INIT_WAIT;
        const uint8_t *params = p + 2;
        uint8_t wait_ms = (p[1] & LCD_INIT_WAIT) ? params[n] : 0;
        p = params + n + (wait_ms ? 1 : 0);
        if (held && (c == 0x11 || c == 0x29))
            continue;
        if (cmd_data(c, params, n))
            return -1;
        if (wait_ms)
            delay_ms(wait_ms);
    }
    /* after the list: (YP4) 2C; 36 again, bit 27 */
    if ((sl6806_board.lcd_start_after && cmd(0x2c)) ||
        cmd_data(0x36, &sl6806_board.lcd_madctl, 1))
        return -1;
    REG(LCD_AUX) |= LCD_AUX_BIT27;
    return 0;
}

static bool dma_open(void);

static int controller_open(void)
{
    /* gate sequence (Y4-F-0026 step 1): both words low twice, then up */
    for (int i = 0; i < 2; ++i) {
        REG(CLK_GATE_ACK(CLK_GATE_ID_LCDC)) &= ~CLK_GATE_BIT(CLK_GATE_ID_LCDC);
        REG(CLK_GATE_REQ(CLK_GATE_ID_LCDC)) &= ~CLK_GATE_BIT(CLK_GATE_ID_LCDC);
        delay_us(100);
    }
    if (!sl6801_clock_gate_enable(CLK_GATE_ID_LCDC))
        return -1;
    /* clock: source 8 divided by the board's divider, then enable
     * (Y4-F-0026 step 3, Y4-F-0105) */
    REG(CLK_SEL_3F) = (REG(CLK_SEL_3F) &
                       ~(CLK_SEL_3F_DIV_MASK | CLK_SEL_3F_SOURCE8)) |
                      CLK_SEL_3F_DIV(sl6806_board.lcd_clock_div) |
                      CLK_SEL_3F_SOURCE8;
    REG(CLK_SEL_3F) |= CLK_SEL_ENABLE;

    REG(LCD_IF_MODE) = (REG(LCD_IF_MODE) & ~((1u << 3) | 1u)) |
                       sl6806_board.lcd_mode_bit0;
    REG(LCD_TIMING) = (REG(LCD_TIMING) & ~0xffffu) | sl6806_board.lcd_timing;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) &
                        ~((3u << 20) | (0xfu << 12) | (3u << 10) | (1u << 4) |
                          (3u << 16))) | (1u << 20) | (3u << 10);
    REG(LCDC + 0x04u) = (REG(LCDC + 0x04u) &
                         ~((1u << 1) | (1u << 2) | (1u << 5) | (1u << 6))) |
                        (1u << 3) | ((uint32_t)sl6806_board.lcd_ctrl_bit2 << 2) |
                        ((uint32_t)sl6806_board.lcd_ctrl_bit6 << 6);
    /* pads: the bus pins to the controller, reset a GPIO output */
    for (unsigned i = 0; i < sl6806_board.lcd_n_pins; ++i)
        pin_config(PIN_DESC(sl6806_board.lcd_pins[i],
                            sl6806_board.lcd_pin_cfg));
    REG(LCD_PIN_MAP_LO) = sl6806_board.lcd_map_lo;
    REG(LCD_PIN_MAP_HI) = sl6806_board.lcd_map_hi;
    /* the DMA channel (Y4-F-0026 step 7); PIO frames if it fails */
    dma_on = sl6806_board.lcd_dma && dma_open();
    return sl6806_board.lcd_quad && !dma_on ? -1 : 0;
}

static int window(uint8_t c, uint32_t v0, uint32_t v1)
{
    /* two bytes per value, high byte first (Y4-F-0025) */
    const uint8_t b[4] = { v0 >> 8, v0, v1 >> 8, v1 };
    if (sl6806_board.lcd_quad)
        return quad_window(c, b);
    return cmd_data(c, b, 4);
}

/* One pixel by PIO (Y4-F-0095): a count-2 parameter transfer, its bytes
 * swapped: +0x30 goes out low byte first */
static inline __attribute__((always_inline)) int pio_pixel(fb_data c)
{
    return param(swap16(c), 2);
}

static int ICODE_ATTR __attribute__((noinline))
    push_pixels(const fb_data *p, uint32_t count)
{
    while (count--) {
        if (pio_pixel(*p++))
            return -1;
    }
    return 0;
}

static volatile bool dma_busy;
static bool dma_wake;               /* a thread sleeps on dma_sem */
static const uint8_t *dma_src;
static uint32_t dma_left, dma_chunk;
static struct semaphore dma_sem;

/* One chunk (Y4-F-0148): frame steps 5 and 6, then the chunk's 13
 * steps */
static void dma_chunk_start(void)
{
    uint32_t x = dma_left < DMA_CHUNK_MAX ? dma_left : DMA_CHUNK_MAX;
    dma_chunk = x;
    if (x < DMA_CHUNK_MAX)
        REG(LCD_CONTROL) &= ~LCD_CTRL_BIT18;
    REG(LCD_COUNT) = x / 2u - 1u;
    REG(LCD_CONTROL) |= LCD_CTRL_WRITE;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) & ~(3u << 2)) | LCD_PHASE(2);
    wait_status(LCD_STATUS_BUSY, 0);
    REG(LCD_AUX) = (REG(LCD_AUX) & ~(0x1ffu << 8)) |
                   ((sl6806_board.lcd_quad ? 3u : 1u) << 8);
    REG(LCD_AUX) |= 1u << 31;
    REG(LCD_AUX) |= 1u << 19;
    REG(DMA_CH_SOURCE(DMA_CH)) = (uint32_t)(uintptr_t)dma_src;
    REG(DMA_CH_DEST(DMA_CH)) = LCD_DATA;
    REG(DMA_CH_COUNT(DMA_CH)) =
        (REG(DMA_CH_COUNT(DMA_CH)) & ~DMA_COUNT_BYTES_MASK) | x;
    REG(DMA_CH_CONTROL(DMA_CH)) =
        (REG(DMA_CH_CONTROL(DMA_CH)) & ~DMA_CONTROL_BIT29) |
        DMA_CONTROL_ENABLE;
    /* the quad bus's last chunk goes with bit 18 clear, whatever its size:
     * the command ends with it (Y4-F-0214) */
    if (sl6806_board.lcd_quad && x == dma_left)
        REG(LCD_CONTROL) &= ~LCD_CTRL_BIT18;
    else
        REG(LCD_CONTROL) |= LCD_CTRL_BIT18;
    REG(LCD_CONTROL) |= LCD_CTRL_START;
}

#ifdef HAVE_LCD_VSCROLL
static bool te_next_run(void);
#endif

/* A chunk's end (Y4-F-0148): the status written back; the controller
 * idle; its done bit cleared here, all interrupt 74 would do (Y4-F-0148),
 * so that line stays off; the next chunk or the frame's end */
static void dma_end(void)
{
    uint32_t status = REG(DMA_CH_STATUS(DMA_CH));
    REG(DMA_CH_STATUS(DMA_CH)) = status;
    if (!(status & DMA_STATUS_COMPLETE) || !dma_busy)
        return;
    wait_status(LCD_STATUS_UPDATING, 0);
    for (uint32_t i = 0; i < POLLS; ++i) {
        REG(LCD_STATUS) = LCD_STATUS_DONE;
        if (!(REG(LCD_STATUS) & LCD_STATUS_DONE))
            break;
    }
    dma_left -= dma_chunk;
    dma_src += dma_chunk;
    if (dma_left) {
        dma_chunk_start();
        return;
    }
    REG(LCD_CONTROL) &= ~LCD_CTRL_PIXEL_MASK;
#ifdef HAVE_LCD_VSCROLL
    if (te_next_run())
        return;
#endif
    dma_busy = false;
    if (dma_wake)
        semaphore_release(&dma_sem);
}

static void dma_irq(void)
{
    dma_end();
}

/* The channel's set-up at the panel open (Y4-F-0148), before the reset
 * pulse and the init list (Y4-F-0026 step 7) */
static bool dma_open(void)
{
    if (!sl6801_clock_gate_enable(CLK_GATE_ID_DMA))
        return false;
    REG(DMA_CH_CONTROL(DMA_CH)) &= ~DMA_CONTROL_ENABLE;
    REG(DMA_CH_CONTROL(DMA_CH)) =
        (REG(DMA_CH_CONTROL(DMA_CH)) & ~DMA_PANEL_FIELDS) | DMA_PANEL_CONFIG;
    REG(DMA_CH_COUNT(DMA_CH)) =
        (REG(DMA_CH_COUNT(DMA_CH)) & 0x00ffffffu) | DMA_COUNT_PANEL;
    REG(DMA_CH_STATUS(DMA_CH)) = REG(DMA_CH_STATUS(DMA_CH));
    REG(DMA_CH_INTMASK(DMA_CH)) =
        (REG(DMA_CH_INTMASK(DMA_CH)) & 0x3ffcu) | 0x00080000u | 2u;
    semaphore_init(&dma_sem, 1, 0);
    yp3_irq_disable(DMA_LINE);
    yp3_irq_install(DMA_LINE, dma_irq);
    yp3_irq_priority(DMA_LINE, LCD_DMA_PRIO);
    yp3_irq_clear(DMA_LINE);
    yp3_irq_enable(DMA_LINE);
    return true;
}

/* A frame's pixels after 2C (Y4-F-0148; none of the head on the quad bus,
 * whose rows are whole multiples of 8 bytes): the head by PIO while the byte
 * count is not a multiple of 8, 2-byte pixels, then the chunks. A thread
 * sleeps until the end; elsewhere the end is polled with the line off. */
static int push_dma(const fb_data *p, uint32_t count, bool sleep_ok)
{
    while (count && (count * 2u) % 8u) {
        if (pio_pixel(*p++))
            return -1;
        count--;
    }
    if (!count)
        return 0;
    dma_src = (const uint8_t *)p;
    dma_left = count * 2u;
    /* an end that came just after a timed-out wait left its count */
    semaphore_wait(&dma_sem, TIMEOUT_NOBLOCK);
    dma_busy = true;
    dma_wake = sleep_ok;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) & ~LCD_CTRL_PIXEL_MASK) | (1u << 20);
    if (sleep_ok) {
        dma_chunk_start();
        semaphore_wait(&dma_sem, HZ / 2);
    } else {
        yp3_irq_disable(DMA_LINE);
        dma_chunk_start();
        uint32_t t0 = REG(SL6801_COUNTER_LO);
        while (dma_busy && REG(SL6801_COUNTER_LO) - t0 < DMA_POLL_US)
            if (REG(DMA_CH_STATUS(DMA_CH)) & DMA_STATUS_COMPLETE)
                dma_end();
        yp3_irq_clear(DMA_LINE);
        yp3_irq_enable(DMA_LINE);
    }
    if (!dma_busy)
        return 0;
    REG(DMA_CH_CONTROL(DMA_CH)) &= ~DMA_CONTROL_ENABLE;
    dma_busy = false;
    if (sl6806_board.lcd_quad)
        REG(LCD_CONTROL) &= ~LCD_CTRL_BIT18;
#ifdef YP3_DEV
    dev_log("lcd: DMA frame timed out, %lu bytes left, status %08lx",
            (unsigned long)dma_left,
            (unsigned long)REG(DMA_CH_STATUS(DMA_CH)));
#endif
    return -1;
}

/* The panel's rows [AT, AT + ROWS) are written next */
static int rows_window(int at, int rows)
{
    const int row0 = sl6806_board.lcd_row_offset;
    return window(0x2a, 0, LCD_WIDTH - 1) ||
           window(0x2b, row0 + at, row0 + at + rows - 1) ||
           (sl6806_board.lcd_quad ? quad_pixels() : cmd(0x2c)) ? -1 : 0;
}

/* ROWS screen rows from TOP on, to the panel's from AT on */
static int push_rows_at(const fb_data *fb, int top, int rows, int at, bool sleep_ok)
{
    if (rows_window(at, rows))
        return -1;
    const fb_data *p = fb + LCD_WIDTH * top;
    uint32_t count = (uint32_t)rows * LCD_WIDTH;
    return dma_on ? push_dma(p, count, sleep_ok) : push_pixels(p, count);
}

#ifndef HAVE_LCD_VSCROLL
static int push_rows(const fb_data *fb, int top, int bottom, bool sleep_ok)
{
    if (top < 0) top = 0;
    if (bottom > LCD_HEIGHT) bottom = LCD_HEIGHT;
    if (top >= bottom)
        return 0;
    return push_rows_at(fb, top, bottom - top, top, sleep_ok);
}
#else
/* The panel's own scroll. A step goes out at a refresh pulse (Y4-F-0242): the
 * pulse's interrupt sends the new first row and starts the rows it brings in,
 * and the DMA's goes on with the rest, while the thread sleeps. So neither
 * waits for a thread that decodes, and nothing polls. The interrupt is on only
 * while a step waits. */
#define PANEL_ROWS      320     /* its memory's (Y4-F-0243) */
#define TE_WAIT         4       /* ticks; without a pulse the step goes anyway */
#define TE_REST         (2 * HZ)    /* and none is waited for so long */

static struct lcd_vscroll vs;
static struct {
    volatile bool armed;
    bool send_area, send_first;
    uint8_t area[6], first[2];
    struct { int y, at, rows; } run[4];  /* above, the area in two, below */
    int runs, next;
    bool failed;
} te;
static long te_none_until;

/* The next run of the step's rows; false: all have gone */
static bool te_next_run(void)
{
    if (te.next >= te.runs)
        return false;
    const int i = te.next++;
    if (rows_window(te.run[i].at, te.run[i].rows)) {
        te.failed = true;
        te.runs = 0;
        return false;
    }
    dma_src = (const uint8_t *)((const fb_data *)lcd_framebuffer_default.fb_ptr +
                                LCD_WIDTH * te.run[i].y);
    dma_left = (uint32_t)te.run[i].rows * LCD_WIDTH * sizeof(fb_data);
    dma_busy = true;
    REG(LCD_CONTROL) = (REG(LCD_CONTROL) & ~LCD_CTRL_PIXEL_MASK) | (1u << 20);
    dma_chunk_start();
    return true;
}

static void te_start(void)
{
    te.armed = false;
    if ((te.send_area && cmd_data(DCS_VSCROLL_AREA, te.area, sizeof te.area)) ||
        (te.send_first && cmd_data(DCS_VSCROLL_START, te.first, sizeof te.first))) {
        te.failed = true;
        te.runs = 0;
    }
    te.send_area = te.send_first = false;
    if (!te_next_run())
        semaphore_release(&dma_sem);
}

static void te_irq(void)
{
    const bool pulse = REG(LCD_STATUS) & LCD_STATUS_TE;
    REG(LCD_STATUS) = LCD_STATUS_TE;
    yp3_irq_disable(LCDC_IRQ);
    if (pulse && te.armed)
        te_start();
}

/* What te holds goes out at the next pulse, from a thread; back once it has */
static int te_send(void)
{
    static bool open;
    if (!open) {
        yp3_irq_install(LCDC_IRQ, te_irq);
        yp3_irq_priority(LCDC_IRQ, LCD_DMA_PRIO);
        open = true;
    }
    if (wait_idle())
        return -1;
    clear_aux();
    te.next = 0;
    te.failed = false;
    semaphore_wait(&dma_sem, TIMEOUT_NOBLOCK);
    dma_wake = true;
    const bool pulses = !TIME_BEFORE(current_tick, te_none_until);
    if (pulses) {
        int old = disable_irq_save();
        REG(LCD_STATUS) = LCD_STATUS_TE;
        te.armed = true;
        yp3_irq_clear(LCDC_IRQ);
        yp3_irq_enable(LCDC_IRQ);
        restore_irq(old);
        if (semaphore_wait(&dma_sem, TE_WAIT) == OBJ_WAIT_SUCCEEDED)
            return te.failed ? -1 : 0;
    }
    yp3_irq_disable(LCDC_IRQ);
    if (!pulses || te.armed) {
        if (pulses) {
            te_none_until = current_tick + TE_REST;
#ifdef YP3_DEV
            dev_log("lcd: no refresh pulse in %d ticks, status %08lx", TE_WAIT,
                    (unsigned long)REG(LCD_STATUS));
#endif
        }
        te_start();
    }
    if (semaphore_wait(&dma_sem, HZ / 2) == OBJ_WAIT_SUCCEEDED)
        return te.failed ? -1 : 0;
    REG(DMA_CH_CONTROL(DMA_CH)) &= ~DMA_CONTROL_ENABLE;
    dma_busy = false;
    te.runs = 0;
    if (sl6806_board.lcd_quad)
        REG(LCD_CONTROL) &= ~LCD_CTRL_BIT18;
#ifdef YP3_DEV
    dev_log("lcd: a scroll step timed out, status %08lx",
            (unsigned long)REG(LCD_STATUS));
#endif
    return -1;
}

/* Screen rows [TOP, BOTTOM) where the panel keeps them, in up to four runs */
static int push_rows(const fb_data *fb, int top, int bottom, bool sleep_ok)
{
    const int row0 = sl6806_board.lcd_row_offset;
    if (!sleep_ok && te.armed) {        /* a panic: the step that waited is lost */
        yp3_irq_disable(LCDC_IRQ);
        te.armed = false;
        vs.area_new = true;
    }
    const bool turn = vs.area_new || vs.first_new;
    if (vs.area_new) {
        top = 0;
        bottom = LCD_HEIGHT;
        lcd_vscroll_area(&vs, te.area, row0, PANEL_ROWS);
        te.send_area = true;
    }
    if (turn) {
        lcd_vscroll_start(&vs, te.first, row0);
        te.send_first = true;
        vs.area_new = vs.first_new = false;
    }
    if (top < 0) top = 0;
    if (bottom > LCD_HEIGHT) bottom = LCD_HEIGHT;
    te.runs = 0;
    for (int y = top, rows; y < bottom; y += rows) {
        rows = bottom - y;
        const int at = lcd_vscroll_place(&vs, y, &rows);
        te.run[te.runs].y = y;
        te.run[te.runs].at = at;
        te.run[te.runs++].rows = rows;
    }
    if (turn && sleep_ok && dma_on)
        return te_send();
    const int runs = te.runs;
    te.runs = 0;                        /* not the interrupt's */
    if (turn) {
        if ((te.send_area && cmd_data(DCS_VSCROLL_AREA, te.area, sizeof te.area)) ||
            cmd_data(DCS_VSCROLL_START, te.first, sizeof te.first))
            return -1;
        te.send_area = te.send_first = false;
    }
    for (int i = 0; i < runs; i++)
        if (push_rows_at(fb, te.run[i].y, te.run[i].rows, te.run[i].at, sleep_ok))
            return -1;
    return 0;
}
#endif /* HAVE_LCD_VSCROLL */

static void update_rows(int top, int bottom)
{
    bool lock = irq_enabled() && get_interrupt_number() == 0;
    if (lock)
        mutex_lock(&lcd_mtx);
#ifdef HAVE_LCD_VSCROLL_SWITCH
    lcd_dev_place_sent();
#endif
    if (lcd_ready && lcd_on &&
        push_rows((const fb_data *)lcd_framebuffer_default.fb_ptr, top,
                  bottom, lock))
        lcd_ready = false;
#ifdef YP3_DEV
    /* without a panel: the wait its frame gives the other threads, 15 ms the
     * whole of it; a coasting list left them none */
    if (lock && dark)
        sleep(MAX(HZ * 15 * (bottom - top) / (1000 * LCD_HEIGHT), 1));
#endif
    if (lock)
        mutex_unlock(&lcd_mtx);
}

#ifdef YP3_DEV
/* Read-back (Y4-F-0092 ID read where the board has one; 0A, 0B, 0C the
 * same way) */
static void log_read_back(void)
{
    uint32_t id = 0, power = 0, madctl = 0, colmod = 0;
    if ((sl6806_board.lcd_id_cmd &&
         read_word(sl6806_board.lcd_id_cmd, &id)) ||
        read_word(0x0a, &power) ||
        read_word(0x0b, &madctl) || read_word(0x0c, &colmod))
        dev_log("lcd: read-back timed out");
    dev_log("lcd: id %08lx power %08lx madctl %08lx colmod %08lx",
            (unsigned long)id, (unsigned long)power, (unsigned long)madctl,
            (unsigned long)colmod);
}
#endif

bool yp4_lcd_failed(void)
{
    return !lcd_ready;
}

void lcd_init_device(void)
{
    mutex_init(&lcd_mtx);
    sl6806_backlight_dark();
#ifdef YP3_DEV
    char lit[4];
    held = !dev_config("lit", lit, sizeof lit);
    if (held)
        dev_log("lcd: held in sleep (no lit)");
    char v[4];
    /* "lcdoff": the panel, its pins and its controller stay as the boot loader
     * left them: a board's first start, and long runs without its light */
    if (dev_config("lcdoff", v, sizeof v)) {
        dev_log("lcd: lcdoff: not touched");
        dark = true;
        return;
    }
#endif
    if (controller_open() || panel_init()) {
        dev_log("lcd: bring-up failed");
        /* a half-set panel must not be driven: a reset, which leaves it
         * off and asleep (a command could be taken as the parameters of
         * the one cut short); the light stays off (backlight-yp4.c) */
        if (sl6806_board.lcd_quad)
            panel_reset();
        return;
    }
    lcd_ready = true;
#ifdef YP3_DEV
    if (sl6806_board.lcd_quad)
        dev_log("lcd: init list sent, no transfer error");
    else
        log_read_back();
#endif
}

void lcd_update(void)
{
    update_rows(0, LCD_HEIGHT);
}

void lcd_update_rect(int x, int y, int width, int height)
{
    if (width <= 0 || height <= 0 || x >= LCD_WIDTH || x + width <= 0)
        return;
    update_rows(y, y + height);
}

#ifdef HAVE_LCD_VSCROLL
void lcd_vscroll(int top, int height, int dy)
{
    if (!lcd_vscroll_fits(top, height, dy))
        return;
    if (dy)
        lcd_vscroll_framebuffer(top, height, dy);
    mutex_lock(&lcd_mtx);
    if (dy) {
        lcd_vscroll_step(&vs, top, height, dy);
    } else if (lcd_ready && lcd_on && dma_on) { /* a frame like the last: only its time */
        te.runs = 0;
        if (te_send())
            lcd_ready = false;
    } else {
        sleep(1);
    }
    mutex_unlock(&lcd_mtx);
}
#endif

#ifdef HAVE_LCD_VSCROLL_SWITCH
void lcd_vscroll_set_way(int way)
{
    mutex_lock(&lcd_mtx);
    lcd_vscroll_way = way;
    mutex_unlock(&lcd_mtx);
}

/* N refresh pulses timed: a status bit polled, no pin and no interrupt */
void lcd_dev_te(int n)
{
    uint32_t first = 0, last = 0, least = ~0u, most = 0;
    int seen = 0;
    mutex_lock(&lcd_mtx);
    REG(LCD_STATUS) = LCD_STATUS_TE;
    const uint32_t t0 = REG(SL6801_COUNTER_LO);
    while (seen <= n) {
        const uint32_t now = REG(SL6801_COUNTER_LO);
        if (now - t0 > (uint32_t)n * 40000u + 100000u)
            break;
        if (!(REG(LCD_STATUS) & LCD_STATUS_TE)) {
            yield();
            continue;
        }
        REG(LCD_STATUS) = LCD_STATUS_TE;
        if (seen++) {
            least = MIN(least, now - last);
            most = MAX(most, now - last);
        } else {
            first = now;
        }
        last = now;
    }
    mutex_unlock(&lcd_mtx);
    dev_log("te: %d pulses, %lu us apart, %lu to %lu; status %08lx aux %08lx", seen,
            seen > 1 ? (unsigned long)(last - first) / (seen - 1) : 0ul,
            seen > 1 ? (unsigned long)least : 0ul, (unsigned long)most,
            (unsigned long)REG(LCD_STATUS), (unsigned long)REG(LCD_AUX));
}

/* N steps of ROWS rows up and down again over a grey screen, for the camera:
 * what comes in at the bottom is red, at the top blue. Red at the top or blue
 * at the bottom is a row shown at the wrong place. */
void lcd_dev_scroll_test(int rows, int n)
{
    const int top = 48, height = LCD_HEIGHT - 2 * top;
    fb_data *fb = (fb_data *)lcd_framebuffer_default.fb_ptr;
    rows = MAX(2, MIN(rows, height / 4));
    for (int i = 0; i < LCD_WIDTH * LCD_HEIGHT; i++) {
        const int y = i / LCD_WIDTH;
        fb[i] = y < top || y >= top + height ? FB_RGBPACK(0, 0, 0) :
                y < top + rows ? FB_RGBPACK(0, 0, 255) : FB_RGBPACK(96, 96, 96);
    }
    lcd_update();
    const uint32_t t0 = REG(SL6801_COUNTER_LO);
    for (int i = 0; i < n; i++) {
        const bool up = !(i & 1);
        const int y = up ? top + height - rows : top;
        lcd_vscroll(top, height, up ? rows : -rows);
        for (int j = 0; j < rows * LCD_WIDTH; j++)
            fb[y * LCD_WIDTH + j] = up ? FB_RGBPACK(255, 0, 0) : FB_RGBPACK(0, 0, 255);
        lcd_update_rect(0, y, LCD_WIDTH, rows);
    }
    dev_log("vstest: %d steps of %d rows, way %d, %lu us each", n, rows, lcd_vscroll_way,
            (unsigned long)(REG(SL6801_COUNTER_LO) - t0) / MAX(n, 1));
}
#endif

#ifdef HAVE_LCD_ENABLE
/* Display off / on (Y4-F-0092): 28 or 29, then 10 ms */
void lcd_enable(bool on)
{
    if (!lcd_ready || held)
        return;
    mutex_lock(&lcd_mtx);
    bool const changed = on != lcd_on;
    if (changed) {
        if (on && lcd_asleep) {
            /* wake: 11, 120 ms, 29, 10 ms; then bit 27 = 1 */
            cmd(0x11);
            sleep(MS_TO_TICKS(120));
            cmd(0x29);
            sleep(MS_TO_TICKS(10));
            REG(LCD_AUX) |= LCD_AUX_BIT27;
            lcd_asleep = false;
        } else if (!lcd_asleep) {
            cmd(on ? 0x29 : 0x28);
            sleep(MS_TO_TICKS(10));
        }
        lcd_on = on;
    }
    mutex_unlock(&lcd_mtx);
    /* on already: backlight_on() asks at every key press */
    if (on && changed) {
        update_rows(0, LCD_HEIGHT);
        send_event(LCD_EVENT_ACTIVATION, NULL);
    }
}

bool lcd_active(void)
{
    return lcd_on;
}
#endif

#ifdef HAVE_LCD_SLEEP
/* Called by the backlight thread a while after the backlight went off.
 * Sleep (Y4-F-0092): bit 27 = 0; wait for no update; 28, 10 ms, 10,
 * 120 ms. */
void lcd_sleep(void)
{
    if (!lcd_ready || held)
        return;
    mutex_lock(&lcd_mtx);
    if (!lcd_asleep) {
        REG(LCD_AUX) &= ~LCD_AUX_BIT27;
        wait_status(LCD_STATUS_BUSY | LCD_STATUS_UPDATING, 0);
        cmd(0x28);
        sleep(MS_TO_TICKS(10));
        cmd(0x10);
        sleep(MS_TO_TICKS(120));
        lcd_asleep = true;
        lcd_on = false;
    }
    mutex_unlock(&lcd_mtx);
}

/* At shutdown, so the shutdown screen shows. */
void lcd_awake(void)
{
    lcd_enable(true);
}
#endif

void lcd_set_contrast(int contrast) { (void)contrast; }
