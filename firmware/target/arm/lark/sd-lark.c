/* SPDX-License-Identifier: GPL-2.0-or-later */
/*
 * The card on SD host 0 of the Lark SoC, 4-bit bus, on the board's pads
 * (PIN_SD_*, below).
 *
 * The host sends one command per start; a data command moves its blocks
 * through a one-word FIFO window, fed or drained by DMA. The response
 * token is kept low bits first in LARK_SD_RSP(0..), so a short response's
 * 32 status bits are token bits 39:8 and an R2's register bits 127:0 are
 * token bits 127:0.
 *
 * NOT FROM A DATASHEET: the host's registers and values (lark.h and below)
 * come from analysis of the stock firmware and from measurement, as
 * lark.h's do (the controller: L-F-0024, L-F-0026; the rest found in the
 * TS17's bring-up). What is marked not decoded is unverified.
 */
#include "config.h"
#include <string.h>
#include <errno.h>
#include <limits.h>
#include "system.h"
#include "kernel.h"
#include "sd.h"
#include "storage.h"
#include "sdmmc.h"
#include "gpio-lark.h"
#include "devlog.h"
#include "backlight.h"
#include "button.h"
#include "font.h"
#include "lcd.h"
#include "power.h"
#include "usb.h"

/* The board's pads (gpio-lark.h): PIN_SD_BUS0..4, PIN_SD_CLK, PIN_SD_POWER
 * (high: powered), PIN_SD_DETECT (low: a card) */
#define SD_PIN_MODE     0x580a      /* function 0x0a, pad 0x58: L-F-0024 */
#define SD_CLK_PIN_MODE 0x300a      /* the clock's, without 0x800 (L-F-0024) */
static const uint8_t sd_bus_pins[] = {
    PIN_SD_BUS0, PIN_SD_BUS1, PIN_SD_BUS2, PIN_SD_BUS3, PIN_SD_BUS4,
};

#define SD_INIT_HZ      100000
#define SD_DATA_HZ      16000000    /* default speed */
#define SD_HS_HZ        40000000    /* high speed: 38.4 MHz from the PLL */
#define SD_SWITCH_HS    0x80fffff1  /* CMD6: function group 1 to high speed */
#define SD_SWITCH_BYTES 64
#define SD_OCR_REQUEST  0x40ff8000  /* high capacity, 2.7-3.6 V */
#define SD_OCR_READY    (1u << 31)
#define SD_OCR_CCS      (1u << 30)
#define SD_R1_READY     (1u << 8)
#define MAX_BLOCKS      128         /* per command */
#define SD_DMA_CH       LARK_DMA_CH_SD

/* What each kind of command expects back: the host's transfer mode, and
 * the status bits that mean it failed. */
#define FAIL_NO_RSP     LARK_SD_ST_NO_RSP
#define FAIL_CMD        (FAIL_NO_RSP | LARK_SD_ST_CMD_CRC)
#define FAIL_ANY        (FAIL_CMD | LARK_SD_ST_RD_CRC | LARK_SD_ST_WR_CRC)
enum rsp { RSP_NONE, RSP_R1, RSP_R1B, RSP_R2, RSP_R3, RSP_READ, RSP_WRITE };
static const struct { uint8_t mode, fail; } rsp_kind[] =
{
    [RSP_NONE]  = { LARK_SD_CTL_NO_RSP, 0 },
    [RSP_R1]    = { LARK_SD_CTL_SHORT, FAIL_ANY },  /* also R6 and R7 */
    [RSP_R1B]   = { LARK_SD_CTL_BUSY, FAIL_CMD },
    [RSP_R2]    = { LARK_SD_CTL_LONG, FAIL_CMD },
    [RSP_R3]    = { LARK_SD_CTL_SHORT, FAIL_NO_RSP },   /* no CRC */
    [RSP_READ]  = { LARK_SD_CTL_READ, FAIL_ANY },
    [RSP_WRITE] = { LARK_SD_CTL_WRITE, FAIL_ANY },
};

/* LARK_SD_CTL_DELAY's code for each bus clock, up to its rate (firmware
 * analysis) */
static const struct { unsigned max_hz, delay; } clk_delays[] =
{
    { 199999, 0xf }, { 15000000, 0xa }, { 30000000, 9 }, { UINT_MAX, 8 },
};

static tCardInfo card_info;
static struct mutex sd_mutex;
static bool card_ready;
static bool block_addressing;
static long last_activity;
static unsigned clk_delay;
/* For buffers the DMA can't use directly (not cache-line aligned) */
static uint32_t bounce[SD_BLOCK_SIZE / 4] CACHEALIGN_ATTR;

static void set_clock(unsigned hz)
{
    unsigned d;
    if (hz < 2000000) {
        d = (LARK_CLK_SD_BASE_HZ / 128 + hz - 1) / hz;
        LARK_CLK_SD0 = LARK_CLK_SD_DIV128 | (d - 1);
    } else if (hz <= LARK_CLK_SD_BASE_HZ) {
        d = (LARK_CLK_SD_BASE_HZ + hz - 1) / hz;
        LARK_CLK_SD0 = d - 1;
    } else {
        d = (LARK_PLL_HZ + hz - 1) / hz;
        LARK_CLK_SD0 = LARK_CLK_SD_PLL | (d - 1);
    }
    unsigned i = 0;
    while (hz > clk_delays[i].max_hz)
        i++;
    clk_delay = clk_delays[i].delay;
}

/* After a failure: a reset pulse clears the host; its set-up comes back */
static void host_recover(void)
{
    uint32_t en = LARK_SD_EN;
    lark_module_start(LARK_MODULE_SD0);
    LARK_SD_EN = en;
}

static bool wait_done(long timeout)
{
    long end = current_tick + timeout;
    while (LARK_SD_CTL & LARK_SD_CTL_START)
        if (TIME_AFTER(current_tick, end))
            return false;
    return true;
}

static void start_cmd(uint32_t cmd, uint32_t arg, enum rsp kind,
                      unsigned blocks, unsigned block_size)
{
    bool data = kind == RSP_READ || kind == RSP_WRITE;
    LARK_SD_CTL = rsp_kind[kind].mode | LARK_SD_CTL_DELAY(clk_delay) |
                  LARK_SD_CTL_FIXED | (data ? LARK_SD_CTL_DATA : 0);
    LARK_SD_ARG = arg;
    LARK_SD_CMD = cmd;
    LARK_SD_BLK_NUM = blocks;
    LARK_SD_BLK_SIZE = block_size;
    LARK_SD_CTL |= LARK_SD_CTL_START;
}

static int send_cmd(uint32_t cmd, uint32_t arg, enum rsp kind, uint32_t *resp)
{
    start_cmd(cmd, arg, kind, 0, 0);
    if (!wait_done(2 * HZ)) {
        host_recover();
        return -1;
    }
    if (LARK_SD_STATE & rsp_kind[kind].fail) {
        host_recover();
        return -2;
    }
    if (kind == RSP_R1B && !(LARK_SD_STATE & LARK_SD_ST_DAT0)) {
        long end = current_tick + 2 * HZ;
        LARK_SD_CTL |= LARK_SD_CTL_BUSYWAIT;
        while (!(LARK_SD_STATE & LARK_SD_ST_DAT0) && !TIME_AFTER(current_tick, end));
        LARK_SD_CTL &= ~LARK_SD_CTL_BUSYWAIT;
        if (!(LARK_SD_STATE & LARK_SD_ST_DAT0))
            return -3;
    }
    if (resp && kind == RSP_R2) {
        for (int i = 0; i < 4; i++)
            resp[i] = LARK_SD_RSP(3 - i);
    } else if (resp) {
        *resp = (LARK_SD_RSP(0) >> 8) | (LARK_SD_RSP(1) << 24);
    }
    return 0;
}

static int send_acmd(uint32_t cmd, uint32_t arg, enum rsp kind, uint32_t *resp)
{
    int rc = send_cmd(SD_APP_CMD, card_info.rca, RSP_R1, NULL);
    return rc ? rc : send_cmd(cmd, arg, kind, resp);
}

/* A data command's blocks by DMA between BUF (cache-line aligned) and the
 * host's FIFO window. Other threads run meanwhile. */
static int dma_blocks(uint32_t cmd, uint32_t arg, bool write, void *buf,
                      unsigned blocks, unsigned block_size)
{
    const unsigned bytes = blocks * block_size;
    const uint32_t fifo = (uintptr_t)&LARK_SD_FIFO_DATA;
    const enum rsp kind = write ? RSP_WRITE : RSP_READ;

    if (write)
        commit_dcache_range(buf, bytes);
    else
        discard_dcache_range(buf, bytes);
    LARK_DMA_CTL(SD_DMA_CH) = LARK_DMA_CTL_BURST1 |
        (write ? LARK_DMA_CTL_TO_SLOT(LARK_DMA_SLOT_SD0)
               : LARK_DMA_CTL_FROM_SLOT(LARK_DMA_SLOT_SD0));
    LARK_DMA_SRC(SD_DMA_CH) = write ? lark_dma_address(buf) : fifo;
    LARK_DMA_DST(SD_DMA_CH) = write ? fifo : lark_dma_address(buf);
    LARK_DMA_LEN(SD_DMA_CH) = bytes;
    LARK_DMA_START(SD_DMA_CH) = LARK_DMA_GO;

    LARK_SD_EN |= LARK_SD_EN_DMA;
    LARK_SD_STATE = (LARK_SD_STATE & ~LARK_SD_ST_DMA_9) | LARK_SD_ST_DMA;
    start_cmd(cmd, arg, kind, blocks, block_size);

    long end = current_tick + blocks * HZ / 2 + HZ / 10;
    bool ok = true;
    while ((LARK_SD_CTL & LARK_SD_CTL_START) || (LARK_DMA_START(SD_DMA_CH) & LARK_DMA_GO)) {
        if ((LARK_SD_STATE & LARK_SD_ST_NO_RSP) || TIME_AFTER(current_tick, end)) {
            ok = false;
            break;
        }
        yield();
    }
    uint32_t state = LARK_SD_STATE;
    LARK_SD_STATE = state & ~(LARK_SD_ST_DMA | LARK_SD_ST_DMA_9);
    LARK_SD_EN &= ~LARK_SD_EN_DMA;
    if (!ok)
        LARK_DMA_START(SD_DMA_CH) = 0;
    LARK_DMA_PEND = LARK_DMA_DONE(SD_DMA_CH) | LARK_DMA_HALF(SD_DMA_CH);

    if (ok && !(state & rsp_kind[kind].fail)) {
        if (!write)
            discard_dcache_range(buf, bytes);
        return 0;
    }
    dev_log("sd: cmd%lu %08lx: %lu bytes left, state %08lx",
                (unsigned long)cmd, (unsigned long)arg,
                (unsigned long)LARK_DMA_REMAIN(SD_DMA_CH), (unsigned long)state);
    host_recover();
    return -1;
}

/* CMD6 to high-speed timing; the card's 64-byte answer has function group
 * 1's new setting in byte 16, bits 3:0 (SD spec, switch function status). */
static bool switch_high_speed(void)
{
    if (dma_blocks(SD_SWITCH_FUNC, SD_SWITCH_HS, false, bounce, 1,
                   SD_SWITCH_BYTES))
        return false;
    return (((uint8_t *)bounce)[16] & 0xf) == 1;
}

static int wait_card_ready(void)
{
    long end = current_tick + HZ;
    uint32_t status;
    do {
        if (send_cmd(SD_SEND_STATUS, card_info.rca, RSP_R1, &status))
            return -1;
        if ((status & SD_R1_READY) && ((status >> 9) & 0xf) == SD_TRAN)
            return 0;
        yield();
    } while (!TIME_AFTER(current_tick, end));
    return -2;
}

static void bus_pins(bool host)
{
    for (unsigned i = 0; i < ARRAYLEN(sd_bus_pins); i++) {
        if (host)
            lark_pin_mode(LARK_PAD_SD, sd_bus_pins[i], SD_PIN_MODE);
        else
            lark_gpio_output(LARK_PAD_SD, sd_bus_pins[i], false);
    }
    if (host)
        lark_pin_mode(LARK_PAD_SD, PIN_SD_CLK, SD_CLK_PIN_MODE);
    else
        lark_gpio_output(LARK_PAD_SD, PIN_SD_CLK, false);
}

static int card_init(void)
{
    uint32_t r, ocr = 0;

    if (lark_gpio_get(PIN_SD_DETECT)) {
        sleep(HZ / 10);
        if (lark_gpio_get(PIN_SD_DETECT))
            return -1;                  /* no card */
    }

    /* Power cycle with the bus held low, so the card starts from reset */
    bus_pins(false);
    lark_gpio_output(LARK_PAD_SD, PIN_SD_POWER, false);
    sleep(HZ / 5);
    lark_gpio_set(LARK_PAD_SD, PIN_SD_POWER, true);
    sleep(HZ / 50);
    bus_pins(true);

    lark_module_start(LARK_MODULE_SD0);
    lark_module_clock(LARK_MODULE_DMA, true);
    set_clock(SD_INIT_HZ);
    LARK_SD_EN = (LARK_SD_EN & ~LARK_SD_EN_WIDTH_MASK) | LARK_SD_EN_INIT;

    card_info.rca = 0;
    send_cmd(SD_GO_IDLE_STATE, 0, RSP_NONE, NULL);
    sleep(1);
    bool v2 = send_cmd(SD_SEND_IF_COND, 0x1aa, RSP_R1, &r) == 0 &&
              (r & 0xfff) == 0x1aa;

    for (int i = 0; i < 100 && !(ocr & SD_OCR_READY); i++) {
        if (i)
            sleep(HZ / 50);
        int rc = send_acmd(SD_APP_OP_COND, SD_OCR_REQUEST, RSP_R3, &ocr);
        if (rc) {
            /* SD only: both players take a microSD card, and MMC is not
             * supported (it would need CMD1 and EXT_CSD) */
            dev_log("sd: no answer to ACMD41 (%d, v2 %d): not an SD card?",
                        rc, v2);
            return -2;
        }
    }
    if (!(ocr & SD_OCR_READY))
        return -3;
    card_info.ocr = ocr;
    block_addressing = ocr & SD_OCR_CCS;

    if (send_cmd(SD_ALL_SEND_CID, 0, RSP_R2, (uint32_t *)card_info.cid))
        return -4;
    if (send_cmd(SD_SEND_RELATIVE_ADDR, 0, RSP_R1, &r))
        return -5;
    card_info.rca = r & 0xffff0000;
    if (send_cmd(SD_SEND_CSD, card_info.rca, RSP_R2, (uint32_t *)card_info.csd))
        return -6;
    sd_parse_csd(&card_info);
    if (send_cmd(SD_SELECT_CARD, card_info.rca, RSP_R1B, NULL))
        return -7;
    if (send_acmd(SD_SET_BUS_WIDTH, 2, RSP_R1, NULL))
        return -8;
    LARK_SD_EN = (LARK_SD_EN & ~LARK_SD_EN_WIDTH_MASK) | LARK_SD_EN_4BIT;
    if (!block_addressing && send_cmd(SD_SET_BLOCKLEN, SD_BLOCK_SIZE, RSP_R1, NULL))
        return -9;
    bool hs = switch_high_speed();
    set_clock(hs ? SD_HS_HZ : SD_DATA_HZ);

    dev_log("sd: v2 %d hs %d ocr %08lx cid %08lx %08lx %08lx %08lx",
                v2, hs, (unsigned long)ocr, card_info.cid[0], card_info.cid[1],
                card_info.cid[2], card_info.cid[3]);
    dev_log("sd: csd %08lx %08lx %08lx %08lx, %lu blocks",
                card_info.csd[0], card_info.csd[1], card_info.csd[2],
                card_info.csd[3], (unsigned long)card_info.numblocks);
    return 0;
}

int sd_init(void)
{
    mutex_init(&sd_mutex);
    lark_gpio_input(LARK_PAD_SD, PIN_SD_DETECT);
    int rc = card_init();
    if (rc) {
        dev_log("sd: init failed (%d)", rc);
        return 0;                       /* nothing mounts; not fatal */
    }
    card_info.initialized = 1;
    card_ready = true;
    last_activity = current_tick;
    return 0;
}

/* A card is started once, at boot. One taken out of the player and put back,
 * or another one, is idle: it answers no transfer until it is started again.
 * It mustn't be: the filesystem's cached sectors, its place in the FAT and
 * the open files are of the card as it was, and a write with them destroys
 * what was put on it elsewhere. So after a failed transfer the card is asked
 * at the address it got at boot (CMD13). One that kept its power answers, and
 * the request fails as before. One that was out doesn't: then nothing is read
 * or written any more, the player says that the card was removed, and a key
 * restarts it. */
static bool card_out;

/* The bus has just had an error, so one lost answer proves nothing. A card
 * still busy with a write answers too. */
#define KEPT_STATE_TRIES 8
static bool card_kept_state(void)
{
    for (int t = 0; t < KEPT_STATE_TRIES; t++) {
        uint32_t status;
        if (t)
            sleep(1);
        if (send_cmd(SD_SEND_STATUS, card_info.rca, RSP_R1, &status) == 0 &&
            ((status >> 9) & 0xf) >= SD_STBY)
            return true;
    }
    return false;
}

/* Everything Rockbox knows of the card is out of date and its own files are
 * on it, so only a restart helps: at a key press, or on battery a power-off
 * after NO_CARD_OFF_S. This keeps the driver's lock, so no thread gets at the
 * card any more; those that don't need it run on, hence the drawing again
 * and again. In English: the translation may be on the card that is gone. */
#define NO_CARD_OFF_S 300
static void card_was_out(void)
{
    static const char *const lines[] = { "Card was removed.", "Press a key." };
    long off_tick = current_tick + NO_CARD_OFF_S * HZ;
    bool released = false;

    for (unsigned n = 0; ; n++) {
        if (n % 5u == 0u) {
            struct viewport *vp = lcd_set_viewport(NULL);
            int font = lcd_getfont();
            unsigned fg = lcd_get_foreground(), bg = lcd_get_background();
            int w, h;
            lcd_setfont(FONT_SYSFIXED);
            lcd_set_foreground(LCD_BLACK);
            lcd_set_background(LCD_WHITE);
            lcd_clear_display();
            for (int i = 0; i < (int)ARRAYLEN(lines); i++) {
                lcd_getstringsize(lines[i], &w, &h);
                lcd_putsxy((LCD_WIDTH - w) / 2, LCD_HEIGHT / 2 + (i - 1) * h,
                           lines[i]);
            }
            lcd_update();
            lcd_set_foreground(fg);
            lcd_set_background(bg);
            lcd_setfont(font);
            lcd_set_viewport(vp);
            backlight_on();
        }
        sleep(HZ / 10);
        if (button_status() == BUTTON_NONE)
            released = true;
        else if (released)
            system_reboot();
        if (charger_inserted())
            off_tick = current_tick + NO_CARD_OFF_S * HZ;
        if (TIME_AFTER(current_tick, off_tick))
            power_off();
    }
}

static int transfer(sector_t start, int count, void *buf, bool write)
{
    if (!card_ready)
        return -ENODEV;
    if (count <= 0 || start + count > card_info.numblocks)
        return -EINVAL;

    mutex_lock(&sd_mutex);
    uint8_t *p = buf;
    int rc = card_out ? -1 : 0;
    while (count && !rc) {
        bool aligned = !((uintptr_t)p & (CACHEALIGN_SIZE - 1));
        unsigned n = aligned ? MIN(count, MAX_BLOCKS) : 1;
        uint32_t addr = block_addressing ? start : start * SD_BLOCK_SIZE;
        void *dma_buf = aligned ? (void *)p : bounce;
        uint32_t cmd = write ? (n > 1 ? SD_WRITE_MULTIPLE_BLOCK : SD_WRITE_BLOCK)
                             : (n > 1 ? SD_READ_MULTIPLE_BLOCK : SD_READ_SINGLE_BLOCK);

        if (write && !aligned)
            memcpy(bounce, p, SD_BLOCK_SIZE);
        rc = dma_blocks(cmd, addr, write, dma_buf, n, SD_BLOCK_SIZE);
        if (n > 1 && send_cmd(SD_STOP_TRANSMISSION, 0, RSP_R1B, NULL))
            rc = rc ? rc : -2;
        if (write && !rc)
            rc = wait_card_ready();
        if (!write && !aligned && !rc)
            memcpy(p, bounce, SD_BLOCK_SIZE);
        start += n;
        count -= n;
        p += n * SD_BLOCK_SIZE;
    }
    if (rc && !card_out && !card_kept_state()) {
        dev_log("sd: the card was out");
        card_out = true;
    }
    /* a PC that has the card gets an error; the message comes with Rockbox's
     * first access after it */
    if (card_out && !usb_exclusive_storage())
        card_was_out();
    last_activity = current_tick;
    mutex_unlock(&sd_mutex);
    return rc ? -EIO : 0;
}

int sd_read_sectors(IF_MD(int drive,) sector_t start, int count, void *buf)
{
    IF_MD((void)drive;)
    return transfer(start, count, buf, false);
}

int sd_write_sectors(IF_MD(int drive,) sector_t start, int count, const void *buf)
{
    IF_MD((void)drive;)
    return transfer(start, count, (void *)buf, true);
}

bool sd_present(IF_MD_NONVOID(int drive))
{
    IF_MD((void)drive;)
    return card_ready;
}

bool sd_removable(IF_MD_NONVOID(int drive))
{
    IF_MD((void)drive;)
    return false;
}

tCardInfo *card_get_info_target(int card_no)
{
    return card_no == 0 && card_ready ? &card_info : NULL;
}

int sd_event(long id, intptr_t data)
{
    return storage_event_default_handler(id, data, last_activity, STORAGE_SD);
}

long sd_last_disk_activity(void) { return last_activity; }
bool sd_disk_is_active(void) { return false; }
int sd_num_drives(int first_drive) { (void)first_drive; return 1; }
int sd_spinup_time(void) { return 0; }
void sd_enable(bool on) { (void)on; }
void sd_sleepnow(void) { }
int sd_soft_reset(void) { return 0; }
void sd_close(void) { }
